#include "JTSSpaceDebugTravelManager.h"
#include "EngineUtils.h"
#include "space/Planets/Mars/JTSMineSettlement.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"
#include "Algo/AllOf.h"
#include "space/Core/JTSGameState.h"
#include "space/Modes/JTSSpaceWorldGameMode.h"
#include "space/Player/JTSPlayerController.h"
#include "space/Player/JTSPlayerState.h"
#include "space/Systems/JTSExpeditionSubsystem.h"
#include "space/World/JTSSpaceWorldManager.h"
#include "space/World/JTSPlanetAnchor.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Items/JTSWorldPickupActor.h"
#include "space/Items/JTSPortableCredentialDock.h"
#include "space/Player/JTSCharacter.h"
#include "space/World/Facility/JTSControlTerminal.h"
#include "space/World/Facility/JTSFacilityController.h"

#include "space/World/JTSNestBossEncounter.h"
#include "space/Systems/JTSMarsPerceptionSubsystem.h"
#include "space/Planets/Mars/JTSMarsB3Devices.h"
#include "space/Planets/Mars/JTSB3Heating.h"

bool FJTSDebugStageShortcut::IsActive(const AJTSGameState& State) const
{
	if (!EncounterId.IsNone()) return State.DefeatedEncounterIds.Contains(EncounterId);
	if (!ToggleCredential.IsNone()) return State.HasImportantItem(ToggleCredential) && State.FacilityFlagIds.Contains(ActiveFlag);
	if (!ActiveFlag.IsNone() && !State.FacilityFlagIds.Contains(ActiveFlag)) return false;
	return (!FacilityFlags.IsEmpty() || !ImportantItems.IsEmpty() || !ActiveFlag.IsNone())
		&& Algo::AllOf(ImportantItems, [&State](FName Item) { return State.HasImportantItem(Item); })
		&& Algo::AllOf(FacilityFlags, [&State](FName Flag) { return State.FacilityFlagIds.Contains(Flag); });
}

bool FJTSDebugStageShortcut::IsLocked(const AJTSGameState& State) const
{
	if (!ToggleCredential.IsNone()) return !LockFlag.IsNone() && State.FacilityFlagIds.Contains(LockFlag);
	return !EncounterId.IsNone() && IsActive(State);
}

AJTSSpaceDebugTravelManager::AJTSSpaceDebugTravelManager()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	bAlwaysRelevant = true;
}

AJTSSpaceDebugTravelManager* AJTSSpaceDebugTravelManager::Find(const UObject* Context)
{
	if (const UWorld* World = Context ? Context->GetWorld() : nullptr)
		for (TActorIterator<AJTSSpaceDebugTravelManager> It(World); It; ++It) return *It;
	return nullptr;
}

bool AJTSSpaceDebugTravelManager::IsAvailable() const
{
#if UE_BUILD_SHIPPING
	return false;
#else
	return bEnabled;
#endif
}

bool AJTSSpaceDebugTravelManager::ContainsDestination(FName PlanetId) const
{
	return !PlanetId.IsNone() && Destinations.ContainsByPredicate([PlanetId](const auto& Entry) { return Entry.PlanetId == PlanetId; });
}

bool AJTSSpaceDebugTravelManager::CanUse(const AJTSPlayerController* Controller) const
{
	const auto* State = Controller ? Controller->GetPlayerState<AJTSPlayerState>() : nullptr;
	return IsAvailable() && State && State->IsExpeditionHost();
}

const FJTSDebugAccessPermit* AJTSSpaceDebugTravelManager::FindAccessPermit(FName ItemId) const
{
	return ItemId.IsNone()?nullptr:AccessPermits.FindByPredicate([ItemId](const auto& Entry){return Entry.ItemId==ItemId;});
}

void AJTSSpaceDebugTravelManager::GrantAccessPermit(AJTSPlayerController* Controller, FName ItemId)
{
	const auto* Entry=FindAccessPermit(ItemId);
	if (!HasAuthority() || !CanUse(Controller) || !Entry) return;
	auto* Expedition=GetGameInstance()?GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>():nullptr;
	if (!Expedition) return;
	Expedition->RecordImportantItem(ItemId);
	ProgramDeviceCredential(Entry->DeviceItemId, ItemId);
	Expedition->RequestSave();
}

void AJTSSpaceDebugTravelManager::ProgramDeviceCredential(EJTSItemId DeviceItemId, FName CredentialId, bool bGrant) const
{
	if (DeviceItemId == EJTSItemId::None || CredentialId.IsNone()) return;
	for (TActorIterator<AJTSCharacter> It(GetWorld()); It; ++It)
		if (auto* Inventory = It->GetInventoryComponent()) Inventory->RecordItemCredential(DeviceItemId, CredentialId, bGrant);
	for (TActorIterator<AJTSWorldPickupActor> It(GetWorld()); It; ++It) It->RecordItemCredential(DeviceItemId, CredentialId, bGrant);
	for (TActorIterator<AJTSPlayerState> It(GetWorld()); It; ++It) It->RecordLockerItemCredential(DeviceItemId, CredentialId, bGrant);
	for (TActorIterator<AJTSControlTerminal> It(GetWorld()); It; ++It) It->RecordDockedItemCredential(DeviceItemId, CredentialId, bGrant);
	for (TActorIterator<AJTSPortableCredentialDock> It(GetWorld()); It; ++It) It->RecordDockedItemCredential(DeviceItemId, CredentialId, bGrant);
}

namespace
{
    AJTSMineSettlement* DebugMine(UWorld* World)
    {
        for (TActorIterator<AJTSMineSettlement> It(World); It; ++It)
            if (!It->RailFlag.IsNone() && !It->LeverFlag.IsNone()) return *It;
        return nullptr;
    }
}

FJTSReclaimDebugState AJTSSpaceDebugTravelManager::GetReclaimState() const
{
    if (!HasAuthority()) return Reclaim;
    FJTSReclaimDebugState Result;
    if (const auto* E=GetGameInstance() ? GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>() : nullptr)
    {
        const auto& Snapshot=E->GetSnapshot();
        Result.Worms=Snapshot.Mine.Worms;
        Result.Plow=Snapshot.Mine.Plow;
        if (const auto* Mine=DebugMine(GetWorld()))
        {
            Result.bRailAvailable=true;
            Result.bRail=Snapshot.FacilityFlagIds.Contains(Mine->RailFlag);
            Result.bBreach=Snapshot.FacilityFlagIds.Contains(Mine->Breach);
        }
    }
    return Result;
}

void AJTSSpaceDebugTravelManager::PreReplication(IRepChangedPropertyTracker& Tracker)
{
    Super::PreReplication(Tracker);
    if (IsAvailable() && GetWorld()->GetTimeSeconds()>=NextReclaimUpdate)
    {
        Reclaim=GetReclaimState();
        NextReclaimUpdate=GetWorld()->GetTimeSeconds()+.2;
    }
}

bool AJTSSpaceDebugTravelManager::ApplyReclaim(AJTSPlayerController* Controller,FName Id,UJTSExpeditionSubsystem& E)
{
    using namespace JTSReclaimDebug;
    auto& Snapshot=E.GetMutableSnapshot();
    auto& Bed=Snapshot.Mine;
    if (Id==Scent)
    {
        auto* Character=Controller->ResolveExpeditionCharacter();
        auto* Bag=IsValid(Character) ? Character->GetInventoryComponent() : nullptr;
        if (!Bag) return true;
        constexpr auto Item=EJTSItemId::WormKingPheromone;
        const int32 Count=Bag->GetItemCount(Item);
        if (Count>0) Bag->TryRemoveItem(Item,Count);
        else if (!Bag->TryAddItemById(Item,1)) return true;
    }
    else if (Id==Rail)
    {
        if (auto* Mine=DebugMine(GetWorld())) Mine->ToggleDebugRail();
        NextReclaimUpdate=0;
        ForceNetUpdate();
        return true;
    }
    else if (Id==Clear) Bed.Worms=0;
    else if (Id==Less) Bed.Worms=FMath::Max(0,Bed.Worms-1);
    else if (Id==More || Id==Ten)
        Bed.Worms=int32(FMath::Min<int64>(MAX_int32,int64(Bed.Worms)+(Id==More ? 1 : 10)));
    else if (Id==PlowDown || Id==PlowUp)
        Bed.Plow=FMath::Clamp(Bed.Plow+(Id==PlowUp ? 1 : -1),1,4);
    else if (Id==ChainDown || Id==ChainUp)
    {
        auto& Battery=Snapshot.MarsBMBattery;
        const int32 Tier=FMath::Clamp(Battery.ChainTier()+(Id==ChainUp ? 1 : -1),0,5);
        if (Tier==Battery.ChainTier()) return true;
        Battery.UpgradeStacks.SetNumZeroed(int32(EJTSBMUpgrade::Count));
        Battery.UpgradeStacks[int32(EJTSBMUpgrade::BlowerChain)]=Tier;
        // GetOfferedUpgrade already substitutes cards invalidated by changed stacks.
        E.SyncProgression();
    }
    else return false;
    E.RequestSave();
    NextReclaimUpdate=0;
    ForceNetUpdate();
    return true;
}

void AJTSSpaceDebugTravelManager::ApplyStageShortcut(AJTSPlayerController* Controller, FName ShortcutId)
{
	if (!HasAuthority() || !CanUse(Controller) || ShortcutId.IsNone()) return;
	const auto* Entry = StageShortcuts.FindByPredicate([ShortcutId](const auto& Shortcut) { return Shortcut.Id == ShortcutId; });
	auto* Expedition = GetGameInstance() ? GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>() : nullptr;
	const auto* State = GetWorld()->GetGameState<AJTSGameState>();
	if (!Expedition || !State) return;
    if (ApplyReclaim(Controller, ShortcutId, *Expedition)) return;
    if (!Entry || Entry->IsLocked(*State)) return;

	if (!Entry->ToggleCredential.IsNone() && Entry->IsActive(*State))
	{
		auto& Snapshot = Expedition->GetMutableSnapshot();
		Snapshot.ImportantItemIds.Remove(Entry->ToggleCredential);
		Snapshot.FacilityFlagIds.Remove(Entry->ActiveFlag);
		ProgramDeviceCredential(Entry->DeviceItemId, Entry->ToggleCredential, false);
		Expedition->SyncProgression();
		for (TActorIterator<AJTSControlTerminal> It(GetWorld()); It; ++It)
			if (It->RestartedFlag == Entry->ActiveFlag) It->ApplyGrantedCompletion();
		Expedition->RequestSave();
		return;
	}

	if (Entry->FacilityFlags.Contains(UJTSMarsPerceptionSubsystem::UndergroundPowerFlag))
		Expedition->EnsureDebugMarsBMPower();

	for (FName ItemId : Entry->ImportantItems) ProgramDeviceCredential(Entry->DeviceItemId, ItemId);
	Expedition->GrantProgression(Entry->FacilityFlags, Entry->ImportantItems);
	if (!Entry->FacilityFlags.IsEmpty())
	{
		for (TActorIterator<AJTSFacilityController> It(GetWorld()); It; ++It)
			if (Entry->FacilityFlags.Contains(It->CompletedFlag)) It->ApplyGrantedCompletion();
		for (TActorIterator<AJTSControlTerminal> It(GetWorld()); It; ++It)
			if (Entry->FacilityFlags.Contains(It->RestartedFlag)) It->ApplyGrantedCompletion();
		if (Entry->FacilityFlags.Contains(AJTSB3Bridge::HeatingCompleteFlag))
			for (TActorIterator<AJTSB3HeatingValve> It(GetWorld()); It; ++It) It->ApplyGrantedHeating();
	}
	if (!Entry->EncounterId.IsNone())
	{
		for (TActorIterator<AJTSNestBossEncounter> It(GetWorld()); It; ++It)
			if (It->EncounterId == Entry->EncounterId) It->GrantDebugDefeat();
		// A streamed-out encounter restores its door and reward from the snapshot on BeginPlay.
		Expedition->MarkEncounterDefeated(Entry->EncounterId);
	}
	Expedition->RequestSave();
}

FName AJTSSpaceDebugTravelManager::GetPreferredPlanetId() const
{
	const auto* Expedition = GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>();
	const FName Preferred = Expedition->GetDebugDefaultPlanetId();
	return IsAvailable() && ContainsDestination(Preferred) ? Preferred : NAME_None;
}

void AJTSSpaceDebugTravelManager::BeginPlay()
{
	Super::BeginPlay();
	if (HasAuthority())
	{
		DefaultPlanetId = GetPreferredPlanetId();
		if (DefaultPlanetId.IsNone())
			if (const auto* Manager = AJTSSpaceWorldManager::FindSpaceWorldManager(this))
				if (const auto* Planet = Manager->GetCurrentPlanet()) DefaultPlanetId = Planet->GetPlanetId();
	}
}

void AJTSSpaceDebugTravelManager::Request(AJTSPlayerController* Controller, FName PlanetId, bool bSetDefault)
{
	if (!HasAuthority() || !CanUse(Controller) || !ContainsDestination(PlanetId)) return;
	auto* Manager = AJTSSpaceWorldManager::FindSpaceWorldManager(this);
	auto* GameMode = GetWorld()->GetAuthGameMode<AJTSSpaceWorldGameMode>();
	AJTSPlanetAnchor* Planet = Manager ? Manager->FindPlanetById(PlanetId) : nullptr;
	// Distant planets temporarily disable terrain collision for presentation. The landing
	// manager restores it before validating arrival; destination eligibility is configuration.
	if (!GameMode || !Planet || !IsValid(Planet->GetGameplaySurfaceActor())) return;
	if (bSetDefault)
	{
		if (GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>()->SetDebugDefaultPlanetId(PlanetId))
		{
			DefaultPlanetId = PlanetId;
			Status = NSLOCTEXT("SpaceDebug", "DefaultSaved", "Default saved for next play.");
		}
		else Status = NSLOCTEXT("SpaceDebug", "SaveFailed", "Default could not be saved.");
		ForceNetUpdate();
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now - LastTravelTime < 1.0) return;
	LastTravelTime = Now;
	const bool bSuccess = GameMode->DebugTravelExpedition(Controller, Planet);
	Status = bSuccess ? NSLOCTEXT("SpaceDebug", "Arrived", "Crew and ship arrived.")
		: NSLOCTEXT("SpaceDebug", "Failed", "No safe arrival. Travel cancelled.");
	ForceNetUpdate();
}

void AJTSSpaceDebugTravelManager::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AJTSSpaceDebugTravelManager, bEnabled);
	DOREPLIFETIME(AJTSSpaceDebugTravelManager, Destinations);
	DOREPLIFETIME(AJTSSpaceDebugTravelManager, AccessPermits);
	DOREPLIFETIME(AJTSSpaceDebugTravelManager, StageShortcuts);
	DOREPLIFETIME(AJTSSpaceDebugTravelManager, DefaultPlanetId);
    DOREPLIFETIME(AJTSSpaceDebugTravelManager, Reclaim);
	DOREPLIFETIME(AJTSSpaceDebugTravelManager, Status);
}
