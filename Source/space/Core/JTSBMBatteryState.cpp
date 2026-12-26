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
constexpr float BaseChargePerKilogram = FJTSBMBatteryState::FuelPerKg;
// Match the original first upgrade at the base operating point.
constexpr float ChargeStep = BaseChargePerKilogram * .25f;
constexpr float CapacityStep = BaseCapacity * .25f;
constexpr float BaseSurgeChance = .12f;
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


}

int32 FJTSBMBatteryState::GetStacks(EJTSBMUpgrade Upgrade) const
{
    if (Upgrade == EJTSBMUpgrade::BatchDepositBonus)
        return GetStacks(EJTSBMUpgrade::CritChance) + (UpgradeStacks.IsValidIndex(int32(Upgrade)) ? UpgradeStacks[int32(Upgrade)] : 0);
    const int32 Index = int32(Upgrade);
    return UpgradeStacks.IsValidIndex(Index) ? UpgradeStacks[Index] : 0;
}

int32 FJTSBMBatteryState::NextLevelXP() const
{
    return XPPerKilogram * UpgradeWeightKg(Level, GetCrewSize());
}

int32 FJTSBMBatteryState::UpgradeWeightKg(int32 Step, int32 Players)
{
    static constexpr int32 Kg[][4] = {
        {3, 6, 8, 9},
        {6, 12, 16, 19},
        {10, 20, 25, 30},
        {16, 30, 40, 50},
        {25, 45, 55, 60},
        {37, 68, 79, 88},
        {51, 94, 109, 121},
        {68, 126, 145, 161},
        {89, 165, 190, 210},
        {115, 213, 245, 270},
        {148, 274, 315, 345},
        {190, 352, 404, 440},
        {243, 450, 516, 560},
        {310, 574, 658, 712},
        {395, 732, 837, 905},
        {502, 930, 1063, 1150},
        {638, 1182, 1350, 1460},
        {810, 1500, 1715, 1855},
        {1030, 1908, 2178, 2355},
        {1310, 2425, 2765, 2990},
    };
    const int32 Base = Kg[FMath::Clamp(Step, 0, 19)][FMath::Clamp(Players, 1, 4)-1];
    const double Scale = FMath::Pow(1.27, FMath::Clamp(Step - 19, 0, 32));
    return FMath::RoundToInt(FMath::Min(2000000., Base * Scale));
}
int32 FJTSBMBatteryState::GetOfferLevel() const { return PendingOffers.IsEmpty() ? 0 : PendingOffers[0].Level; }
float FJTSBMBatteryState::CapacitySeconds() const { return BaseCapacity + CapacityStep * GetStacks(EJTSBMUpgrade::Capacity); }
bool FJTSBMBatteryState::UpdateCrewSize(int32 Players)
{
    const int32 NewSize = FMath::Clamp(Players, 1, 4);
    if (CrewSize == NewSize) return false;
    const double Ratio = (XP + XPFraction / 1000.) / NextLevelXP();
    CrewSize = NewSize;
    const int64 Limit = int64(NextLevelXP()) * 1000;
    const int64 Adjusted = FMath::Clamp<int64>(FMath::RoundToInt64(Ratio * Limit), 0, Limit - 1);
    XP = int32(Adjusted / 1000);
    XPFraction = int32(Adjusted % 1000);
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

void FJTSBMBatteryState::ConsumeFuel(float ElapsedSeconds)
{
    if (bPowered)
        ReserveSeconds = FMath::Max(0.f, ReserveSeconds - ElapsedSeconds * DrainPerSecond());
}
float FJTSBMBatteryState::ChargePerKilogram() const
{
    return BaseChargePerKilogram + ChargeStep * GetStacks(EJTSBMUpgrade::Capacity)
        + ChargeStep * GetStacks(EJTSBMUpgrade::BatchDepositBonus);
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
    return FMath::Max(0.f, ReserveSeconds) / DrainPerSecond();
}

bool FJTSBMBatteryState::HasIgnitionCharge() const { return ReserveSeconds >= CapacitySeconds() * IgnitionRatio; }
bool FJTSBMBatteryState::CanIgnite() const { return !bPowered && HasIgnitionCharge(); }

EJTSBMLightingTier FJTSBMBatteryState::LightingTier() const
{
    if (!bPowered || !HasFuel()) return EJTSBMLightingTier::Off;
    const float Available = FMath::Min(ReserveSeconds, UnlockedCapacitySeconds());
    const float Capacity = CapacitySeconds();
    if (CapacityStage == EJTSBMCapacityStage::Full && Available >= Capacity * FullThreshold()) return EJTSBMLightingTier::Full;
    if (Available >= Capacity * MediumThreshold()) return EJTSBMLightingTier::Medium;
    return EJTSBMLightingTier::Low;
}

int32 FJTSBMBatteryState::WeightToNextUpgrade() const
{
    const int64 Remaining = FMath::Max<int64>(0, int64(NextLevelXP() - XP) * GramsPerKilogram - XPFraction);
    return int32((Remaining + XPPerKilogram - 1) / XPPerKilogram);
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
    case EJTSBMUpgrade::TurnerSpeed: return OfferLevel >= 2 ? 5 : 0;
    case EJTSBMUpgrade::AverageBlockWeight: return GetStacks(Upgrade) < 4 ? 5 : 0;
    case EJTSBMUpgrade::Capacity: return OfferLevel % 2 ? 4 : 0;
    case EJTSBMUpgrade::DrainRate: return OfferLevel % 2 && GetStacks(Upgrade) < 2 ? 3 : 0;
    case EJTSBMUpgrade::RidingTurner: return OfferLevel >= 2 && !GetStacks(Upgrade) ? 4 : 0;
    case EJTSBMUpgrade::RollerWidth: return 4;
    case EJTSBMUpgrade::Stabilizer: return !GetStacks(Upgrade) ? 3 : 0;
    case EJTSBMUpgrade::BatchDepositBonus: return 5;
    case EJTSBMUpgrade::BlowerChain:
        return OfferLevel < 4 || ChainTier() >= 5 ? 0 : OfferLevel < 7 ? 3 : OfferLevel < 10 ? 5 : OfferLevel < 13 ? 7 : 10;
    case EJTSBMUpgrade::StormSweep:
        return OfferLevel >= 12 && ChainTier() == 5 && GetStacks(EJTSBMUpgrade::BatchDepositBonus) >= 2 && !GetStacks(Upgrade) ? 10 : 0;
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
    int32 Grams = 0;
    bool bAmber;
    for (int32 I = 0; I < Count; ++I) Grams += RollGrams(Random, bAmber);
    return DepositMass(Count, Grams, Random);
}

float FJTSBMBatteryState::ChainMultiplier() const
{
    if (!bPowered || !HasFuel() || !ChainTier()) return 0.f;
    return GetStacks(EJTSBMUpgrade::StormSweep) ? 1.5f : .9f + .1f * ChainTier();
}

float FJTSBMBatteryState::SurgeChance(int32 Count) const
{
    const bool Storm = ChainTier() >= 5 && GetStacks(EJTSBMUpgrade::StormSweep) > 0;
    return FMath::Min(1.f, BaseSurgeChance * (Storm ? 2.f : 1.f)
        + (Count >= BatchMinimumItems ? .03f * GetStacks(EJTSBMUpgrade::BatchDepositBonus) : 0.f));
}

int32 FJTSBMBatteryState::RollGrams(FRandomStream& Random, bool& bAmber) const
{
    const int32 Rank = FMath::Min(4, GetStacks(EJTSBMUpgrade::AverageBlockWeight));
    bAmber = Rank && Random.RandRange(1, 100) <= 2 + 4 * Rank;
    const int32 Grams = AverageBlockGrams() + Random.RandRange(-BlockSpreadGrams, BlockSpreadGrams);
    return bAmber ? FMath::RoundToInt(Grams * (Rank >= 3 ? 3.f : 2.5f)) : Grams;
}

FJTSBMIntakeCue FJTSBMBatteryState::CreditMass(int32 Count, int32 Grams, FRandomStream& Random)
{
    FJTSBMIntakeCue Cue;
    if (Count <= 0 || Grams <= 0) return Cue;
    Cue.WeightGrams = Grams;
    Cue.bSurge = Random.FRand() < SurgeChance(Count);
    Cue.bBatchPulse = Count >= BatchMinimumItems && BatchChargeBonusPerKilogram() > 0;
    const float Charge = ChargePerKilogram() + (Count >= BatchMinimumItems ? BatchChargeBonusPerKilogram() : 0.f)
        + (Cue.bSurge ? BaseChargePerKilogram : 0.f);
    const float AddedFuel = Cue.WeightGrams / float(GramsPerKilogram) * Charge;
    ReserveSeconds += AddedFuel;
    Cue.GrantedSeconds = AddedFuel / DrainPerSecond();
    return Cue;
}

FJTSBMIntakeCue FJTSBMBatteryState::DepositMass(int32 Count, int32 Grams, FRandomStream& Random)
{
    const auto Cue = CreditMass(Count, Grams, Random);
    if (!Cue.WeightGrams) return Cue;
    const int64 Credit = int64(Cue.WeightGrams) * XPPerKilogram + XPFraction;
    XP += int32(Credit / GramsPerKilogram);
    XPFraction = int32(Credit % GramsPerKilogram);
    while (XP >= NextLevelXP())
    {
        XP -= NextLevelXP();
        GrantUpgradePoint(Random);
    }
    return Cue;
}

void FJTSBMBatteryState::GrantUpgradePoint(FRandomStream& Random)
{
    FJTSBMUpgradeOffer& Offer = PendingOffers.AddDefaulted_GetRef();
    Offer.Level = ++Level;
    FillOffer(Offer, Random);
    RefreshCapacityUnlocks();
}

void FJTSBMBatteryState::FillOffer(FJTSBMUpgradeOffer& Offer, FRandomStream& Random) const
{
    using U = EJTSBMUpgrade;
    const int32 L = Offer.Level;
    Offer.Choices.Reset();
    auto Include = [&](U Card)
    {
        if (Offer.Choices.Num() < 3 && GetOfferWeight(Card, L)) Offer.Choices.AddUnique(Card);
    };
    Include(U::StormSweep);
    if (L == 1) Include(U::ExtraDropChance);
    if (L == 2) Include(U::TurnerSpeed);
    if (L == 4 || L == 8 || L == 10 || L >= 12) Include(U::BlowerChain);
    if ((L == 8 && !GetStacks(U::ExcavationFrequency)) || (L == 12 && GetStacks(U::ExcavationFrequency) < 2))
        Include(U::ExcavationFrequency);
    if (L == 6)
    {
        Include(U::AverageBlockWeight);
        Include(U::BatchDepositBonus);
        Include(U::TripleDropChance);
    }
    if (L >= 8 && L <= 10) Include(U::QuintupleDropChance);
    while (Offer.Choices.Num() < 3)
    {
        const U Next = DrawUpgrade(Random, L, Offer.Choices);
        if (Next == U::Count) break;
        Offer.Choices.Add(Next);
    }
    for (int32 I = Offer.Choices.Num() - 1; I > 0; --I) Offer.Choices.Swap(I, Random.RandRange(0, I));
}

bool FJTSBMBatteryState::SelectUpgrade(int32 OfferLevel, int32 ChoiceIndex)
{
    if (OfferLevel == 0 || GetOfferLevel() != OfferLevel) return false;
    const EJTSBMUpgrade Upgrade = GetOfferedUpgrade(ChoiceIndex);
    if (Upgrade == EJTSBMUpgrade::Count) return false;
    UpgradeStacks.SetNum(int32(EJTSBMUpgrade::Count));
    ++UpgradeStacks[int32(Upgrade)];
    PendingOffers.RemoveAt(0);
    if (!PendingOffers.IsEmpty())
    {
        // Resolve milestones against the previous pick even after a multi-level batch.
        FRandomStream Next(PendingOffers[0].Level * 7919 + int32(Upgrade));
        FillOffer(PendingOffers[0], Next);
    }
    RefreshCapacityUnlocks();
    return true;
}

FText FJTSBMBatteryState::UpgradeName(EJTSBMUpgrade Upgrade)
{
    switch (Upgrade)
    {
    case EJTSBMUpgrade::RidingTurner: return FText::FromString(TEXT("坐驾翻土车"));
    case EJTSBMUpgrade::RollerWidth: return FText::FromString(TEXT("滚轮加宽"));
    case EJTSBMUpgrade::Stabilizer: return FText::FromString(TEXT("基础稳压"));
    case EJTSBMUpgrade::ExtraDropChance: return NSLOCTEXT("BM", "DoubleExcavationYield", "双份产出");
    case EJTSBMUpgrade::TripleDropChance: return NSLOCTEXT("BM", "TripleExcavationYield", "三份产出");
    case EJTSBMUpgrade::QuintupleDropChance: return NSLOCTEXT("BM", "QuintupleExcavationYield", "五份产出");
    case EJTSBMUpgrade::ExcavationFrequency: return NSLOCTEXT("BM", "ExcavationFrequency", "挖掘频率");
    case EJTSBMUpgrade::TurnerSpeed: return NSLOCTEXT("BM", "Speed", "涡轮翻土");
    case EJTSBMUpgrade::BlowerChain: return FText::FromString(TEXT("吹风链条"));
    case EJTSBMUpgrade::StormSweep: return FText::FromString(TEXT("风暴清扫线"));
    case EJTSBMUpgrade::BatchDepositBonus: return NSLOCTEXT("BM", "Batch", "批量涌流");
    case EJTSBMUpgrade::DrainRate: return NSLOCTEXT("BM", "Drain", "降低耗电");
    case EJTSBMUpgrade::Capacity: return NSLOCTEXT("BM", "Capacity", "电池扩容");
    case EJTSBMUpgrade::AverageBlockWeight: return NSLOCTEXT("BM", "AverageBlockWeight", "高能琥珀块");
    default: return FText::GetEmpty();
    }
}

FText FJTSBMBatteryState::UpgradeDescription(EJTSBMUpgrade Upgrade) const
{
    const int32 Stacks = GetStacks(Upgrade);
    switch (Upgrade)
    {
    case EJTSBMUpgrade::RidingTurner: return FText::FromString(TEXT("解锁坐驾驾驶与倒车"));
    case EJTSBMUpgrade::RollerWidth: return FText::FromString(TEXT("作业宽度增加 10% 基础值"));
    case EJTSBMUpgrade::Stabilizer: return FText::FromString(TEXT("中亮门槛降至 32%，全亮降至 70%"));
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
        return FText::Format(NSLOCTEXT("BM", "ExcavationFrequencyRatingPreview", "频率 {0} → {1}\n缩短两次出料之间的行驶距离"),
            ExcavationFrequency(), ExcavationFrequency(1));
    case EJTSBMUpgrade::TurnerSpeed:
        return FText::Format(NSLOCTEXT("BM", "TurnerSpeedValue", "车速 +{0} 米/秒，提升转向"), Number(TurnerSpeedStep / 100.f));
    case EJTSBMUpgrade::BlowerChain:
        return FText::FromString(FString::Printf(TEXT("开启第 %d 排双侧风机\n链速 %.1f 倍"), Stacks+1, 1.+.1*Stacks));
    case EJTSBMUpgrade::StormSweep:
        return FText::FromString(TEXT("链速 1.5 倍\n基础涌流率 24%"));
    case EJTSBMUpgrade::BatchDepositBonus:
        return FText::FromString(TEXT("每千克发电 +3.75\n同批 ≥3 块再加 3.75\n涌流率 +3%"));
    case EJTSBMUpgrade::DrainRate:
        return FText::Format(NSLOCTEXT("BM", "DrainValue", "每秒耗电 −{0} 电量"), Number(FMath::Min(DrainStep, DrainPerSecond() - MinDrain)));
    case EJTSBMUpgrade::Capacity:
        return FText::Format(NSLOCTEXT("BM", "CapacityValue", "容量 +{0} 电量，每千克发电 +{1} 电量"),
            Number(CapacityStep), Number(ChargeStep));
    case EJTSBMUpgrade::AverageBlockWeight:
        return FText::FromString(FString::Printf(TEXT("均重 +0.25 kg\n%d%% 产出 %.1f 倍琥珀块"), 6+4*Stacks, Stacks>=2 ? 3. : 2.5));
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
