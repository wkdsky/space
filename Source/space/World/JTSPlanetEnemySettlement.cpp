#include "space/World/JTSPlanetEnemySettlement.h"
#include "space/Components/JTSLouseBehavior.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/World/Facility/JTSInteriorZone.h"

#include "Components/SphereComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "TimerManager.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Components/JTSCreatureTacticsComponent.h"
#include "Math/RotationMatrix.h"
#include "space/Systems/JTSExpeditionSubsystem.h"
#include "space/World/JTSPlanetAnchor.h"
#include "space/World/JTSPlanetSettlementEnemy.h"
#include "space/World/JTSPlanetSurfaceGameplay.h"

AJTSPlanetEnemySettlement::AJTSPlanetEnemySettlement()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = false;
	EditorRadius = CreateDefaultSubobject<USphereComponent>(TEXT("EncounterRadius"));
	SetRootComponent(EditorRadius);
	EditorRadius->InitSphereRadius(SpawnRadius);
	EditorRadius->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	EditorRadius->SetHiddenInGame(true);
}

void AJTSPlanetEnemySettlement::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	EditorRadius->SetSphereRadius(FMath::Max(0.0f, SpawnRadius), false);
}

void AJTSPlanetEnemySettlement::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Deactivate();
	Super::EndPlay(EndPlayReason);
}

bool AJTSPlanetEnemySettlement::AcceptSpawnPoint_Implementation(FVector GroundPoint, AJTSPlanetAnchor* Planet) const
{
	return IsValid(Planet);
}

void AJTSPlanetEnemySettlement::ConfigureSpawnedEnemy_Implementation(AActor* Enemy)
{
}

int32 AJTSPlanetEnemySettlement::GetSpawnedEnemyCount() const
{
	int32 Count = 0;
	for (const TWeakObjectPtr<AActor>& Enemy : SpawnedEnemies)
	{
		if (Enemy.IsValid())
		{
			const UJTSHealthComponent* Health = Enemy->FindComponentByClass<UJTSHealthComponent>();
			if (!Health || !Health->IsDead()) ++Count;
		}
	}
	return Count;
}

void AJTSPlanetEnemySettlement::RallyLivingEnemies(AActor* Target, float Seconds)
{
	if (!HasAuthority() || !IsValid(Target)) return;
	for (const auto& Enemy : SpawnedEnemies)
	{
		if (!Enemy.IsValid()) continue;
		const auto* Health = Enemy->FindComponentByClass<UJTSHealthComponent>();
		if (Health && Health->IsDead()) continue;
		if (auto* Tactics = Enemy->FindComponentByClass<UJTSCreatureTacticsComponent>())
			Tactics->RallyTo(Target, Seconds);
	}
}

void AJTSPlanetEnemySettlement::Activate(AJTSPlanetAnchor* Planet, AActor* SurfaceController)
{
	if (!HasAuthority() || bActive || !IsValid(Planet) || GetWorld() == nullptr || GetNetMode() == NM_Client) return;
	if (EnemyClass == nullptr || !EnemyClass->ImplementsInterface(UJTSPlanetSettlementEnemy::StaticClass()))
	{
		UE_LOG(LogTemp, Warning, TEXT("Enemy settlement %s requires a class implementing JTSPlanetSettlementEnemy."), *GetName());
		return;
	}
	FJTSPlanetSurfaceHit CenterHit;
	if (!AJTSInteriorZone::ProjectGameplayGround(Planet, GetSettlementLocation(), CenterHit)
		|| !AcceptSpawnPoint(CenterHit.ImpactPoint, Planet))
	{
		UE_LOG(LogTemp, Warning, TEXT("Enemy settlement %s has no accepted real surface at its marker."), *GetName());
		return;
	}
	FJTSPlanetSurfaceFrame CenterFrame;
	if (!AJTSInteriorZone::GroundFrame(Planet, CenterHit.ImpactPoint, GetActorForwardVector(), CenterFrame)) return;
	bActive = true;
	ActivePlanet = Planet;
	ActiveSurfaceController = SurfaceController;
	SettlementCenter = CenterFrame.Location;
	if (!SpawnAnchors.IsEmpty())
	{
		SpawnSlots.SetNum(SpawnAnchors.Num());
		UpdateAnchoredPopulation();
		GetWorldTimerManager().SetTimer(RefillTimer, this, &ThisClass::UpdateAnchoredPopulation, .25f, true);
		return;
	}
	SpawnMissingEnemies(FMath::Clamp(EnemyCount, 0, 512));
	RecoveryState.Reset(FMath::Clamp(EnemyCount, 0, 512), static_cast<int32>(GetUniqueID()));
	if (bMaintainPopulation)
	{
		FTimerManagerTimerParameters TimerParameters;
		TimerParameters.bLoop = true;
		TimerParameters.bMaxOncePerFrame = true;
		TimerParameters.FirstDelay = FMath::Max(0.25f, Recovery.bEnabled ? Recovery.CheckInterval : RefillInterval)
			* (Recovery.bEnabled ? FMath::FRandRange(0.8f, 1.2f) : 1.0f);
		GetWorld()->GetTimerManager().SetTimer(RefillTimer, this, &ThisClass::RefillPopulation,
			FMath::Max(0.25f, Recovery.bEnabled ? Recovery.CheckInterval : RefillInterval), TimerParameters);
	}
	UE_LOG(LogTemp, Log, TEXT("Enemy settlement %s spawned %d/%d actors on %s; refill=%d."),
		*GetName(), GetSpawnedEnemyCount(), EnemyCount, *Planet->GetPlanetId().ToString(), bMaintainPopulation);
}

void AJTSPlanetEnemySettlement::RecordAnchorDeaths(AController* InstigatorController, AActor* Causer)
{
	const double Now = GetWorld()->GetTimeSeconds();
	for (FSpawnSlot& Slot : SpawnSlots)
	{
		if (!Slot.bOccupied) continue;
		const AActor* Enemy = Slot.Enemy.Get();
		const auto* Health = Enemy ? Enemy->FindComponentByClass<UJTSHealthComponent>() : nullptr;
		if (Enemy && (!Health || !Health->IsDead())) continue;
		Slot.bOccupied = false;
		Slot.ReadyAt = bMaintainPopulation ? Now + IndividualRespawnDelay : TNumericLimits<double>::Max();
		Slot.Enemy.Reset();
	}
}

void AJTSPlanetEnemySettlement::UpdateAnchoredPopulation()
{
	if (!HasAuthority() || !bActive) return;
	AJTSPlanetAnchor* Planet = ActivePlanet.Get();
	if (!Planet) { Deactivate(); return; }
	const auto* Instance = GetGameInstance();
	const auto* Expedition = Instance ? Instance->GetSubsystem<UJTSExpeditionSubsystem>() : nullptr;
	const bool bSuppressed = !SuppressionFlag.IsNone() && (DisabledPopulationFlags.Contains(SuppressionFlag)
		|| (Expedition && Expedition->GetSnapshot().FacilityFlagIds.Contains(SuppressionFlag)));
	const int32 Capacity = bSuppressed ? 0 : FMath::Min(SpawnSlots.Num(), FMath::Max(0, EnemyCount));
	const int32 ActiveCount = Expedition && !ReductionFlag.IsNone() && Expedition->GetSnapshot().FacilityFlagIds.Contains(ReductionFlag)
		? FMath::DivideAndRoundUp(Capacity, 2) : Capacity;
	if (EnabledAnchorCount != ActiveCount)
	{
		for (int32 Index = 0; Index < SpawnSlots.Num(); ++Index)
		{
			const bool bEnabled = Index < ActiveCount;
			if (AActor* Anchor = SpawnAnchors[Index]; IsValid(Anchor))
			{
				Anchor->SetActorHiddenInGame(!bEnabled);
				Anchor->ForceNetUpdate();
			}
			if (!bEnabled)
			{
				FSpawnSlot& Slot = SpawnSlots[Index];
				if (AActor* Enemy = Slot.Enemy.Get()) Enemy->Destroy();
				Slot = {};
			}
		}
		EnabledAnchorCount = ActiveCount;
	}

	RecordAnchorDeaths(nullptr, nullptr);
	SpawnedEnemies.RemoveAll([](const TWeakObjectPtr<AActor>& Enemy)
	{
		const auto* Health = Enemy.IsValid() ? Enemy->FindComponentByClass<UJTSHealthComponent>() : nullptr;
		return !Enemy.IsValid() || (Health && Health->IsDead());
	});
	const double Now = GetWorld()->GetTimeSeconds();
	for (int32 Index = 0; Index < ActiveCount; ++Index)
	{
		FSpawnSlot& Slot = SpawnSlots[Index];
		const AActor* Anchor = SpawnAnchors[Index];
		if (Slot.bOccupied || Now < Slot.ReadyAt || !IsValid(Anchor)) continue;
		FJTSPlanetSurfaceFrame Frame;
		if (bUseAuthoredAnchorPose)
		{
			Frame.Location = Anchor->GetActorLocation();
			Frame.Transform = Anchor->GetActorTransform();
		}
		else if (!AJTSInteriorZone::GroundFrame(Planet, Anchor->GetActorLocation(), Anchor->GetActorForwardVector(), Frame)) continue;
		if (!AcceptSpawnPoint(Frame.Location, Planet)) continue;
		AActor* Enemy = SpawnSettlementEnemy(Frame.Transform, Frame.Location);
		if (!Enemy) continue;
        if (auto* Creature=Cast<AJTSPlanetSurfaceCreature>(Enemy);
            Creature && (Creature->ActorHasTag(TEXT("BioLouseAdult")) || Creature->ActorHasTag(TEXT("BioLouseYoung"))))
        {
            auto* Behavior=NewObject<UJTSLouseBehavior>(Creature);
            Behavior->RegisterComponent();
            Behavior->Configure(*SpawnAnchors[Index],Slot.ReadyAt>0,Index);
        }
		Slot.Enemy = Enemy;
		Slot.bOccupied = true;
		if (auto* Health = Enemy->FindComponentByClass<UJTSHealthComponent>())
			Health->OnDeath.AddDynamic(this, &ThisClass::RecordAnchorDeaths);
	}
}

void AJTSPlanetEnemySettlement::RefillPopulation()
{
	if (!HasAuthority() || !bActive) return;
	if (!ActivePlanet.IsValid()) { Deactivate(); return; }
	const int32 Before = GetSpawnedEnemyCount();
	const int32 Budget = Recovery.bEnabled
		? RecoveryState.Update(Before, FMath::Clamp(EnemyCount, 0, 512), GetWorld()->GetTimeSeconds(), Recovery)
		: FMath::Clamp(RefillBatchSize, 1, 512);
	if (Budget <= 0) return;
	SpawnMissingEnemies(Budget, true);
	if (Recovery.bEnabled) RecoveryState.Commit(GetSpawnedEnemyCount() - Before);
}

void AJTSPlanetEnemySettlement::SpawnMissingEnemies(int32 SpawnBudget, bool bReplenishing)
{
	AJTSPlanetAnchor* const Planet = ActivePlanet.Get();
	if (!HasAuthority() || !bActive || !IsValid(Planet) || !GetWorld()) return;
	SpawnedEnemies.RemoveAll([](const TWeakObjectPtr<AActor>& Enemy)
	{
		const UJTSHealthComponent* Health = Enemy.IsValid() ? Enemy->FindComponentByClass<UJTSHealthComponent>() : nullptr;
		return !Enemy.IsValid() || (Health && Health->IsDead());
	});
	TArray<FVector> AcceptedLocations;
	const int32 DesiredCount = FMath::Clamp(EnemyCount, 0, 512);
	const int32 Missing = FMath::Min(SpawnBudget, DesiredCount - SpawnedEnemies.Num());
	if (Missing <= 0) return;
	for (const auto& Enemy : SpawnedEnemies) AcceptedLocations.Add(Enemy->GetActorLocation());
	TArray<FVector> PlayerLocations;
	const float PlayerClearance = FMath::Max(MinimumPlayerDistance,
		bReplenishing && Recovery.bEnabled ? Recovery.MinimumPlayerDistance : 0.0f);
	if (PlayerClearance > 0)
		for (TActorIterator<APawn> It(GetWorld()); It; ++It)
			if (It->IsPlayerControlled()) PlayerLocations.Add(It->GetActorLocation());
	const int32 MaxAttempts = FMath::Max(32, Missing * 40);
	int32 Added = 0;
	for (int32 Attempt = 0; Attempt < MaxAttempts && Added < Missing; ++Attempt)
	{
		FJTSPlanetSurfaceHit Hit;
		const bool bInside=AJTSInteriorZone::FindAt(GetWorld(),SettlementCenter)!=nullptr;
        const FVector Candidate=SettlementCenter+GetActorForwardVector()*FMath::FRandRange(-SpawnRadius,SpawnRadius)+GetActorRightVector()*FMath::FRandRange(-SpawnRadius,SpawnRadius);
        const bool bGround=bInside?AJTSInteriorZone::ProjectFloor(Planet,Candidate,Hit):Planet->RandomPointInSurfaceCap(Planet->GetRadialUpVector(SettlementCenter),FMath::Max(0.0f,SpawnRadius),Hit);
        if (!bGround
			|| !(AJTSInteriorZone::FindAt(GetWorld(),Hit.ImpactPoint) || Planet->IsSurfacePlacementAllowed(Hit))
			|| Planet->ApproximateSurfaceArcDistance(SettlementCenter, Hit.ImpactPoint) > SpawnRadius
			|| !AcceptSpawnPoint(Hit.ImpactPoint, Planet)) continue;
		if (PlayerLocations.ContainsByPredicate([&](const FVector& Position)
			{ return Planet->ApproximateSurfaceArcDistance(Position, Hit.ImpactPoint) < PlayerClearance; })) continue;
		bool bTooClose = false;
		for (const FVector& Existing : AcceptedLocations)
		{
			if (Planet->ApproximateSurfaceArcDistance(Existing, Hit.ImpactPoint) < MinimumSpacing)
			{
				bTooClose = true;
				break;
			}
		}
		if (bTooClose) continue;
		const FVector Direction = Planet->ProjectDirectionToSurfaceTangent(
			Hit.ImpactPoint - SettlementCenter, Hit.ImpactPoint);
		FJTSPlanetSurfaceFrame Frame;
		if (!AJTSInteriorZone::GroundFrame(Planet, Hit.ImpactPoint, Direction, Frame)) continue;
		const FTransform SpawnTransform(Frame.Transform.GetRotation(), Frame.Location);
		AActor* Enemy = SpawnSettlementEnemy(SpawnTransform, Hit.ImpactPoint);
		if (!Enemy) continue;
		AcceptedLocations.Add(Hit.ImpactPoint);
		++Added;
	}
}

AActor* AJTSPlanetEnemySettlement::SpawnSettlementEnemy(const FTransform& Pose, const FVector& Ground)
{
	if (!HasAuthority() || !bActive || !ActivePlanet.IsValid() || !EnemyClass) return nullptr;
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Params.OverrideLevel = GetLevel();
	AActor* Enemy = GetWorld()->SpawnActor<AActor>(EnemyClass, Pose, Params);
	if (!IsValid(Enemy)) return nullptr;
	if (!IJTSPlanetSettlementEnemy::Execute_InitializeForSettlement(Enemy, ActivePlanet.Get(), SettlementCenter, Ground))
	{
		Enemy->Destroy(); return nullptr;
	}
	ConfigureSpawnedEnemy(Enemy);
	// Refuge-specific finite populations can reject a placement after resolving its actual home.
	if (!IsValid(Enemy) || Enemy->IsActorBeingDestroyed()) return nullptr;
	if (auto* Gameplay = Cast<IJTSPlanetSurfaceGameplay>(ActiveSurfaceController.Get())) Gameplay->RegisterSurfaceRuntimeActor(Enemy);
	SpawnedEnemies.Add(Enemy);
	return Enemy;
}

void AJTSPlanetEnemySettlement::Deactivate()
{
	if (!HasAuthority()) return;
	bActive = false;
	if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(RefillTimer);
	for (const TWeakObjectPtr<AActor>& Enemy : SpawnedEnemies)
	{
		if (Enemy.IsValid()) Enemy->Destroy();
	}
	SpawnedEnemies.Reset();
	SpawnSlots.Reset();
	EnabledAnchorCount = INDEX_NONE;
	RecoveryState.Reset(0);
	ActivePlanet.Reset();
	ActiveSurfaceController.Reset();
}
