// Copyright Epic Games, Inc. All Rights Reserved.

#include "space/World/JTSPlanetLandingManager.h"
#include "space/Components/JTSShipScannerComponent.h"
#include "space/Items/JTSWorldPickupActor.h"
#include "space/Ships/JTSSpacecraftCollisionQuery.h"

#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/PlayerStart.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Core/JTSGameState.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Components/JTSSpacecraftFlightMovementComponent.h"
#include "Math/RotationMatrix.h"
#include "space/Components/JTSSpacecraftGroundProbeComponent.h"
#include "space/Components/JTSSpacecraftLandingSupportComponent.h"
#include "space/Systems/JTSExpeditionSubsystem.h"
#include "space/Player/JTSCharacter.h"
#include "space/Player/JTSPlayerController.h"
#include "space/Player/JTSPlayerState.h"
#include "space/Ships/JTSSpacecraftActor.h"
#include "space/World/JTSPlanetAnchor.h"
#include "space/World/JTSPlanetArrivalAnchor.h"
#include "space/World/JTSPlanetLandingSite.h"
#include "space/World/JTSSpaceWorldManager.h"

namespace
{
	TMap<const UWorld*, TWeakObjectPtr<AJTSPlanetLandingManager>> GPlanetLandingManagers;

	const TCHAR* GetLandingValidationFailureName(EJTSLandingValidationFailure Failure)
	{
		switch (Failure)
		{
		case EJTSLandingValidationFailure::None:
			return TEXT("None");
		case EJTSLandingValidationFailure::NoPlanet:
			return TEXT("NoPlanet");
		case EJTSLandingValidationFailure::NoLandingSite:
			return TEXT("NoLandingSite");
		case EJTSLandingValidationFailure::OutsideLandingArea:
			return TEXT("OutsideLandingArea");
		case EJTSLandingValidationFailure::TooHigh:
			return TEXT("TooHigh");
		case EJTSLandingValidationFailure::TooFast:
			return TEXT("TooFast");
		case EJTSLandingValidationFailure::InvalidAttitude:
			return TEXT("InvalidAttitude");
		case EJTSLandingValidationFailure::TooSteep:
			return TEXT("TooSteep");
		case EJTSLandingValidationFailure::NoSurface:
			return TEXT("NoSurface");
		case EJTSLandingValidationFailure::CollisionBlocked:
			return TEXT("CollisionBlocked");
		case EJTSLandingValidationFailure::InvalidLandingTarget:
			return TEXT("InvalidLandingTarget");
		case EJTSLandingValidationFailure::InvalidFlightState:
			return TEXT("InvalidFlightState");
		case EJTSLandingValidationFailure::MissingLandingGear: return TEXT("MissingLandingGear");
		case EJTSLandingValidationFailure::UnsupportedFoot: return TEXT("UnsupportedFoot");
		case EJTSLandingValidationFailure::UnevenFootSurface: return TEXT("UnevenFootSurface");
		case EJTSLandingValidationFailure::GearTravelExceeded: return TEXT("GearTravelExceeded");
		case EJTSLandingValidationFailure::UnstableSupport: return TEXT("UnstableSupport");
		case EJTSLandingValidationFailure::ApproachBlocked: return TEXT("ApproachBlocked");
		default:
			return TEXT("Unknown");
		}
	}

	FVector MakeTangentForward(const FVector& PreferredForward, const FVector& Up)
	{
		FVector Forward = FVector::VectorPlaneProject(PreferredForward, Up).GetSafeNormal();
		if (!Forward.IsNearlyZero())
		{
			return Forward;
		}

		FVector TangentX;
		FVector TangentY;
		Up.FindBestAxisVectors(TangentX, TangentY);
		return TangentX.GetSafeNormal();
	}
}

DEFINE_LOG_CATEGORY_STATIC(LogJTSPlanetLanding, Log, All);

AJTSPlanetLandingManager::AJTSPlanetLandingManager()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	bAlwaysRelevant = true;
	DefaultSpacecraftClass = AJTSSpacecraftActor::StaticClass();
}

AJTSPlanetLandingManager* AJTSPlanetLandingManager::FindPlanetLandingManager(const UObject* WorldContextObject)
{
	UWorld* const World = WorldContextObject != nullptr ? WorldContextObject->GetWorld() : nullptr;
	if (World == nullptr)
	{
		return nullptr;
	}

	if (const TWeakObjectPtr<AJTSPlanetLandingManager>* const CachedManager = GPlanetLandingManagers.Find(World))
	{
		if (AJTSPlanetLandingManager* const Manager = CachedManager->Get(); IsValid(Manager))
		{
			return Manager;
		}

		GPlanetLandingManagers.Remove(World);
	}

	if (World->PersistentLevel == nullptr)
	{
		return nullptr;
	}

	for (AActor* const Actor : World->PersistentLevel->Actors)
	{
		if (AJTSPlanetLandingManager* const Manager = Cast<AJTSPlanetLandingManager>(Actor); IsValid(Manager))
		{
			GPlanetLandingManagers.Add(World, Manager);
			return Manager;
		}
	}

	return nullptr;
}

void AJTSPlanetLandingManager::BeginPlay()
{
	Super::BeginPlay();

	GPlanetLandingManagers.Add(GetWorld(), this);
	DiscoverPersistentLandingSites();
}

void AJTSPlanetLandingManager::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (const TWeakObjectPtr<AJTSPlanetLandingManager>* const CachedManager = GPlanetLandingManagers.Find(GetWorld());
		CachedManager != nullptr && CachedManager->Get() == this)
	{
		GPlanetLandingManagers.Remove(GetWorld());
	}

	RegisteredLandingSites.Empty();
	ArrivalSpacecraftByPlanet.Empty();
	PlayerSpacecraft.Empty();
	SpacecraftLandedDelegate.Clear();

	Super::EndPlay(EndPlayReason);
}

bool AJTSPlanetLandingManager::RegisterLandingSite(AJTSPlanetLandingSite* LandingSite)
{
	if (!IsValid(LandingSite))
	{
		return false;
	}

	RegisteredLandingSites.Add(LandingSite);
	UE_LOG(LogJTSPlanetLanding, Log, TEXT("LandingSite Registered: Site=%s Planet=%s"),
		*GetNameSafe(LandingSite), *LandingSite->GetPlanetId().ToString());
	return true;
}

void AJTSPlanetLandingManager::UnregisterLandingSite(AJTSPlanetLandingSite* LandingSite)
{
	if (LandingSite != nullptr)
	{
		RegisteredLandingSites.Remove(LandingSite);
	}
}

TArray<AJTSPlanetLandingSite*> AJTSPlanetLandingManager::GetLandingSitesForPlanet(AJTSPlanetAnchor* Planet) const
{
	TArray<AJTSPlanetLandingSite*> Result;
	if (!IsValid(Planet))
	{
		return Result;
	}

	for (const TWeakObjectPtr<AJTSPlanetLandingSite>& WeakLandingSite : RegisteredLandingSites)
	{
		AJTSPlanetLandingSite* const LandingSite = WeakLandingSite.Get();
		if (IsValid(LandingSite) && LandingSite->GetPlanetAnchor() == Planet)
		{
			Result.Add(LandingSite);
		}
	}

	Result.Sort([](const AJTSPlanetLandingSite& Left, const AJTSPlanetLandingSite& Right)
	{
		return Left.GetPathName() < Right.GetPathName();
	});
	return Result;
}

bool AJTSPlanetLandingManager::IsLocationInsideLandingArea(AJTSPlanetAnchor* Planet, const FVector& Location) const
{
	for (AJTSPlanetLandingSite* const LandingSite : GetLandingSitesForPlanet(Planet))
	{
		if (LandingSite->IsLandingEnabled() && LandingSite->IsLocationInsideLandingArea(Location))
		{
			return true;
		}
	}

	return false;
}

AJTSPlanetLandingSite* AJTSPlanetLandingManager::GetNearestLandingSite(
	AJTSPlanetAnchor* Planet,
	const FVector& Location) const
{
	AJTSPlanetLandingSite* NearestSite = nullptr;
	float NearestDistanceSquared = TNumericLimits<float>::Max();
	for (AJTSPlanetLandingSite* const LandingSite : GetLandingSitesForPlanet(Planet))
	{
		if (!IsValid(LandingSite) || !LandingSite->IsLandingEnabled())
		{
			continue;
		}

		FVector ClosestAreaPoint;
		if (!LandingSite->FindClosestPointInLandingArea(Location, ClosestAreaPoint))
		{
			continue;
		}

		const float DistanceSquared = FVector::DistSquared(Location, ClosestAreaPoint);
		if (DistanceSquared < NearestDistanceSquared)
		{
			NearestDistanceSquared = DistanceSquared;
			NearestSite = LandingSite;
		}
	}

	return NearestSite;
}

float AJTSPlanetLandingManager::GetLandingDistance(AJTSPlanetAnchor* Planet, const FVector& Location) const
{
	AJTSPlanetLandingSite* const NearestSite = GetNearestLandingSite(Planet, Location);
	if (!IsValid(NearestSite))
	{
		return -1.0f;
	}

	FVector ClosestAreaPoint;
	return NearestSite->FindClosestPointInLandingArea(Location, ClosestAreaPoint)
		? FVector::Distance(Location, ClosestAreaPoint)
		: -1.0f;
}

bool AJTSPlanetLandingManager::IsLandingAvailable(AJTSSpacecraftActor* Spacecraft) const
{
	FJTSPlanetLandingValidationResult ValidationResult;
	const auto* Support = IsValid(Spacecraft) ? Spacecraft->GetLandingSupportComponent() : nullptr;
	return Support && Support->GetLandingPreview(ResolvePlanetForSpacecraft(Spacecraft), ValidationResult);
}

void AJTSPlanetLandingManager::DrawDebugLandingAreas(AJTSPlanetAnchor* Planet, float Duration) const
{
	for (AJTSPlanetLandingSite* const LandingSite : GetLandingSitesForPlanet(Planet))
	{
		if (IsValid(LandingSite) && LandingSite->IsLandingEnabled())
		{
			LandingSite->DrawDebugLandingSite(Duration);
		}
	}
}

bool AJTSPlanetLandingManager::StartLandingSequence(APlayerController* PlayerController, AJTSPlanetAnchor* Planet)
{
	if (!HasAuthority() || !IsValid(PlayerController) || !IsValid(Planet))
	{
		UE_LOG(LogJTSPlanetLanding, Error, TEXT("Landing Start failed: PlayerController or Planet is invalid."));
		return false;
	}

	UE_LOG(LogJTSPlanetLanding, Log, TEXT("Landing Start: Planet=%s PlayerController=%s"),
		*Planet->GetPlanetId().ToString(), *GetNameSafe(PlayerController));

	if (AJTSSpaceWorldManager* const SpaceWorldManager = AJTSSpaceWorldManager::FindSpaceWorldManager(this))
	{
		SpaceWorldManager->SetCurrentPlanet(Planet);
		SpaceWorldManager->SetTravelState(EJTSSpaceTravelState::Surface);
		SpaceWorldManager->SetSurfaceGameplayReady(false);
		SpaceWorldManager->RequestPlanetContentLoad(Planet, true);
	}

	FTransform PlayerSpawnTransform;
	FTransform SpacecraftSpawnTransform;
	if (!ResolveArrivalTransforms(PlayerController, Planet, PlayerSpawnTransform, SpacecraftSpawnTransform))
	{
		UE_LOG(LogJTSPlanetLanding, Error, TEXT("Landing Start failed: Planet=%s could not resolve independent arrival transforms."),
			*Planet->GetPlanetId().ToString());
		return false;
	}

	AJTSSpacecraftActor* const Spacecraft = FindOrSpawnArrivalSpacecraft(
		Planet,
		SpacecraftSpawnTransform,
		PlayerSpawnTransform.GetLocation());
	const bool bSpacecraftSpawned = IsValid(Spacecraft);
	UE_LOG(LogJTSPlanetLanding, Log, TEXT("Spacecraft Spawn Success: %s Planet=%s Requested Location=%s Final Location=%s Grounded=%s Spacecraft=%s"),
		bSpacecraftSpawned ? TEXT("TRUE") : TEXT("FALSE"),
		*Planet->GetPlanetId().ToString(),
		*SpacecraftSpawnTransform.GetLocation().ToCompactString(),
		bSpacecraftSpawned ? *Spacecraft->GetActorLocation().ToCompactString() : TEXT("<none>"),
		bSpacecraftSpawned && Spacecraft->IsGroundedOnPlanet() ? TEXT("TRUE") : TEXT("FALSE"),
		*GetNameSafe(Spacecraft));
	if (bSpacecraftSpawned && Spacecraft->IsGroundedOnPlanet())
	{
		UE_LOG(LogJTSPlanetLanding, Log, TEXT("Ground Detection Result: Context=InitialSpacecraftSpawn Planet=%s Hit=TRUE Source=InitialParking Location=%s"),
			*Planet->GetPlanetId().ToString(),
			*Spacecraft->GetActorLocation().ToCompactString());
	}
	else
	{
		LogGroundDetectionResult(
			Planet,
			bSpacecraftSpawned ? Spacecraft->GetActorLocation() : SpacecraftSpawnTransform.GetLocation(),
			TEXT("InitialSpacecraftSpawn"));
	}

	if (!bSpacecraftSpawned || !Spacecraft->IsGroundedOnPlanet())
	{
		UE_LOG(LogJTSPlanetLanding, Error, TEXT("Landing Start failed: Planet=%s has no grounded arrival spacecraft for safe player placement."),
			*Planet->GetPlanetId().ToString());
		return false;
	}

	FJTSPlayerRespawnTransformResult PlayerRespawnTransform;
	if (!FindPlayerRespawnTransform(Spacecraft, PlayerRespawnTransform, GetPlayerSpawnSlot(PlayerController))
		|| !PlayerRespawnTransform.bIsValid)
	{
		UE_LOG(LogJTSPlanetLanding, Error, TEXT("Landing Start failed: Planet=%s could not find a safe exterior spawn beside Spacecraft=%s."),
			*Planet->GetPlanetId().ToString(), *GetNameSafe(Spacecraft));
		return false;
	}

	AJTSCharacter* Character = nullptr;
	const bool bCharacterSpawned = SpawnAndConfigureCharacter(PlayerController, Planet, PlayerRespawnTransform.Transform, Character);
	UE_LOG(LogJTSPlanetLanding, Log, TEXT("Character Spawn Success: %s Planet=%s Spawn Location=%s Character=%s Source=%d"),
		bCharacterSpawned ? TEXT("TRUE") : TEXT("FALSE"),
		*Planet->GetPlanetId().ToString(),
		*PlayerRespawnTransform.Transform.GetLocation().ToCompactString(),
		*GetNameSafe(Character),
		static_cast<int32>(PlayerRespawnTransform.Source));
	UE_LOG(LogJTSPlanetLanding, Log, TEXT("Gravity Enabled: %s Planet=%s Character=%s"),
		bCharacterSpawned && Character->IsPlanetGravityEnabled() ? TEXT("TRUE") : TEXT("FALSE"),
		*Planet->GetPlanetId().ToString(),
		*GetNameSafe(Character));

	if (bCharacterSpawned)
	{
		RegisterPlayerSpacecraft(PlayerController, Spacecraft);
	}

	// Arrival is complete only after the landed craft exists and the character is placed at a
	// clearance-tested exterior point. This prevents replication from ever showing a top-of-ship spawn.
	const bool bArrivalCompleted = bCharacterSpawned;
	if (bArrivalCompleted)
	{
		InitialLandingSequenceCompletedDelegate.Broadcast(PlayerController, Planet, Character, Spacecraft);
	}

	return bArrivalCompleted;
}

FOnJTSInitialLandingSequenceCompleted& AJTSPlanetLandingManager::OnInitialLandingSequenceCompleted()
{
	return InitialLandingSequenceCompletedDelegate;
}

FOnJTSSpacecraftLanded& AJTSPlanetLandingManager::OnSpacecraftLanded()
{
	return SpacecraftLandedDelegate;
}

void AJTSPlanetLandingManager::NotifySpacecraftLanded(AJTSSpacecraftActor* Spacecraft, AJTSPlanetAnchor* Planet)
{
	if (HasAuthority() && IsValid(Spacecraft) && IsValid(Planet))
	{
		SpacecraftLandedDelegate.Broadcast(Spacecraft, Planet);
	}
}

bool AJTSPlanetLandingManager::TransferExpedition(APlayerController* Requester, AJTSPlanetAnchor* Planet)
{
	AJTSSpacecraftActor* Ship = GetPlayerSpacecraft(Requester);
	auto* Manager = AJTSSpaceWorldManager::FindSpaceWorldManager(this);
	if (!HasAuthority() || !IsValid(Planet) || !Ship || !Manager) return false;
	// Restore authored geometry/collision before querying a destination hidden in another system.
	Manager->PrepareForPlanetArrival();
	FTransform PlayerArrival, ShipArrival;
	if (!Planet->HasGameplaySurface() || !ResolveArrivalTransforms(Requester, Planet, PlayerArrival, ShipArrival))
	{
		Manager->UpdateCelestialPresentation(Ship);
		return false;
	}
	FJTSPlanetSurfaceFrame Frame;
	if (!Planet->GetSurfaceFrameAlongGravity(ShipArrival.GetLocation(), InitialGroundProbeDistance,
		ShipArrival.GetUnitAxis(EAxis::X), Frame))
	{
		Manager->UpdateCelestialPresentation(Ship);
		return false;
	}
	const FTransform OldTransform = Ship->GetActorTransform();
	AJTSPlanetAnchor* OldPlanet = Ship->GetLandedPlanet();
	const bool bWasLanded = Ship->IsLanded();
	const FVector OldVelocity = Ship->GetFlightMovement()->Velocity;
	const auto OldFootContacts = Ship->GetLandingSupportComponent()->GetFootContacts();
	if (!Ship->SnapSpacecraftToSurfaceTransform(Planet, Frame.Transform))
	{
		Manager->UpdateCelestialPresentation(Ship);
		return false;
	}

	TArray<APlayerController*> Controllers;
	TArray<AActor*> RelocatingActors;
	TArray<FTransform> Spawns;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* PC = It->Get();
		if (!PC) continue;
		const auto* State = PC->GetPlayerState<AJTSPlayerState>();
		const bool bBoarded = Ship->GetOccupants().ContainsByPredicate([State](const auto& Seat) { return Seat.PlayerState == State; });
		if (bBoarded || !Cast<AJTSCharacter>(PC->GetPawn())) continue;
		Controllers.Add(PC);
		RelocatingActors.Add(PC->GetPawn());
	}
	for (APlayerController* PC : Controllers)
	{
		FJTSPlayerRespawnTransformResult Result;
		if (!BuildScannerSpawnTransform(Ship, Planet, GetPlayerSpawnSlot(PC), Result.Transform, &Spawns, &RelocatingActors)
			&& !BuildSafeSpacecraftExitTransform(Ship, Planet, GetPlayerSpawnSlot(PC), Result.Transform, &Spawns))
		{
			Ship->SetActorTransform(OldTransform, false, nullptr, ETeleportType::TeleportPhysics);
			Ship->GetLandingSupportComponent()->SetContacts(OldFootContacts);
			if (bWasLanded) Ship->SetGroundedPlanet(OldPlanet);
			else
			{
				Ship->InitializeForPlanetArrival(Manager->GetCurrentPlanet() ? Manager->GetCurrentPlanet() : Planet);
				Ship->GetFlightMovement()->Velocity = OldVelocity;
			}
			Manager->UpdateCelestialPresentation(Ship);
			return false;
		}
		Spawns.Add(Result.Transform);
	}
	Manager->SetCurrentPlanet(Planet);
	Manager->SetTravelState(EJTSSpaceTravelState::Surface);
	Manager->RequestPlanetContentLoad(Planet, true);
	Ship->InitializeForPlanetArrival(Planet);
	Ship->SetGroundedPlanet(Planet);
	for (const auto& Seat : Ship->GetOccupants())
		if (Seat.Character) Seat.Character->SetGameplayPlanet(Planet);
	// Boarded players travel attached to the same craft and retain their seats. Exterior crew
	// move to independently clearance-tested slots; no character or inventory is recreated.
	for (int32 Index = 0; Index < Controllers.Num(); ++Index)
	{
		AJTSCharacter* Character = CastChecked<AJTSCharacter>(Controllers[Index]->GetPawn());
		Character->GetCharacterMovement()->StopMovementImmediately();
		AJTSCharacter* Moved = nullptr;
		SpawnAndConfigureCharacter(Controllers[Index], Planet, Spawns[Index], Moved);
		Controllers[Index]->SetControlRotation(Spawns[Index].Rotator());
		Controllers[Index]->ClientSetRotation(Spawns[Index].Rotator(), true);
		Character->ForceNetUpdate();
		RegisterPlayerSpacecraft(Controllers[Index], Ship);
	}
	for (auto It = ArrivalSpacecraftByPlanet.CreateIterator(); It; ++It)
		if (It.Value() == Ship) It.RemoveCurrent();
	ArrivalSpacecraftByPlanet.Add(Planet, Ship);
	Ship->ForceNetUpdate();
	Manager->UpdateCelestialPresentation(Ship);
	return true;
}

bool AJTSPlanetLandingManager::RequestLanding(
	AJTSSpacecraftActor* Spacecraft,
	FJTSPlanetLandingValidationResult& OutResult,
	bool bAllowControlledDescentCapture)
{
	if (!HasAuthority())
	{
		OutResult = FJTSPlanetLandingValidationResult();
		OutResult.Failure = EJTSLandingValidationFailure::InvalidFlightState;
		return false;
	}
	OutResult = FJTSPlanetLandingValidationResult();
	if (!IsValid(Spacecraft))
	{
		OutResult.Failure = EJTSLandingValidationFailure::InvalidFlightState;
		return false;
	}

	if (Spacecraft->GetFlightState() != EJTSSpacecraftFlightState::LandingRequest)
	{
		OutResult.Failure = EJTSLandingValidationFailure::InvalidFlightState;
		Spacecraft->CancelLandingRequest(OutResult.Failure);
		return false;
	}

	AJTSPlanetAnchor* Planet = nullptr;
	if (QueryLandingAvailability(Spacecraft, OutResult, Planet, bAllowControlledDescentCapture)
		&& OutResult.bIsValid)
	{
		if (Spacecraft->BeginLandingAssist(OutResult, LandingAssistDuration))
		{
			if (AJTSSpaceWorldManager* const SpaceWorldManager = AJTSSpaceWorldManager::FindSpaceWorldManager(this))
			{
				if (SpaceWorldManager->GetCurrentPlanet() == Planet)
				{
					SpaceWorldManager->SetTravelState(EJTSSpaceTravelState::Landing);
				}
			}
			UE_LOG(LogJTSPlanetLanding, Log, TEXT("%s accepted: Planet=%s Correction=%.1f GroundDistance=%.1f Slope=%.1f"),
				bAllowControlledDescentCapture ? TEXT("Automatic landing capture") : TEXT("Landing Request"),
				*Planet->GetPlanetId().ToString(),
				OutResult.PositionCorrection,
				OutResult.GroundDistance,
				OutResult.GroundSlopeDegrees);
			return true;
		}

		OutResult.bIsValid = false;
		OutResult.Failure = EJTSLandingValidationFailure::InvalidFlightState;
	}

	Spacecraft->CancelLandingRequest(OutResult.Failure);
	if (!bAllowControlledDescentCapture)
	{
		UE_LOG(LogJTSPlanetLanding, Warning, TEXT("Landing Request rejected: Planet=%s Spacecraft=%s Reason=%s"),
			*GetNameSafe(Planet),
			*GetNameSafe(Spacecraft),
			GetLandingValidationFailureName(OutResult.Failure));
	}
	return false;
}

bool AJTSPlanetLandingManager::FindPlayerRespawnTransform(
	const AJTSSpacecraftActor* Spacecraft,
	FJTSPlayerRespawnTransformResult& OutResult,
	int32 PreferredSlot) const
{
	OutResult = FJTSPlayerRespawnTransformResult();
	if (!IsValid(Spacecraft) || !Spacecraft->IsLanded())
	{
		return false;
	}

	AJTSPlanetAnchor* const Planet = Spacecraft->GetLandedPlanet();
	if (!IsValid(Planet))
	{
		return false;
	}

	if (BuildScannerSpawnTransform(Spacecraft, Planet, PreferredSlot, OutResult.Transform))
	{
		OutResult.bIsValid = true;
		OutResult.Source = EJTSRespawnTransformSource::RecoveryArea;
		return true;
	}

	if (BuildSafeSpacecraftExitTransform(Spacecraft, Planet, PreferredSlot, OutResult.Transform))
	{
		OutResult.bIsValid = true;
		OutResult.Source = EJTSRespawnTransformSource::SpacecraftExitSafe;
		return true;
	}

	return false;
}

bool AJTSPlanetLandingManager::RespawnPlayerAtLandedSpacecraft(APlayerController* PlayerController)
{
	if (!HasAuthority())
	{
		return false;
	}
	AJTSSpacecraftActor* const Spacecraft = GetPlayerSpacecraft(PlayerController);
	if (!IsValid(PlayerController) || !IsValid(Spacecraft) || !Spacecraft->IsLanded())
	{
		UE_LOG(LogJTSPlanetLanding, Log, TEXT("Player Respawn waiting: PlayerController=%s Spacecraft=%s Reason=NoLandedSpacecraft"),
			*GetNameSafe(PlayerController), *GetNameSafe(Spacecraft));
		return false;
	}

	FJTSPlayerRespawnTransformResult RespawnResult;
	if (!FindPlayerRespawnTransform(Spacecraft, RespawnResult, GetPlayerSpawnSlot(PlayerController))
		|| !RespawnResult.bIsValid)
	{
		UE_LOG(LogJTSPlanetLanding, Warning, TEXT("Player Respawn failed: PlayerController=%s Spacecraft=%s Reason=NoRespawnTransform"),
			*GetNameSafe(PlayerController), *GetNameSafe(Spacecraft));
		return false;
	}

	UWorld* const World = GetWorld();
	AGameModeBase* const GameMode = World != nullptr ? World->GetAuthGameMode<AGameModeBase>() : nullptr;
	if (!IsValid(GameMode))
	{
		return false;
	}

	// Transfer the remaining payload after item-configured death drops, before replacing the pawn.
	TArray<FJTSItemInstance> CarriedItems;
	int32 SelectedSlot = 0;
	bool bHadInventory = false;
	bool bWaistLampEquipped = false;
	if (APawn* const ExistingPawn = PlayerController->GetPawn())
	{
		if (const auto* Inventory = ExistingPawn->FindComponentByClass<UJTSInventoryComponent>())
		{
			CarriedItems = Inventory->GetItemSlots();
			SelectedSlot = Inventory->GetSelectedQuickbarSlot();
			bWaistLampEquipped = Inventory->IsWaistLampEquipped();
			bHadInventory = true;
		}
		PlayerController->UnPossess();
		ExistingPawn->Destroy();
	}

	GameMode->RestartPlayerAtTransform(PlayerController, RespawnResult.Transform);
	AJTSCharacter* const Character = Cast<AJTSCharacter>(PlayerController->GetPawn());
	AJTSPlanetAnchor* const Planet = Spacecraft->GetLandedPlanet();
	if (!IsValid(Character) || !IsValid(Planet))
	{
		return false;
	}

	Character->SetGameplayPlanet(Planet);
	Character->InitializePlanetFrame();
	Character->BeginPlanetFalling();
	if (bHadInventory && Character->GetInventoryComponent())
	{
		Character->GetInventoryComponent()->RestoreItems(CarriedItems, SelectedSlot, bWaistLampEquipped);
	}
	// Respawn starts a fresh life, including health capacity granted by the possessed PlayerState.
	if (UJTSHealthComponent* const Health = Character->GetHealthComponent())
	{
		Health->Heal(Health->GetMaxHealth());
	}
	if (AJTSPlayerState* const PlayerState = PlayerController->GetPlayerState<AJTSPlayerState>())
	{
		PlayerState->SetBoarded(false);
		PlayerState->SetExpeditionStatus(EJTSPlayerExpeditionStatus::Active);
	}
	RegisterPlayerSpacecraft(PlayerController, Spacecraft);
	UE_LOG(LogJTSPlanetLanding, Log, TEXT("Player Respawn Success: PlayerController=%s Spacecraft=%s Source=%d Location=%s"),
		*GetNameSafe(PlayerController),
		*GetNameSafe(Spacecraft),
		static_cast<int32>(RespawnResult.Source),
		*RespawnResult.Transform.GetLocation().ToCompactString());
	return true;
}

bool AJTSPlanetLandingManager::ReturnPlayerToLandedSpacecraft(APlayerController* PlayerController)
{
	if (!HasAuthority() || !IsValid(PlayerController)) return false;

	auto* Character = Cast<AJTSCharacter>(PlayerController->GetPawn());
	auto* BoardedShip = Character ? Character->GetBoardedSpacecraft() : Cast<AJTSSpacecraftActor>(PlayerController->GetPawn());
	const auto* State = GetWorld()->GetGameState<AJTSGameState>();
	auto* ActiveShip = State ? State->GetActiveSpacecraft() : nullptr;
	auto* Ship = BoardedShip ? BoardedShip : (ActiveShip ? ActiveShip : GetPlayerSpacecraft(PlayerController));
	FJTSPlayerRespawnTransformResult Result;
	if (!FindPlayerRespawnTransform(Ship, Result, GetPlayerSpawnSlot(PlayerController))) return false;
	if (BoardedShip && !BoardedShip->TryDisembarkPlayerForController(PlayerController)) return false;

	Character = Cast<AJTSCharacter>(PlayerController->GetPawn());
	return IsValid(Character) && Character->MoveToPlanetRespawnPoint(Ship->GetLandedPlanet(), Result.Transform);
}

void AJTSPlanetLandingManager::RegisterPlayerSpacecraft(APlayerController* PlayerController, AJTSSpacecraftActor* Spacecraft)
{
	if (IsValid(PlayerController) && IsValid(Spacecraft))
	{
		PlayerSpacecraft.Add(PlayerController, Spacecraft);
	}
}

AJTSSpacecraftActor* AJTSPlanetLandingManager::GetPlayerSpacecraft(const APlayerController* PlayerController) const
{
	if (!IsValid(PlayerController))
	{
		return nullptr;
	}

	if (const TWeakObjectPtr<AJTSSpacecraftActor>* const Spacecraft = PlayerSpacecraft.Find(const_cast<APlayerController*>(PlayerController)))
	{
		return Spacecraft->Get();
	}

	return nullptr;
}

void AJTSPlanetLandingManager::SetDefaultSpacecraftClass(TSubclassOf<AJTSSpacecraftActor> InSpacecraftClass)
{
	if (InSpacecraftClass != nullptr)
	{
		DefaultSpacecraftClass = InSpacecraftClass;
	}
}

void AJTSPlanetLandingManager::DiscoverPersistentLandingSites()
{
	UWorld* const World = GetWorld();
	if (World == nullptr)
	{
		return;
	}

	for (TActorIterator<AJTSPlanetLandingSite> It(World); It; ++It)
	{
		RegisterLandingSite(*It);
	}
}

AJTSPlanetAnchor* AJTSPlanetLandingManager::ResolvePlanetForSpacecraft(AJTSSpacecraftActor* Spacecraft) const
{
	if (!IsValid(Spacecraft))
	{
		return nullptr;
	}

	if (AJTSPlanetAnchor* const FlightPlanet = Spacecraft->GetFlightPlanet())
	{
		return FlightPlanet;
	}

	if (AJTSSpaceWorldManager* const SpaceWorldManager = AJTSSpaceWorldManager::FindSpaceWorldManager(this))
	{
		// A free-flight craft has no landing reference until it is actually inside a planet's
		// configured influence range. Do not fall back to the mathematically nearest (often departed)
		// planet in deep space, or landing UI and surface probes would remain Moon-centred.
		if (AJTSPlanetAnchor* const NearestPlanet = SpaceWorldManager->FindNearestGameplayPlanet(Spacecraft->GetActorLocation(), true))
		{
			return NearestPlanet;
		}

		if (AJTSPlanetAnchor* const CurrentPlanet = SpaceWorldManager->GetCurrentPlanet();
			IsValid(CurrentPlanet) && CurrentPlanet->IsWithinGravityInfluence(Spacecraft->GetActorLocation()))
		{
			return CurrentPlanet;
		}
	}

	return nullptr;
}

bool AJTSPlanetLandingManager::QueryLandingAvailability(
	AJTSSpacecraftActor* Spacecraft, FJTSPlanetLandingValidationResult& OutResult,
	AJTSPlanetAnchor*& OutPlanet, bool bAllowControlledDescentCapture) const
{
	OutResult = FJTSPlanetLandingValidationResult();
	OutPlanet = ResolvePlanetForSpacecraft(Spacecraft);
	if (!IsValid(Spacecraft) || !IsValid(OutPlanet))
	{
		OutResult.Failure = EJTSLandingValidationFailure::NoPlanet;
		return false;
	}
	const auto* Support = Spacecraft->GetLandingSupportComponent();
	return Support && Support->FindLanding(OutPlanet, bAllowControlledDescentCapture, OutResult);
}

bool AJTSPlanetLandingManager::BuildRespawnTransformAtAreaPoint(
	const AJTSSpacecraftActor* Spacecraft,
	AJTSPlanetAnchor* Planet,
	const FVector& AreaPoint,
	FTransform& OutTransform,
	bool bRequireClearance) const
{
	if (!IsValid(Spacecraft) || !IsValid(Planet))
	{
		return false;
	}

	const FVector ProbeUp = Planet->GetRadialUpVector(AreaPoint);
	const float ProbeLift = FMath::Max(150.0f, Spacecraft->GetPlayerRespawnCapsuleHalfHeight() + Spacecraft->GetPlayerRespawnClearance());
	FJTSPlanetSurfaceHit SurfaceHit;
	if (!Planet->ProbeSurfaceAlongGravity(
		AreaPoint + ProbeUp * ProbeLift,
		FMath::Max(ProbeLift + 1.0f, RespawnSurfaceProbeDistance),
		SurfaceHit))
	{
		return false;
	}

	const FVector SurfaceUp = SurfaceHit.ImpactNormal.GetSafeNormal();
	const FVector Forward = MakeTangentForward(Spacecraft->GetActorForwardVector(), SurfaceUp);
	OutTransform = FTransform(
		FRotationMatrix::MakeFromXZ(Forward, SurfaceUp).ToQuat(),
		SurfaceHit.ImpactPoint + SurfaceUp * (Spacecraft->GetPlayerRespawnCapsuleHalfHeight() + Spacecraft->GetPlayerRespawnClearance()));
	return !bRequireClearance || IsRespawnTransformClear(Spacecraft, OutTransform);
}

bool AJTSPlanetLandingManager::BuildScannerSpawnTransform(const AJTSSpacecraftActor* Spacecraft,
    AJTSPlanetAnchor* Planet, int32 PreferredSlot, FTransform& OutTransform, const TArray<FTransform>* ReservedTransforms,
    const TArray<AActor*>* RelocatingActors) const
{
    const auto* Scanner = Spacecraft->Scanner.Get();
    FTransform Ground;
    if (!Scanner || !Scanner->ResolveGround(Ground)) return false;

    const float Clearance = Spacecraft->GetPlayerRespawnCapsuleRadius() * 2.f + 10.f;
    const float Radius = FMath::Min(Scanner->ZoneRadius - 10.f, Clearance + 2.f);
    const auto IsClear = [&](const FTransform& Candidate)
    {
        if (ReservedTransforms && ReservedTransforms->ContainsByPredicate([&](const FTransform& Reserved)
        {
            return FVector::DistSquared(Candidate.GetLocation(), Reserved.GetLocation()) < FMath::Square(Clearance);
        })) return false;
        return IsRespawnTransformClear(Spacecraft, Candidate, &Ground, RelocatingActors);
    };
    for (int32 Index = 0; Index < 5; ++Index)
    {
        const float Angle = (PreferredSlot + Index - 1) * HALF_PI;
        const FVector Offset = Index == 0 ? FVector::ZeroVector : FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0) * Radius;
        if (Index == 0)
        {
            const FVector Up = Ground.GetUnitAxis(EAxis::Z);
            OutTransform = Ground;
            OutTransform.AddToTranslation(Up * (Spacecraft->GetPlayerRespawnCapsuleHalfHeight() + Spacecraft->GetPlayerRespawnClearance()));
            if (IsClear(OutTransform)) return true;
        }
        else
        {
            const FVector Point = Ground.TransformPositionNoScale(Offset);
            if (BuildRespawnTransformAtAreaPoint(Spacecraft, Planet, Point, OutTransform, false)
                && IsClear(OutTransform)) return true;
        }
    }
    return false;
}

bool AJTSPlanetLandingManager::BuildSafeSpacecraftExitTransform(
	const AJTSSpacecraftActor* Spacecraft,
	AJTSPlanetAnchor* Planet,
	int32 PreferredSlot,
	FTransform& OutTransform,
	const TArray<FTransform>* ReservedTransforms) const
{
	if (!IsValid(Spacecraft) || !IsValid(Planet))
	{
		return false;
	}

	const FVector SpacecraftLocation = Spacecraft->GetActorLocation();
	const FVector SurfaceUp = Planet->GetRadialUpVector(SpacecraftLocation).GetSafeNormal();
	if (SurfaceUp.IsNearlyZero())
	{
		return false;
	}

	FVector PreferredDirection;
	float ExitDistance = 0.0f;
	if (const USceneComponent* const ExitPoint = Spacecraft->GetExitPoint())
	{
		const FVector ExitOffset = FVector::VectorPlaneProject(ExitPoint->GetComponentLocation() - SpacecraftLocation, SurfaceUp);
		ExitDistance = ExitOffset.Size();
		PreferredDirection = ExitOffset.GetSafeNormal();
	}
	if (PreferredDirection.IsNearlyZero())
	{
		PreferredDirection = FVector::VectorPlaneProject(-Spacecraft->GetActorRightVector(), SurfaceUp).GetSafeNormal();
	}
	if (PreferredDirection.IsNearlyZero())
	{
		PreferredDirection = MakeTangentForward(Spacecraft->GetActorForwardVector(), SurfaceUp);
	}

	const float SearchRadius = FMath::Max(200.0f, Spacecraft->GetPlayerRespawnSearchRadius());
	// The boarding trigger is deliberately generous so players can interact with a large craft.
	// It is not hull geometry and must never push a spawn outside a small, authored landing zone.
	// Use the airlock offset as the preferred safe radius and let the real collision test reject
	// any candidate still inside the physical ship.
	const float MinimumExteriorRadius = FMath::Max(
		180.0f,
		FMath::Max(
			ExitDistance + Spacecraft->GetPlayerRespawnCapsuleRadius() + 55.0f,
			Spacecraft->GetPlayerRespawnCapsuleRadius() * 2.0f + 160.0f));
	const float BaseRadius = FMath::Min(SearchRadius, MinimumExteriorRadius);
	constexpr int32 DirectionCount = 12;
	constexpr int32 RingCount = 6;
	const int32 SafePreferredSlot = FMath::Max(0, PreferredSlot);
	const auto FindCandidate = [this, Spacecraft, Planet, SpacecraftLocation, SurfaceUp, PreferredDirection, SearchRadius, BaseRadius, SafePreferredSlot, ReservedTransforms](
		FTransform& CandidateOutTransform)
	{
		float PreviousRadius = -1.0f;
		for (int32 RingIndex = 0; RingIndex < RingCount; ++RingIndex)
		{
			const float Radius = FMath::Min(SearchRadius, BaseRadius + RingIndex * 120.0f);
			if (FMath::IsNearlyEqual(Radius, PreviousRadius))
			{
				continue;
			}
			PreviousRadius = Radius;

			for (int32 StepIndex = 0; StepIndex < DirectionCount; ++StepIndex)
			{
				const int32 DirectionIndex = (SafePreferredSlot + StepIndex) % DirectionCount;
				const float Angle = 2.0f * PI * static_cast<float>(DirectionIndex) / static_cast<float>(DirectionCount);
				const FVector CandidateDirection = FQuat(SurfaceUp, Angle).RotateVector(PreferredDirection).GetSafeNormal();
				const FVector CandidateAreaPoint = SpacecraftLocation + CandidateDirection * Radius;

				FTransform CandidateTransform;
				if (!BuildRespawnTransformAtAreaPoint(Spacecraft, Planet, CandidateAreaPoint, CandidateTransform, true))
				{
					continue;
				}
				// A batch transfer validates every slot before moving any pawn. Reserve the
				// planned capsules as well as checking the current physics scene.
				if (ReservedTransforms)
				{
					const float RadiusWithMargin = Spacecraft->GetPlayerRespawnCapsuleRadius() + 10.0f;
					const float HalfSegment = FMath::Max(0.0f, Spacecraft->GetPlayerRespawnCapsuleHalfHeight() - Spacecraft->GetPlayerRespawnCapsuleRadius());
					const FVector Axis = CandidateTransform.GetUnitAxis(EAxis::Z) * HalfSegment;
					const FVector Center = CandidateTransform.GetLocation();
					const bool bReserved = ReservedTransforms->ContainsByPredicate([&](const FTransform& Reserved)
					{
						const FVector OtherAxis = Reserved.GetUnitAxis(EAxis::Z) * HalfSegment;
						FVector Closest, OtherClosest;
						FMath::SegmentDistToSegmentSafe(Center - Axis, Center + Axis,
							Reserved.GetLocation() - OtherAxis, Reserved.GetLocation() + OtherAxis, Closest, OtherClosest);
						return FVector::DistSquared(Closest, OtherClosest) < FMath::Square(RadiusWithMargin * 2.0f);
					});
					if (bReserved) continue;
				}

				CandidateOutTransform = CandidateTransform;
				return true;
			}
		}
		return false;
	};

	return FindCandidate(OutTransform);
}

bool AJTSPlanetLandingManager::IsRespawnTransformClear(const AJTSSpacecraftActor* Spacecraft,
	const FTransform& Transform, const FTransform* ScannerFrame, const TArray<AActor*>* RelocatingActors) const
{
	UWorld* const World = GetWorld();
	if (World == nullptr || !IsValid(Spacecraft))
	{
		return false;
	}

	FCollisionQueryParams PlacementParams(SCENE_QUERY_STAT(JTSLandingRespawnPlacement), false);
	if (RelocatingActors) PlacementParams.AddIgnoredActors(*RelocatingActors);
	if (ScannerFrame && Spacecraft->Scanner)
	{
		// Respawn resolves the destination before destroying the character from the previous life.
		for (TActorIterator<AJTSCharacter> It(World); It; ++It)
		{
			if (const UJTSHealthComponent* Health = It->GetHealthComponent(); Health && Health->IsDead())
				PlacementParams.AddIgnoredActor(*It);
		}
		for (TActorIterator<AJTSWorldPickupActor> It(World); It; ++It)
		{
			const FVector P = ScannerFrame->InverseTransformPositionNoScale(It->GetInteractionAnchorWorldLocation());
			if (P.Z >= -15. && P.Z <= Spacecraft->Scanner->ZoneHeight
				&& P.SizeSquared2D() <= FMath::Square(Spacecraft->Scanner->ZoneRadius))
				PlacementParams.AddIgnoredActor(*It);
		}
	}
	const FCollisionShape CapsuleShape = FCollisionShape::MakeCapsule(
		Spacecraft->GetPlayerRespawnCapsuleRadius(),
		Spacecraft->GetPlayerRespawnCapsuleHalfHeight());
	const bool bHitsShipOrWorld = World->OverlapBlockingTestByChannel(
		Transform.GetLocation(),
		Transform.GetRotation(),
		ECC_Visibility,
		CapsuleShape,
		PlacementParams);
	const bool bHitsPawn = World->OverlapBlockingTestByChannel(
		Transform.GetLocation(),
		Transform.GetRotation(),
		ECC_Pawn,
		CapsuleShape,
		PlacementParams);
	return !bHitsShipOrWorld && !bHitsPawn;
}

int32 AJTSPlanetLandingManager::GetPlayerSpawnSlot(const APlayerController* PlayerController) const
{
	const UWorld* const World = GetWorld();
	if (!IsValid(PlayerController) || World == nullptr)
	{
		return 0;
	}

	int32 SlotIndex = 0;
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It, ++SlotIndex)
	{
		if (It->Get() == PlayerController)
		{
			return SlotIndex;
		}
	}

	return 0;
}

bool AJTSPlanetLandingManager::SpawnAndConfigureCharacter(
	APlayerController* PlayerController,
	AJTSPlanetAnchor* Planet,
	const FTransform& SpawnTransform,
	AJTSCharacter*& OutCharacter) const
{
	OutCharacter = nullptr;
	if (!HasAuthority() || !IsValid(PlayerController) || !IsValid(Planet))
	{
		return false;
	}

	AJTSCharacter* Character = Cast<AJTSCharacter>(PlayerController->GetPawn());
	if (!IsValid(Character))
	{
		UWorld* const World = GetWorld();
		AGameModeBase* const GameMode = World != nullptr ? World->GetAuthGameMode<AGameModeBase>() : nullptr;
		if (!IsValid(GameMode))
		{
			return false;
		}

		if (APawn* const ExistingPawn = PlayerController->GetPawn())
		{
			PlayerController->UnPossess();
			ExistingPawn->Destroy();
		}

		GameMode->RestartPlayerAtTransform(PlayerController, SpawnTransform);
		Character = Cast<AJTSCharacter>(PlayerController->GetPawn());
	}
	else
	{
		Character->SetActorLocationAndRotation(
			SpawnTransform.GetLocation(),
			SpawnTransform.GetRotation(),
			false,
			nullptr,
			ETeleportType::TeleportPhysics);
	}

	if (!IsValid(Character))
	{
		return false;
	}

	Character->SetGameplayPlanet(Planet);
	Character->InitializePlanetFrame();
	Character->BeginPlanetFalling();
	OutCharacter = Character;
	return true;
}

AJTSSpacecraftActor* AJTSPlanetLandingManager::FindOrSpawnArrivalSpacecraft(
	AJTSPlanetAnchor* Planet,
	const FTransform& SpawnTransform,
	const FVector& PreferredSurfaceLocation)
{
	if (!HasAuthority() || !IsValid(Planet))
	{
		return nullptr;
	}

	if (const TWeakObjectPtr<AJTSSpacecraftActor>* const ExistingSpacecraft = ArrivalSpacecraftByPlanet.Find(Planet))
	{
		if (AJTSSpacecraftActor* const Spacecraft = ExistingSpacecraft->Get(); IsValid(Spacecraft))
		{
			// Every expedition shares this planet's one arrival craft. A later player must not
			// reset its flight/storage state or teleport it to that player's arrival point.
			return Spacecraft;
		}
	}

	UWorld* const World = GetWorld();
	if (World == nullptr || World->PersistentLevel == nullptr)
	{
		return nullptr;
	}

	TSubclassOf<AJTSSpacecraftActor> SpacecraftClass;
	if (UJTSExpeditionSubsystem* const Expedition = World->GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>())
	{
		SpacecraftClass = Expedition->GetSnapshot().SpacecraftClass.LoadSynchronous();
	}
	if (SpacecraftClass == nullptr)
	{
		SpacecraftClass = DefaultSpacecraftClass;
	}
	if (SpacecraftClass == nullptr)
	{
		SpacecraftClass = AJTSSpacecraftActor::StaticClass();
	}

	FActorSpawnParameters SpawnParameters;
	SpawnParameters.OverrideLevel = World->PersistentLevel;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AJTSSpacecraftActor* const Spacecraft = World->SpawnActor<AJTSSpacecraftActor>(
		SpacecraftClass,
		SpawnTransform,
		SpawnParameters);
	if (!IsValid(Spacecraft))
	{
		return nullptr;
	}

	Spacecraft->RestorePersistentStorage();
	Spacecraft->InitializeForPlanetArrival(Planet);
	ParkArrivalSpacecraftOnSurface(Spacecraft, Planet, PreferredSurfaceLocation);
	ArrivalSpacecraftByPlanet.Add(Planet, Spacecraft);
	return Spacecraft;
}

bool AJTSPlanetLandingManager::ParkArrivalSpacecraftOnSurface(
	AJTSSpacecraftActor* Spacecraft,
	AJTSPlanetAnchor* Planet,
	const FVector& PreferredSurfaceLocation) const
{
	if (!IsValid(Spacecraft) || !IsValid(Planet))
	{
		return false;
	}

	const auto ResolveAndPark = [this, Spacecraft, Planet](const FVector& QueryLocation, const TCHAR* Source)
	{
		const float ProbeDistance = FMath::Max(
			FMath::Max(100.0f, InitialGroundProbeDistance),
			FMath::Abs(Planet->GetApproximateAltitude(QueryLocation))
				+ FMath::Max(1000.0f, InitialGroundProbeDistance * 0.25f));
		FJTSPlanetSurfaceFrame SurfaceFrame;
		if (!Planet->GetSurfaceFrameAlongGravity(
			QueryLocation,
			ProbeDistance,
			Spacecraft->GetActorForwardVector(),
			SurfaceFrame))
		{
			return false;
		}

		if (!Spacecraft->SnapSpacecraftToSurfaceTransform(Planet, SurfaceFrame.Transform))
		{
			return false;
		}

		UE_LOG(LogJTSPlanetLanding, Log, TEXT("Initial Spacecraft surface parking complete: Source=%s Spacecraft=%s Planet=%s Location=%s"),
			Source,
			*GetNameSafe(Spacecraft),
			*Planet->GetPlanetId().ToString(),
			*Spacecraft->GetActorLocation().ToCompactString());
		return true;
	};

	if (ResolveAndPark(Spacecraft->GetActorLocation(), TEXT("SpacecraftArrival")))
	{
		return true;
	}

	if (ResolveAndPark(PreferredSurfaceLocation, TEXT("PlayerSurfaceFallback")))
	{
		return true;
	}

	if (ParkArrivalSpacecraftOnPhysicalGround(Spacecraft, Planet, PreferredSurfaceLocation))
	{
		return true;
	}

	UE_LOG(LogJTSPlanetLanding, Warning, TEXT("Initial Spacecraft surface parking failed: Spacecraft=%s Planet=%s Reason=NoSurfaceAtArrivalOrPlayer"),
		*GetNameSafe(Spacecraft), *Planet->GetPlanetId().ToString());
	return false;
}

bool AJTSPlanetLandingManager::ParkArrivalSpacecraftOnPhysicalGround(
	AJTSSpacecraftActor* Spacecraft,
	AJTSPlanetAnchor* Planet,
	const FVector& QueryLocation) const
{
	UWorld* const World = GetWorld();
	if (!IsValid(World) || !IsValid(Spacecraft) || !IsValid(Planet))
	{
		return false;
	}

	const FVector SurfaceUp = Planet->GetRadialUpVector(QueryLocation).GetSafeNormal();
	const FVector GravityDirection = Planet->GetGravityDirection(QueryLocation).GetSafeNormal();
	if (SurfaceUp.IsNearlyZero() || GravityDirection.IsNearlyZero())
	{
		return false;
	}

	const float TraceDistance = FMath::Max(
		FMath::Max(100.0f, InitialGroundProbeDistance),
		FMath::Abs(Planet->GetApproximateAltitude(QueryLocation))
			+ FMath::Max(1000.0f, InitialGroundProbeDistance * 0.25f));
	const FVector TraceStart = QueryLocation + SurfaceUp * 25.0f;
	const FVector TraceEnd = TraceStart + GravityDirection * TraceDistance;

	FCollisionObjectQueryParams GroundObjectQuery;
	GroundObjectQuery.AddObjectTypesToQuery(ECC_WorldStatic);
	GroundObjectQuery.AddObjectTypesToQuery(ECC_WorldDynamic);
	FCollisionQueryParams GroundTraceParameters(SCENE_QUERY_STAT(JTSArrivalPhysicalGroundTrace), true, this);
	JTSSpacecraftCollision::IgnoreSelfAndAttachments(GroundTraceParameters, Spacecraft);
	GroundTraceParameters.bTraceComplex = true;

	const auto FindGroundHit = [&World, &GroundObjectQuery, &GroundTraceParameters, TraceStart, TraceEnd, SurfaceUp](bool bTraceComplex, FHitResult& OutGroundHit)
	{
		GroundTraceParameters.bTraceComplex = bTraceComplex;
		TArray<FHitResult> GroundHits;
		World->LineTraceMultiByObjectType(
			GroundHits,
			TraceStart,
			TraceEnd,
			GroundObjectQuery,
			GroundTraceParameters);

		for (const FHitResult& CandidateHit : GroundHits)
		{
			if (!CandidateHit.bBlockingHit || !IsValid(CandidateHit.GetComponent()))
			{
				continue;
			}

			FVector CandidateNormal = CandidateHit.ImpactNormal.GetSafeNormal();
			if (CandidateNormal.IsNearlyZero())
			{
				CandidateNormal = CandidateHit.Normal.GetSafeNormal();
			}

			// An arrival trace always travels toward the planet. Accept an outward-facing real ground
			// surface only, never the underside of a mesh or an unrelated overhead blocker.
			if (CandidateNormal.IsNearlyZero()
				|| FVector::DotProduct(CandidateNormal, SurfaceUp) < 0.15f)
			{
				continue;
			}

			OutGroundHit = CandidateHit;
			return true;
		}

		return false;
	};

	FHitResult GroundHit;
	if (!FindGroundHit(true, GroundHit) && !FindGroundHit(false, GroundHit))
	{
		return false;
	}

	FVector GroundUp = GroundHit.ImpactNormal.GetSafeNormal();
	if (GroundUp.IsNearlyZero())
	{
		GroundUp = GroundHit.Normal.GetSafeNormal();
	}
	if (GroundUp.IsNearlyZero())
	{
		return false;
	}

	const FVector GroundForward = MakeTangentForward(Spacecraft->GetActorForwardVector(), GroundUp);
	const FTransform GroundSurfaceTransform(
		FRotationMatrix::MakeFromXZ(GroundForward, GroundUp).ToQuat(),
		GroundHit.ImpactPoint);
	if (!Spacecraft->SnapSpacecraftToSurfaceTransform(Planet, GroundSurfaceTransform))
	{
		return false;
	}

	UE_LOG(LogJTSPlanetLanding, Warning, TEXT("Initial Spacecraft surface parking used physical-ground fallback: Spacecraft=%s Planet=%s GroundActor=%s GroundComponent=%s Location=%s Normal=%s ConfiguredSurfaceActor=%s ConfiguredSurfaceComponent=%s. Update PlanetAnchor GameplaySurfaceActor/Component to this ground for future generic surface queries."),
		*GetNameSafe(Spacecraft),
		*Planet->GetPlanetId().ToString(),
		*GetNameSafe(GroundHit.GetActor()),
		*GetNameSafe(GroundHit.GetComponent()),
		*GroundHit.ImpactPoint.ToCompactString(),
		*GroundUp.ToCompactString(),
		*GetNameSafe(Planet->GetGameplaySurfaceActor()),
		*GetNameSafe(Planet->GetGameplaySurfaceComponent()));
	return true;
}

bool AJTSPlanetLandingManager::ResolveArrivalTransforms(
	APlayerController* PlayerController,
	AJTSPlanetAnchor* Planet,
	FTransform& OutPlayerTransform,
	FTransform& OutSpacecraftTransform) const
{
	if (!IsValid(PlayerController) || !IsValid(Planet))
	{
		return false;
	}

	AJTSPlanetArrivalAnchor* BestArrivalAnchor = nullptr;
	UWorld* const World = GetWorld();
	if (World != nullptr)
	{
		for (TActorIterator<AJTSPlanetArrivalAnchor> It(World); It; ++It)
		{
			AJTSPlanetArrivalAnchor* const Candidate = *It;
			if (!IsValid(Candidate) || !Candidate->IsArrivalEnabled() || Candidate->GetPlanetAnchor() != Planet)
			{
				continue;
			}

			if (!IsValid(BestArrivalAnchor)
				|| Candidate->GetPriority() > BestArrivalAnchor->GetPriority()
				|| (Candidate->GetPriority() == BestArrivalAnchor->GetPriority()
					&& Candidate->GetPathName() < BestArrivalAnchor->GetPathName()))
			{
				BestArrivalAnchor = Candidate;
			}
		}
	}

	if (IsValid(BestArrivalAnchor))
	{
		OutPlayerTransform = BestArrivalAnchor->GetPlayerArrivalTransform();
		OutSpacecraftTransform = BestArrivalAnchor->GetSpacecraftArrivalTransform();
		UE_LOG(LogJTSPlanetLanding, Log, TEXT("Landing Anchor: %s Planet=%s"),
			*GetNameSafe(BestArrivalAnchor), *Planet->GetPlanetId().ToString());
	}
	else
	{
		AGameModeBase* const GameMode = World != nullptr ? World->GetAuthGameMode<AGameModeBase>() : nullptr;
		AActor* const PlayerStart = IsValid(GameMode) ? GameMode->FindPlayerStart(PlayerController) : nullptr;
		OutPlayerTransform = IsValid(PlayerStart) ? PlayerStart->GetActorTransform() : Planet->GetApproachEntryTransform();
		const FVector SurfaceUp = Planet->GetRadialUpVector(OutPlayerTransform.GetLocation());
		const FVector SurfaceForward = Planet->ProjectDirectionToSurfaceTangent(
			OutPlayerTransform.GetUnitAxis(EAxis::X),
			OutPlayerTransform.GetLocation());
		const FQuat SurfaceRotation = FRotationMatrix::MakeFromXZ(SurfaceForward, SurfaceUp).ToQuat();
		OutSpacecraftTransform = FTransform(
			SurfaceRotation,
			OutPlayerTransform.GetLocation() + SurfaceRotation.RotateVector(GenericArrivalSpacecraftOffset));
		UE_LOG(LogJTSPlanetLanding, Warning, TEXT("Landing Anchor: <none>; using PlayerStart-adjacent surface fallback for Planet=%s."),
			*Planet->GetPlanetId().ToString());
	}

	// The vehicle transform belongs to the shared craft. Player transforms deliberately use a
	// deterministic four-slot fan so seamless travel never stacks the expedition into one capsule.
	TArray<APlayerController*> Controllers;
	if (World != nullptr)
	{
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			if (APlayerController* const Candidate = It->Get(); IsValid(Candidate))
			{
				Controllers.Add(Candidate);
			}
		}
	}
	Controllers.Sort([](const APlayerController& Left, const APlayerController& Right)
	{
		const APlayerState* const LeftState = Left.GetPlayerState<APlayerState>();
		const APlayerState* const RightState = Right.GetPlayerState<APlayerState>();
		return (LeftState != nullptr ? LeftState->GetPlayerId() : INDEX_NONE)
			< (RightState != nullptr ? RightState->GetPlayerId() : INDEX_NONE);
	});
	const int32 ArrivalIndex = FMath::Max(0, Controllers.IndexOfByKey(PlayerController)) % 4;
	static const FVector2D ArrivalOffsets[4] = {
		FVector2D(-220.0f, -220.0f), FVector2D(220.0f, -220.0f),
		FVector2D(-220.0f, 220.0f), FVector2D(220.0f, 220.0f)
	};
	const FVector2D Offset = ArrivalOffsets[ArrivalIndex];
	const FVector OffsetLocation = OutPlayerTransform.GetLocation()
		+ OutPlayerTransform.GetUnitAxis(EAxis::X).GetSafeNormal() * Offset.X
		+ OutPlayerTransform.GetUnitAxis(EAxis::Y).GetSafeNormal() * Offset.Y;
	OutPlayerTransform.SetLocation(OffsetLocation);
	return true;
}

void AJTSPlanetLandingManager::LogGroundDetectionResult(
	AJTSPlanetAnchor* Planet,
	const FVector& Location,
	const TCHAR* Context) const
{
	if (!IsValid(Planet))
	{
		UE_LOG(LogJTSPlanetLanding, Log, TEXT("Ground Detection Result: Context=%s Planet=<none> Hit=FALSE"), Context);
		return;
	}

	FJTSPlanetSurfaceHit SurfaceHit;
	const bool bHit = Planet->ProbeSurfaceAlongGravity(Location, InitialGroundProbeDistance, SurfaceHit);
	UE_LOG(LogJTSPlanetLanding, Log, TEXT("Ground Detection Result: Context=%s Planet=%s Hit=%s Distance=%.1f Location=%s Normal=%s"),
		Context,
		*Planet->GetPlanetId().ToString(),
		bHit ? TEXT("TRUE") : TEXT("FALSE"),
		bHit ? SurfaceHit.Distance : -1.0f,
		bHit ? *SurfaceHit.ImpactPoint.ToCompactString() : TEXT("<none>"),
		bHit ? *SurfaceHit.ImpactNormal.ToCompactString() : TEXT("<none>"));
}
