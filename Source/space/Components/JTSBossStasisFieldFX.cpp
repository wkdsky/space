#include "space/Components/JTSBossStasisPresentationComponent.h"
#include "Components/DecalComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Sound/SoundBase.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "TimerManager.h"
#include "space/Characters/JTSPlanetBoss.h"
#include "space/Components/JTSBossStasisCombatComponent.h"

namespace
{
using FStasisField = UJTSBossStasisCombatComponent;

double StasisClock(const UWorld& World)
{
	const auto* State = World.GetGameState();
	return State ? State->GetServerWorldTimeSeconds() : World.GetTimeSeconds();
}

void Retire(USceneComponent* Part, float Delay)
{
	FTimerHandle Handle;
	Part->GetWorld()->GetTimerManager().SetTimer(Handle,
		FTimerDelegate::CreateWeakLambda(Part, [Part] { Part->DestroyComponent(); }), Delay, false);
}

void RemoveField(TArray<TWeakObjectPtr<USceneComponent>>& Parts)
{
	for (auto& Part : Parts) if (Part.IsValid()) Part->DestroyComponent();
	Parts.Reset();
}
}

UNiagaraComponent* UJTSBossStasisPresentationComponent::Particles(UNiagaraSystem* System, FVector Point,
	FQuat Frame, FVector Scale, FName Socket)
{
	if (!System || GetNetMode() == NM_DedicatedServer || !FApp::CanEverRender()) return nullptr;
	auto* FX = NewObject<UNiagaraComponent>(GetOwner(), NAME_None, RF_Transient);
	FX->SetAutoActivate(false);
	FX->SetAsset(System);
	if (!Socket.IsNone())
	{
		FX->SetupAttachment(CastChecked<AJTSPlanetBoss>(GetOwner())->Mesh, Socket);
		FX->SetAbsolute(false, false, true);
	}
	// Fields with explicit dimensions already carry their gameplay radius.
	if (Scale.Equals(FVector::OneVector) && System != ToxicSporeFog && System != MiteCleansePulse) Scale *= BodyScale;
	FX->SetRelativeTransform(FTransform(Frame, Point, Scale));
	FX->RegisterComponent();
	FX->Activate(true);
	return FX;
}

void UJTSBossStasisPresentationComponent::GroundMark(UMaterialInterface* Surface, FVector Point, FQuat Frame,
	float Length, float Width, float Life, FLinearColor Hue, float HalfArc, float Age)
{
	if (!Surface || Life <= Age || Length < 1 || Width < 1 || GetNetMode() == NM_DedicatedServer) return;
	auto* Mat = UMaterialInstanceDynamic::Create(Surface, this);
	Mat->SetVectorParameterValue(TEXT("Hue"), Hue);
	Mat->SetScalarParameterValue(TEXT("StartSec"), GetWorld()->GetTimeSeconds() - Age);
	Mat->SetScalarParameterValue(TEXT("Lifetime"), Life);
	Mat->SetScalarParameterValue(TEXT("Span"), HalfArc);
	USceneComponent* Mark = nullptr;
	if (Surface == PlasmaRift || Surface == ImpactBasin || Surface == WaveScorch)
	{
		// The arena has an emissive floor. A thin translucent fracture also darkens that channel.
		auto* Layer = NewObject<UStaticMeshComponent>(GetOwner(), NAME_None, RF_Transient);
		Layer->SetStaticMesh(ProjectionMesh);
		Layer->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Layer->SetGenerateOverlapEvents(false);
		Layer->SetCanEverAffectNavigation(false);
		Layer->SetCastShadow(false);
		Layer->SetWorldTransform(FTransform(Frame, Point + Frame.GetUpVector() * 2, FVector(Length, Width, 1) / 100));
		Layer->SetTranslucentSortPriority(Surface == WaveScorch ? -3 : Surface == ImpactBasin ? -2 : -1);
		Layer->SetMaterial(0, Mat);
		Mark = Layer;
	}
	else
	{
		auto* Decal = NewObject<UDecalComponent>(GetOwner(), NAME_None, RF_Transient);
		// Decal projection is local X. Its UV axes are local Z and Y, respectively.
		Decal->DecalSize = FVector(13, Width * .5, Length * .5);
		Decal->SetWorldLocationAndRotation(Point, FRotationMatrix::MakeFromXZ(-Frame.GetUpVector(), Frame.GetForwardVector()).ToQuat());
		Decal->SetFadeScreenSize(0);
		Decal->SetSortOrder(3);
		Decal->SetDecalMaterial(Mat);
		Mark = Decal;
	}
	Mark->RegisterComponent();
	if (Surface == PlasmaRift) Cracks.Add(Mark);
	else Effects.Add(Mark);
	Retire(Mark, Life - Age);
}

UPointLightComponent* UJTSBossStasisPresentationComponent::Glint(FVector Point, FLinearColor Hue,
	float Range, float Power, float Seconds)
{
	if (GetNetMode() == NM_DedicatedServer || !FApp::CanEverRender()) return nullptr;
	auto* Light = NewObject<UPointLightComponent>(GetOwner(), NAME_None, RF_Transient);
	Light->SetMobility(EComponentMobility::Movable);
	Light->SetUseInverseSquaredFalloff(false);
	Light->SetLightFalloffExponent(2.7f);
	Light->SetCastShadows(false);
	Light->SetWorldLocation(Point);
	Light->SetLightColor(Hue);
	Light->SetIntensity(Power);
	Light->SetAttenuationRadius(Range);
	Light->RegisterComponent();
	if (Seconds <= 0) Effects.Add(Light);
	else
	{
		for (int32 I = 1; I < 9; ++I)
		{
			FTimerHandle Step;
			const float T = I / 9.f;
			GetWorld()->GetTimerManager().SetTimer(Step, FTimerDelegate::CreateWeakLambda(Light,
				[Light, T, Power] { Light->SetIntensity(Power * FMath::Square(1.f - T)); }), T * Seconds, false);
		}
		Retire(Light, Seconds);
	}
	return Light;
}

void UJTSBossStasisPresentationComponent::StopFields()
{
	ClearCrystals();
	RemoveField(Cracks);
}

void UJTSBossStasisPresentationComponent::ShowCracks(const TArray<FJTSStasisHazard>& Hazards)
{
	RemoveField(Cracks);
	if (PresentedAction == EJTSBossAction::Death || GetNetMode() == NM_DedicatedServer) return;
	const FVector Up = GetOwner()->GetActorUpVector();
	const double Now = StasisClock(*GetWorld());
	const float Duration = GetOwner()->FindComponentByClass<FStasisField>()->CrackSeconds;
	for (const auto& H : Hazards)
	{
		const FVector Axis = H.End - H.Start;
		const float Life = H.Expires - Now;
		if (Life <= 0 || Axis.SizeSquared() < 1) continue;
		const auto Frame = FRotationMatrix::MakeFromXZ(Axis, Up).ToQuat();
		const FVector Mid = (H.Start + H.End) * .5;
		GroundMark(PlasmaRift, Mid, Frame, Axis.Size(), H.HalfWidth * 2, Duration,
			FLinearColor::White, UE_PI, FMath::Max(0.f, Duration - Life));
		if (auto* FX = Particles(ElectricCrack, Mid + Up * 3, Frame, FVector(Axis.Size() / 1000, H.HalfWidth / 80, BodyScale)))
		{
			Cracks.Add(FX);
			Retire(FX, Life);
		}
	}
}

void UJTSBossStasisPresentationComponent::ShowPulse(FVector Ground, float Radius, bool bCleanse)
{
	if (PresentedAction == EJTSBossAction::Death || GetNetMode() == NM_DedicatedServer) return;
	const FVector Up = GetOwner()->GetActorUpVector();
	const auto R = GetOwner()->GetActorQuat();
	const FLinearColor Hue = bCleanse ? FLinearColor(.08f, 4, 6) : FLinearColor(8, .24f, 3);
	GroundMark(CleanseFront, Ground, R, Radius * 2.12f, Radius * 2.12f, .48f, Hue);
	if (auto* FX = Particles(bCleanse ? MiteCleansePulse : CrystalImpact, Ground + Up * 9, R, FVector(Radius / 350.f)))
		Retire(FX, 1);
	Glint(Ground + Up * 73, Hue.GetClamped(), Radius, 3, .3f);
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now >= NextPulseSound && PresentedAction != EJTSBossAction::Stagger)
	{
		NextPulseSound = Now + .26;
		PlayCue(bCleanse ? CleanseCue : ExplosionCue, Ground, bCleanse ? .45f : .49f);
	}
}

void UJTSBossStasisPresentationComponent::ClearAirborne()
{
	GetWorld()->GetTimerManager().ClearTimer(ShardTimer);
	RemoveField(RainEffects);
	Shards.Reset();
}

void UJTSBossStasisPresentationComponent::ClearCrystals()
{
	ClearAirborne();
	for (auto& Pair : Clouds) if (Pair.Value.IsValid()) Pair.Value->DestroyComponent();
	Clouds.Reset();
}

void UJTSBossStasisPresentationComponent::ShowCrystals(const TArray<FJTSStasisCrystal>& Crystals)
{
	if (GetNetMode() == NM_DedicatedServer) return;
	ClearAirborne();
	if (PresentedAction == EJTSBossAction::Death) { ClearCrystals(); return; }
	const double Now = StasisClock(*GetWorld());
	const FVector Up = GetOwner()->GetActorUpVector();
	const FQuat R = GetOwner()->GetActorQuat();
	// All shards in a salvo share one server timestamp. A later cleanse must not replay it.
	if (!Crystals.IsEmpty() && Now >= Crystals[0].ImpactTime && Crystals[0].ImpactTime > LastCrystalImpact)
	{
		LastCrystalImpact = Crystals[0].ImpactTime;
		const auto* PC = GetWorld()->GetFirstPlayerController();
		if (PC && PC->GetPawn() && PresentedAction != EJTSBossAction::Stagger)
		{
			const FVector Ear = PC->GetPawn()->GetActorLocation();
			FVector Nearest = Crystals[0].Ground;
			for (const auto& C : Crystals)
				if (FVector::DistSquared(C.Ground, Ear) < FVector::DistSquared(Nearest, Ear)) Nearest = C.Ground;
			PlayCue(Cues.FindRef(EJTSBossAction::CrystalRain), Nearest, .48f, Now - LastCrystalImpact);
		}
	}
	// A cleanse can remove a subset. Keep the age and motion of unaffected clouds.
	for (auto It = Clouds.CreateIterator(); It; ++It)
	{
		if (Crystals.ContainsByPredicate([&](const auto& C) { return C.Ground == It.Key() && C.ImpactTime <= Now; })) continue;
		if (It.Value().IsValid()) It.Value()->DestroyComponent();
		It.RemoveCurrent();
	}
	for (const auto& C : Crystals)
	{
		const float Left = C.ImpactTime - Now;
		const float Life = Left + FStasisField::FogSeconds;
		if (Life <= 0 || Clouds.Contains(C.Ground)) continue;
		if (Left > 0)
		{
			// Only reflected light on the actual deck, retired together with the falling shard.
			if (auto* Glow = Glint(C.Ground + Up * 42, FLinearColor(1,.14f,.38f), C.Radius * .88f, .92f, 0))
			{
				Effects.Remove(Glow);
				RainEffects.Add(Glow);
			}
			auto* Shard = NewObject<UStaticMeshComponent>(GetOwner(), NAME_None, RF_Transient);
			Shard->SetStaticMesh(CrystalMesh);
			Shard->SetWorldLocation(C.Launch);
			Shard->SetWorldScale3D(FVector(BodyScale));
			Shard->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Shard->SetGenerateOverlapEvents(false);
			Shard->SetCanEverAffectNavigation(false);
			Shard->SetCastShadow(false);
			Shard->RegisterComponent();
			Shards.Add(Shard);
			RainEffects.Add(Shard);
			if (auto* FX = Particles(CrystalTrail, C.Launch, R))
			{
				FX->AttachToComponent(Shard, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
				RainEffects.Add(FX);
			}
			continue;
		}
		if (Left > -.21f)
		{
			if (auto* Burst = Particles(CrystalImpact, C.Ground + Up * 8, R)) Retire(Burst, 1);
			Glint(C.Ground + Up * 64, FLinearColor(1,.04f,.34f), 279, 3.4f, .24f);
		}
		if (auto* Fog = Particles(ToxicSporeFog, C.Ground + Up * 17, R, FVector(C.Radius / 220.f)))
		{
			Clouds.Add(C.Ground, Fog);
			Retire(Fog, Life);
		}
	}
	if (!Shards.IsEmpty())
	{
		GetWorld()->GetTimerManager().SetTimer(ShardTimer, this, &ThisClass::UpdateShards, 1.f / 60,
			FTimerManagerTimerParameters{ .bLoop = true, .bMaxOncePerFrame = true });
		UpdateShards();
	}
}

void UJTSBossStasisPresentationComponent::UpdateShards()
{
	const auto& Crystals = GetOwner()->FindComponentByClass<FStasisField>()->GetCrystals();
	const double Now = StasisClock(*GetWorld());
	const FVector Up = GetOwner()->GetActorUpVector();
	// One salvo shares an impact time. Its cooldown exceeds flight plus fog lifetime.
	if (Crystals.Num() != Shards.Num() || Crystals.IsEmpty() || Now >= Crystals[0].ImpactTime)
	{
		ShowCrystals(Crystals);
		return;
	}
	for (int32 I = 0; I < Crystals.Num(); ++I)
	{
		const auto& C = Crystals[I];
		const double T = FMath::Clamp(1. - (C.ImpactTime - Now) / FStasisField::CrystalFlight, 0., 1.);
		const double LaunchHeight = (C.Launch - C.Ground) | Up;
		const double Lift = 4. * FMath::Clamp(320. + I * 17., 0., 940. - LaunchHeight);
		const FVector Point = FMath::Lerp(C.Launch, C.Ground, T) + Up * (Lift * T * (1 - T));
		const FVector Speed = C.Ground - C.Launch + Up * (Lift * (1 - 2 * T));
		if (auto* Shard = Shards[I].Get())
			Shard->SetWorldLocationAndRotation(Point, FRotationMatrix::MakeFromZ(Speed).ToQuat());
	}
}
