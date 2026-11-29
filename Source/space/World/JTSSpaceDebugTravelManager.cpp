#include "JTSSpaceDebugTravelManager.h"
#include "EngineUtils.h"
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

bool FJTSDebugStageShortcut::IsActive(const AJTSGameState& State) const
{
	if (!ActiveFlag.IsNone()) return State.FacilityFlagIds.Contains(ActiveFlag);
	if (!ImportantItems.IsEmpty())
		return Algo::AllOf(ImportantItems, [&State](FName Item) { return State.HasImportantItem(Item); });
	return !FacilityFlags.IsEmpty() && Algo::AllOf(FacilityFlags, [&State](FName Flag) { return State.FacilityFlagIds.Contains(Flag); });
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

void AJTSSpaceDebugTravelManager::ProgramDeviceCredential(EJTSItemId DeviceItemId, FName CredentialId) const
{
	if (DeviceItemId == EJTSItemId::None || CredentialId.IsNone()) return;
	for (TActorIterator<AJTSCharacter> It(GetWorld()); It; ++It)
		if (auto* Inventory = It->GetInventoryComponent()) Inventory->RecordItemCredential(DeviceItemId, CredentialId);
	for (TActorIterator<AJTSWorldPickupActor> It(GetWorld()); It; ++It) It->RecordItemCredential(DeviceItemId, CredentialId);
	for (TActorIterator<AJTSPlayerState> It(GetWorld()); It; ++It) It->RecordLockerItemCredential(DeviceItemId, CredentialId);
	for (TActorIterator<AJTSControlTerminal> It(GetWorld()); It; ++It) It->RecordDockedItemCredential(DeviceItemId, CredentialId);
	for (TActorIterator<AJTSPortableCredentialDock> It(GetWorld()); It; ++It) It->RecordDockedItemCredential(DeviceItemId, CredentialId);
}

void AJTSSpaceDebugTravelManager::ApplyStageShortcut(AJTSPlayerController* Controller, FName ShortcutId)
{
	if (!HasAuthority() || !CanUse(Controller) || ShortcutId.IsNone()) return;
	const auto* Entry = StageShortcuts.FindByPredicate([ShortcutId](const auto& Shortcut) { return Shortcut.Id == ShortcutId; });
	auto* Expedition = GetGameInstance() ? GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>() : nullptr;
	if (!Entry || !Expedition) return;

	for (FName ItemId : Entry->ImportantItems) ProgramDeviceCredential(Entry->DeviceItemId, ItemId);
	Expedition->GrantProgression(Entry->FacilityFlags, Entry->ImportantItems);
	if (!Entry->FacilityFlags.IsEmpty())
	{
		for (TActorIterator<AJTSFacilityController> It(GetWorld()); It; ++It)
			if (Entry->FacilityFlags.Contains(It->CompletedFlag)) It->ApplyGrantedCompletion();
		for (TActorIterator<AJTSControlTerminal> It(GetWorld()); It; ++It)
			if (Entry->FacilityFlags.Contains(It->RestartedFlag)) It->ApplyGrantedCompletion();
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
	DOREPLIFETIME(AJTSSpaceDebugTravelManager, Status);
}
