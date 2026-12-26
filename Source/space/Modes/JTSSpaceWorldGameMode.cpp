// Copyright Epic Games, Inc. All Rights Reserved.

#include "space/Modes/JTSSpaceWorldGameMode.h"

#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "UObject/Package.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "space/Core/JTSGameState.h"
#include "space/Player/JTSCharacter.h"
#include "space/Player/JTSPlayerController.h"
#include "space/Player/JTSPlayerState.h"
#include "Kismet/GameplayStatics.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Components/JTSSpacecraftDurabilityComponent.h"
#include "space/Components/JTSSpacecraftFlightMovementComponent.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Components/JTSShipDockComponent.h"
#include "space/Items/JTSItemDefinition.h"
#include "space/Items/JTSItemDefinitionLibrary.h"
#include "space/Ships/JTSSpacecraftActor.h"
#include "space/Ships/JTSShipDockActor.h"
#include "space/Systems/JTSExpeditionSubsystem.h"
#include "space/Systems/JTSOnlineSessionSubsystem.h"
#include "space/UI/JTSPrototypeHUD.h"
#include "space/World/JTSPlanetAnchor.h"
#include "space/World/JTSPlanetLandingManager.h"
#include "space/Planets/Moon/JTSMoonSurfaceController.h"
#include "space/World/JTSSpaceWorldManager.h"
#include "space/World/JTSSpaceDebugTravelManager.h"

AJTSSpaceWorldGameMode::AJTSSpaceWorldGameMode()
{
	PrimaryActorTick.bCanEverTick = false;
	HUDClass = AJTSPrototypeHUD::StaticClass();
	bStartPlayersAsSpectators = true;
	SpaceWorldManagerClass = AJTSSpaceWorldManager::StaticClass();
	PlanetLandingManagerClass = AJTSPlanetLandingManager::StaticClass();
	SpacecraftClass = AJTSSpacecraftActor::StaticClass();

	FJTSSurfaceGameplayControllerDefinition MoonSurfaceGameplay;
	MoonSurfaceGameplay.PlanetId = TEXT("Moon");
	MoonSurfaceGameplay.ControllerClass = AJTSMoonSurfaceController::StaticClass();
	SurfaceGameplayControllers.Add(MoonSurfaceGameplay);
}

void AJTSSpaceWorldGameMode::BeginPlay()
{
	Super::BeginPlay();
	if (GetWorld() == nullptr || GetWorld()->GetNetMode() == NM_Client)
	{
		return;
	}
	StartedLandingSequences.Empty();
	InitializedSurfacePlanets.Empty();
	const auto* EntryExpedition = GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>();
	if (auto* State = GetGameState<AJTSGameState>(); State && EntryExpedition && EntryExpedition->HasActiveExpedition())
	{
		const auto& Snapshot = EntryExpedition->GetSnapshot();
		State->SetExpeditionId(Snapshot.ExpeditionId);
		// Restoring an ending never starts a new landing, emits the hook or writes the slot again.
		if (Snapshot.SolarHeat.IsTerminal())
		{
			State->PublishSolarHeat(Snapshot.SolarHeat.Band, Snapshot.SolarHeat.ServerTime, Snapshot.SolarHeat.HitPoint, true);
			FinishSolarExpedition(nullptr);
			return;
		}
	}
	const FString EntryMap = EntryExpedition ? EntryExpedition->GetSnapshot().CurrentMapPackage : FString();
	const FString EntryPlanetId = EntryExpedition ? EntryExpedition->GetSnapshot().CurrentPlanetId : FString();

	AJTSSpaceWorldManager* const WorldManager = FindOrCreateSpaceWorldManager();
	if (!IsValid(WorldManager))
	{
		UE_LOG(LogTemp, Error, TEXT("SpaceWorldGameMode could not create or find its SpaceWorldManager."));
		return;
	}

	SpaceWorldManager = WorldManager;
	WorldManager->InitializeCurrentPlanet();
	if (UJTSExpeditionSubsystem* const Expedition = GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>())
	{
		Expedition->SetCurrentMap(GetWorld()->GetPackage()->GetName());
		if (!EntryPlanetId.IsEmpty())
		{
			if (AJTSPlanetAnchor* const SavedPlanet = WorldManager->FindPlanetById(FName(*EntryPlanetId)))
			{
				WorldManager->SetCurrentPlanet(SavedPlanet);
			}
		}
	}
	WorldManager->SetTravelState(EJTSSpaceTravelState::Surface);
	if (EntryMap.IsEmpty())
		if (auto* Debug = AJTSSpaceDebugTravelManager::Find(this))
			if (auto* Preferred = WorldManager->FindPlanetById(Debug->GetPreferredPlanetId()))
				WorldManager->SetCurrentPlanet(Preferred);

	if (UWorld* const World = GetWorld())
	{
		if (AJTSGameState* const JTSGameState = World->GetGameState<AJTSGameState>())
		{
			JTSGameState->SetFailureReason(EJTSFailureReason::None);
			// The session is already in progress during seamless arrival. Do not briefly reopen
			// PreLogin admission while surface actors finish initializing.
			JTSGameState->SetGameplayPhase(EJTSGameplayPhase::SpaceFlight);
		}
		if (UJTSOnlineSessionSubsystem* const Online = World->GetGameInstance()->GetSubsystem<UJTSOnlineSessionSubsystem>())
		{
			Online->UpdateExpeditionPhase(EJTSGameplayPhase::SpaceFlight);
		}
	}

	AJTSPlanetLandingManager* const LandingManager = FindOrCreatePlanetLandingManager();
	if (!IsValid(LandingManager))
	{
		UE_LOG(LogTemp, Error, TEXT("SpaceWorldGameMode could not create or find its PlanetLandingManager."));
		return;
	}

	PlanetLandingManager = LandingManager;
	LandingManager->SetDefaultSpacecraftClass(SpacecraftClass);
	LandingManager->OnInitialLandingSequenceCompleted().AddUObject(
		this,
		&AJTSSpaceWorldGameMode::HandleInitialLandingSequenceCompleted);
	LandingManager->OnSpacecraftLanded().AddUObject(
		this,
		&AJTSSpaceWorldGameMode::HandleSpacecraftLanded);

	if (UWorld* const World = GetWorld())
	{
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			StartInitialLandingSequence(It->Get());
		}
	}
}

void AJTSSpaceWorldGameMode::HandleSolarMelt(AJTSSpacecraftActor* Ship, const FString& ExpeditionId,
	double ServerTime, const FVector& HitPoint)
{
	auto* State = GetGameState<AJTSGameState>();
	if (!HasAuthority() || !State || !IsValid(Ship) || Ship != State->GetActiveSpacecraft()
		|| State->GetExpeditionId() != ExpeditionId || State->GetSolarHeat().IsTerminal()) return;

	// Latch before damage callbacks, including the case where inertial drift carried a wreck into the core.
	State->PublishSolarHeat(EJTSSolarBand::Melt, ServerTime, HitPoint);
	// Pin even a through-going chord to its first contact for the replicated final frame.
	Ship->SetActorLocation(HitPoint, false, nullptr, ETeleportType::TeleportPhysics);
	Ship->GetFlightMovementComponent()->StopMovementImmediately();
	if (auto* Hull = Ship->FindComponentByClass<UJTSSpacecraftDurabilityComponent>())
	{
		if (Hull->Hull > 0.f) UGameplayStatics::ApplyDamage(Ship, Hull->Hull, nullptr, nullptr, nullptr);
		if (Hull->Hull > 0.f) Hull->RestoreHull(0.f);
		Hull->EstimatedSurvivalSeconds = 0.f;
		Ship->ForceNetUpdate();
	}
	FinishSolarExpedition(Ship);
	OnSolarMelt.Broadcast(Ship, ExpeditionId, ServerTime, HitPoint);
	UE_LOG(LogTemp, Log, TEXT("OnSolarMelt Ship=%s ExpeditionId=%s ServerTime=%.6f HitPoint=%s"),
		*GetNameSafe(Ship), *ExpeditionId, ServerTime, *HitPoint.ToString());
	if (auto* Expedition = GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>();
		Expedition && Expedition->HasActiveExpedition() && Expedition->GetSnapshot().ExpeditionId == ExpeditionId)
	{
		if (!Expedition->SaveNow()) Expedition->RequestSave();
	}
}

void AJTSSpaceWorldGameMode::FinishSolarExpedition(AJTSSpacecraftActor* Ship)
{
	GetGameState<AJTSGameState>()->SetGameplayPhase(EJTSGameplayPhase::SolarMelt);
	for (auto* Player : GetActivePlayerStates())
	{
		// The driver's possessed pawn is the ship. Remote crew may still be on the surface.
		auto* Character = Cast<AJTSCharacter>(Player->GetPawn());
		if (Ship)
			for (const auto& Seat : Ship->GetOccupants())
				if (Seat.PlayerState == Player && Seat.Character) { Character = Seat.Character.Get(); break; }
		Player->SetExpeditionStatus(EJTSPlayerExpeditionStatus::Dead);
		Player->ForceNetUpdate();
		// Set terminal health without firing ordinary inventory-drop / landed-respawn handlers.
		if (IsValid(Character)) Character->GetHealthComponent()->RestoreAuthoritativeHealth(0.f);
	}
	if (auto* Online = GetGameInstance()->GetSubsystem<UJTSOnlineSessionSubsystem>())
		Online->UpdateExpeditionPhase(EJTSGameplayPhase::SolarMelt);
}

void AJTSSpaceWorldGameMode::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (AJTSPlanetLandingManager* const LandingManager = PlanetLandingManager.Get())
	{
		LandingManager->OnInitialLandingSequenceCompleted().RemoveAll(this);
		LandingManager->OnSpacecraftLanded().RemoveAll(this);
	}

	for (TPair<FName, TWeakObjectPtr<AActor>>& Entry : ActiveSurfaceGameplayControllers)
	{
		if (AActor* const ControllerActor = Entry.Value.Get())
		{
			if (IJTSPlanetSurfaceGameplay* const SurfaceGameplay = Cast<IJTSPlanetSurfaceGameplay>(ControllerActor))
			{
				SurfaceGameplay->ShutdownSurfaceGameplay();
			}
		}
	}
	ActiveSurfaceGameplayControllers.Empty();
	InitializedSurfacePlanets.Empty();
	StartedLandingSequences.Empty();
	PlanetLandingManager.Reset();
	SpaceWorldManager.Reset();

	Super::EndPlay(EndPlayReason);
}

void AJTSSpaceWorldGameMode::HandleStartingNewPlayer_Implementation(APlayerController* NewPlayer)
{
	Super::HandleStartingNewPlayer_Implementation(NewPlayer);
	if (GetWorld() != nullptr && GetWorld()->GetNetMode() != NM_Client)
	{
		StartInitialLandingSequence(NewPlayer);
	}
}

void AJTSSpaceWorldGameMode::HandlePlayerCharacterDeath(AJTSCharacter* Character)
{
	if (const auto* State = GetGameState<AJTSGameState>(); State && State->GetSolarHeat().IsTerminal()) return;
	if (GetWorld() == nullptr || GetWorld()->GetNetMode() == NM_Client)
	{
		return;
	}
	APlayerController* const PlayerController = IsValid(Character)
		? Cast<APlayerController>(Character->GetController())
		: nullptr;
	AJTSPlanetLandingManager* const LandingManager = PlanetLandingManager.Get();
	if (!IsValid(PlayerController) || !IsValid(LandingManager))
	{
		return;
	}

	if (!LandingManager->RespawnPlayerAtLandedSpacecraft(PlayerController))
	{
		UE_LOG(LogTemp, Log, TEXT("Player death is waiting for a landed spacecraft: PlayerController=%s"),
			*GetNameSafe(PlayerController));
	}
}

AJTSSpaceWorldManager* AJTSSpaceWorldGameMode::FindOrCreateSpaceWorldManager()
{
	if (AJTSSpaceWorldManager* const ExistingManager = AJTSSpaceWorldManager::FindSpaceWorldManager(this))
	{
		return ExistingManager;
	}

	UWorld* const World = GetWorld();
	if (World == nullptr || World->PersistentLevel == nullptr)
	{
		return nullptr;
	}

	TSubclassOf<AJTSSpaceWorldManager> ManagerClass = SpaceWorldManagerClass;
	if (ManagerClass == nullptr)
	{
		ManagerClass = AJTSSpaceWorldManager::StaticClass();
	}

	FActorSpawnParameters SpawnParameters;
	SpawnParameters.Name = TEXT("JTSSpaceWorldManager");
	SpawnParameters.OverrideLevel = World->PersistentLevel;
	return World->SpawnActor<AJTSSpaceWorldManager>(ManagerClass, FTransform::Identity, SpawnParameters);
}

AJTSPlanetLandingManager* AJTSSpaceWorldGameMode::FindOrCreatePlanetLandingManager()
{
	if (AJTSPlanetLandingManager* const ExistingManager = AJTSPlanetLandingManager::FindPlanetLandingManager(this))
	{
		return ExistingManager;
	}

	UWorld* const World = GetWorld();
	if (World == nullptr || World->PersistentLevel == nullptr)
	{
		return nullptr;
	}

	TSubclassOf<AJTSPlanetLandingManager> ManagerClass = PlanetLandingManagerClass;
	if (ManagerClass == nullptr)
	{
		ManagerClass = AJTSPlanetLandingManager::StaticClass();
	}

	FActorSpawnParameters SpawnParameters;
	SpawnParameters.Name = TEXT("JTSPlanetLandingManager");
	SpawnParameters.OverrideLevel = World->PersistentLevel;
	return World->SpawnActor<AJTSPlanetLandingManager>(ManagerClass, FTransform::Identity, SpawnParameters);
}

void AJTSSpaceWorldGameMode::StartInitialLandingSequence(APlayerController* PlayerController)
{
	if (const auto* State = GetGameState<AJTSGameState>(); State && State->GetSolarHeat().IsTerminal()) return;
	if (!IsValid(PlayerController) || StartedLandingSequences.Contains(PlayerController))
	{
		return;
	}

	AJTSSpaceWorldManager* const WorldManager = SpaceWorldManager.Get();
	AJTSPlanetLandingManager* const LandingManager = PlanetLandingManager.Get();
	if (!IsValid(WorldManager) || !IsValid(LandingManager))
	{
		return;
	}

	if (!LandingManager->StartLandingSequence(PlayerController, WorldManager->GetCurrentPlanet()))
	{
		UE_LOG(LogTemp, Error, TEXT("SpaceWorld initial landing sequence failed: PlayerController=%s Planet=%s"),
			*GetNameSafe(PlayerController),
			*GetNameSafe(WorldManager->GetCurrentPlanet()));
		return;
	}

	// Direct SpaceWorld entry and seamless joins may still carry the pre-launch state.
	// Activate only a controller that actually entered the landing sequence.
	if (AJTSPlayerState* Player = PlayerController->GetPlayerState<AJTSPlayerState>();
		Player && (Player->GetExpeditionStatus() == EJTSPlayerExpeditionStatus::InLobby
			|| Player->GetExpeditionStatus() == EJTSPlayerExpeditionStatus::Ready
			|| Player->GetExpeditionStatus() == EJTSPlayerExpeditionStatus::InFrontEnd))
	{
		Player->SetReady(false);
		Player->SetExpeditionStatus(Player->IsBoarded() ? EJTSPlayerExpeditionStatus::Boarded : EJTSPlayerExpeditionStatus::Active);
	}
	StartedLandingSequences.Add(PlayerController);
}

void AJTSSpaceWorldGameMode::HandleInitialLandingSequenceCompleted(
	APlayerController* PlayerController,
	AJTSPlanetAnchor* Planet,
	AJTSCharacter* Character,
	AJTSSpacecraftActor* Spacecraft)
{
	InitializeSurfacePlayer(PlayerController, Planet, Character, Spacecraft, true);
}

void AJTSSpaceWorldGameMode::HandleSpacecraftLanded(AJTSSpacecraftActor* Spacecraft, AJTSPlanetAnchor* Planet)
{
	if (!HasAuthority() || !IsValid(Spacecraft) || !IsValid(Planet) || !FindSurfaceGameplayDefinition(Planet))
	{
		return;
	}

	if (AJTSSpaceWorldManager* const WorldManager = SpaceWorldManager.Get())
	{
		if (WorldManager->GetCurrentPlanet() != Planet)
		{
			WorldManager->SetCurrentPlanet(Planet);
		}
		WorldManager->SetTravelState(EJTSSpaceTravelState::Surface);
	}

	InitializeSurfaceExpeditionCrew(Planet, Spacecraft, Cast<APlayerController>(Spacecraft->GetController()));
}

void AJTSSpaceWorldGameMode::InitializeSurfaceExpeditionCrew(
	AJTSPlanetAnchor* Planet,
	AJTSSpacecraftActor* Spacecraft,
	APlayerController* FallbackController)
{
	if (!HasAuthority() || !IsValid(Planet) || GetWorld() == nullptr)
	{
		return;
	}

	TSet<AJTSCharacter*> HandledCharacters;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* const PC = It->Get();
		if (AJTSCharacter* const Character = PC != nullptr ? Cast<AJTSCharacter>(PC->GetPawn()) : nullptr)
		{
			if (!HandledCharacters.Contains(Character))
			{
				HandledCharacters.Add(Character);
				InitializeSurfacePlayer(PC, Planet, Character, Spacecraft, false);
			}
		}
	}

	if (IsValid(Spacecraft))
	{
		for (const FJTSSpacecraftOccupantState& Seat : Spacecraft->GetOccupants())
		{
			AJTSCharacter* const Character = Seat.Character.Get();
			if (!IsValid(Character) || HandledCharacters.Contains(Character))
			{
				continue;
			}
			HandledCharacters.Add(Character);
			APlayerController* SeatPC = Seat.PlayerState ? Seat.PlayerState->GetPlayerController() : nullptr;
			if (!IsValid(SeatPC))
			{
				SeatPC = Cast<APlayerController>(Character->GetController());
			}
			if (!IsValid(SeatPC))
			{
				SeatPC = FallbackController;
			}
			InitializeSurfacePlayer(SeatPC, Planet, Character, Spacecraft, false);
		}
	}
}

bool AJTSSpaceWorldGameMode::DebugTravelExpedition(AJTSPlayerController* Requester, AJTSPlanetAnchor* Planet)
{
	if (const auto* State = GetGameState<AJTSGameState>(); State && State->GetSolarHeat().IsTerminal()) return false;
	if (!HasAuthority() || !IsHostController(Requester) || !Planet || !FindSurfaceGameplayDefinition(Planet)) return false;
	auto* Landing = PlanetLandingManager.Get();
	if (!Landing || !Landing->TransferExpedition(Requester, Planet)) return false;
	auto* Ship = Landing->GetPlayerSpacecraft(Requester);
	InitializeSurfaceExpeditionCrew(Planet, Ship, Requester);
	return true;
}

void AJTSSpaceWorldGameMode::InitializeSurfacePlayer(APlayerController* PlayerController,
	AJTSPlanetAnchor* Planet, AJTSCharacter* Character, AJTSSpacecraftActor* Spacecraft, bool bRestoreLoadout)
{
	AJTSSpaceWorldManager* const WorldManager = SpaceWorldManager.Get();
	if (!IsValid(WorldManager) || !IsValid(Planet) || !IsValid(Character) || !IsValid(Spacecraft))
	{
		UE_LOG(LogTemp, Error, TEXT("SpaceWorld surface gameplay received an incomplete arrival context: Planet=%s Player=%s Spacecraft=%s."),
			*GetNameSafe(Planet), *GetNameSafe(Character), *GetNameSafe(Spacecraft));
		return;
	}

	const FJTSSurfaceGameplayControllerDefinition* const Definition = FindSurfaceGameplayDefinition(Planet);
	if (Definition == nullptr)
	{
		UE_LOG(LogTemp, Error, TEXT("SpaceWorld has no surface gameplay definition for PlanetId=%s."), *Planet->GetPlanetId().ToString());
		WorldManager->SetSurfaceGameplayReady(false);
		return;
	}

	AActor* const ControllerActor = FindOrSpawnSurfaceGameplayController(*Definition, Planet);
	IJTSPlanetSurfaceGameplay* const SurfaceGameplay = Cast<IJTSPlanetSurfaceGameplay>(ControllerActor);
	if (!IsValid(ControllerActor) || SurfaceGameplay == nullptr || !SurfaceGameplay->SupportsPlanet(Planet))
	{
		UE_LOG(LogTemp, Error, TEXT("SpaceWorld surface gameplay controller is invalid or does not support PlanetId=%s. Controller=%s."),
			*Planet->GetPlanetId().ToString(), *GetNameSafe(ControllerActor));
		WorldManager->SetSurfaceGameplayReady(false);
		return;
	}

	FJTSSurfaceGameplayContext Context;
	Context.Planet = Planet;
	Context.Player = Character;
	for (AJTSPlayerState* const PlayerState : GetActivePlayerStates())
	{
		if (AJTSCharacter* const ActiveCharacter = PlayerState != nullptr ? Cast<AJTSCharacter>(PlayerState->GetPawn()) : nullptr)
		{
			Context.Players.AddUnique(ActiveCharacter);
		}
	}
	for (const FJTSSpacecraftOccupantState& Seat : Spacecraft->GetOccupants())
	{
		if (IsValid(Seat.Character))
		{
			Context.Players.AddUnique(Seat.Character.Get());
		}
	}
	Context.Players.AddUnique(Character);
	if (UJTSExpeditionSubsystem* const Expedition = GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>(); bRestoreLoadout && Expedition)
	{
		Expedition->RestorePlayerState(Character->GetPlayerState<AJTSPlayerState>(), Character);
	}
	if (bRestoreLoadout) ApplyConfiguredStartingItems(Character, Spacecraft);
	Context.Spacecraft = Spacecraft;
	Context.GameplayData = Definition->GameplayData.IsNull() ? nullptr : Definition->GameplayData.LoadSynchronous();
	if (!Definition->GameplayData.IsNull() && !IsValid(Context.GameplayData))
	{
		UE_LOG(LogTemp, Error, TEXT("SpaceWorld could not load surface gameplay data for PlanetId=%s."), *Planet->GetPlanetId().ToString());
		WorldManager->SetSurfaceGameplayReady(false);
		return;
	}

	const FName PlanetId = Planet->GetPlanetId();
	const bool bAlreadyInitialized = InitializedSurfacePlanets.Contains(PlanetId);
	if (!bAlreadyInitialized && !SurfaceGameplay->InitializeSurfaceGameplay(Context))
	{
		UE_LOG(LogTemp, Error, TEXT("SpaceWorld surface gameplay initialization failed: PlanetId=%s Controller=%s."),
			*Planet->GetPlanetId().ToString(), *GetNameSafe(ControllerActor));
		WorldManager->SetSurfaceGameplayReady(false);
		return;
	}

	if (!bAlreadyInitialized)
	{
		InitializedSurfacePlanets.Add(PlanetId);
		ActiveSurfaceGameplayControllers.Add(PlanetId, ControllerActor);
	}
	SurfaceGameplay->RegisterSurfacePlayer(Character);
	WorldManager->SetSurfaceGameplayReady(true);
	if (AJTSGameState* const JTSGameState = GetWorld() != nullptr ? GetWorld()->GetGameState<AJTSGameState>() : nullptr)
	{
		JTSGameState->SetFailureReason(EJTSFailureReason::None);
		JTSGameState->SetGameplayPhase(EJTSGameplayPhase::MoonExploration);
	}
	if (UJTSOnlineSessionSubsystem* const Online = GetGameInstance()->GetSubsystem<UJTSOnlineSessionSubsystem>())
	{
		Online->UpdateExpeditionPhase(EJTSGameplayPhase::MoonExploration);
	}
	UE_LOG(LogTemp, Log, TEXT("SpaceWorld surface gameplay ready: PlanetId=%s Controller=%s."),
		*Planet->GetPlanetId().ToString(), *GetNameSafe(ControllerActor));
}

void AJTSSpaceWorldGameMode::ApplyConfiguredStartingItems(AJTSCharacter* Character, AJTSSpacecraftActor* Spacecraft)
{
	if (!IsValid(Character) || !HasAuthority())
	{
		return;
	}

	UJTSInventoryComponent* const Inventory = Character->FindComponentByClass<UJTSInventoryComponent>();
	if (!IsValid(Inventory))
	{
		return;
	}
	const auto* Docks = Spacecraft ? Spacecraft->GetDockComponent() : nullptr;
	AJTSShipDockActor* Terminal = Docks ? Docks->GetTerminal() : nullptr;

#if WITH_EDITOR
	const TArray<EJTSItemId>& TestItemIds = GetDefault<AJTSSpaceWorldGameMode>()->EditorTestStartingItemIds;
	if (GetWorld()->WorldType == EWorldType::PIE && !TestItemIds.IsEmpty())
	{
		if (auto* Expedition = GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>())
		{
			Expedition->EnableEditorTestLoadout();
		}
		// PIE uses the real inventory and combat ranks. Reserve a reachable slot for a physical
		// communicator, keeping its identity and credentials when resuming a test expedition.
		TArray<FJTSItemInstance> TestLoadout;
		for (const FJTSItemInstance& Item : Inventory->GetItemSlots())
			if (Item.ItemId == EJTSItemId::PortableCommunicator && !Item.IsEmpty()) TestLoadout.Add(Item);
		const bool bIssueDevice = TestLoadout.IsEmpty() && IsValid(Terminal)
			&& TestItemIds.Contains(EJTSItemId::PortableCommunicator);
		// Keep only EMP stacks the player recovered in the mine. Never replenish them from the PIE kit.
		for (const FJTSItemInstance& Item : Inventory->GetItemSlots())
			if (Item.ItemId == EJTSItemId::NoctisEMP && !Item.IsEmpty()) TestLoadout.Add(Item);
		const int32 PackLimit = Inventory->GetInventoryCapacity() - int32(bIssueDevice);
		AJTSPlayerState* Player = Character->GetPlayerState<AJTSPlayerState>();
		int32 GearIndex = 0;
		for (const EJTSItemId ItemId : TestItemIds)
		{
			if (ItemId == EJTSItemId::PortableCommunicator || ItemId == EJTSItemId::NoctisEMP || ItemId == EJTSItemId::None) continue;
			const FJTSItemInstance Gear = UJTSItemDefinitionLibrary::MakeInstance(ItemId);
			if (TestLoadout.Num() < PackLimit)
			{
				TestLoadout.Insert(Gear, GearIndex++);
			}
			else if (Player && !Player->GetShipLockerSlots().ContainsByPredicate(
				[ItemId](const FJTSShipLockerSlot& Slot) { return Slot.StandardItem.ItemId == ItemId; }))
			{
				Player->TryStorePurchasedItem(Gear);
			}
		}
		Inventory->RestoreItems(TestLoadout, 0);
		if (bIssueDevice) Terminal->IssueStartingCommunicator(Inventory);
		return;
	}
#endif

	TSet<EJTSItemId> GrantedIds;
	for (const EJTSItemId ItemId : StartingItemIds)
	{
		if (ItemId == EJTSItemId::None || GrantedIds.Contains(ItemId))
		{
			continue;
		}
		GrantedIds.Add(ItemId);
		if (Inventory->GetItemCount(ItemId) > 0)
		{
			continue;
		}
		const UJTSItemDefinition* const Definition = UJTSItemDefinitionLibrary::GetItemDefinition(this, ItemId);
		if (IsValid(Definition) && Definition->IsHoldable())
		{
			const bool bAdded = ItemId == EJTSItemId::PortableCommunicator
				? IsValid(Terminal) && Terminal->IssueStartingCommunicator(Inventory)
				: Inventory->TryAddItemById(ItemId);
			UE_LOG(
				LogTemp,
				Log,
				TEXT("SpaceWorld starter item: Character=%s ItemId=%d Added=%d ActiveItem=%d"),
				*GetNameSafe(Character),
				static_cast<int32>(ItemId),
				bAdded,
				static_cast<int32>(Inventory->GetActiveItemId()));
		}
		else
		{
			UE_LOG(
				LogTemp,
				Warning,
				TEXT("SpaceWorld starter item rejected: Character=%s ItemId=%d Definition=%s Holdable=%d"),
				*GetNameSafe(Character),
				static_cast<int32>(ItemId),
				*GetNameSafe(Definition),
				IsValid(Definition) && Definition->IsHoldable());
		}
	}
}

const FJTSSurfaceGameplayControllerDefinition* AJTSSpaceWorldGameMode::FindSurfaceGameplayDefinition(
	const AJTSPlanetAnchor* Planet) const
{
	if (!IsValid(Planet))
	{
		return nullptr;
	}

	return SurfaceGameplayControllers.FindByPredicate([Planet](const FJTSSurfaceGameplayControllerDefinition& Definition)
	{
		return !Definition.PlanetId.IsNone() && Definition.PlanetId == Planet->GetPlanetId();
	});
}

AActor* AJTSSpaceWorldGameMode::FindOrSpawnSurfaceGameplayController(
	const FJTSSurfaceGameplayControllerDefinition& Definition,
	AJTSPlanetAnchor* Planet)
{
	if (GetWorld() == nullptr || GetWorld()->GetNetMode() == NM_Client || !IsValid(Planet) || Definition.ControllerClass == nullptr)
	{
		return nullptr;
	}

	if (const TWeakObjectPtr<AActor>* const ActiveController = ActiveSurfaceGameplayControllers.Find(Planet->GetPlanetId()))
	{
		if (AActor* const ControllerActor = ActiveController->Get(); IsValid(ControllerActor))
		{
			return ControllerActor;
		}
	}

	UWorld* const World = GetWorld();
	if (World == nullptr)
	{
		return nullptr;
	}

	for (TActorIterator<AActor> ActorIt(World); ActorIt; ++ActorIt)
	{
		AActor* const Candidate = *ActorIt;
		IJTSPlanetSurfaceGameplay* const SurfaceGameplay = Cast<IJTSPlanetSurfaceGameplay>(Candidate);
		if (IsValid(Candidate) && SurfaceGameplay != nullptr && SurfaceGameplay->SupportsPlanet(Planet))
		{
			return Candidate;
		}
	}

	FActorSpawnParameters SpawnParameters;
	SpawnParameters.OverrideLevel = World->PersistentLevel;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	return World->SpawnActor<AActor>(Definition.ControllerClass, FTransform::Identity, SpawnParameters);
}
