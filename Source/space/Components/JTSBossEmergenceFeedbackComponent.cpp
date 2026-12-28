#include "space/Components/JTSBossEmergenceFeedbackComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneCaptureComponentCube.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureRenderTargetCube.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Camera/CameraModifier_CameraShake.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "TimerManager.h"
#include "space/Characters/JTSPlanetBoss.h"
#include "space/World/JTSPlanetAnchor.h"

void UJTSGroundTremorPattern::GetShakePatternInfoImpl(FCameraShakeInfo& Info) const
{
	Info.Duration = 3.f; Info.BlendIn = .18f; Info.BlendOut = .45f;
}
void UJTSGroundTremorPattern::StartShakePatternImpl(const FCameraShakePatternStartParams& Params) { State.Start(this, Params); }
void UJTSGroundTremorPattern::UpdateShakePatternImpl(const FCameraShakePatternUpdateParams& Params, FCameraShakePatternUpdateResult& Result)
{
	const float Scale = State.Update(Params.DeltaTime) * Params.GetTotalScale();
	const float T = State.GetElapsedTime();
	Result.Location = FVector(0, 1.2f * FMath::Sin(T * 2 * PI * 9), 1.8f * FMath::Sin(T * 2 * PI * 12)) * Scale;
	Result.Rotation = FRotator(.65f * FMath::Sin(T * 2 * PI * 11), .28f * FMath::Sin(T * 2 * PI * 8), .32f * FMath::Sin(T * 2 * PI * 13)) * Scale;
	Result.Flags |= ECameraShakePatternUpdateResultFlags::SkipAutoScale;
}
UJTSGroundTremorShake::UJTSGroundTremorShake(const FObjectInitializer& Initializer) : Super(Initializer)
{
	bSingleInstance = false;
	SetRootShakePattern(CreateDefaultSubobject<UJTSGroundTremorPattern>(TEXT("Tremor")));
}
UJTSBossEmergenceFeedbackComponent::UJTSBossEmergenceFeedbackComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	ShakeClass = UJTSGroundTremorShake::StaticClass();
}
void UJTSBossEmergenceFeedbackComponent::BeginPlay()
{
	Super::BeginPlay();
	RefreshAction();
}
void UJTSBossEmergenceFeedbackComponent::RefreshAction()
{
	if (GetNetMode() == NM_DedicatedServer) return;
	if (ImpactDust) RefreshSurfaceFX();
	const auto* Boss = Cast<AJTSPlanetBoss>(GetOwner());
	if (Boss && Boss->Combat->IsEncounterActive() && Boss->Combat->GetAction() == EJTSBossAction::Emerge)
	{
		GetWorld()->GetTimerManager().SetTimer(FeedbackTimer, this, &ThisClass::UpdateFeedback, .05f, true);
		UpdateFeedback();
	}
	else
	{
		StopFeedback();
		GetWorld()->GetTimerManager().ClearTimer(FeedbackTimer);
	}
}
void UJTSBossEmergenceFeedbackComponent::UpdateFeedback()
{
	const auto* Boss = Cast<AJTSPlanetBoss>(GetOwner());
	if (!Boss || !Boss->Combat->IsEncounterActive() || Boss->Combat->GetAction() != EJTSBossAction::Emerge)
	{
		StopFeedback(); GetWorld()->GetTimerManager().ClearTimer(FeedbackTimer); return;
	}
	const auto* Planet = Boss->Combat->GetPlanet();
	if (!Planet) return; // Wait for initial combat replication.
	if (Boss->Combat->GetActionElapsed() >= Boss->Combat->EmergenceDuration)
	{
		StopFeedback(); GetWorld()->GetTimerManager().ClearTimer(FeedbackTimer); return;
	}
	for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		auto* PC = It->Get();
		if (!PC || !PC->IsLocalController() || !PC->PlayerCameraManager) continue;
		APlayerCameraManager* Camera = PC->PlayerCameraManager;
		const APawn* Pawn = PC->GetPawn();
		const float Distance = Pawn ? FVector::Dist(Pawn->GetActorLocation(), Boss->GetActorLocation()) : BIG_NUMBER;
		FJTSPlanetSurfaceHit Ground;
		const bool bInside = Pawn && Distance < Radius && (Boss->Combat->GetArenaZone()
			? Boss->Combat->IsInEncounterArea(Pawn->GetActorLocation(), Radius)
			: Planet->ProjectPointToSurface(Pawn->GetActorLocation(), Ground)
				&& FVector::Dist(Pawn->GetActorLocation(), Ground.ImpactPoint) < MaximumHeight);
		const float Scale = FMath::Clamp((Radius - Distance) / FMath::Max(1.f, Radius * .3f), 0.f, 1.f);
		auto* Existing = Shakes.Find(Camera);
		if (bInside && (!Existing || !Existing->IsValid() || Existing->Get()->IsFinished()) && ShakeClass)
		{
			FAddCameraShakeParams Params(Scale);
			Params.DurationOverride = FMath::Max(.01f, Boss->Combat->EmergenceDuration - Boss->Combat->GetActionElapsed());
			Shakes.Add(Camera, Camera->StartCameraShake(ShakeClass, Params));
		}
		else if (bInside && Existing && Existing->IsValid()) Existing->Get()->ShakeScale = Scale;
		else if (!bInside)
			if (auto* Shake = Shakes.Find(Camera)) { if (Shake->IsValid()) Camera->StopCameraShake(Shake->Get(), false); Shakes.Remove(Camera); }
	}
}
void UJTSBossEmergenceFeedbackComponent::StopFeedback()
{
	for (const auto& Pair : Shakes) if (Pair.Key.IsValid() && Pair.Value.IsValid()) Pair.Key->StopCameraShake(Pair.Value.Get(), false);
	Shakes.Reset();
}
void UJTSBossEmergenceFeedbackComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	StopFeedback();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(FeedbackTimer);
		World->GetTimerManager().ClearTimer(SurfaceTimer);
	}
	Super::EndPlay(Reason);
}

void UJTSBossEmergenceFeedbackComponent::SampleEnvironment()
{
	auto* Boss = CastChecked<AJTSPlanetBoss>(GetOwner());
	if (MirrorSlots.IsEmpty() || !GetWorld()->Scene) return;
	const FVector Eye = Boss->GetActorLocation() + Boss->GetActorUpVector() * Boss->Mesh->Bounds.SphereRadius * .55f;
	if (Probe && FVector::DistSquared(Probe->GetComponentLocation(), Eye) < FMath::Square(450.f)) return;
	if (!Probe)
	{
		auto* Cube = NewObject<UTextureRenderTargetCube>(this);
		Cube->bHDR = false;
		Cube->InitAutoFormat(128);
		Cube->UpdateResourceImmediate();
		Probe = NewObject<USceneCaptureComponentCube>(Boss);
		Probe->bCaptureEveryFrame = false;
		Probe->bCaptureOnMovement = false;
		Probe->TextureTarget = Cube;
		Probe->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
		Probe->HiddenActors.Add(Boss);
		Probe->ShowFlags.SetMotionBlur(false);
		Probe->ShowFlags.SetLumenReflections(false);
		Probe->ShowFlags.SetScreenSpaceReflections(false);
		auto& Post = Probe->PostProcessSettings;
		Post.bOverride_AutoExposureMethod = true;
		Post.AutoExposureMethod = AEM_Manual;
		Post.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
		Post.AutoExposureApplyPhysicalCameraExposure = false;
		Probe->RegisterComponent();
		for (int32 Slot : MirrorSlots)
			if (auto* MID = Boss->Mesh->CreateDynamicMaterialInstance(Slot))
			{
				MID->SetTextureParameterValue(TEXT("NearbyReflection"), Cube);
				MID->SetScalarParameterValue(TEXT("NearbyReflectionWeight"), 1);
				Mirrors.Add(MID);
			}
	}
	Probe->SetWorldLocation(Eye);
	Probe->CaptureScene();
}

void UJTSBossEmergenceFeedbackComponent::RefreshSurfaceFX()
{
	const auto* Boss = CastChecked<AJTSPlanetBoss>(GetOwner());
	const auto* Combat = Boss->Combat.Get();
	auto& Timers = GetWorld()->GetTimerManager();
	Timers.ClearTimer(SurfaceTimer);
	if (Chips) Chips->ClearInstances();
	for (const auto& MID : Mirrors) MID->SetScalarParameterValue(TEXT("ImpactPulse"), 0);
	if (!Combat->IsEncounterActive()) return;
	const auto A = Combat->GetAction();
	if (A != EJTSBossAction::Emerge && A != EJTSBossAction::Slam && A != EJTSBossAction::Sweep
		&& A != EJTSBossAction::Charge && A != EJTSBossAction::Leap) return;
	if (LastStart != Combat->GetActionStart())
	{
		LastStart = Combat->GetActionStart();
		LastBurst = INDEX_NONE;
	}
	Timers.SetTimer(SurfaceTimer, this, &ThisClass::UpdateSurfaceFX, 1.f / 30, true);
	UpdateSurfaceFX();
}

void UJTSBossEmergenceFeedbackComponent::UpdateSurfaceFX()
{
	auto* Boss = CastChecked<AJTSPlanetBoss>(GetOwner());
	const auto* C = Boss->Combat.Get();
	const auto* Planet = C->GetPlanet();
	if (!Planet) return;
	const auto A = C->GetAction();
	const bool Emerge = A == EJTSBossAction::Emerge;
	const bool Leap = A == EJTSBossAction::Leap;
	const bool Charge = A == EJTSBossAction::Charge;
	const bool Sweep = A == EJTSBossAction::Sweep;
	const auto* Attack = C->Attacks.Find(A);
	const float Age = C->GetActionElapsed();
	if ((!Emerge && !Attack) || Age >= C->GetActionDuration())
	{
		GetWorld()->GetTimerManager().ClearTimer(SurfaceTimer);
		if (Chips) Chips->ClearInstances();
		for (const auto& MID : Mirrors) MID->SetScalarParameterValue(TEXT("ImpactPulse"), 0);
		return;
	}
	const float Windup = Emerge ? C->EmergenceDuration * .47f : Attack->Windup;
	const float T = Age - Windup - (Leap ? Attack->Active : 0.f);
	if ((!Emerge && Age < .15f) || (Emerge && T >= 0 && T < .2f) || (!Probe && !Emerge))
		SampleEnvironment();
	const float Pulse = .46f * FMath::SmoothStep(0.f, Windup, Age) * (1 - FMath::SmoothStep(Windup, Windup + .2f, Age))
		+ .78f * FMath::Max(0.f, 1 - FMath::Abs(T) * 5);
	for (const auto& MID : Mirrors) MID->SetScalarParameterValue(TEXT("ImpactPulse"), Pulse);
	if (T < 0) return;
	const FVector Origin = Boss->GetActorLocation();
	const FVector Up = (Origin - Planet->GetPlanetCenter()).GetSafeNormal();
	const FVector Forward = Boss->GetActorForwardVector();
	const int32 Count = Charge ? 5 : Sweep || Emerge ? 3 : 1;
	const float Gap = Emerge ? .22f : Attack->Active / Count;
	const int32 Burst = FMath::Min(Count - 1, FMath::FloorToInt(T / FMath::Max(Gap, .01f)));
	if (Burst > LastBurst)
	{
		LastBurst = Burst;
		if (T - Burst * Gap > .22f) return; // Late replication must not replay old impacts.
		const FVector Direction = Sweep ? Forward.RotateAngleAxis(Attack->ArcDegrees * (Burst - 1) * .36, Up) : Forward;
		const float Reach = Emerge || Leap ? 0 : Charge ? -85.f : Attack->Reach * .58f;
		FJTSPlanetSurfaceHit Hit;
		if (!Planet->ProjectPointToSurface(Origin + Direction * Reach, Hit)) return;
		const FQuat Rotation = FRotationMatrix::MakeFromZX(Up, Direction).ToQuat();
		const FVector Point = Hit.ImpactPoint + Up * 8;
		const float Size = Charge || Sweep ? .92f : 1.65f;
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), ImpactDust, Point, Rotation.Rotator(), FVector(Size));
		if (Burst == 0)
		{
			if (ImpactStone)
			{
				if (!Chips)
				{
					Chips = NewObject<UInstancedStaticMeshComponent>(Boss);
					Chips->SetCollisionEnabled(ECollisionEnabled::NoCollision);
					Chips->SetCanEverAffectNavigation(false);
					Chips->SetStaticMesh(ImpactStone);
					Chips->RegisterComponent();
				}
				Chips->SetWorldTransform(FTransform(Rotation, Point));
			}
			if (!Emerge && ShakeClass)
				for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
				{
					auto* PC = It->Get();
					if (!PC || !PC->IsLocalController() || !PC->PlayerCameraManager || !PC->GetPawn()) continue;
					const float Falloff = 1 - FVector::Dist(PC->GetPawn()->GetActorLocation(), Point) / FMath::Max(1.f, Radius * .45f);
					if (Falloff <= 0) continue;
					FAddCameraShakeParams Params(Falloff * Size * .62f);
					Params.DurationOverride = .55f;
					PC->PlayerCameraManager->StartCameraShake(ShakeClass, Params);
				}
		}
	}
	// A single short-lived batch. Local Z is the radial normal at impact.
	if (!Chips || LastBurst == INDEX_NONE) return;
	if (T >= .85f)
	{
		if (Chips->GetInstanceCount()) Chips->ClearInstances();
		return;
	}
	const float RadiusCm = FMath::Max(1.f, ImpactStone->GetBounds().SphereRadius);
	for (int32 I = 0; I < 18; ++I)
	{
		const float Life = .48f + (I * 7 % 11) * .036f;
		const float F = FMath::Min(T / Life, 1.f);
		const float Angle = I * 2.4f;
		const float D = (30 + F * (105 + I * 19 % 165));
		const FVector P(D * FMath::Cos(Angle), D * FMath::Sin(Angle), (160 + I * 29 % 255) * F * (1 - F));
		const float Scale = (4 + I * 5 % 9) * (1 - FMath::SmoothStep(.7f, 1.f, F)) / RadiusCm;
		const FTransform Pose(FRotator(420 * F, Angle * 57, 260 * F), P, FVector(Scale));
		if (I >= Chips->GetInstanceCount()) Chips->AddInstance(Pose);
		else Chips->UpdateInstanceTransform(I, Pose, false, I == 17, true);
	}
}
