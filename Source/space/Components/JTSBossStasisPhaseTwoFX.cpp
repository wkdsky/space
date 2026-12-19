#include "space/Components/JTSBossStasisPresentationComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "NiagaraComponent.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "space/Characters/JTSPlanetBoss.h"
#include "space/Components/JTSBossStasisCombatComponent.h"

namespace
{
using FStasis = UJTSBossStasisCombatComponent;
using EStasisAction = EJTSBossAction;
constexpr FTimerManagerTimerParameters MotionLoop{ .bLoop = true, .bMaxOncePerFrame = true };
}

void UJTSBossStasisPresentationComponent::SetPhaseLight(float Intensity)
{
	auto* Boss = CastChecked<AJTSPlanetBoss>(GetOwner());
	Boss->Mesh->SetScalarParameterValueOnMaterials(TEXT("Phase2"), Intensity);
	for (UStaticMeshComponent* Layer : Mist)
		Layer->SetVisibility(Intensity <= 0 && PresentedAction != EStasisAction::Death
			&& PresentedAction != EStasisAction::Stagger && PresentedAction != EStasisAction::Phase2Transform);
}

void UJTSBossStasisPresentationComponent::Trail(int32 Side, float Delay, float Lifetime)
{
	if (!ChainTips.IsValidIndex(Side) || Delay + Lifetime <= 0) return;
	Schedule(Delay, [this, Side, Delay, Lifetime]
	{
		if (auto* FX = Particles(ChainWhipRibbon, FVector::ZeroVector, FQuat::Identity, FVector::OneVector, ChainTips[Side]))
		{
			Effects.Add(FX);
			Schedule(Lifetime + FMath::Min(0.f, Delay), [Weak = TWeakObjectPtr<UNiagaraComponent>(FX)]
			{
				if (Weak.IsValid()) Weak->Deactivate();
			});
		}
	});
}

void UJTSBossStasisPresentationComponent::PresentPhaseTwo(EJTSBossAction Action)
{
	using A = EJTSBossAction;
	auto* Boss = CastChecked<AJTSPlanetBoss>(GetOwner());
	auto* Mesh = Boss->Mesh.Get();
	const auto* Combat = Boss->Combat.Get();
	const float Elapsed = Combat->GetActionElapsed();
	const FVector Floor = Boss->GetActorLocation(), Forward = Boss->GetActorForwardVector(), Up = Boss->GetActorUpVector();
	const FQuat Rotation = Boss->GetActorQuat();
	const auto* Attack = Combat->Attacks.Find(Action);
	if (!Attack) return;
	const float Windup = Attack->Windup;
	const float Left = Windup - Elapsed;
	if (Action == A::CrystalRain)
	{
		Schedule(Left, [Mesh] { Mesh->SetScalarParameterValueOnMaterials(TEXT("RainFlash"), 0); });
		return;
	}
	if (Action == A::ChainVortex)
	{
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const float Peak = Left + Side * FStasis::RightSweepDelay + .4f;
			Schedule(Peak, [this, Mesh, Side, Peak]
			{
				if (ChainTips.IsValidIndex(Side))
					PlayCue(Side ? RightSweepCue.Get() : Cues.FindRef(EJTSBossAction::ChainVortex).Get(),
						Mesh->GetSocketLocation(ChainTips[Side]), .58f, -Peak);
			});
		}
		CueAt(Left + Attack->Active, ChainDropCue, Floor, .60f);
		StartWhips();
		return;
	}
	if (Action == A::AnchorSlingshot && Left > 0)
	{
		auto* Beam = Particles(AnchorBeam, Floor, Rotation);
		Beams.Add(Beam);
		Effects.Add(Beam);
		const FVector Hook = Combat->GetSecondAim();
		if (!Hook.IsZero()) CueAt(.37f - Elapsed, Cues.FindRef(Action), Hook, .57f);
		if (Elapsed < .5f)
			Schedule(.37f - Elapsed, [this, Hook, Floor, Up]
			{
				const FVector Out = (Floor - Hook).GetSafeNormal();
				PlayParticles(PillarDeflectSparks, Hook, FRotationMatrix::MakeFromXZ(Out, Up).ToQuat());
				Glint(Hook + Out * 44, FLinearColor(1,.23f,.04f), 455, 4, .32f);
			});
		StartWhips();
		return;
	}
	if (Action != A::CrossCombo) return;
	// Advance only the first anticipation. Keep the 1.02 / 1.60 / 2.39 / 4.59 s marker spacing.
	Schedule(Left, [Mesh, Combat, Windup]
	{
		Mesh->SetPlayRate(1.f);
		Mesh->SetPosition(1.02f + Combat->GetActionElapsed() - Windup, false);
	});
	const float UntilImpact = Left + Attack->Active;
	for (int32 I = 0; I < 2; ++I)
	{
		const float Until = Left + I * FStasis::SecondCutDelay;
		Trail(I, Until - .39f, .64f);
		Trail(I, UntilImpact - .31f, .49f);
		const FVector Axis = Forward.RotateAngleAxis(I ? 16. : -16., Up);
		const FVector Point = Floor + Axis * (Attack->Reach * .5);
		CueAt(Until, I ? CrossRightCue : CrossLeftCue, Point, .54f);
		if (Until <= 0) continue;
		Schedule(Until, [this, Point, Axis, Up, I]
		{
			PlayParticles(ChainScrapeSparks, Point, FRotationMatrix::MakeFromXZ(Axis, Up).ToQuat());
			Glint(Point + Up * 57, I ? FLinearColor(.82f,.04f,1) : FLinearColor(.1f,.45f,1), 319, 3, .22f);
		});
	}
	CueAt(UntilImpact, Cues.FindRef(Action), Floor + Forward * (428 * BodyScale), .66f);
	if (UntilImpact + Attack->Recovery <= 0) return;
	Schedule(UntilImpact, [this, Rotation, Floor, UntilImpact, Forward, Up]
	{
		const FVector Pit = Floor + Forward * (428 * BodyScale);
		if (UntilImpact >= -.17f)
		{
			GroundMark(ImpactBasin, Pit, Rotation, 548 * BodyScale, 548 * BodyScale, 1.9f);
			for (int32 I : {-1, 1})
			{
				const FQuat Cut = FQuat(Up, I * .68) * Rotation;
				GroundMark(PlasmaRift, Pit, Cut, 476 * BodyScale, 110 * BodyScale, 1.51f);
				PlayParticles(WhipImpact, Pit + Cut.GetForwardVector() * (78 * BodyScale), Cut);
			}
			Glint(Pit + Up * 95, FLinearColor(.37f,.49f,1), 650, 7.4f, .49f);
		}
		Scorched = 0;
		for (int32 I = 0; I < 3; ++I)
		{
			auto* FX = Particles(CrossLightningWave, Floor, Rotation);
			Beams.Add(FX);
			Effects.Add(FX);
			WaveLights.Add(Glint(Floor, FLinearColor(.18f,.46f,1), 258, 3.12f, 0));
		}
		GetWorld()->GetTimerManager().SetTimer(MotionTimer, this, &ThisClass::UpdateWaves, 1.f / 60, MotionLoop);
		UpdateWaves();
	});
}

void UJTSBossStasisPresentationComponent::StartWhips()
{
	const auto* Combat = CastChecked<AJTSPlanetBoss>(GetOwner())->Combat.Get();
	const auto& Attack = Combat->Attacks.FindChecked(PresentedAction);
	const bool bSpin = PresentedAction == EStasisAction::ChainVortex;
	const float Left = Attack.Windup - Combat->GetActionElapsed();
	NextDeflection = 0;
	for (int I = 0; I < 2; ++I)
	{
		NextScrape[I] = 0;
		bDeflected[I] = false;
		if (bSpin || PresentedAction == EStasisAction::ScissorSweep)
		{
			const float Delay = bSpin ? Left + I * FStasis::RightSweepDelay - .09f : Left - .33f;
			Trail(I, Delay, bSpin ? FStasis::SweepDuration + .14f : .88f);
			auto* Arc = Particles(AnchorBeam, GetOwner()->GetActorLocation(), GetOwner()->GetActorQuat());
			if (Arc) Arc->SetVisibility(false);
			Beams.Add(Arc);
			Effects.Add(Arc);
		}
	}
	GetWorld()->GetTimerManager().SetTimer(MotionTimer, this, &ThisClass::UpdateWhips, 1.f / 60, MotionLoop);
	UpdateWhips();
}

void UJTSBossStasisPresentationComponent::UpdateWhips()
{
	const auto* Boss = CastChecked<AJTSPlanetBoss>(GetOwner());
	const auto* Combat = Boss->Combat.Get();
	const auto* Attack = Combat->Attacks.Find(PresentedAction);
	const float Elapsed = Combat->GetActionElapsed();
	const bool bSpin = PresentedAction == EStasisAction::ChainVortex;
	const bool bAnchor = PresentedAction == EStasisAction::AnchorSlingshot;
	if (!Attack || ChainTips.Num() < 2 || Elapsed >= Attack->Windup + (bAnchor ? 0 : Attack->Active))
	{
		for (auto& Beam : Beams) if (Beam.IsValid()) Beam->DestroyComponent();
		GetWorld()->GetTimerManager().ClearTimer(MotionTimer);
		return;
	}
	const FVector Up = Boss->GetActorUpVector(), Center = Boss->GetActorLocation();
	if (bAnchor)
	{
		if (Beams.IsEmpty() || !Beams[0].IsValid()) return;
		const FVector Tip = Boss->Mesh->GetSocketLocation(ChainTips[0]);
		const FVector Hook = FMath::Lerp(Tip, Combat->GetSecondAim(), FMath::Min(1.f, Elapsed / .38f));
		const FVector Axis = Hook - Tip;
		const auto Twist = FQuat(Axis.GetSafeNormal(UE_SMALL_NUMBER, Up), .26 * FMath::Sin(Elapsed * 47));
		if (Axis.SizeSquared() > 1)
			Beams[0]->SetWorldTransform(FTransform(Twist * FRotationMatrix::MakeFromXZ(Axis, Up).ToQuat(),
				(Tip + Hook) * .5, FVector(Axis.Size() * .01, BodyScale, BodyScale)));
		return;
	}
	for (int32 I = 0; I < 2; ++I)
	{
		const float T = Elapsed - Attack->Windup - (bSpin ? I * FStasis::RightSweepDelay : -.25f);
		auto* Arc = Beams[I].Get();
		if (T < 0 || T > (bSpin ? FStasis::SweepDuration : .69f))
		{
			if (Arc) Arc->SetVisibility(false);
			continue;
		}
		const FVector Tip = Boss->Mesh->GetSocketLocation(ChainTips[I]);
		const FVector Axis = FVector::VectorPlaneProject(Tip - Center, Up).GetSafeNormal();
		const FVector Start = Center + Up * (95 * BodyScale);
		FHitResult Hit;
		const bool bHit = GetWorld()->LineTraceSingleByObjectType(Hit, Start, Start + Axis * Attack->Reach,
			FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(SCENE_QUERY_STAT(StasisWhipView), false, Boss));
		if (bHit && Hit.GetActor() && Hit.GetActor()->ActorHasTag(Boss->FindComponentByClass<FStasis>()->PillarTag))
			ShowDeflection(Hit.ImpactPoint, Hit.ImpactNormal);
		// Carry the discharge from the moving socket to the actual sweep limit, clipped by cover.
		if (Arc)
		{
			const FVector Stop = bHit ? Hit.ImpactPoint : Center + Axis * Attack->Reach + Up * 13;
			const FVector Gap = Stop - Tip;
			const bool bConduct = Gap.SizeSquared() > 16 && (bHit || (Gap | Axis) > 0);
			Arc->SetVisibility(bConduct);
			if (bConduct)
				Arc->SetWorldTransform(FTransform(FRotationMatrix::MakeFromXZ(Gap, Up).ToQuat(),
					(Tip + Stop) * .5, FVector(Gap.Size() * .01, .65 * BodyScale, .72 * BodyScale)));
		}
		if (Elapsed < NextScrape[I]) continue;
		NextScrape[I] = Elapsed + .064f;
		const double Reach = FMath::Min<double>(bHit ? Hit.Distance : Attack->Reach, FVector::Dist(Tip, Center));
		const FVector Along = (Up ^ Axis) * (I ? 1. : -1.);
		PlayParticles(ChainScrapeSparks, Center + Up * 9 + Axis * Reach, FRotationMatrix::MakeFromXZ(Along, Up).ToQuat());
	}
}

void UJTSBossStasisPresentationComponent::ShowDeflection(FVector Contact, FVector Normal)
{
	if (PresentedAction != EStasisAction::ChainVortex && PresentedAction != EStasisAction::ScissorSweep) return;
	const double Time = GetWorld()->GetTimeSeconds();
	if (Time < NextDeflection || GetNetMode() == NM_DedicatedServer) return;
	NextDeflection = Time + .13;
	// The local trace and the replicated hit can report the same pillar over several frames.
	if (PresentedAction == EStasisAction::ChainVortex)
	{
		const auto* Combat = CastChecked<AJTSPlanetBoss>(GetOwner())->Combat.Get();
		const float T = Combat->GetActionElapsed() - Combat->Attacks.FindChecked(PresentedAction).Windup;
		const int32 Side = T >= FStasis::RightSweepDelay ? 1 : 0;
		if (!bDeflected[Side])
		{
			bDeflected[Side] = true;
			PlayCue(DeflectCue, Contact, .52f);
		}
	}
	const FVector Up = GetOwner()->GetActorUpVector();
	PlayParticles(PillarDeflectSparks, Contact + Normal * 6, FRotationMatrix::MakeFromXZ(Normal, Up).ToQuat());
	Glint(Contact + Normal * 53 + Up * 25, FLinearColor(1,.24f,.028f), 393, 5, .31f);
}

void UJTSBossStasisPresentationComponent::ShowSlingSweep(FVector Landing)
{
	if (PresentedAction != EStasisAction::AnchorSlingshot || GetNetMode() == NM_DedicatedServer) return;
	auto* Boss = CastChecked<AJTSPlanetBoss>(GetOwner());
	Boss->Mesh->SetPlayRate(1);
	Boss->Mesh->SetPosition(1.87f, false);
	PlayCue(SlingLandCue, Landing, .63f);
	const FVector Up = Boss->GetActorUpVector(), Forward = Boss->GetActorForwardVector();
	Trail(1, 0, .42f);
	for (int I = 0; I < 5; ++I)
	{
		const FVector Dir = Forward.RotateAngleAxis(64. - I * 32., Up);
		PlayParticles(ChainScrapeSparks, Landing + Dir * (525 * BodyScale) + Up * 7, FRotationMatrix::MakeFromXZ(Dir, Up).ToQuat());
	}
}

void UJTSBossStasisPresentationComponent::UpdateWaves()
{
	auto* Boss = CastChecked<AJTSPlanetBoss>(GetOwner());
	const auto* Attack = Boss->Combat->Attacks.Find(PresentedAction);
	if (!Attack) return;
	const float Time = Boss->Combat->GetActionElapsed() - Attack->Windup - Attack->Active;
	const float Distance = FMath::Max(0.f, Time * FStasis::WaveSpeed);
	const FVector Up = Boss->GetActorUpVector();
	const FVector Floor = Boss->GetActorLocation();
	const FVector Origin = Floor + Up * 24;
	const bool bTrail = Distance - Scorched > 147.f;
	for (int32 I = 0; I < Beams.Num(); ++I)
	{
		auto* Wave = Beams[I].Get();
		auto* Light = WaveLights[I].Get();
		const FVector Axis = Boss->GetActorForwardVector().RotateAngleAxis((I - 1) * FStasis::WaveAngle, Up);
		if (!Wave || Distance >= FStasis::WaveRange || GetWorld()->LineTraceTestByObjectType(Origin, Origin + Axis * Distance,
			FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(SCENE_QUERY_STAT(StasisWaveView), false, Boss)))
		{
			if (Light) Light->DestroyComponent();
			if (Wave) Wave->DestroyComponent();
			continue;
		}
		const FQuat Frame = FRotationMatrix::MakeFromXZ(Axis, Up).ToQuat();
		const FVector Point = Floor + Axis * Distance;
		Wave->SetWorldTransform(FTransform(Frame, Point + Up * 5, FVector(1.22, 1, 1.12) * BodyScale));
		if (Light) Light->SetWorldLocation(Point + Up * 54);
		if (bTrail)
			GroundMark(WaveScorch, Point - Axis * 84, Frame, 210, 107, .91f);
	}
	if (bTrail) Scorched = Distance;
	if (Distance >= FStasis::WaveRange) GetWorld()->GetTimerManager().ClearTimer(MotionTimer);
}
