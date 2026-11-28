#include "space/Systems/JTSExpeditionSubsystem.h"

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
        MarsBMLastUpdate = Now;
        MarsBMRandom.GenerateNewSeed();
    }
    const float Elapsed = float(FMath::Max(0., Now - MarsBMLastUpdate));
    MarsBMLastUpdate = Now;
    auto& Battery = Snapshot.MarsBMBattery;
    if (!Battery.bPowered) return;

    const FName Flag = UJTSMarsPerceptionSubsystem::UndergroundPowerFlag;
    const bool bHasPowerFlag = Snapshot.FacilityFlagIds.Contains(Flag);
    if (bHasPowerFlag)
        Battery.ReserveSeconds = FMath::Max(0.f, Battery.ReserveSeconds - Elapsed * Battery.DrainPerSecond());
    if (bHasPowerFlag && Battery.ReserveSeconds > 0.f) return;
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

bool UJTSExpeditionSubsystem::TrySelectMarsBMUpgrade(int32 OfferLevel, int32 ChoiceIndex)
{
    if (!GetWorld() || GetWorld()->GetNetMode() == NM_Client || !Snapshot.FacilityFlagIds.Contains(SolarPower)) return false;
    AdvanceMarsBMBattery();
    if (!Snapshot.MarsBMBattery.SelectUpgrade(OfferLevel, ChoiceIndex)) return false;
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
    if (Count == 0 || !Inventory->TryRemoveItem(EJTSItemId::Vermicake, Count)) return {};
    AdvanceMarsBMBattery();
    const FJTSBMIntakeCue Cue = Snapshot.MarsBMBattery.Deposit(Count, MarsBMRandom);
    if (auto* State = GetWorld()->GetGameState<AJTSGameState>()) State->PublishMarsBMBattery(Snapshot.MarsBMBattery);
    RequestSave();
    return Cue;
}
