#include "JTSSpaceDebugTravelManager.h"
#include "EngineUtils.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "space/World/Facility/JTSInteriorZone.h"
#include "space/Planets/Mars/JTSMarsB4Devices.h"
#include "space/Planets/Mars/JTSBreachSwarmDirector.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/Items/JTSItemDefinitionLibrary.h"
#include "space/Systems/JTSWorldPickupRegistrySubsystem.h"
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
	if (Id == JTSReclaimDebug::Stage)
        return State.DefeatedEncounterIds.Contains(EncounterId) && State.FacilityFlagIds.Contains(AJTSMineSettlement::PatrolClearFlag)
            && State.GetMarsBMBattery().Owns(9);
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
    AJTSSoilBed* DebugField(UWorld* World)
    {
        for (TActorIterator<AJTSSoilBed> It(World); It; ++It)
            if (It->bReclaim) return *It;
        return nullptr;
    }

    void FieldItems(AJTSSoilBed& Field, TArray<AJTSWorldPickupActor*>& Items)
    {
        Field.GetWorld()->GetSubsystem<UJTSWorldPickupRegistrySubsystem>()->GetRegisteredPickups(Items);
        const auto Frame = Field.Bounds->GetComponentTransform();
        const FVector Extent = Field.Bounds->GetUnscaledBoxExtent();
        Items.RemoveAll([&](AJTSWorldPickupActor* Item)
        {
            return !IsValid(Item) || !Item->IsGroundFeedstock() ||
                !FBox(-Extent, Extent).IsInside(Frame.InverseTransformPosition(Item->GetActorLocation()));
        });
    }

    void AdjustField(AActor& Source, AJTSSoilBed& Field, const FJTSBMBatteryState& Battery, int32 Delta)
    {
        if (Delta < 0)
        {
            TArray<AJTSWorldPickupActor*> Items;
            FieldItems(Field, Items);
            for (auto* Item : Items)
            {
                auto Payload = Item->GetItemInstance();
                if (Payload.StackCount > -Delta)
                {
                    Payload.StackCount += Delta;
                    Payload.RetainBlocks(0, Payload.StackCount);
                    Item->InitializeItemInstance(Payload);
                    break;
                }
                if (Item->Destroy()) Delta += Payload.StackCount;
                if (!Delta) break;
            }
            return;
        }
        const auto Frame = Field.Bounds->GetComponentTransform();
        const FVector Extent = Field.Bounds->GetUnscaledBoxExtent();
        FRandomStream Roll(FMath::Rand());
        for (int32 I = 0; I < Delta; ++I)
        {
            auto Item = UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::Vermicake);
            Item.BlockGrams.Add(Battery.RollGrams(Roll, Item.bAmberBlock));
            const FVector Local((I%5-2)*Extent.X*.35, (I/5-.5)*Extent.Y + Roll.FRandRange(-90,90), 95);
            AJTSWorldPickupActor::SpawnDispensedPickup(Source, Item,
                FTransform(Frame.GetRotation(), Frame.TransformPosition(Local)), -Frame.GetUnitAxis(EAxis::Z)*980);
        }
    }

    bool JumpToZone(AJTSCharacter* Player, AJTSPlanetAnchor* Planet, FName Zone)
    {
        if (!IsValid(Player) || !Planet || Player->IsBoarded() || Player->GetGameplayPlanet()!=Planet) return false;
        for (TActorIterator<AJTSInteriorZone> It(Player->GetWorld()); It; ++It)
        {
            if (It->Planet!=Planet || It->ZoneId!=Zone) continue;
            const auto Frame = It->Bounds->GetComponentTransform();
            const FVector E = It->Bounds->GetUnscaledBoxExtent();
            for (double Radius : {.55, .75, .35})
                for (int32 I=0; I<8; ++I)
                {
                    const double Angle = I*PI/4;
                    const FVector Probe = Frame.TransformPosition(FVector(E.X*Radius*FMath::Cos(Angle), E.Y*Radius*FMath::Sin(Angle), 0));
                    FJTSPlanetSurfaceHit Floor;
                    if (!AJTSInteriorZone::ProjectFloor(Planet, Probe, Floor) || !It->Contains(Floor.ImpactPoint+It->GetActorUpVector()*10)) continue;
                    const FVector Up = AJTSInteriorZone::GetGameplayUp(*Planet, Probe);
                    const FVector Target = Floor.ImpactPoint+Up*(Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()+4);
                    const auto Rotation = FRotationMatrix::MakeFromZX(Up, It->GetActorLocation()-Probe).Rotator();
                    if (!Player->TeleportTo(Target, Rotation)) continue;
                    Player->GetCharacterMovement()->StopMovementImmediately();
                    Player->InitializePlanetFrame();
                    Player->ForceNetUpdate();
                    return true;
                }
        }
        return false;
    }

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
        if (auto* Field=DebugField(GetWorld()))
        {
            Result.bField=true;
            TArray<AJTSWorldPickupActor*> Items;
            FieldItems(*Field, Items);
            for (auto* Item : Items) Result.Cakes+=Item->GetItemInstance().StackCount;
        }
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
    if (Id==HubJump || Id==BedJump)
    {
        auto* Mine=DebugMine(GetWorld());
        const bool Jumped=Mine && JumpToZone(Controller->ResolveExpeditionCharacter(), Mine->Planet,
            Id==HubJump ? FName("Hub") : FName("Mars_Mine_Cultivation"));
        Status=FText::FromString(Jumped ? TEXT("已传送") : TEXT("请先在火星下船，确认目标区域已加载"));
        ForceNetUpdate();
        return true;
    }
    if (Id==CakeUp || Id==CakeDown || Id==CakeTen || Id==CakeMinusTen)
    {
        if (auto* Field=DebugField(GetWorld()))
            AdjustField(*this, *Field, Snapshot.MarsBMBattery, Id==CakeUp ? 1 : Id==CakeDown ? -1 : Id==CakeTen ? 10 : -10);
        NextReclaimUpdate=0;
        ForceNetUpdate();
        return true;
    }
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
    else if (Id==Less || Id==MinusFive || Id==More || Id==Five)
    {
        const int32 Delta=Id==Less ? -1 : Id==MinusFive ? -5 : Id==More ? 1 : 5;
        Bed.Worms=int32(FMath::Clamp<int64>(int64(Bed.Worms)+Delta,0,MAX_int32));
    }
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
    const bool ReclaimStage = ShortcutId == JTSReclaimDebug::Stage;
    auto* Mine = ReclaimStage ? DebugMine(GetWorld()) : nullptr;
    if (ReclaimStage && (!Mine || Mine->King.IsNone())) return;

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
    if (Mine)
    {
        auto& Save = Expedition->GetMutableSnapshot();
        for (TActorIterator<AJTSBreachSwarmDirector> It(GetWorld()); It; ++It)
        {
            if (!It->BreachWall || It->BreachWall->CompletedFlag!=Mine->Breach || It->Routes.Num()>31) continue;
            Save.BreachSwarmDefeatedSlots.Add(It->WaveId, int32((1u<<It->Routes.Num())-1));
            for (auto* Drone : It->GetWaveDrones()) Drone->Destroy();
        }
        Save.FacilityFlagIds.Add(AJTSMineSettlement::PatrolClearFlag);
        Mine->BindTunnelPatrols();
        for (TActorIterator<AJTSNestBossEncounter> It(GetWorld()); It; ++It)
            if (It->EncounterId==Mine->King) It->GrantDebugDefeat();
        Expedition->MarkEncounterDefeated(Mine->King);
        auto& Battery=Save.MarsBMBattery;
        Battery.bWormKingDefeated=true;
        // Grant the shared exchange result without spending an existing player's supplies.
        Battery.PurchasedShopFlags |= 1<<9;
        Save.FacilityFlagIds.Add(Battery.ModuleFlag(9));
        Expedition->SyncProgression();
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
        const int32 BR = StageShortcuts.IndexOfByPredicate([](const auto& S){return S.Id==TEXT("MarsClearBR");});
        if (BR!=INDEX_NONE && !StageShortcuts.ContainsByPredicate([](const auto& S){return S.Id==JTSReclaimDebug::Stage;}))
        {
            auto Shortcut=StageShortcuts[BR];
            Shortcut.Id=JTSReclaimDebug::Stage;
            Shortcut.DisplayName=FText::FromString(TEXT("开启复垦区"));
            StageShortcuts.Insert(Shortcut, BR+1);
        }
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
