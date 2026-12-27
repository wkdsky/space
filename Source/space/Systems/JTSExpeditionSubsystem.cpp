#include "space/Systems/JTSExpeditionSubsystem.h"

#include "EngineUtils.h"
#include "UObject/Package.h"
#include "space/Items/JTSPortableCredentialDock.h"
#include "space/Items/JTSWorldPickupActor.h"
#include "space/World/Facility/JTSControlTerminal.h"
#include "space/World/Facility/JTSInteriorZone.h"
#include "space/World/JTSPlanetAnchor.h"
#include "space/Components/JTSInteriorStateComponent.h"
#include "space/Components/JTSSpacecraftDurabilityComponent.h"
#include "space/Systems/JTSCoordinateSettings.h"
// Copyright Epic Games, Inc. All Rights Reserved.


#include "Engine/World.h"
#include "GameFramework/PlayerState.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/SecureHash.h"
#include "space/Components/JTSCarryComponent.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Components/JTSCharacterVitalsComponent.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Components/JTSShipScannerComponent.h"
#include "space/Components/JTSStellarLoadoutComponent.h"
#include "space/Core/JTSGameState.h"
#include "space/Items/JTSItemDefinitionLibrary.h"
#include "space/Player/JTSCharacter.h"
#include "space/Player/JTSPlayerState.h"
#include "space/Ships/JTSSpacecraftActor.h"
#include "space/Components/JTSMaterialProcessorComponent.h"
#include "space/Components/JTSShipDockComponent.h"
#include "space/Components/JTSStellarExchangeComponent.h"
#include "space/Ships/JTSShipDockActor.h"
#include "space/Systems/JTSExpeditionSaveGame.h"
#include "space/Systems/JTSMarsPerceptionSubsystem.h"

void UJTSExpeditionSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (const auto* Preferences = Cast<UJTSSpaceDebugSaveGame>(UGameplayStatics::LoadGameFromSlot(TEXT("JumpToSpaceDebugPreferences"), 0)))
		DebugDefaultPlanetId = Preferences->DefaultPlanetId;
}

bool UJTSExpeditionSubsystem::SetDebugDefaultPlanetId(FName PlanetId)
{
	if (PlanetId.IsNone() || !GetWorld() || GetWorld()->GetNetMode() == NM_Client) return false;
	auto* Preferences = Cast<UJTSSpaceDebugSaveGame>(UGameplayStatics::CreateSaveGameObject(UJTSSpaceDebugSaveGame::StaticClass()));
	Preferences->DefaultPlanetId = PlanetId;
	if (!UGameplayStatics::SaveGameToSlot(Preferences, TEXT("JumpToSpaceDebugPreferences"), 0)) return false;
	DebugDefaultPlanetId = PlanetId;
	return true;
}

void UJTSExpeditionSubsystem::Deinitialize()
{
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(DeferredSaveTimer);
	}
	Super::Deinitialize();
}

FString UJTSExpeditionSubsystem::GetSaveGameSlotName(int32 InSaveSlot) const
{
	return FString::Printf(TEXT("%s_%02d"), *SaveSlotPrefix, FMath::Clamp(InSaveSlot, 1, MaximumSaveSlots));
}

bool UJTSExpeditionSubsystem::HasSaveInSlot(int32 InSaveSlot) const
{
	if (InSaveSlot < 1 || InSaveSlot > MaximumSaveSlots)
	{
		return false;
	}

	return UGameplayStatics::DoesSaveGameExist(GetSaveGameSlotName(InSaveSlot), 0)
		|| (InSaveSlot == 1 && UGameplayStatics::DoesSaveGameExist(SaveSlotName, 0));
}

bool UJTSExpeditionSubsystem::DeleteExpeditionSlot(int32 InSaveSlot)
{
	if (InSaveSlot < 1 || InSaveSlot > MaximumSaveSlots)
	{
		return false;
	}

	// SaveGame files are a host-local authority concern. A connected client must never
	// mutate its local cache as though it were the shared expedition save.
	if (const UWorld* const World = GetWorld(); World != nullptr && World->GetNetMode() == NM_Client)
	{
		return false;
	}

	bool bDeletedAnySave = false;
	const FString PhysicalSlotName = GetSaveGameSlotName(InSaveSlot);
	if (UGameplayStatics::DoesSaveGameExist(PhysicalSlotName, 0))
	{
		bDeletedAnySave |= UGameplayStatics::DeleteGameInSlot(PhysicalSlotName, 0);
	}

	// Slot one also owns the compatibility projection for pre-four-slot saves.
	if (InSaveSlot == 1 && UGameplayStatics::DoesSaveGameExist(SaveSlotName, 0))
	{
		bDeletedAnySave |= UGameplayStatics::DeleteGameInSlot(SaveSlotName, 0);
	}

	if (!bDeletedAnySave)
	{
		return false;
	}

	if (ActiveSaveSlot == InSaveSlot)
	{
		if (UWorld* const World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(DeferredSaveTimer);
		}
		Snapshot = FJTSExpeditionSnapshot();
		bSolarResultSaved = false;
		NormalizeCoordinates();
		JoinCode.Reset();
		JoinPasswordHash.Reset();
		ActiveSaveSlot = INDEX_NONE;
		ActivePlaySegmentStartedUtc = FDateTime();
		bResumeRequested = false;
	}

	return true;
}

bool UJTSExpeditionSubsystem::HasSavedSnapshot() const
{
	for (int32 SlotIndex = 1; SlotIndex <= MaximumSaveSlots; ++SlotIndex)
	{
		if (HasSaveInSlot(SlotIndex))
		{
			return true;
		}
	}
	return false;
}

int32 UJTSExpeditionSubsystem::FindFirstAvailableSaveSlot() const
{
	for (int32 SlotIndex = 1; SlotIndex <= MaximumSaveSlots; ++SlotIndex)
	{
		if (!UGameplayStatics::DoesSaveGameExist(GetSaveGameSlotName(SlotIndex), 0))
		{
			return SlotIndex;
		}
	}
	return 1;
}

void UJTSExpeditionSubsystem::NormalizeSnapshotMetadata(int32 PreferredSaveSlot)
{
	Snapshot.CurrentMapPackage = UWorld::RemovePIEPrefix(Snapshot.CurrentMapPackage);
	if (PreferredSaveSlot >= 1 && PreferredSaveSlot <= MaximumSaveSlots)
	{
		Snapshot.SaveSlot = PreferredSaveSlot;
	}
	else if (Snapshot.SaveSlot < 1 || Snapshot.SaveSlot > MaximumSaveSlots)
	{
		Snapshot.SaveSlot = ActiveSaveSlot >= 1 && ActiveSaveSlot <= MaximumSaveSlots
			? ActiveSaveSlot
			: FindFirstAvailableSaveSlot();
	}

	if (Snapshot.DisplayName.TrimStartAndEnd().IsEmpty())
	{
		Snapshot.DisplayName = FString::Printf(TEXT("Expedition %02d"), Snapshot.SaveSlot);
	}
	if (Snapshot.CurrentCheckpoint.IsEmpty())
	{
		Snapshot.CurrentCheckpoint = Snapshot.GameplayPhase == EJTSGameplayPhase::WaitingToStart
			? TEXT("Pre-Launch")
			: TEXT("In Progress");
	}
	if (Snapshot.LastPlayedUtcTicks <= 0)
	{
		Snapshot.LastPlayedUtcTicks = Snapshot.SavedUtcTicks;
	}
	Snapshot.PlaytimeSeconds = FMath::Max(0.0, Snapshot.PlaytimeSeconds);
	NormalizeCoordinates();
	if (Snapshot.SaveVersion<6)
	{
		// Matches EJTSAvatarColor order and UJTSGameInstance::GetSelectedAvatarLinearColor.
		const FLinearColor Palette[4]={FLinearColor(.10f,.45f,1.f),FLinearColor(1.f,.34f,.06f),FLinearColor(.18f,.85f,.28f),FLinearColor(.58f,.25f,.90f)};
		for (auto& Player:Snapshot.Players) Player.Appearance.UpperColor=Palette[FMath::Clamp(int32(Player.AvatarColor),0,3)].ToFColor(true);
	}
	Snapshot.SaveVersion = FMath::Max(6, Snapshot.SaveVersion);
}

void UJTSExpeditionSubsystem::StartNewExpedition(const FString& InExpeditionId)
{
	const int32 SelectedSlot = ActiveSaveSlot >= 1 && ActiveSaveSlot <= MaximumSaveSlots
		? ActiveSaveSlot
		: FindFirstAvailableSaveSlot();
	Snapshot = FJTSExpeditionSnapshot();
	bSolarResultSaved = false;
	NormalizeCoordinates();
	Snapshot.ExpeditionId = InExpeditionId.IsEmpty() ? FGuid::NewGuid().ToString(EGuidFormats::Digits) : InExpeditionId;
	Snapshot.SaveSlot = SelectedSlot;
	Snapshot.DisplayName = FString::Printf(TEXT("Expedition %02d"), SelectedSlot);
	Snapshot.CurrentCheckpoint = TEXT("Pre-Launch");
	Snapshot.SaveVersion = 6;
	ActiveSaveSlot = SelectedSlot;
	ActivePlaySegmentStartedUtc = FDateTime::UtcNow();
	JoinCode.Reset();
	JoinPasswordHash.Reset();
	bResumeRequested = false;
}

bool UJTSExpeditionSubsystem::BeginNewExpeditionInSlot(int32 InSaveSlot, const FString& InDisplayName)
{
	if (InSaveSlot < 1 || InSaveSlot > MaximumSaveSlots)
	{
		return false;
	}

	ActiveSaveSlot = InSaveSlot;
	Snapshot = FJTSExpeditionSnapshot();
	bSolarResultSaved = false;
	NormalizeCoordinates();
	Snapshot.ExpeditionId = FGuid::NewGuid().ToString(EGuidFormats::Digits);
	Snapshot.SaveSlot = InSaveSlot;
	Snapshot.DisplayName = InDisplayName.TrimStartAndEnd();
	Snapshot.CurrentCheckpoint = TEXT("Pre-Launch");
	Snapshot.SaveVersion = 6;
	NormalizeSnapshotMetadata(InSaveSlot);
	ActivePlaySegmentStartedUtc = FDateTime::UtcNow();
	JoinCode.Reset();
	JoinPasswordHash.Reset();
	bResumeRequested = false;
	return true;
}

FJTSExpeditionSaveSummary UJTSExpeditionSubsystem::BuildSaveSummary(const FJTSExpeditionSnapshot& InSnapshot, int32 InSaveSlot) const
{
	FJTSExpeditionSaveSummary Result;
	Result.bOccupied = !InSnapshot.ExpeditionId.IsEmpty();
	Result.SaveSlot = InSaveSlot;
	Result.ExpeditionId = InSnapshot.ExpeditionId;
	Result.DisplayName = InSnapshot.DisplayName.IsEmpty()
		? FString::Printf(TEXT("Expedition %02d"), InSaveSlot)
		: InSnapshot.DisplayName;
	Result.CurrentPlanet = InSnapshot.CurrentPlanetId.IsEmpty() ? TEXT("Earth") : InSnapshot.CurrentPlanetId;
	Result.CurrentCheckpoint = InSnapshot.CurrentCheckpoint.IsEmpty() ? TEXT("Pre-Launch") : InSnapshot.CurrentCheckpoint;
	Result.CurrentPhase = InSnapshot.GameplayPhase;
	Result.LastPlayedUtcTicks = InSnapshot.LastPlayedUtcTicks > 0 ? InSnapshot.LastPlayedUtcTicks : InSnapshot.SavedUtcTicks;
	Result.PlaytimeSeconds = FMath::Max(0.0, InSnapshot.PlaytimeSeconds);
	Result.SaveVersion = InSnapshot.SaveVersion;
	return Result;
}

TArray<FJTSExpeditionSaveSummary> UJTSExpeditionSubsystem::GetSaveSlotSummaries() const
{
	TArray<FJTSExpeditionSaveSummary> Result;
	Result.Reserve(MaximumSaveSlots);
	for (int32 SlotIndex = 1; SlotIndex <= MaximumSaveSlots; ++SlotIndex)
	{
		FJTSExpeditionSaveSummary Summary;
		Summary.SaveSlot = SlotIndex;
		if (const UJTSExpeditionSaveGame* const SaveGame = Cast<UJTSExpeditionSaveGame>(UGameplayStatics::LoadGameFromSlot(GetSaveGameSlotName(SlotIndex), 0)))
		{
			Summary = BuildSaveSummary(SaveGame->Snapshot, SlotIndex);
		}
		else if (SlotIndex == 1)
		{
			// One-time compatibility projection for saves created before the four-slot front end.
			if (const UJTSExpeditionSaveGame* const LegacySave = Cast<UJTSExpeditionSaveGame>(UGameplayStatics::LoadGameFromSlot(SaveSlotName, 0)))
			{
				Summary = BuildSaveSummary(LegacySave->Snapshot, SlotIndex);
			}
		}
		Result.Add(Summary);
	}
	return Result;
}

bool UJTSExpeditionSubsystem::LoadSnapshotFromSaveGameSlot(const FString& PhysicalSlotName, int32 InSaveSlot)
{
	if (!UGameplayStatics::DoesSaveGameExist(PhysicalSlotName, 0))
	{
		return false;
	}

	const UJTSExpeditionSaveGame* const SaveGame = Cast<UJTSExpeditionSaveGame>(UGameplayStatics::LoadGameFromSlot(PhysicalSlotName, 0));
	if (SaveGame == nullptr || SaveGame->Snapshot.ExpeditionId.IsEmpty())
	{
		return false;
	}

	Snapshot = SaveGame->Snapshot;
	Snapshot.EcoBase.Migrate(Snapshot.FacilityFlagIds);
	Snapshot.Mine.Workshop.Restore();
	Snapshot.RefreshMineAuthority();
	bSolarResultSaved = Snapshot.SolarHeat.IsTerminal();
	// Resolve banked weight against the revised curve before scaling for a different crew.
	auto& Battery = Snapshot.MarsBMBattery;
	while (Battery.XP >= Battery.NextLevelXP())
	{
		Battery.XP -= Battery.NextLevelXP();
		Battery.GrantUpgradePoint(MarsBMRandom);
	}
	if (Snapshot.MarsBMBattery.CrewSize == 0) Snapshot.MarsBMBattery.UpdateCrewSize(Snapshot.Players.Num());
	Snapshot.Mine.Skills.MergeBattery(Battery);
	const FName BmPowerFlag = UJTSMarsPerceptionSubsystem::UndergroundPowerFlag;
	if (!Snapshot.MarsBMBattery.bPowered || !Snapshot.MarsBMBattery.HasFuel()
		|| !Snapshot.FacilityFlagIds.Contains(BmPowerFlag))
	{
		Snapshot.MarsBMBattery.bPowered = false;
		Snapshot.FacilityFlagIds.Remove(BmPowerFlag);
	}
	MarsBMClockWorld.Reset();
	ActiveSaveSlot = InSaveSlot;
	NormalizeSnapshotMetadata(InSaveSlot);
	ActivePlaySegmentStartedUtc = FDateTime::UtcNow();
	bResumeRequested = false;
	if (const auto* State = GetWorld() ? GetWorld()->GetGameState<AJTSGameState>() : nullptr;
		State && !State->IsWaitingToStart()) SyncProgression();
	return true;
}

bool UJTSExpeditionSubsystem::LoadExpeditionSlot(int32 InSaveSlot)
{
	if (InSaveSlot < 1 || InSaveSlot > MaximumSaveSlots)
	{
		return false;
	}

	if (LoadSnapshotFromSaveGameSlot(GetSaveGameSlotName(InSaveSlot), InSaveSlot))
	{
		return true;
	}

	return InSaveSlot == 1 && LoadSnapshotFromSaveGameSlot(SaveSlotName, InSaveSlot);
}

void UJTSExpeditionSubsystem::SetJoinCredentials(const FString& InJoinCode, const FString& PlaintextPassword)
{
	JoinCode = InJoinCode;
	JoinPasswordHash = PlaintextPassword.IsEmpty() ? FString() : FMD5::HashAnsiString(*PlaintextPassword);
}

bool UJTSExpeditionSubsystem::ValidateJoinCredentials(const FString& InJoinCode, const FString& PasswordHash) const
{
	return JoinCode == InJoinCode
		&& (JoinPasswordHash.IsEmpty() || JoinPasswordHash == PasswordHash);
}

void UJTSExpeditionSubsystem::CaptureWorldState(const AJTSGameState* GameState, const AJTSSpacecraftActor* Spacecraft)
{
	if (Snapshot.SolarHeat.IsTerminal()) return;
	// Staging must never replace the saved gameplay map, inventory or resume destination.
	if (GameState && GameState->IsWaitingToStart()) return;
	if (GameState != nullptr)
	{
		Snapshot.GameplayPhase = GameState->GetGameplayPhase();
		Snapshot.SolarHeat = GameState->GetSolarHeat();
		if (Snapshot.SolarHeat.IsTerminal()) Snapshot.CurrentCheckpoint = TEXT("Solar Melt");
		Snapshot.CurrentPlanetId = GameState->GetCurrentPlanetId();
		if (const UWorld* const World = GameState->GetWorld())
		{
			Snapshot.CurrentMapPackage = UWorld::RemovePIEPrefix(World->GetPackage()->GetName());
		}
	}
	if (Spacecraft != nullptr)
	{
		CaptureSpacecraftState(Spacecraft);
        TArray<FJTSItemInstance> Sockets;
        for(TActorIterator<AJTSPortableCredentialDock> It(Spacecraft->GetWorld());It;++It)
            if(It->GetRackSlot()>=0 && It->GetOwner() && It->GetOwner()->GetOwner()==Spacecraft)
            {
                Sockets.SetNum(FMath::Max(Sockets.Num(),It->GetRackSlot()+1));
                Sockets[It->GetRackSlot()]=It->GetDockedItem();
            }
        if(Sockets.Num()==4)
        {
            auto Stow=[&](const FJTSItemInstance& Item)
            {
                if(Item.ItemId!=EJTSItemId::PortableCommunicator || Item.IsEmpty()) return;
                for(auto& Slot:Sockets) if(Slot.IsEmpty()) {Slot=Item;break;}
            };
            for(TActorIterator<AJTSWorldPickupActor> It(Spacecraft->GetWorld());It;++It)
                if(!It->IsActorBeingDestroyed()) Stow(It->GetItemInstance());
            for(TActorIterator<AJTSControlTerminal> It(Spacecraft->GetWorld());It;++It)
                {
                    const auto& Item=It->GetDockedItem();
                    bool Saved=false;
                    for(const auto& Pair:Snapshot.AggregationDockedItems) Saved |= Pair.Value.InstanceId==Item.InstanceId;
                    if(!Saved) Stow(Item);
                }
            Snapshot.CommunicatorSlots=MoveTemp(Sockets);
        }
	}
	Snapshot.Players.Reset();
	if (GameState != nullptr)
	{
		for (APlayerState* const RawPlayerState : GameState->PlayerArray)
		{
			const AJTSPlayerState* const PlayerState = Cast<AJTSPlayerState>(RawPlayerState);
			const AJTSCharacter* Character = PlayerState != nullptr ? Cast<AJTSCharacter>(PlayerState->GetPawn()) : nullptr;
            if(!Character && PlayerState && Spacecraft)
                for(const auto& Occupant:Spacecraft->GetOccupants())
                    if(Occupant.PlayerState==PlayerState) {Character=Occupant.Character;break;}
			if (PlayerState == nullptr)
			{
				continue;
			}

			FJTSPlayerSnapshot& PlayerSnapshot = Snapshot.Players.AddDefaulted_GetRef();
			PlayerSnapshot.PlayerId = PlayerState->GetOnlineIdentityString();
            if (Character && !Character->IsBoarded())
                if (const auto* Zone=AJTSInteriorZone::FindAt(Character->GetWorld(),Character->GetActorLocation()))
                {
                    PlayerSnapshot.InteriorZoneId=Zone->ZoneId;
                    PlayerSnapshot.InteriorLocalPosition=Zone->GetActorTransform().InverseTransformPosition(Character->GetActorLocation());
                    PlayerSnapshot.InteriorLocalRotation=(Zone->GetActorQuat().Inverse()*Character->GetActorQuat()).Rotator();
                }
			PlayerSnapshot.DisplayName = PlayerState->GetPlayerName();
			PlayerSnapshot.AvatarColor = PlayerState->GetAvatarColor();
			PlayerSnapshot.Appearance = PlayerState->GetAppearance();
			PlayerSnapshot.ProgressionLevel = PlayerState->GetProgressionLevel();
			PlayerSnapshot.ExperienceInCurrentLevel = PlayerState->GetExperienceInCurrentLevel();
			PlayerSnapshot.UnspentAbilityPoints = PlayerState->GetUnspentAbilityPoints();
			PlayerSnapshot.InventorySlotAbilityRank = PlayerState->GetAbilityRank(EJTSPlayerAbility::InventorySlots);
			PlayerSnapshot.StackLimitAbilityRank = PlayerState->GetAbilityRank(EJTSPlayerAbility::StackLimit);
			PlayerSnapshot.RunSpeedAbilityRank = PlayerState->GetAbilityRank(EJTSPlayerAbility::RunSpeed);
			PlayerSnapshot.StaminaAbilityRank = PlayerState->GetAbilityRank(EJTSPlayerAbility::Stamina);
			PlayerSnapshot.CriticalChanceAbilityRank = PlayerState->GetAbilityRank(EJTSPlayerAbility::CriticalChance);
			PlayerSnapshot.HealthAbilityRank = PlayerState->GetAbilityRank(EJTSPlayerAbility::Health);
			PlayerSnapshot.DefenseAbilityRank = PlayerState->GetAbilityRank(EJTSPlayerAbility::Defense);
			PlayerSnapshot.ShipLockerSlots = PlayerState->GetShipLockerSlots();
			PlayerSnapshot.DiscoveredStellarCoreIds = PlayerState->GetDiscoveredStellarCoreIds();
			PlayerSnapshot.StellarFirmwareUnits = PlayerState->GetStellarFirmwareUnits();
			PlayerSnapshot.StellarLoadoutSlots = PlayerState->GetStellarLoadout()->GetSlots();
			PlayerSnapshot.StellarEnergy = PlayerState->GetStellarLoadout()->GetEnergy();
			if (const UJTSHealthComponent* const Health = Character != nullptr ? Character->GetHealthComponent() : nullptr)
			{
				PlayerSnapshot.Health = Health->GetHealth();
			}
			if (Character)
			{
				PlayerSnapshot.Satiety = Character->GetVitalsComponent()->GetSatiety();
				PlayerSnapshot.Hydration = Character->GetVitalsComponent()->GetHydration();
				PlayerSnapshot.NauseaSeverity = Character->GetVitalsComponent()->GetNauseaSeverity();
			}
			if (const UJTSInventoryComponent* const Inventory = Character != nullptr ? Character->GetInventoryComponent() : nullptr)
			{
				PlayerSnapshot.ItemInventory = Inventory->GetItemSlots();
				PlayerSnapshot.SelectedQuickbarSlot = Inventory->GetSelectedQuickbarSlot();
				// Keep the old projection populated so v1/v2 saves and readers remain compatible.
				PlayerSnapshot.Inventory = ToResourceArray(Inventory->GetResourceAmounts());
			}
		}
	}
}

void UJTSExpeditionSubsystem::RestoreSpacecraft(AJTSSpacecraftActor* Spacecraft) const
{
    if (Spacecraft && Snapshot.bHasSpacecraftHull) if (auto* H=Spacecraft->FindComponentByClass<UJTSSpacecraftDurabilityComponent>()) H->RestoreHull(Snapshot.SpacecraftHull);
	if(Spacecraft) Spacecraft->Scanner->RestoreState(Snapshot.ScannerCargo,Snapshot.AnalysisSample);
	if (Spacecraft) Spacecraft->GetStellarExchange()->RestoreSnapshot(Snapshot.StellarExchange);
	if (Spacecraft && Snapshot.bHasShipDockLoadout)
	{
		auto* Docks = Spacecraft->GetDockComponent();
		TArray<FName> Installed = Snapshot.InstalledShipDockIds;
		// Legacy expeditions predate the physical exchange. Respect the Blueprint's
		// initial configuration without reinstalling any previously removed modules.
		if (Snapshot.SaveVersion < 9)
			for (const UJTSShipDockDefinition* Definition : Docks->Catalog)
				if (Definition && Definition->ActorClass && Docks->InitialInstalledIds.Contains(Definition->ModuleId)
					&& Definition->ActorClass->GetDefaultObject<AJTSShipDockActor>()->GetService() == EJTSShipDockService::StellarExchange)
					Installed.AddUnique(Definition->ModuleId);
		Docks->RestoreInstalledIds(Installed);
	}
	if (Spacecraft != nullptr && !Snapshot.SpacecraftStorage.IsEmpty())
	{
		Spacecraft->RestoreStorageSnapshot(Snapshot.SpacecraftStorage);
	}
	if (Spacecraft)
		if (UJTSMaterialProcessorComponent* Processor = Spacecraft->GetMaterialProcessor())
			Processor->RestoreGraph(Snapshot.MaterialProcessingGraph);
}

void UJTSExpeditionSubsystem::RestorePlayerState(AJTSPlayerState* PlayerState, AJTSCharacter* Character) const
{
	if (PlayerState == nullptr || Character == nullptr || !Character->HasAuthority())
	{
		return;
	}

	const FJTSPlayerSnapshot* const SavedPlayer = Snapshot.Players.FindByPredicate([PlayerState](const FJTSPlayerSnapshot& Candidate)
	{
		return Candidate.PlayerId == PlayerState->GetOnlineIdentityString();
	});
	if (SavedPlayer == nullptr)
	{
		return;
	}

	PlayerState->SetAvatarColor(SavedPlayer->AvatarColor);
    if (!SavedPlayer->InteriorZoneId.IsNone() && !Character->IsBoarded())
        for (TActorIterator<AJTSInteriorZone> It(Character->GetWorld());It;++It)
            if (It->ZoneId==SavedPlayer->InteriorZoneId && It->Planet && It->Planet->GetPlanetId().ToString()==Snapshot.CurrentPlanetId)
            {
                const FVector P=It->GetActorTransform().TransformPosition(SavedPlayer->InteriorLocalPosition);
                if (It->Contains(P)) { Character->TeleportTo(P,(It->GetActorQuat()*SavedPlayer->InteriorLocalRotation.Quaternion()).Rotator(),false,false); if (auto* S=Character->FindComponentByClass<UJTSInteriorStateComponent>()) S->Zone=*It; }
                break;
            }
	PlayerState->SetAppearance(SavedPlayer->Appearance);
	PlayerState->RestoreShipLockerSlots(SavedPlayer->ShipLockerSlots);
	PlayerState->RestoreDiscoveredStellarCoreIds(SavedPlayer->DiscoveredStellarCoreIds);
	PlayerState->RestoreStellarFirmwareUnits(SavedPlayer->StellarFirmwareUnits);
	PlayerState->GetStellarLoadout()->RestoreState(SavedPlayer->StellarLoadoutSlots, SavedPlayer->StellarEnergy);
	PlayerState->RestoreProgression(
		SavedPlayer->ProgressionLevel,
		SavedPlayer->ExperienceInCurrentLevel,
		SavedPlayer->UnspentAbilityPoints,
		SavedPlayer->InventorySlotAbilityRank,
		SavedPlayer->StackLimitAbilityRank,
		SavedPlayer->RunSpeedAbilityRank,
		SavedPlayer->StaminaAbilityRank,
		SavedPlayer->CriticalChanceAbilityRank,
		SavedPlayer->HealthAbilityRank,
		SavedPlayer->DefenseAbilityRank);
	Character->GetVitalsComponent()->RestoreVitals(SavedPlayer->Satiety, SavedPlayer->Hydration);
	Character->GetVitalsComponent()->SetNauseaSeverity(SavedPlayer->NauseaSeverity);
	if (UJTSHealthComponent* const Health = Character->GetHealthComponent())
	{
		Health->RestoreAuthoritativeHealth(SavedPlayer->Health);
	}
	if (UJTSInventoryComponent* const Inventory = Character->GetInventoryComponent(); IsValid(Inventory))
	{
		TArray<FJTSItemInstance> RestoredItems = SavedPlayer->ItemInventory;
		// v3 migration: former equipment is folded into the only inventory. Retired backpacks are
		// deliberately ignored by IsGameplayItemAvailable rather than creating expansion state.
		for (const FJTSItemInstance& LegacyWearable : SavedPlayer->Wearables)
		{
			if (!LegacyWearable.IsEmpty() && UJTSItemDefinitionLibrary::IsGameplayItemAvailable(LegacyWearable.ItemId))
			{
				RestoredItems.Add(LegacyWearable);
			}
		}
		if (!RestoredItems.IsEmpty())
		{
			Inventory->RestoreItems(RestoredItems, SavedPlayer->SelectedQuickbarSlot);
		}
		else
		{
			// v1/v2 migration: legacy resource snapshots become current one-unit item instances.
			TArray<EJTSResourceType> LegacyResources;
			for (const FJTSResourceAmount& Resource : SavedPlayer->Inventory)
			{
				for (int32 Index = 0; Index < FMath::Max(0, Resource.Amount); ++Index)
				{
					LegacyResources.Add(Resource.ResourceType);
				}
			}
			Inventory->RestoreLegacyResources(LegacyResources);
		}
	}
}

void UJTSExpeditionSubsystem::SetSpacecraftSnapshot(TSubclassOf<AJTSSpacecraftActor> SpacecraftClass, const TMap<EJTSResourceType, int32>& Storage)
{
	Snapshot.SpacecraftClass = SpacecraftClass;
	Snapshot.SpacecraftStorage = ToResourceArray(Storage);
}

void UJTSExpeditionSubsystem::CaptureSpacecraftState(const AJTSSpacecraftActor* Spacecraft)
{
	if (!Spacecraft) return;
	Snapshot.SpacecraftClass = Spacecraft->GetClass();
    if (const auto* H=Spacecraft->FindComponentByClass<UJTSSpacecraftDurabilityComponent>()) { Snapshot.bHasSpacecraftHull=true; Snapshot.SpacecraftHull=H->Hull; }
	Snapshot.SpacecraftStorage = Spacecraft->ExportStorageSnapshot();
	Snapshot.ScannerCargo = Spacecraft->Scanner->GetCargo();
	Snapshot.AnalysisSample = Spacecraft->Scanner->ExportPendingSample();
	Snapshot.bHasShipDockLoadout = true;
	Snapshot.InstalledShipDockIds = Spacecraft->GetDockComponent()->GetInstalledIds();
	Snapshot.StellarExchange = Spacecraft->GetStellarExchange()->CaptureSnapshot();
	Snapshot.SaveVersion = FMath::Max(9, Snapshot.SaveVersion);
	if (const UJTSMaterialProcessorComponent* Processor = Spacecraft->GetMaterialProcessor())
		Snapshot.MaterialProcessingGraph = Processor->GetSavedGraph();
}

void UJTSExpeditionSubsystem::SetCurrentMap(const FString& MapPackageName)
{
	Snapshot.CurrentMapPackage = UWorld::RemovePIEPrefix(MapPackageName);
}

void UJTSExpeditionSubsystem::SetCurrentPlanetId(const FString& PlanetId)
{
	Snapshot.CurrentPlanetId = PlanetId;
}

void UJTSExpeditionSubsystem::SetCurrentCheckpoint(const FString& Checkpoint)
{
	Snapshot.CurrentCheckpoint = Checkpoint;
}

bool UJTSExpeditionSubsystem::IsEntranceBlocked(FName EntranceId) const
{
	return !EntranceId.IsNone() && Snapshot.BlockedEntranceIds.Contains(EntranceId);
}
void UJTSExpeditionSubsystem::MarkEntranceBlocked(FName EntranceId)
{
	if (!GetWorld() || GetWorld()->GetNetMode() == NM_Client || EntranceId.IsNone()) return;
	if (Snapshot.BlockedEntranceIds.Contains(EntranceId)) return;
	Snapshot.BlockedEntranceIds.Add(EntranceId);
	SyncProgression();
	Snapshot.SaveVersion = FMath::Max(7, Snapshot.SaveVersion);
	if (HasActiveExpedition() && !SaveNow()) RequestSave();
}

bool UJTSExpeditionSubsystem::RecordImportantItem(FName ItemId)
{
	if (!GetWorld() || GetWorld()->GetNetMode() == NM_Client || ItemId.IsNone() || Snapshot.ImportantItemIds.Contains(ItemId)) return false;
	Snapshot.ImportantItemIds.Add(ItemId);
	NormalizeCoordinates();
	// Save the shared grant together with the original chip, before the immediate save.
	if (ItemId != FJTSMineProgress::LogisticsChip() || !SetFacilityFlag(FJTSMineProgress::AuthFlag(0)))
		SyncProgression();
	Snapshot.SaveVersion = FMath::Max(8, Snapshot.SaveVersion);
	if (HasActiveExpedition() && !SaveNow()) RequestSave();
	return true;
}

void UJTSExpeditionSubsystem::GrantProgression(const TArray<FName>& FacilityFlags, const TArray<FName>& ImportantItems)
{
	if (!GetWorld() || GetWorld()->GetNetMode() == NM_Client) return;
	const int32 PreviousFlags = Snapshot.FacilityFlagIds.Num();
	const int32 PreviousItems = Snapshot.ImportantItemIds.Num();
	for (FName Id : FacilityFlags) if (!Id.IsNone()) Snapshot.FacilityFlagIds.Add(Id);
	for (FName Id : ImportantItems) if (!Id.IsNone()) Snapshot.ImportantItemIds.Add(Id);
	if (PreviousFlags == Snapshot.FacilityFlagIds.Num() && PreviousItems == Snapshot.ImportantItemIds.Num()) return;

	NormalizeCoordinates();
	Snapshot.SaveVersion = FMath::Max(8, Snapshot.SaveVersion);
	SyncProgression();
	RequestSave();
}
void UJTSExpeditionSubsystem::MarkEncounterDefeated(FName EncounterId)
{
	if (!GetWorld() || GetWorld()->GetNetMode() == NM_Client || EncounterId.IsNone() || Snapshot.DefeatedEncounterIds.Contains(EncounterId)) return;
	Snapshot.DefeatedEncounterIds.Add(EncounterId);
	SyncProgression();
	Snapshot.SaveVersion = FMath::Max(8, Snapshot.SaveVersion);
	if (HasActiveExpedition() && !SaveNow()) RequestSave();
}
void UJTSExpeditionSubsystem::RequestSave()
{
	if (bSolarResultSaved && Snapshot.SolarHeat.IsTerminal()) return;
	UWorld* const World = GetWorld();
	if (World == nullptr || World->GetNetMode() == NM_Client)
	{
		return;
	}
	World->GetTimerManager().SetTimer(DeferredSaveTimer, this, &UJTSExpeditionSubsystem::FlushDeferredSave, 1.0f, false);
}

void UJTSExpeditionSubsystem::UpdatePlaytime()
{
	if (ActivePlaySegmentStartedUtc.GetTicks() <= 0)
	{
		ActivePlaySegmentStartedUtc = FDateTime::UtcNow();
		return;
	}

	const FDateTime Now = FDateTime::UtcNow();
	Snapshot.PlaytimeSeconds += FMath::Max(0.0, (Now - ActivePlaySegmentStartedUtc).GetTotalSeconds());
	ActivePlaySegmentStartedUtc = Now;
}

bool UJTSExpeditionSubsystem::SaveNow()
{
	if (bSolarResultSaved && Snapshot.SolarHeat.IsTerminal()) return true;
	UWorld* const World = GetWorld();
	if (World == nullptr || World->GetNetMode() == NM_Client || Snapshot.ExpeditionId.IsEmpty())
	{
		return false;
	}
	if (MarsBMClockWorld.Get() == World) AdvanceMarsBMBattery();

	if (ActiveSaveSlot < 1 || ActiveSaveSlot > MaximumSaveSlots)
	{
		ActiveSaveSlot = Snapshot.SaveSlot >= 1 && Snapshot.SaveSlot <= MaximumSaveSlots
			? Snapshot.SaveSlot
			: FindFirstAvailableSaveSlot();
	}
	if (const auto* State=World->GetGameState<AJTSGameState>(); State && !State->IsWaitingToStart())
		CaptureWorldState(State,State->GetActiveSpacecraft());
	NormalizeSnapshotMetadata(ActiveSaveSlot);
	UpdatePlaytime();
	Snapshot.SavedUtcTicks = FDateTime::UtcNow().GetTicks();
	Snapshot.LastPlayedUtcTicks = Snapshot.SavedUtcTicks;
#if WITH_EDITOR
	// Keep a PIE test loadout in its running expedition without replacing the original save.
	if (bEditorTestLoadoutActive) return true;
#endif

	UJTSExpeditionSaveGame* const SaveGame = Cast<UJTSExpeditionSaveGame>(UGameplayStatics::CreateSaveGameObject(UJTSExpeditionSaveGame::StaticClass()));
	if (SaveGame == nullptr)
	{
		return false;
	}
	SaveGame->Snapshot = Snapshot;
	const bool bSaved = UGameplayStatics::SaveGameToSlot(SaveGame, GetSaveGameSlotName(ActiveSaveSlot), 0);
	if (bSaved && Snapshot.SolarHeat.IsTerminal())
	{
		bSolarResultSaved = true;
		World->GetTimerManager().ClearTimer(DeferredSaveTimer);
	}
	return bSaved;
}

bool UJTSExpeditionSubsystem::LoadMostRecentSnapshot()
{
	int32 BestSlot = INDEX_NONE;
	int64 BestTicks = TNumericLimits<int64>::Lowest();
	for (int32 SlotIndex = 1; SlotIndex <= MaximumSaveSlots; ++SlotIndex)
	{
		FJTSExpeditionSnapshot Candidate;
		const UJTSExpeditionSaveGame* const SaveGame = Cast<UJTSExpeditionSaveGame>(UGameplayStatics::LoadGameFromSlot(GetSaveGameSlotName(SlotIndex), 0));
		if (SaveGame != nullptr)
		{
			Candidate = SaveGame->Snapshot;
		}
		else if (SlotIndex == 1)
		{
			if (const UJTSExpeditionSaveGame* const LegacySave = Cast<UJTSExpeditionSaveGame>(UGameplayStatics::LoadGameFromSlot(SaveSlotName, 0)))
			{
				Candidate = LegacySave->Snapshot;
			}
		}

		if (!Candidate.ExpeditionId.IsEmpty())
		{
			const int64 CandidateTicks = Candidate.LastPlayedUtcTicks > 0 ? Candidate.LastPlayedUtcTicks : Candidate.SavedUtcTicks;
			if (BestSlot == INDEX_NONE || CandidateTicks > BestTicks)
			{
				BestSlot = SlotIndex;
				BestTicks = CandidateTicks;
			}
		}
	}

	return BestSlot != INDEX_NONE && LoadExpeditionSlot(BestSlot);
}

void UJTSExpeditionSubsystem::MarkResumeRequested()
{
	bResumeRequested = HasActiveExpedition();
}

bool UJTSExpeditionSubsystem::ConsumeResumeRequest()
{
	const bool bWasRequested = bResumeRequested;
	bResumeRequested = false;
	return bWasRequested;
}

void UJTSExpeditionSubsystem::ResetClientTransientState()
{
	if (UWorld* const World = GetWorld(); World != nullptr && World->GetNetMode() == NM_Client)
	{
		Snapshot = FJTSExpeditionSnapshot();
		bSolarResultSaved = false;
		NormalizeCoordinates();
		JoinCode.Reset();
		JoinPasswordHash.Reset();
		ActiveSaveSlot = INDEX_NONE;
		ActivePlaySegmentStartedUtc = FDateTime();
		bResumeRequested = false;
	}
}

void UJTSExpeditionSubsystem::FlushDeferredSave()
{
	SaveNow();
}

TArray<FJTSResourceAmount> UJTSExpeditionSubsystem::ToResourceArray(const TMap<EJTSResourceType, int32>& Storage)
{
	TArray<FJTSResourceAmount> Result;
	for (const TPair<EJTSResourceType, int32>& Pair : Storage)
	{
		if (Pair.Value > 0)
		{
			FJTSResourceAmount& Entry = Result.AddDefaulted_GetRef();
			Entry.ResourceType = Pair.Key;
			Entry.Amount = Pair.Value;
		}
	}
	return Result;
}

TMap<EJTSResourceType, int32> UJTSExpeditionSubsystem::ToResourceMap(const TArray<FJTSResourceAmount>& Storage)
{
	TMap<EJTSResourceType, int32> Result;
	for (const FJTSResourceAmount& Entry : Storage)
	{
		if (Entry.Amount > 0)
		{
			Result.FindOrAdd(Entry.ResourceType) += Entry.Amount;
		}
	}
	return Result;
}

void UJTSExpeditionSubsystem::NormalizeCoordinates()
{
    const auto* Settings=GetDefault<UJTSCoordinateSettings>();
    for (FName Id:Settings->DefaultCoordinateIds) if (!Id.IsNone()) Snapshot.LoadedCoordinateIds.Add(Id);
    for (const auto& Pair:Settings->KeyCoordinateGrants)
        if (Snapshot.ImportantItemIds.Contains(Pair.Key))
            for (FName Id:Pair.Value.CoordinateIds) if (!Id.IsNone()) Snapshot.LoadedCoordinateIds.Add(Id);
}
void UJTSExpeditionSubsystem::SyncProgression()
{
    if (!GetWorld() || GetWorld()->GetNetMode()==NM_Client) return;
    Snapshot.RefreshMineAuthority();
    Snapshot.Mine.Skills.MergeBattery(Snapshot.MarsBMBattery, false);
    if (auto* S=GetWorld()->GetGameState<AJTSGameState>())
    {
        S->LoadedCoordinateIds=Snapshot.LoadedCoordinateIds.Array();
        const bool bPickupChange = S->Noctis.PickedMask != Snapshot.Noctis.PickedMask;
        S->Noctis = Snapshot.Noctis;
        S->FacilityFlagIds=Snapshot.FacilityFlagIds.Array();
        S->BlockedEntranceIds=Snapshot.BlockedEntranceIds.Array();
        S->DefeatedEncounterIds=Snapshot.DefeatedEncounterIds.Array();
        S->PublishMarsBMBattery(Snapshot.MarsBMBattery);
        S->SetImportantItems(Snapshot.ImportantItemIds.Array());
        if (bPickupChange) S->OnRep_Noctis();
        S->ForceNetUpdate();
    }
}
bool UJTSExpeditionSubsystem::LoadCoordinate(FName Id)
{
    if (!GetWorld() || GetWorld()->GetNetMode()==NM_Client || Id.IsNone() || Snapshot.LoadedCoordinateIds.Contains(Id)) return false;
    Snapshot.LoadedCoordinateIds.Add(Id); SyncProgression(); RequestSave(); return true;
}
bool UJTSExpeditionSubsystem::SetFacilityFlag(FName Id)
{
    if (!GetWorld() || GetWorld()->GetNetMode()==NM_Client || Id.IsNone() || Snapshot.FacilityFlagIds.Contains(Id)) return false;
    Snapshot.FacilityFlagIds.Add(Id); SyncProgression(); RequestSave(); return true;
}
bool UJTSExpeditionSubsystem::ClearFacilityFlag(FName Id)
{
    if (!GetWorld() || GetWorld()->GetNetMode()==NM_Client || !Snapshot.FacilityFlagIds.Remove(Id)) return false;
    for (int32 I=1; I<=3; ++I)
        if (Id==FJTSMineProgress::AuthFlag(I)) Snapshot.FacilityFlagIds.Remove(FJTSMineProgress::ZoneTag(I));
    SyncProgression();
    RequestSave();
    return true;
}
