#include "space/Components/JTSBossStasisPresentationComponent.h"
#include "Camera/CameraModifier_CameraShake.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/PlayerController.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "TimerManager.h"
#include "Sound/SoundBase.h"
#include "space/Characters/JTSPlanetBoss.h"
#include "space/Components/JTSBossEmergenceFeedbackComponent.h"
#include "space/Components/JTSBossStasisCombatComponent.h"

namespace
{
constexpr float ImpactEnd = .35f;
constexpr float WakeTime = .6f;
constexpr float Rupture = UJTSBossStasisCombatComponent::RuptureSeconds;
constexpr float Settle = 2.1f;
constexpr FTimerManagerTimerParameters TransitionLoop{ .bLoop = true, .bMaxOncePerFrame = true };

void StopParticles(TArray<TWeakObjectPtr<UNiagaraComponent>>& Effects)
{
	for (auto& FX : Effects) if (FX.IsValid()) FX->DestroyComponent();
	Effects.Reset();
}
}

UNiagaraComponent* UJTSBossStasisPresentationComponent::PlayParticles(UNiagaraSystem* System,
	FVector Point, FQuat Rotation, float Age)
{
	if (!System) return nullptr;
	auto* FX = UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, System, Point, Rotation.Rotator(),
		FVector(BodyScale), true, true, ENCPoolMethod::None, false);
	if (FX)
	{
		ActionParticles.Add(FX);
		if (Age > .035f) FX->AdvanceSimulationByTime(Age, 1.f / 60);
	}
	return FX;
}

void UJTSBossStasisPresentationComponent::SetChainsLive(bool bLive)
{
	if (!bLive)
	{
		StopParticles(ChainArcs);
		return;
	}
	if (!ChainArcs.IsEmpty() || !ChainEnergizedArc || GetNetMode() == NM_DedicatedServer) return;
	auto* Mesh = CastChecked<AJTSPlanetBoss>(GetOwner())->Mesh.Get();
	// Each fork spans a short group of rigid links. The imported chain runs along local -Y.
	for (const FName Bone : ArcBones)
	{
		if (!Mesh->DoesSocketExist(Bone)) continue;
		if (auto* Arc = UNiagaraFunctionLibrary::SpawnSystemAttached(ChainEnergizedArc, Mesh, Bone,
			FVector::ZeroVector, FRotator(0, -90, 0), EAttachLocation::KeepRelativeOffset,
			false, true, ENCPoolMethod::None, false))
			ChainArcs.Add(Arc);
	}
}

void UJTSBossStasisPresentationComponent::Flash(FVector Point, FLinearColor Color, float Radius, float Intensity)
{
	auto* Light = FlashLight.Get();
	if (Intensity <= .001f)
	{
		if (Light) Light->DestroyComponent();
		FlashLight.Reset();
		return;
	}
	if (!Light)
	{
		Light = NewObject<UPointLightComponent>(GetOwner(), NAME_None, RF_Transient);
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetCastShadows(PresentedAction == EJTSBossAction::Phase2Transform);
		Light->SetUseInverseSquaredFalloff(false);
		Light->SetLightFalloffExponent(2.f);
		Light->SetAttenuationRadius(Radius);
		Light->SetWorldLocation(Point);
		Light->RegisterComponent();
		FlashLight = Light;
	}
	Light->SetWorldLocation(Point);
	Light->SetLightColor(Color);
	Light->SetIntensity(Intensity);
}

void UJTSBossStasisPresentationComponent::ResetTransition()
{
	if (ShellHitTime >= 0) UpdateShellHit(UJTSBossStasisCombatComponent::FlinchSeconds);
	StopParticles(ActionParticles);
	Stars.Reset();
	Vents.Reset();
	if (FlashLight.IsValid()) FlashLight->DestroyComponent();
	FlashLight.Reset();
}

void UJTSBossStasisPresentationComponent::PresentStagger()
{
	auto* Boss = CastChecked<AJTSPlanetBoss>(GetOwner());
	const auto* Combat = Boss->Combat.Get();
	const float Time = Combat->GetActionElapsed();
	const FVector Contact = Combat->GetSecondAim();
	if (!Contact.IsZero() && Time < ImpactEnd)
	{
		const FVector Up = Boss->GetActorUpVector();
		const FVector Bounce = FVector::VectorPlaneProject(Boss->GetActorLocation() - Contact, Up);
		PlayCue(Cues.FindRef(EJTSBossAction::Stagger), Contact, .68f, Time);
		PlayParticles(PillarImpact, Contact, FRotationMatrix::MakeFromXZ(Bounce, Up).ToQuat(), Time);
		const auto* PC = GetWorld()->GetFirstPlayerController();
		if (PC && PC->PlayerCameraManager && PC->GetPawn() && Time < .23f
			&& Combat->IsInEncounterArea(PC->GetPawn()->GetActorLocation(), 0))
		{
			const float Distance = FVector::Dist(PC->GetPawn()->GetActorLocation(), Contact);
			FAddCameraShakeParams Params(.46f * (1.f - FMath::SmoothStep(300.f, 2700.f, Distance)));
			Params.DurationOverride = .23f - Time;
			PC->PlayerCameraManager->StartCameraShake(UJTSGroundTremorShake::StaticClass(), Params);
		}
	}
	const float End = Combat->GetActionDuration() - WakeTime;
	if (Time < End)
	{
		Schedule(ImpactEnd - Time, [this, Boss]
		{
			Stars = PlayParticles(HeadDizzyStars, Boss->Mesh->GetSocketLocation(HeadBone)
				+ Boss->GetActorUpVector() * StarHeight, Boss->GetActorQuat());
		});
		float SideSign = 1.f;
		for (float At : { 1.09f, 2.86f, 3.64f })
		{
			SideSign *= -1;
			if (At <= Time || At + .2f > End) continue;
			Schedule(At - Time, [this, Boss, SideSign]
			{
				const auto* Rules = Boss->FindComponentByClass<UJTSBossStasisCombatComponent>();
				const FVector Waist = Boss->Mesh->GetSocketLocation(Rules->WaistSocket);
				const FQuat Side = Boss->GetActorQuat() * FQuat(FVector::UpVector, SideSign > 0 ? 0.f : UE_PI);
				PlayParticles(SeamDischarge, Waist + Side.GetRightVector() * (143 * BodyScale), Side);
			});
		}
	}
	GetWorld()->GetTimerManager().SetTimer(MotionTimer, this, &ThisClass::UpdateStagger, 1.f / 60, TransitionLoop);
	UpdateStagger();
}

void UJTSBossStasisPresentationComponent::ShowShellHit(FVector Offset, FVector Direction, double Start)
{
	auto* Boss = CastChecked<AJTSPlanetBoss>(GetOwner());
	if (PresentedAction != EJTSBossAction::Stagger || Boss->Combat->GetActionStart() != Start) return;
	ShellHitTime = Boss->Combat->GetActionElapsed();
	ShellDirection = Direction;
	Boss->Mesh->SetVectorParameterValueOnMaterials(TEXT("ShellHit"), Offset);
	const FVector Contact = Boss->GetActorLocation() + Offset;
	const FQuat Frame = FRotationMatrix::MakeFromXZ(-Direction, Boss->GetActorUpVector()).ToQuat();
	if (auto* Sparks = Particles(ChainScrapeSparks, Contact - Direction * 8, Frame, FVector(.62)))
	{
		Effects.Add(Sparks);
		Schedule(.18f, [Weak = TWeakObjectPtr<UNiagaraComponent>(Sparks)]
		{
			if (Weak.IsValid()) Weak->DestroyComponent();
		});
	}
	UpdateShellHit(0);
}

void UJTSBossStasisPresentationComponent::UpdateShellHit(float Time)
{
	// Single damped compression. No recoil on the actor root, chains or collision boxes.
	const float T = FMath::Clamp(Time / UJTSBossStasisCombatComponent::FlinchSeconds, 0.f, 1.f);
	const float Pulse = FMath::SmoothStep(0.f, .21f, T) * FMath::Square(1.f - FMath::SmoothStep(.21f, 1.f, T));
	const FVector Push = ShellDirection * (3.f * Pulse);
	auto* Mesh = CastChecked<AJTSPlanetBoss>(GetOwner())->Mesh.Get();
	Mesh->SetVectorParameterValueOnMaterials(TEXT("ShellPush"), Push);
	Mesh->SetScalarParameterValueOnMaterials(TEXT("ShellFlash"), FMath::Square(1.f - FMath::Min(1.f, T * 1.65f)));
	if (T >= 1) ShellHitTime = -1;
}

void UJTSBossStasisPresentationComponent::UpdateStagger()
{
	auto* Boss = CastChecked<AJTSPlanetBoss>(GetOwner());
	const auto* Combat = Boss->Combat.Get();
	auto* Mesh = Boss->Mesh.Get();
	const float T = Combat->GetActionElapsed();
	if (ShellHitTime >= 0) UpdateShellHit(T - ShellHitTime);
	const float Left = Combat->GetActionDuration() - T;
	// The tether interrupt lasts longer than pillar stun. Keep the final wake at real speed.
	if (Combat->GetActionDuration() > 4.5f)
	{
		Mesh->SetPlayRate(Left > WakeTime ? 3.9f / (Combat->GetActionDuration() - WakeTime) : 1.f);
		Mesh->SetPosition(Left > WakeTime ? T * Mesh->GetPlayRate() : 4.5f - Left, false);
	}
	const float Off = FMath::SmoothStep(.025f, .29f, T);
	const float Body = 1.f - .925f * Off * FMath::SmoothStep(.015f, .44f, Left);
	const float Eyes = 1.f - .94f * Off * FMath::SmoothStep(.34f, WakeTime, Left);
	Mesh->SetScalarParameterValueOnMaterials(TEXT("StasisPower"), Body);
	Mesh->SetScalarParameterValueOnMaterials(TEXT("EyePower"), Eyes);
	const FVector Contact = Combat->GetSecondAim();
	if (!Contact.IsZero() && (T < ImpactEnd || FlashLight.IsValid()))
		Flash(Contact - Boss->GetActorForwardVector() * 47, FLinearColor(1, .29f, .035f), 465,
			6.f * FMath::Square(1.f - FMath::SmoothStep(.01f, .23f, T)));
	if (Stars.IsValid())
	{
		if (Left <= WakeTime)
		{
			Stars->DestroyComponent();
			Stars.Reset();
		}
		else
		{
			const FVector Up = Boss->GetActorUpVector();
			const FVector Point = Mesh->GetSocketLocation(HeadBone) + Up * (StarHeight + 5 * FMath::Sin(T * 6));
			// Tilt the orbit towards the local viewer to separate near and far stars at eye level.
			const auto* PC = GetWorld()->GetFirstPlayerController();
			const FVector ToView = PC && PC->PlayerCameraManager
				? PC->PlayerCameraManager->GetCameraLocation() - Point : FVector::ZeroVector;
			const FVector Tilt = FVector::VectorPlaneProject(ToView, Up).GetSafeNormal();
			const FQuat Bank = FQuat::FindBetweenNormals(Up, (Up + Tilt * .43).GetSafeNormal());
			const FQuat Orbit = Bank * FQuat(Up, T * 3.42f) * Boss->GetActorQuat();
			Stars->SetWorldLocationAndRotation(Point, Orbit);
		}
	}
	if (Left < .16f && Boss->FindComponentByClass<UJTSBossStasisCombatComponent>()->IsPhaseTwo())
		SetChainsLive(true);
}

void UJTSBossStasisPresentationComponent::PresentMolt()
{
	auto* Boss = CastChecked<AJTSPlanetBoss>(GetOwner());
	const auto* Rules = Boss->FindComponentByClass<UJTSBossStasisCombatComponent>();
	const float Time = Boss->Combat->GetActionElapsed();
	const FVector Floor = Boss->GetActorLocation() + Boss->GetActorUpVector() * 16;
	const FQuat Frame = Boss->GetActorQuat();
	if (Time < Rupture)
	{
		PlayCue(StrainCue, Boss->Mesh->GetSocketLocation(Rules->WaistSocket), .46f, Time);
		Vents = PlayParticles(PressureLeaks, Boss->Mesh->GetSocketLocation(Rules->WaistSocket), Frame, Time);
		PlayParticles(Inflow, Floor, Frame, Time);
	}
	if (Time < Settle)
		Schedule(Rupture - Time, [this, Boss, Rules, Frame, Floor]
		{
			const float Age = Boss->Combat->GetActionElapsed() - Rupture;
			const FVector Ring = Boss->Mesh->GetSocketLocation(Rules->WaistSocket);
			PlayCue(Cues.FindRef(EJTSBossAction::Phase2Transform), Ring, .68f, Age);
			PlayParticles(ShatterBurst, Ring, Frame, Age);
			const FVector Up = Boss->GetActorUpVector();
			PlayParticles(RimeFront, FVector::PointPlaneProject(Ring, Floor, Up), Frame, Age);
		});
	Schedule(Settle - Time, [this, Floor, Frame]
	{
		SetChainsLive(true);
		PlayParticles(RimeAfterglow, Floor, Frame);
	});
	GetWorld()->GetTimerManager().SetTimer(MotionTimer, this, &ThisClass::UpdateMolt, 1.f / 60, TransitionLoop);
	UpdateMolt();
}

void UJTSBossStasisPresentationComponent::UpdateMolt()
{
	auto* Boss = CastChecked<AJTSPlanetBoss>(GetOwner());
	auto* Mesh = Boss->Mesh.Get();
	const auto* Rules = Boss->FindComponentByClass<UJTSBossStasisCombatComponent>();
	const FVector Waist = Mesh->GetSocketLocation(Rules->WaistSocket);
	const float T = Boss->Combat->GetActionElapsed();
	const float Age = T - Rupture;
	const float Load = FMath::SmoothStep(.04f, Rupture, T) * (1.f - FMath::SmoothStep(0.f, .32f, Age));
	Mesh->SetScalarParameterValueOnMaterials(TEXT("SeamPressure"), Load);
	Mesh->SetScalarParameterValueOnMaterials(TEXT("Phase2"), FMath::SmoothStep(Rupture, Settle, T));
	Mesh->SetScalarParameterValueOnMaterials(TEXT("ChainCharge"), FMath::SmoothStep(1.98f, 2.48f, T));
	if (Vents.IsValid()) Vents->SetWorldLocation(Waist);
	if (Age >= 0 && (T < Settle || FlashLight.IsValid()))
	{
		const float Peak = 1.f - FMath::SmoothStep(.05f, .62f, Age);
		const float Echo = FMath::SmoothStep(.16f, .34f, Age) * (1.f - FMath::SmoothStep(.34f, .94f, Age));
		const FLinearColor Tint = FMath::Lerp(FLinearColor(.025f, .68f, 1), FLinearColor(.58f, .042f, 1),
			FMath::SmoothStep(.14f, .65f, Age));
		Flash(Waist + Boss->GetActorUpVector() * (158 * BodyScale), Tint, 3200, Peak * 5.2f + Echo * 2.f);
	}
}
