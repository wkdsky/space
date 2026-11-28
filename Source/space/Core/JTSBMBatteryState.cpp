#include "space/Core/JTSBMBatteryState.h"

int32 FJTSBMBatteryState::GetStacks(EJTSBMUpgrade Upgrade) const
{
    const int32 Index = int32(Upgrade);
    return UpgradeStacks.IsValidIndex(Index) ? UpgradeStacks[Index] : 0;
}

int32 FJTSBMBatteryState::NextLevelXP() const { return 60 + 15 * FMath::Min(Level, 16); }
int32 FJTSBMBatteryState::GetOfferLevel() const { return PendingOffers.IsEmpty() ? 0 : PendingOffers[0].Level; }
float FJTSBMBatteryState::CapacitySeconds() const { return 180.f * (1.f + .25f * GetStacks(EJTSBMUpgrade::Capacity)); }
float FJTSBMBatteryState::ChargePerItem() const { return 15.f * (1.f + .25f * GetStacks(EJTSBMUpgrade::Capacity)); }
float FJTSBMBatteryState::DrainPerSecond() const { return FMath::Max(.2f, FMath::Pow(.8f, GetStacks(EJTSBMUpgrade::DrainRate))); }
float FJTSBMBatteryState::CritChance() const { return FMath::Min(2.f, .12f + .25f * GetStacks(EJTSBMUpgrade::CritChance)); }
float FJTSBMBatteryState::ExtraDropChance() const { return .35f * GetStacks(EJTSBMUpgrade::ExtraDropChance); }
float FJTSBMBatteryState::TurnerSpeedMultiplier() const { return 1.f + .30f * GetStacks(EJTSBMUpgrade::TurnerSpeed); }
float FJTSBMBatteryState::ReserveRatio() const { return FMath::Clamp(ReserveSeconds / CapacitySeconds(), 0.f, 1.f); }
float FJTSBMBatteryState::RemainingRuntime() const { return ReserveSeconds / DrainPerSecond(); }
bool FJTSBMBatteryState::CanIgnite() const { return !bPowered && ReserveSeconds >= CapacitySeconds() * IgnitionRatio; }

FJTSBMIntakeCue FJTSBMBatteryState::Deposit(int32 Count, FRandomStream& Random)
{
    FJTSBMIntakeCue Cue;
    if (Count <= 0) return Cue;
    const float Chance = CritChance();
    Cue.Multiplier += FMath::FloorToInt(Chance) + int32(Random.FRand() < FMath::Frac(Chance));
    const float Batch = Count >= 3 ? 1.f + .25f * GetStacks(EJTSBMUpgrade::BatchDepositBonus) : 1.f;
    Cue.GrantedSeconds = FMath::Min(CapacitySeconds() - ReserveSeconds, Count * ChargePerItem() * Batch * Cue.Multiplier);
    ReserveSeconds += Cue.GrantedSeconds;
    XP += Count * 15;
    while (XP >= NextLevelXP())
    {
        XP -= NextLevelXP();
        FJTSBMUpgradeOffer& Offer = PendingOffers.AddDefaulted_GetRef();
        Offer.Level = ++Level;
        TArray<EJTSBMUpgrade, TInlineAllocator<7>> Pool;
        for (int32 Index = 0; Index < int32(EJTSBMUpgrade::Count); ++Index)
            Pool.Add(EJTSBMUpgrade(Index));
        for (int32 Index = 0; Index < 3; ++Index)
        {
            const int32 Pick = Random.RandRange(0, Pool.Num() - 1);
            Offer.Choices.Add(Pool[Pick]);
            Pool.RemoveAtSwap(Pick);
        }
    }
    return Cue;
}

bool FJTSBMBatteryState::SelectUpgrade(int32 OfferLevel, int32 ChoiceIndex)
{
    if (OfferLevel == 0 || GetOfferLevel() != OfferLevel || !PendingOffers[0].Choices.IsValidIndex(ChoiceIndex)) return false;
    const EJTSBMUpgrade Upgrade = PendingOffers[0].Choices[ChoiceIndex];
    UpgradeStacks.SetNum(int32(EJTSBMUpgrade::Count));
    ++UpgradeStacks[int32(Upgrade)];
    PendingOffers.RemoveAt(0);
    return true;
}

FText FJTSBMBatteryState::UpgradeName(EJTSBMUpgrade Upgrade)
{
    switch (Upgrade)
    {
    case EJTSBMUpgrade::ExtraDropChance: return NSLOCTEXT("BM", "ExtraDrop", "高产掘土");
    case EJTSBMUpgrade::TurnerSpeed: return NSLOCTEXT("BM", "Speed", "高速推杆");
    case EJTSBMUpgrade::CritChance: return NSLOCTEXT("BM", "Crit", "暴击过载");
    case EJTSBMUpgrade::BatchDepositBonus: return NSLOCTEXT("BM", "Batch", "批量增压");
    case EJTSBMUpgrade::DrainRate: return NSLOCTEXT("BM", "Drain", "稳压节流");
    case EJTSBMUpgrade::Capacity: return NSLOCTEXT("BM", "Capacity", "扩容电芯");
    case EJTSBMUpgrade::TurnerShockStun: return NSLOCTEXT("BM", "Shock", "电击防卡");
    default: return FText::GetEmpty();
    }
}

FText FJTSBMBatteryState::UpgradeDescription(EJTSBMUpgrade Upgrade)
{
    switch (Upgrade)
    {
    case EJTSBMUpgrade::ExtraDropChance: return NSLOCTEXT("BM", "ExtraDropDesc", "额外掉落 +35%");
    case EJTSBMUpgrade::TurnerSpeed: return NSLOCTEXT("BM", "SpeedDesc", "推行速度 +30%");
    case EJTSBMUpgrade::CritChance: return NSLOCTEXT("BM", "CritDesc", "投料暴击 +25%");
    case EJTSBMUpgrade::BatchDepositBonus: return NSLOCTEXT("BM", "BatchDesc", "连投 ≥3 块储能 +25%");
    case EJTSBMUpgrade::DrainRate: return NSLOCTEXT("BM", "DrainDesc", "耗电速率 −20%");
    case EJTSBMUpgrade::Capacity: return NSLOCTEXT("BM", "CapacityDesc", "容量及单块储能 +25%");
    case EJTSBMUpgrade::TurnerShockStun: return NSLOCTEXT("BM", "ShockDesc", "击退蠕虫 · 叠加缩短冷却");
    default: return FText::GetEmpty();
    }
}

FText FJTSBMBatteryState::FormatTime(float Seconds)
{
    const int32 Whole = FMath::CeilToInt(FMath::Max(0.f, Seconds));
    return FText::FromString(FString::Printf(TEXT("%02d:%02d"), Whole / 60, Whole % 60));
}

FText FJTSBMBatteryState::FormatIntake(const FJTSBMIntakeCue& Cue)
{
    FNumberFormattingOptions Format;
    Format.SetMaximumFractionalDigits(1);
    const FText Seconds = FText::AsNumber(Cue.GrantedSeconds, &Format);
    return Cue.Multiplier > 1
        ? FText::Format(NSLOCTEXT("BM", "CritIntake", "×{0}! +{1}s"), Cue.Multiplier, Seconds)
        : FText::Format(NSLOCTEXT("BM", "Intake", "+{0}s"), Seconds);
}
