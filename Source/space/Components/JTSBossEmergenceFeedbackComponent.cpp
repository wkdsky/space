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
	const auto* OwnerBoss = Cast<AJTSPlanetBoss>(GetOwner());
	if (ImpactDust || (OwnerBoss && OwnerBoss->Combat->bPhysicalMoveset)) RefreshSurfaceFX();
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
		Cube->InitAutoFormat(256);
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
	if (Ring) Ring->SetVisibility(false);
	if (Chips) Chips->ClearInstances();
	if (!Combat->bPhysicalMoveset)
		for (const auto& MID : Mirrors) MID->SetScalarParameterValue(TEXT("ImpactPulse"), 0);
	Bursts.Reset();
	for (UStaticMeshComponent* Patch : DustPatches) Patch->SetVisibility(false);
	if (!Combat->IsEncounterActive()) return;
	const auto A = Combat->GetAction();
	if (A != EJTSBossAction::Emerge && A != EJTSBossAction::Slam && A != EJTSBossAction::Sweep
		&& A != EJTSBossAction::Charge && A != EJTSBossAction::Leap
		&& !(Combat->bPhysicalMoveset && (A == EJTSBossAction::Bite || A == EJTSBossAction::ClawSwipe))) return;
	if (LastStart != Combat->GetActionStart())
	{
		LastStart = Combat->GetActionStart();
		LastBurst = INDEX_NONE;
	}
	Timers.SetTimer(SurfaceTimer, this, &ThisClass::UpdateSurfaceFX, 1.f / 30, true);
	UpdateSurfaceFX();
}

void UJTSBossEmergenceFeedbackComponent::EmitContact(const FVector& Center, const FVector& Normal, float Reach, bool bFirst, bool bPreparation)
{
	using A = EJTSBossAction;
	auto* Boss = CastChecked<AJTSPlanetBoss>(GetOwner());
	const auto Move = Boss->Combat->GetAction();
	const bool Heavy = Move == A::Leap || Move == A::Emerge || Move == A::Slam;
	const bool Rear = Move == A::Charge || bPreparation;
#if !UE_BUILD_SHIPPING
	if (!bPreparation && FParse::Param(FCommandLine::Get(), TEXT("BossContactAudit")))
		UE_LOG(LogTemp, Display, TEXT("ContactDust %d %.4f %.4f %s %.1f"), int32(Move), Boss->Combat->GetActionStart(), Boss->Combat->GetActionElapsed(), *Center.ToString(), Reach);
#endif
	const int32 Count = bPreparation ? 8 : Move == A::Leap ? 126 : Heavy ? 60 : Move == A::Bite ? 18 : 7;
	const FQuat Orientation = FRotationMatrix::MakeFromZX(Normal, Boss->GetActorForwardVector()).ToQuat();
	Bursts.Add({FTransform(Orientation, Center), Boss->Combat->GetActionElapsed(), Reach, Count, Rear});
	if (!Chips && ImpactStone)
	{
		Chips = NewObject<UInstancedStaticMeshComponent>(Boss);
		Chips->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Chips->SetCanEverAffectNavigation(false);
		Chips->SetStaticMesh(ImpactStone);
		if (LitChip) Chips->SetMaterial(0, LitChip);
		Chips->RegisterComponent();
		Chips->SetWorldLocation(Center);
	}
	if (!bFirst || !ShakeClass) return;
	for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		auto* PC = It->Get();
		if (!PC || !PC->IsLocalController() || !PC->PlayerCameraManager || !PC->GetPawn()) continue;
		const float Falloff = 1 - FVector::Dist(PC->GetPawn()->GetActorLocation(), Center) / FMath::Max(1.f, Radius * .45f);
		if (Falloff <= 0) continue;
		FAddCameraShakeParams Params(Falloff * (Move == A::Leap ? 1.55f : Heavy ? 1.f : .35f));
		Params.DurationOverride = Heavy ? .68f : .32f;
		PC->PlayerCameraManager->StartCameraShake(ShakeClass, Params);
	}
}

void UJTSBossEmergenceFeedbackComponent::UpdateContacts(float Age)
{
	const auto* Boss = CastChecked<AJTSPlanetBoss>(GetOwner());
	const auto Move = Boss->Combat->GetAction();
	const bool Heavy = Move == EJTSBossAction::Leap || Move == EJTSBossAction::Slam || Move == EJTSBossAction::Emerge;
	const float Life = Heavy ? .84f : .39f;
	Bursts.RemoveAll([=](const FGroundBurst& B){ return Age - B.Start >= Life; });
	int32 PatchIndex = 0;
	TArray<FTransform> Rocks;
	for (const auto& B : Bursts)
	{
		const float T = FMath::Clamp((Age - B.Start) / Life, 0.f, 1.f);
		// A surface skirt and tilted sheets of suspended fines. World-space frames stay behind the moving boss.
		const int32 Layers = Heavy ? 4 : 2;
		for (int32 J = 0; DustPlane && DustRing && J < Layers; ++J)
		{
			if (!DustPatches.IsValidIndex(PatchIndex))
			{
				auto* Patch = NewObject<UStaticMeshComponent>(GetOwner());
				Patch->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				Patch->SetCanEverAffectNavigation(false);
				Patch->SetCastShadow(false);
				Patch->SetStaticMesh(DustPlane);
				Patch->RegisterComponent();
				Patch->CreateDynamicMaterialInstance(0, DustRing);
				DustPatches.Add(Patch);
			}
			UStaticMeshComponent* Patch = DustPatches[PatchIndex++];
			const float R = B.Radius;
			const FVector Offset(B.bRear && J ? -T * R : 0, 0, J ? 5 + R * T * .36f : 3);
			const FQuat Tilt = FRotator(J ? 58.f : 0.f, J * 61.f, 0).Quaternion();
			const FVector Size = J ? FVector(.48f,.92f,1) : FVector(1);
			Patch->SetWorldTransform(FTransform(Tilt, Offset, Size * (R / 50.f)) * B.Frame);
			CastChecked<UMaterialInstanceDynamic>(Patch->GetMaterial(0))->SetScalarParameterValue(TEXT("Expansion"), T);
			Patch->SetVisibility(true);
		}
		if (!Chips || !ImpactStone) continue;
		const FBoxSphereBounds Bounds = ImpactStone->GetBounds();
		for (int32 I = 0; I < B.Count; ++I)
		{
			const float F = FMath::Min(1.f, T * (1.f + .047f * (I % 9)));
			if (F >= 1) continue;
			const float Angle = B.bRear ? PI + FMath::Sin(I * 2.4f) * 1.1f : I * 2.39996f;
			const float D = F * B.Radius * (.46f + .063f * (I % 12));
			const float H = B.Radius * (.67f + .103f * (I % 17)) * F * (1 - F);
			const float Size = (I % 11 == 0 ? 16.f : 1.6f + I % 8) * (Heavy ? 1 : .53f)
				* (1 - FMath::SmoothStep(.69f,1.f,F)) / FMath::Max(1.f, float(Bounds.SphereRadius));
			FTransform Rock(FRotator(410 * F, Angle * 57, 260 * F), FVector(D * FMath::Cos(Angle), D * FMath::Sin(Angle), H + 6),
				FVector(Size, Size * .73f, Size * .92f));
			Rock.AddToTranslation(-Rock.TransformVector(Bounds.Origin));
			Rocks.Add((Rock * B.Frame).GetRelativeTransform(Chips->GetComponentTransform()));
		}
	}
	for (; PatchIndex < DustPatches.Num(); ++PatchIndex) DustPatches[PatchIndex]->SetVisibility(false);
	if (!Chips) return;
	if (Chips->GetInstanceCount() != Rocks.Num())
	{
		Chips->ClearInstances();
		if (!Rocks.IsEmpty()) Chips->AddInstances(Rocks, false, false, false);
	}
	else if (!Rocks.IsEmpty()) Chips->BatchUpdateInstancesTransforms(0, Rocks, false, true, true);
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
		if (Ring) Ring->SetVisibility(false);
		if (Chips) Chips->ClearInstances();
		for (UStaticMeshComponent* Patch : DustPatches) Patch->SetVisibility(false);
		if (!C->bPhysicalMoveset)
			for (const auto& MID : Mirrors) MID->SetScalarParameterValue(TEXT("ImpactPulse"), 0);
		return;
	}
	const float Windup = Emerge ? C->EmergenceDuration * .47f : Attack->Windup;
	const float T = Age - Windup - (Leap ? Attack->Active : 0.f);
	if ((!Emerge && Age < .15f) || (Emerge && T >= 0 && T < .2f) || (!Probe && !Emerge))
		SampleEnvironment();
	if (C->bPhysicalMoveset)
	{
		// Only the non-damaging preparation is clock driven. Impact origins come from ApplyPhysical.
		if (Emerge || Charge || Leap || A == EJTSBossAction::Bite)
		{
			const float Start = Emerge ? Windup : .25f * Windup;
			const float Gap = Emerge ? .22f : Charge ? .18f : Windup;
			const int32 Step = FMath::FloorToInt((Age - Start) / Gap);
			if (Step > LastBurst && Step < (Emerge ? 3 : Charge ? 4 : 1) && (Emerge || Age < Windup))
			{
				LastBurst = Step;
				const FVector Point = Boss->GetActorLocation() + (Charge
					? Boss->GetActorForwardVector() * 208 + Boss->GetActorRightVector() * (Step % 2 ? 115 : -115)
					: FVector::ZeroVector);
				FJTSPlanetSurfaceHit Ground;
				if (Planet->ProjectPointToSurface(Point, Ground))
					EmitContact(Ground.ImpactPoint, Ground.ImpactNormal, Emerge ? 293 : 92, false, !Emerge);
			}
		}
		UpdateContacts(Age);
		return;
	}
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
		if (DustPlane && DustRing)
		{
			if (!Ring)
			{
				Ring = NewObject<UStaticMeshComponent>(Boss);
				Ring->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				Ring->SetCanEverAffectNavigation(false);
				Ring->SetCastShadow(false);
				Ring->SetStaticMesh(DustPlane);
				Ring->RegisterComponent();
				Plume = Ring->CreateDynamicMaterialInstance(0,DustRing);
			}
			Ring->SetWorldTransform(FTransform(FRotationMatrix::MakeFromZX(Hit.ImpactNormal,Direction).ToQuat(),
				Hit.ImpactPoint + Hit.ImpactNormal * 12, FVector(4.8f * Size)));
			Ring->SetVisibility(true);
		}
		else UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), ImpactDust, Point, Rotation.Rotator(), FVector(Size));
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
					if (LitChip) Chips->SetMaterial(0,LitChip);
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
	if (Plume && LastBurst != INDEX_NONE)
		Plume->SetScalarParameterValue(TEXT("Expansion"), FMath::Clamp((T - LastBurst*Gap)/.74f,0.f,1.f));
	// A single short-lived batch. Local Z is the radial normal at impact.
	if (!Chips || !ImpactStone || LastBurst == INDEX_NONE) return;
	const bool TwinImpact = A == EJTSBossAction::Slam;
	const int32 FragmentCount = TwinImpact ? 56 : Emerge ? 72 : 18;
	const float EndTime = Emerge ? 1.28f : .85f;
	if (T >= EndTime)
	{
		if (Chips->GetInstanceCount()) Chips->ClearInstances();
		return;
	}
	const float RadiusCm = FMath::Max(1.f, ImpactStone->GetBounds().SphereRadius);
	// A pair shares a launch time and size. Reflect the cross-track velocity for the other claw.
	for (int32 I = 0; I < FragmentCount; ++I)
	{
		const int32 Seed = TwinImpact ? I / 2 : I;
		const int32 Layer = Emerge ? I / 24 : 0;
		const float Life = .48f + (Seed * 7 % 11) * .036f;
		const float F = FMath::Clamp((T - Layer * Gap) / Life, 0.f, 1.f);
		const float Angle = Seed * 2.399963f;
		const float Side = TwinImpact && (I & 1) ? -1.f : 1.f;
		const float Offset = TwinImpact ? FMath::Min(Attack->Reach * .32f, 126.f) : 0.f;
		const float D = (Emerge ? 138.f : 21.f) + F * (75 + Seed * 19 % 155);
		const float Height = (175 + Seed * 29 % 295 + Layer * 120) * F * (1 - F);
		const FVector P(D * FMath::Cos(Angle), Side * (Offset + D * FMath::Sin(Angle)), Height);
		const float SizeCm = Seed % 7 == 0 ? 14.f : 1.7f + (Seed * 13 % 9);
		const float Scale = SizeCm * FMath::SmoothStep(0.f, .04f, F) * (1 - FMath::SmoothStep(.72f, 1.f, F)) / RadiusCm;
		FTransform Pose(FRotator(420 * F, Angle * 57, Side * 260 * F), P, FVector(Scale, Scale * .78f, Scale * (Seed % 2 ? .61f : 1.14f)));
		if (LitChip)
		{
			Pose.AddToTranslation(FVector(0,0,12) - Pose.TransformVector(ImpactStone->GetBounds().Origin));
		}
		if (I >= Chips->GetInstanceCount()) Chips->AddInstance(Pose);
		else Chips->UpdateInstanceTransform(I, Pose, false, I == FragmentCount - 1, true);
	}
}
