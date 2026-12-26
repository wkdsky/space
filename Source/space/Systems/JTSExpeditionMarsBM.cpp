#include "space/Systems/JTSExpeditionSubsystem.h"
#include "space/Player/JTSPlayerController.h"

#include "GameFramework/GameModeBase.h"
#include "space/Components/JTSDiscoveryComponent.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Core/JTSGameState.h"
#include "space/Player/JTSCharacter.h"
#include "space/Systems/JTSMarsPerceptionSubsystem.h"

namespace
{
const FName SolarPower(TEXT("Mars_Power"));
}

void UJTSExpeditionSubsystem::AdvanceMarsBMBattery()
{
    UWorld* World = GetWorld();
    if (!World || World->GetNetMode() == NM_Client) return;
    const double Now = World->GetTimeSeconds();
    if (MarsBMClockWorld.Get() != World)
    {
        MarsBMClockWorld = World;
        SettleAt = Now + 1.5;
        MarsBMLastUpdate = Now;
        MarsBMRandom.GenerateNewSeed();
        auto& Saved = Snapshot.MarsBMBattery;
        for (int32 I = 0; I < Saved.ProductCount; ++I)
            if (Snapshot.FacilityFlagIds.Contains(Saved.ModuleFlag(I))) Saved.PurchasedShopFlags |= 1 << I;
        Saved.bWormKingDefeated |= Saved.Owns(9);
        if (!Saved.IsListed(Saved.ShopCursorIndex, Snapshot.FacilityFlagIds.Contains(Saved.BasePlanFlag())))
            Saved.ShopCursorIndex = 0;
    }
    const float Elapsed = float(FMath::Max(0., Now - MarsBMLastUpdate));
    auto& Battery = Snapshot.MarsBMBattery;
    auto* State = World->GetGameState<AJTSGameState>();
    auto* Mode = World->GetAuthGameMode();
    const int32 CrewSize = Mode ? Mode->GetNumPlayers() : 0;
    const auto PreviousCapacity = Battery.CapacityStage;
    const bool bCrewChanged = State && !State->IsWaitingToStart() && CrewSize > 0 && Battery.UpdateCrewSize(CrewSize);
    if (bCrewChanged || Battery.CapacityStage != PreviousCapacity)
    {
        Snapshot.Mine.Skills.MergeBattery(Battery);
        RequestSave();
    }
    if (!Battery.bPowered)
    {
        MarsBMLastUpdate = Now;
        if (bCrewChanged) State->PublishMarsBMBattery(Battery);
        return;
    }

    const FName Flag = UJTSMarsPerceptionSubsystem::UndergroundPowerFlag;
    const bool bHasPowerFlag = Snapshot.FacilityFlagIds.Contains(Flag);
    const auto PreviousTier = Battery.LightingTier();
    if (bHasPowerFlag)
    {
        // Carry rounding forward when a single 50 ms debit is smaller than a large reserve's precision.
        const float Before = Battery.ReserveSeconds;
        Battery.ConsumeFuel(Elapsed);
        MarsBMLastUpdate += double(Before - Battery.ReserveSeconds) / Battery.DrainPerSecond();
    }
    if (bHasPowerFlag && Battery.HasFuel())
    {
        if (State && (bCrewChanged || Battery.LightingTier() != PreviousTier)) State->PublishMarsBMBattery(Battery);
        return;
    }
    Battery.bPowered = false;
    if (!ClearFacilityFlag(Flag)) SyncProgression();
}

bool UJTSExpeditionSubsystem::TryIgniteMarsBMBattery()
{
    if (!GetWorld() || GetWorld()->GetNetMode() == NM_Client || !Snapshot.FacilityFlagIds.Contains(SolarPower)) return false;
    AdvanceMarsBMBattery();
    auto& Battery = Snapshot.MarsBMBattery;
    if (!Battery.CanIgnite()) return false;
    Battery.bPowered = true;
    if (!SetFacilityFlag(UJTSMarsPerceptionSubsystem::UndergroundPowerFlag))
    {
        SyncProgression();
        RequestSave();
    }
    return true;
}

void UJTSExpeditionSubsystem::EnsureDebugMarsBMPower()
{
    if (!GetWorld() || GetWorld()->GetNetMode() == NM_Client) return;
    AdvanceMarsBMBattery();
    auto& Battery = Snapshot.MarsBMBattery;
    // A shortcut must not spend the crew's upgrade choices or downgrade a stronger battery.
    if (Battery.CapacityStage == EJTSBMCapacityStage::Starting)
    {
        while (Battery.Level < Battery.MediumCapacityLevel()) Battery.GrantUpgradePoint(MarsBMRandom);
        Battery.CapacityStage = EJTSBMCapacityStage::Medium;
    }
    if (Battery.LightingTier() < EJTSBMLightingTier::Medium)
        Battery.ReserveSeconds = FMath::Max(Battery.ReserveSeconds, Battery.UnlockedCapacitySeconds());
    Battery.bPowered = true;
    Snapshot.Mine.Skills.MergeBattery(Battery);
    if (auto* State = GetWorld()->GetGameState<AJTSGameState>()) State->PublishMarsBMBattery(Battery);
}

void UJTSExpeditionSubsystem::GrantDebugMarsBMUpgradePoint()
{
    if (!GetWorld() || GetWorld()->GetNetMode() == NM_Client) return;
    AdvanceMarsBMBattery();
    Snapshot.MarsBMBattery.GrantUpgradePoint(MarsBMRandom);
    Snapshot.Mine.Skills.MergeBattery(Snapshot.MarsBMBattery);
    if (auto* State = GetWorld()->GetGameState<AJTSGameState>()) State->PublishMarsBMBattery(Snapshot.MarsBMBattery);
    RequestSave();
}

bool UJTSExpeditionSubsystem::TrySelectMarsBMUpgrade(int32 OfferLevel, int32 ChoiceIndex)
{
    if (!GetWorld() || GetWorld()->GetNetMode() == NM_Client || !Snapshot.FacilityFlagIds.Contains(SolarPower)) return false;
    AdvanceMarsBMBattery();
    if (!Snapshot.MarsBMBattery.SelectUpgrade(OfferLevel, ChoiceIndex)) return false;
    Snapshot.Mine.Skills.MergeBattery(Snapshot.MarsBMBattery);
    if (auto* State = GetWorld()->GetGameState<AJTSGameState>()) State->PublishMarsBMBattery(Snapshot.MarsBMBattery);
    RequestSave();
    return true;
}

FJTSBMIntakeCue UJTSExpeditionSubsystem::ConsumeMarsBMFeedstock(AJTSCharacter* Character)
{
    if (!GetWorld() || GetWorld()->GetNetMode() == NM_Client || !Snapshot.FacilityFlagIds.Contains(SolarPower)
        || !UJTSMarsPerceptionSubsystem::IsActivePlayer(Character) || Character->GetWorld() != GetWorld()) return {};
    auto* Inventory = Character->GetInventoryComponent();
    const int32 Count = Inventory->GetItemCount(EJTSItemId::Vermicake);
    int32 Grams = 0;
    for (const auto& Item : Inventory->GetItemSlots())
        if (Item.ItemId == EJTSItemId::Vermicake) Grams += Item.FeedstockGrams();
    if (Count == 0 || !Inventory->TryRemoveItem(EJTSItemId::Vermicake, Count)) return {};
    return DepositBM(Count, Grams);
}

void UJTSExpeditionSubsystem::QueueBM(int32 Count, int32 Grams)
{
    if (!GetWorld() || GetWorld()->GetNetMode() == NM_Client || Count <= 0 || Grams <= 0) return;
    auto& B = Snapshot.MarsBMBattery;
    // Slide for consecutive arrivals until the batch qualifies. Continuous output must still pay out.
    if (B.PendingBlocks < 3) SettleAt = GetWorld()->GetTimeSeconds() + 1.5;
    B.PendingBlocks += Count;
    B.PendingGrams += Grams;
}

FJTSBMIntakeCue UJTSExpeditionSubsystem::FlushBM(double Now)
{
    auto& B = Snapshot.MarsBMBattery;
    if (!B.PendingBlocks || !Snapshot.FacilityFlagIds.Contains(SolarPower) || Now < SettleAt) return {};
    const int32 N = B.PendingBlocks, G = B.PendingGrams;
    B.PendingBlocks = B.PendingGrams = 0;
    return DepositBM(N, G);
}

FJTSBMIntakeCue UJTSExpeditionSubsystem::DepositBM(int32 Count, int32 Grams)
{
    if (!GetWorld() || GetWorld()->GetNetMode() == NM_Client || !Snapshot.FacilityFlagIds.Contains(SolarPower)) return {};
    AdvanceMarsBMBattery();
    const FJTSBMIntakeCue Cue = Snapshot.MarsBMBattery.DepositMass(Count, Grams, MarsBMRandom);
    Snapshot.Mine.Skills.MergeBattery(Snapshot.MarsBMBattery);
    // Starting the circuit already publishes and saves the new reserve and facility flag together.
    if (Cue.WeightGrams > 0 && Snapshot.MarsBMBattery.CanIgnite() && TryIgniteMarsBMBattery()) return Cue;
    if (auto* State = GetWorld()->GetGameState<AJTSGameState>()) State->PublishMarsBMBattery(Snapshot.MarsBMBattery);
    RequestSave();
    return Cue;
}

void UJTSExpeditionSubsystem::StopMarsBMBattery()
{
    if (!GetWorld() || GetWorld()->GetNetMode() == NM_Client) return;
    AdvanceMarsBMBattery();
    Snapshot.MarsBMBattery.bPowered = false;
    ClearFacilityFlag(UJTSMarsPerceptionSubsystem::UndergroundPowerFlag);
}

void UJTSExpeditionSubsystem::RevealWormKey()
{
    if (!GetWorld() || GetWorld()->GetNetMode() == NM_Client || Snapshot.MarsBMBattery.bWormKingDefeated) return;
    Snapshot.MarsBMBattery.bWormKingDefeated = true;
    for (auto It=GetWorld()->GetPlayerControllerIterator(); It; ++It)
        if (auto* PC=Cast<AJTSPlayerController>(It->Get()))
            PC->ClientShowExpeditionNotice(FText::FromString(TEXT("蠕王信息密钥已上架 BM 商店 · 携带蠕王信息素兑换")));
    SyncProgression();
    RequestSave();
}

bool UJTSExpeditionSubsystem::UseBMShop(AJTSCharacter* Character, int32 Action, int32 Seen)
{
    if (!GetWorld() || GetWorld()->GetNetMode() == NM_Client || !Snapshot.FacilityFlagIds.Contains(SolarPower)
        || !UJTSMarsPerceptionSubsystem::IsActivePlayer(Character) || Character->GetWorld() != GetWorld()) return false;
    AdvanceMarsBMBattery();
    auto& B = Snapshot.MarsBMBattery;
    const bool bHasPlan = Snapshot.FacilityFlagIds.Contains(B.BasePlanFlag());
    if (!B.IsListed(Seen, bHasPlan) || Action < -1 || Action > 1 || Seen != B.ShopCursorIndex) return false;
    if (Action)
        B.ShopCursorIndex = B.NextProduct(Seen, Action, bHasPlan);
    else
    {
        auto* Inventory = Character->GetInventoryComponent();
        constexpr auto Scent = EJTSItemId::WormKingPheromone;
        if (!B.PurchaseError(Seen, Inventory && Inventory->GetItemCount(Scent) > 0, bHasPlan).IsEmpty()) return false;
        if (Seen == 9 && !Inventory->TryRemoveItem(Scent, 1)) return false;
        if (!B.Purchase(Seen, true, bHasPlan)) return false;
        Snapshot.FacilityFlagIds.Add(B.ModuleFlag(Seen));
        if (!B.bPowered) Snapshot.FacilityFlagIds.Remove(UJTSMarsPerceptionSubsystem::UndergroundPowerFlag);
        if (Seen == 0 || Seen == 6)
            if (auto* Discovery = UJTSDiscoveryComponent::Find(Character))
                for (bool Young : {false, true})
                {
                    FJTSItemInstance Entry;
                    Entry.ItemId = EJTSItemId::MoonAntCorpse;
                    Entry.StackCount = 1;
                    Entry.SpecimenId = Seen == 6 ? TEXT("Mars_Icegill") : Young ? TEXT("BioLouseYoung") : TEXT("BioLouseAdult");
                    Entry.CreatureLifeStage = Young ? EJTSCreatureLifeStage::Juvenile : EJTSCreatureLifeStage::Adult;
                    Entry.ObservedPlanetIds.Add(TEXT("Mars"));
                    Discovery->Analyze(Entry);
                }
    }
    SyncProgression();
    RequestSave();
    return true;
}
