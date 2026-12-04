#include "space/Core/JTSBMBatteryState.h"

namespace
{
constexpr int32 GramsPerKilogram = 1000;
constexpr int32 XPPerKilogram = 15;
constexpr int32 BaseBlockGrams = GramsPerKilogram;
constexpr int32 BlockSpreadGrams = BaseBlockGrams / 4;
constexpr int32 BlockWeightStepGrams = BlockSpreadGrams;
constexpr int32 BatchMinimumItems = 3;
constexpr float BaseCapacity = 180.f;
constexpr float BaseChargePerKilogram = 15.f;
// Match the original first upgrade at the base operating point.
constexpr float ChargeStep = BaseChargePerKilogram * .25f;
constexpr float CapacityStep = BaseCapacity * .25f;
constexpr float BaseSurgeChance = .12f;
constexpr float MaxSteadySurgeBonus = BaseChargePerKilogram * (2.f - BaseSurgeChance);
constexpr float DrainStep = .2f;
constexpr float MinDrain = .2f;
constexpr float TurnerSpeedStep = 105.f * 3.f / 10.f;
constexpr int32 YieldRanks = 3;
constexpr int32 ExcavationQuantities[] = {1, 2, 3, 5};
constexpr int32 FrequencyUnlockLevels[] = {4, 9, 14};
constexpr int32 FrequencyRanks = UE_ARRAY_COUNT(FrequencyUnlockLevels);

struct FYieldUpgrade
{
    EJTSBMUpgrade Upgrade;
    int32 Chances[YieldRanks];
};

constexpr FYieldUpgrade YieldUpgrades[] = {
    {EJTSBMUpgrade::ExtraDropChance, {35, 60, 85}},
    {EJTSBMUpgrade::TripleDropChance, {15, 40, 70}},
    {EJTSBMUpgrade::QuintupleDropChance, {10, 25, 45}},
};

bool IsYieldUpgrade(EJTSBMUpgrade Upgrade)
{
    for (const FYieldUpgrade& Tier : YieldUpgrades)
        if (Tier.Upgrade == Upgrade) return true;
    return false;
}

FText FormatExcavationOdds(const TStaticArray<int32, 4>& Chances)
{
    TArray<FText> Labels;
    for (int32 Index = 0; Index < Chances.Num(); ++Index)
        if (Chances[Index] > 0)
            Labels.Add(FText::Format(NSLOCTEXT("BM", "YieldProbability", "{0}块 {1}%"), ExcavationQuantities[Index], Chances[Index]));
    return FText::Join(FText::FromString(TEXT("  /  ")), Labels);
}

FText Number(float Value)
{
    FNumberFormattingOptions Format;
    Format.SetMaximumFractionalDigits(3);
    return FText::AsNumber(Value, &Format);
}

float SteadySurgeBonus(int32 Stacks)
{
    return FMath::Min(MaxSteadySurgeBonus, Stacks * ChargeStep);
}
}

int32 FJTSBMBatteryState::GetStacks(EJTSBMUpgrade Upgrade) const
{
    const int32 Index = int32(Upgrade);
    return UpgradeStacks.IsValidIndex(Index) ? UpgradeStacks[Index] : 0;
}

int32 FJTSBMBatteryState::NextLevelXP() const { return 60 + 15 * FMath::Min(Level, 16) - 5 * FMath::Max(0, 3 - Level); }
int32 FJTSBMBatteryState::GetOfferLevel() const { return PendingOffers.IsEmpty() ? 0 : PendingOffers[0].Level; }
float FJTSBMBatteryState::CapacitySeconds() const { return BaseCapacity + CapacityStep * GetStacks(EJTSBMUpgrade::Capacity); }
bool FJTSBMBatteryState::UpdateCrewSize(int32 Players)
{
    const int32 NewSize = FMath::Clamp(Players, 1, 4);
    if (CrewSize == NewSize) return false;
    CrewSize = NewSize;
    RefreshCapacityUnlocks();
    return true;
}

void FJTSBMBatteryState::RefreshCapacityUnlocks()
{
    const int32 Applied = AppliedUpgradeCount();
    if (Level >= FullCapacityLevel() && Applied >= FullCapacityPicks()) CapacityStage = EJTSBMCapacityStage::Full;
    else if (CapacityStage == EJTSBMCapacityStage::Starting && Level >= MediumCapacityLevel() && Applied >= MediumCapacityPicks())
        CapacityStage = EJTSBMCapacityStage::Medium;
}

float FJTSBMBatteryState::UnlockedCapacityRatio() const
{
    if (CapacityStage == EJTSBMCapacityStage::Full) return 1.f;
    return CapacityStage == EJTSBMCapacityStage::Medium ? MediumCapacityRatio : StartingCapacityRatio;
}

void FJTSBMBatteryState::ClampReserve()
{
    ReserveSeconds = FMath::Clamp(ReserveSeconds, 0.f, UnlockedCapacitySeconds());
}
float FJTSBMBatteryState::ChargePerKilogram() const
{
    return BaseChargePerKilogram + ChargeStep * GetStacks(EJTSBMUpgrade::Capacity)
        + SteadySurgeBonus(GetStacks(EJTSBMUpgrade::CritChance));
}
float FJTSBMBatteryState::BatchChargeBonusPerKilogram() const { return ChargeStep * GetStacks(EJTSBMUpgrade::BatchDepositBonus); }
float FJTSBMBatteryState::DrainPerSecond() const { return FMath::Max(MinDrain, 1.f - DrainStep * GetStacks(EJTSBMUpgrade::DrainRate)); }
int32 FJTSBMBatteryState::AverageBlockGrams() const { return BaseBlockGrams + BlockWeightStepGrams * GetStacks(EJTSBMUpgrade::AverageBlockWeight); }
TStaticArray<int32, 4> FJTSBMBatteryState::ExcavationChances() const
{
    TStaticArray<int32, 4> Chances = {100, 0, 0, 0};
    for (int32 TierIndex = 0; TierIndex < UE_ARRAY_COUNT(YieldUpgrades); ++TierIndex)
    {
        const FYieldUpgrade& Tier = YieldUpgrades[TierIndex];
        const int32 Rank = FMath::Clamp(GetStacks(Tier.Upgrade), 0, YieldRanks);
        if (Rank == 0) break;
        const int32 NewChance = Tier.Chances[Rank - 1];
        const int32 Remaining = 100 - NewChance;
        int32 OldCumulative = 0;
        int32 NewCumulative = 0;
        // Round cumulative boundaries so the lower probabilities always total exactly the remainder.
        for (int32 Index = 0; Index <= TierIndex; ++Index)
        {
            OldCumulative += Chances[Index];
            const int32 Boundary = (OldCumulative * Remaining + 50) / 100;
            Chances[Index] = Boundary - NewCumulative;
            NewCumulative = Boundary;
        }
        Chances[TierIndex + 1] = NewChance;
        if (Rank < YieldRanks) break;
    }
    return Chances;
}

int32 FJTSBMBatteryState::RollExcavationYield(int32 Percentile) const
{
    const auto Chances = ExcavationChances();
    for (int32 Index = 0; Index < Chances.Num(); ++Index)
    {
        Percentile -= Chances[Index];
        if (Percentile < 0) return ExcavationQuantities[Index];
    }
    return 1;
}

int32 FJTSBMBatteryState::ExcavationFrequency(int32 AddedRanks) const
{
    const int32 Rank = FMath::Clamp(GetStacks(EJTSBMUpgrade::ExcavationFrequency) + AddedRanks, 0, FrequencyRanks);
    return BaseExcavationFrequency * (1 + Rank);
}
FText FJTSBMBatteryState::GetExcavationOddsText() const { return FormatExcavationOdds(ExcavationChances()); }
float FJTSBMBatteryState::TurnerSpeedBonus() const { return TurnerSpeedStep * GetStacks(EJTSBMUpgrade::TurnerSpeed); }
float FJTSBMBatteryState::ReserveRatio() const { return FMath::Clamp(ReserveSeconds / CapacitySeconds(), 0.f, UnlockedCapacityRatio()); }
float FJTSBMBatteryState::RemainingRuntime() const
{
    return FMath::Max(0.f, FMath::Min(ReserveSeconds, UnlockedCapacitySeconds()) - CapacitySeconds() * IgnitionRatio)
        / DrainPerSecond();
}

bool FJTSBMBatteryState::HasIgnitionCharge() const { return ReserveSeconds >= CapacitySeconds() * IgnitionRatio; }
bool FJTSBMBatteryState::CanIgnite() const { return !bPowered && HasIgnitionCharge(); }

EJTSBMLightingTier FJTSBMBatteryState::LightingTier() const
{
    if (!bPowered || !HasIgnitionCharge()) return EJTSBMLightingTier::Off;
    const float Available = FMath::Min(ReserveSeconds, UnlockedCapacitySeconds());
    const float Capacity = CapacitySeconds();
    if (Available >= Capacity * FullLightingRatio) return EJTSBMLightingTier::Full;
    if (Available >= Capacity * MediumLightingRatio) return EJTSBMLightingTier::Medium;
    return EJTSBMLightingTier::Low;
}

int32 FJTSBMBatteryState::WeightToNextUpgrade() const
{
    const int32 Remaining = FMath::Max(0, (NextLevelXP() - XP) * GramsPerKilogram - XPFraction);
    return FMath::DivideAndRoundUp(Remaining, XPPerKilogram);
}

float FJTSBMBatteryState::UpgradeProgress() const
{
    return FMath::Clamp((XP + float(XPFraction) / GramsPerKilogram) / NextLevelXP(), 0.f, 1.f);
}

FText FJTSBMBatteryState::GetUpgradeProgressText() const
{
    return FText::Format(NSLOCTEXT("BM", "UpgradeWeightRemaining", "距 Lv.{0} 还需投入 {1}"),
        Level + 1, FormatWeight(WeightToNextUpgrade()));
}

EJTSBMUpgrade FJTSBMBatteryState::GetAvailableYieldUpgrade() const
{
    for (const FYieldUpgrade& Tier : YieldUpgrades)
        if (GetStacks(Tier.Upgrade) < YieldRanks) return Tier.Upgrade;
    return EJTSBMUpgrade::Count;
}

int32 FJTSBMBatteryState::GetOfferWeight(EJTSBMUpgrade Upgrade, int32 OfferLevel) const
{
    switch (Upgrade)
    {
    case EJTSBMUpgrade::ExtraDropChance: return Upgrade == GetAvailableYieldUpgrade() ? (OfferLevel <= 4 ? 13 : 8) : 0;
    case EJTSBMUpgrade::TripleDropChance: return Upgrade == GetAvailableYieldUpgrade() ? 9 : 0;
    case EJTSBMUpgrade::QuintupleDropChance: return Upgrade == GetAvailableYieldUpgrade() ? 7 : 0;
    case EJTSBMUpgrade::ExcavationFrequency:
    {
        const int32 Rank = GetStacks(Upgrade);
        return Rank >= 0 && Rank < FrequencyRanks && OfferLevel >= FrequencyUnlockLevels[Rank]
            ? 6 - Rank : 0;
    }
    case EJTSBMUpgrade::TurnerSpeed: return OfferLevel <= 4 ? 5 : 4;
    case EJTSBMUpgrade::AverageBlockWeight: return 4;
    case EJTSBMUpgrade::Capacity: return OfferLevel <= 4 ? 4 : 6;
    case EJTSBMUpgrade::CritChance: return SteadySurgeBonus(GetStacks(Upgrade)) < MaxSteadySurgeBonus ? (OfferLevel <= 4 ? 3 : 5) : 0;
    case EJTSBMUpgrade::DrainRate: return DrainPerSecond() > MinDrain + UE_KINDA_SMALL_NUMBER ? (OfferLevel <= 4 ? 2 : 5) : 0;
    case EJTSBMUpgrade::BatchDepositBonus: return OfferLevel <= 4 ? 2 : 4;
    default: return 0;
    }
}

EJTSBMUpgrade FJTSBMBatteryState::DrawUpgrade(FRandomStream& Random, int32 OfferLevel,
    TConstArrayView<EJTSBMUpgrade> Excluded) const
{
    TStaticArray<int32, int32(EJTSBMUpgrade::Count)> Weights;
    int32 TotalWeight = 0;
    for (int32 Index = 0; Index < Weights.Num(); ++Index)
    {
        const auto Upgrade = EJTSBMUpgrade(Index);
        Weights[Index] = Excluded.Contains(Upgrade) ? 0 : GetOfferWeight(Upgrade, OfferLevel);
        TotalWeight += Weights[Index];
    }
    if (TotalWeight <= 0) return EJTSBMUpgrade::Count;
    int32 Draw = Random.RandRange(1, TotalWeight);
    for (int32 Index = 0; Index < Weights.Num(); ++Index)
        if ((Draw -= Weights[Index]) <= 0) return EJTSBMUpgrade(Index);
    return EJTSBMUpgrade::Count;
}

EJTSBMUpgrade FJTSBMBatteryState::GetOfferedUpgrade(int32 ChoiceIndex) const
{
    if (PendingOffers.IsEmpty() || !PendingOffers[0].Choices.IsValidIndex(ChoiceIndex)) return EJTSBMUpgrade::Count;
    const auto& Offer = PendingOffers[0];
    const auto Choice = Offer.Choices[ChoiceIndex];
    if (GetOfferWeight(Choice, Offer.Level) > 0) return Choice;

    // Preserve the other cards' positions when a queued choice becomes unavailable.
    TArray<EJTSBMUpgrade, TInlineAllocator<6>> Excluded(Offer.Choices);
    const auto YieldUpgrade = GetAvailableYieldUpgrade();
    const bool bOffersYield = Offer.Choices.ContainsByPredicate(IsYieldUpgrade);
    if (bOffersYield) Excluded.AddUnique(YieldUpgrade);
    FRandomStream Replacement(Offer.Level);
    for (int32 Index = 0; Index <= ChoiceIndex; ++Index)
    {
        const auto Original = Offer.Choices[Index];
        if (GetOfferWeight(Original, Offer.Level) > 0) continue;
        const auto Pick = IsYieldUpgrade(Original) && YieldUpgrade != EJTSBMUpgrade::Count && !Offer.Choices.Contains(YieldUpgrade)
            && Offer.Choices.IndexOfByPredicate(IsYieldUpgrade) == Index
            ? YieldUpgrade : DrawUpgrade(Replacement, Offer.Level, Excluded);
        if (Index == ChoiceIndex) return Pick;
        Excluded.Add(Pick);
    }
    return EJTSBMUpgrade::Count;
}

FJTSBMIntakeCue FJTSBMBatteryState::Deposit(int32 Count, FRandomStream& Random)
{
    FJTSBMIntakeCue Cue;
    if (Count <= 0) return Cue;
    Cue.bSurge = Random.FRand() < BaseSurgeChance;
    const int32 Average = AverageBlockGrams();
    for (int32 Index = 0; Index < Count; ++Index)
        Cue.WeightGrams += Random.RandRange(Average - BlockSpreadGrams, Average + BlockSpreadGrams);

    const float Charge = ChargePerKilogram() + (Count >= BatchMinimumItems ? BatchChargeBonusPerKilogram() : 0.f)
        + (Cue.bSurge ? BaseChargePerKilogram : 0.f);
    ClampReserve();
    const int64 Credit = int64(Cue.WeightGrams) * XPPerKilogram + XPFraction;
    XP += int32(Credit / GramsPerKilogram);
    XPFraction = int32(Credit % GramsPerKilogram);
    while (XP >= NextLevelXP())
    {
        XP -= NextLevelXP();
        GrantUpgradePoint(Random);
    }
    Cue.GrantedSeconds = FMath::Min(Cue.WeightGrams / float(GramsPerKilogram) * Charge,
        FMath::Max(0.f, UnlockedCapacitySeconds() - ReserveSeconds));
    ReserveSeconds += Cue.GrantedSeconds;
    return Cue;
}

void FJTSBMBatteryState::GrantUpgradePoint(FRandomStream& Random)
{
    FJTSBMUpgradeOffer& Offer = PendingOffers.AddDefaulted_GetRef();
    Offer.Level = ++Level;
    const bool bGuaranteeOpeningYield = Offer.Level == 1 && GetAvailableYieldUpgrade() == EJTSBMUpgrade::ExtraDropChance;
    if (bGuaranteeOpeningYield) Offer.Choices.Add(EJTSBMUpgrade::ExtraDropChance);
    while (Offer.Choices.Num() < 3)
        Offer.Choices.Add(DrawUpgrade(Random, Offer.Level, Offer.Choices));
    if (bGuaranteeOpeningYield) Offer.Choices.Swap(0, Random.RandRange(0, Offer.Choices.Num() - 1));
    RefreshCapacityUnlocks();
}

bool FJTSBMBatteryState::SelectUpgrade(int32 OfferLevel, int32 ChoiceIndex)
{
    if (OfferLevel == 0 || GetOfferLevel() != OfferLevel) return false;
    const EJTSBMUpgrade Upgrade = GetOfferedUpgrade(ChoiceIndex);
    if (Upgrade == EJTSBMUpgrade::Count) return false;
    UpgradeStacks.SetNum(int32(EJTSBMUpgrade::Count));
    ++UpgradeStacks[int32(Upgrade)];
    PendingOffers.RemoveAt(0);
    RefreshCapacityUnlocks();
    return true;
}

FText FJTSBMBatteryState::UpgradeName(EJTSBMUpgrade Upgrade)
{
    switch (Upgrade)
    {
    case EJTSBMUpgrade::ExtraDropChance: return NSLOCTEXT("BM", "DoubleExcavationYield", "双份产出");
    case EJTSBMUpgrade::TripleDropChance: return NSLOCTEXT("BM", "TripleExcavationYield", "三份产出");
    case EJTSBMUpgrade::QuintupleDropChance: return NSLOCTEXT("BM", "QuintupleExcavationYield", "五份产出");
    case EJTSBMUpgrade::ExcavationFrequency: return NSLOCTEXT("BM", "ExcavationFrequency", "挖掘频率");
    case EJTSBMUpgrade::TurnerSpeed: return NSLOCTEXT("BM", "Speed", "推车提速");
    case EJTSBMUpgrade::CritChance: return NSLOCTEXT("BM", "GenerationEfficiency", "发电效率");
    case EJTSBMUpgrade::BatchDepositBonus: return NSLOCTEXT("BM", "Batch", "批量投料加成");
    case EJTSBMUpgrade::DrainRate: return NSLOCTEXT("BM", "Drain", "降低耗电");
    case EJTSBMUpgrade::Capacity: return NSLOCTEXT("BM", "Capacity", "电池扩容");
    case EJTSBMUpgrade::AverageBlockWeight: return NSLOCTEXT("BM", "AverageBlockWeight", "蚓珀增重");
    default: return FText::GetEmpty();
    }
}

FText FJTSBMBatteryState::UpgradeDescription(EJTSBMUpgrade Upgrade) const
{
    const int32 Stacks = GetStacks(Upgrade);
    switch (Upgrade)
    {
    case EJTSBMUpgrade::ExtraDropChance:
    case EJTSBMUpgrade::TripleDropChance:
    case EJTSBMUpgrade::QuintupleDropChance:
    {
        FJTSBMBatteryState Upgraded;
        Upgraded.UpgradeStacks = UpgradeStacks;
        Upgraded.UpgradeStacks.SetNum(int32(EJTSBMUpgrade::Count));
        const int32 NextRank = FMath::Min(Stacks + 1, YieldRanks);
        Upgraded.UpgradeStacks[int32(Upgrade)] = NextRank;
        return FText::Format(NSLOCTEXT("BM", "ExcavationYieldPreview", "升至 {0}/{1} 级\n每次挖掘的产出\n{2}"),
            NextRank, YieldRanks, Upgraded.GetExcavationOddsText());
    }
    case EJTSBMUpgrade::ExcavationFrequency:
        return FText::Format(NSLOCTEXT("BM", "ExcavationFrequencyRatingPreview", "频率 {0} → {1}\n缩短两次出料之间的推行距离"),
            ExcavationFrequency(), ExcavationFrequency(1));
    case EJTSBMUpgrade::TurnerSpeed:
        return FText::Format(NSLOCTEXT("BM", "TurnerSpeedValue", "推行速度 +{0} 米/秒"), Number(TurnerSpeedStep / 100.f));
    case EJTSBMUpgrade::CritChance:
        return FText::Format(NSLOCTEXT("BM", "GenerationValue", "每千克发电 +{0} 电量"),
            Number(SteadySurgeBonus(Stacks + 1) - SteadySurgeBonus(Stacks)));
    case EJTSBMUpgrade::BatchDepositBonus:
        return FText::Format(NSLOCTEXT("BM", "BatchValue", "同批投料 ≥{0} 块，每千克发电 +{1} 电量"),
            BatchMinimumItems, Number(ChargeStep));
    case EJTSBMUpgrade::DrainRate:
        return FText::Format(NSLOCTEXT("BM", "DrainValue", "每秒耗电 −{0} 电量"), Number(FMath::Min(DrainStep, DrainPerSecond() - MinDrain)));
    case EJTSBMUpgrade::Capacity:
        return FText::Format(NSLOCTEXT("BM", "CapacityValue", "容量 +{0} 电量，每千克发电 +{1} 电量"),
            Number(CapacityStep), Number(ChargeStep));
    case EJTSBMUpgrade::AverageBlockWeight:
        return FText::Format(NSLOCTEXT("BM", "AverageBlockWeightValue", "蚓珀块平均重量 +{0}"), FormatWeight(BlockWeightStepGrams));
    default: return FText::GetEmpty();
    }
}

FText FJTSBMBatteryState::FormatTime(float Seconds)
{
    const int32 Whole = FMath::CeilToInt(FMath::Max(0.f, Seconds));
    return FText::FromString(FString::Printf(TEXT("%02d:%02d"), Whole / 60, Whole % 60));
}

FText FJTSBMBatteryState::FormatWeight(int32 Grams)
{
    FNumberFormattingOptions Format;
    Format.SetMaximumFractionalDigits(3);
    return FText::Format(NSLOCTEXT("BM", "FeedstockWeight", "{0} 千克"),
        FText::AsNumber(double(Grams) / GramsPerKilogram, &Format));
}

FText FJTSBMBatteryState::FormatIntake(const FJTSBMIntakeCue& Cue)
{
    return FText::Format(NSLOCTEXT("BM", "IntakeWeight", "+{0}"), FormatWeight(Cue.WeightGrams));
}
