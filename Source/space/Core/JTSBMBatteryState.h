#pragma once

#include "CoreMinimal.h"
#include "Containers/StaticArray.h"
#include "JTSBMBatteryState.generated.h"

UENUM(BlueprintType)
enum class EJTSBMUpgrade : uint8
{
    ExtraDropChance, TurnerSpeed, CritChance, BatchDepositBonus, DrainRate, Capacity, TurnerShockStun UMETA(Hidden), AverageBlockWeight,
    TripleDropChance, QuintupleDropChance, ExcavationFrequency, BlowerChain, StormSweep,
    RidingTurner, RollerWidth, Stabilizer,
    Count UMETA(Hidden)
};

UENUM(BlueprintType)
enum class EJTSBMLightingTier : uint8 { Off, Low, Medium, Full };

UENUM()
enum class EJTSBMCapacityStage : uint8 { Starting, Medium, Full };

USTRUCT(BlueprintType)
struct SPACE_API FJTSBMUpgradeOffer
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly) int32 Level = 0;
    UPROPERTY(BlueprintReadOnly) TArray<EJTSBMUpgrade> Choices;
};

USTRUCT(BlueprintType)
struct SPACE_API FJTSBMIntakeCue
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly) float GrantedSeconds = 0.f;
    UPROPERTY(BlueprintReadOnly) int32 WeightGrams = 0;
    UPROPERTY(BlueprintReadOnly) bool bSurge = false;
    UPROPERTY(BlueprintReadOnly) bool bBatchPulse = false;
};

USTRUCT(BlueprintType)
struct SPACE_API FJTSBMBatteryState
{
    GENERATED_BODY()

    static constexpr float IgnitionRatio = .10f;
    static constexpr float MediumLightingRatio = .35f;
    static constexpr float FullLightingRatio = .80f;
    static constexpr float StartingCapacityRatio = .30f;
    static constexpr float MediumCapacityRatio = .70f;
    static constexpr int32 BaseExcavationFrequency = 5;

    // Total fuel remaining, including fuel in excess of the currently unlocked output.
    UPROPERTY(BlueprintReadOnly) float ReserveSeconds = 0.f;
    UPROPERTY(BlueprintReadOnly) bool bPowered = false;
    UPROPERTY(BlueprintReadOnly) int32 Level = 0;
    UPROPERTY(BlueprintReadOnly) int32 XP = 0;
    // Thousandths of an XP point. Legacy saves store whole XP and load with a zero remainder.
    UPROPERTY() int32 XPFraction = 0;
    UPROPERTY(BlueprintReadOnly) TArray<FJTSBMUpgradeOffer> PendingOffers;
    UPROPERTY(BlueprintReadOnly) TArray<int32> UpgradeStacks;
    UPROPERTY() int32 CrewSize = 0;
    UPROPERTY() EJTSBMCapacityStage CapacityStage = EJTSBMCapacityStage::Starting;

    UPROPERTY(BlueprintReadOnly) int32 PurchasedShopFlags = 0;
    UPROPERTY(BlueprintReadOnly) int32 ShopCursorIndex = 0;
    UPROPERTY(BlueprintReadOnly) bool bWormKingDefeated = false;
    UPROPERTY() int32 PendingGrams = 0;
    UPROPERTY() int32 PendingBlocks = 0;

    float MediumThreshold() const { return GetStacks(EJTSBMUpgrade::Stabilizer) ? .32f : MediumLightingRatio; }
    float FullThreshold() const { return GetStacks(EJTSBMUpgrade::Stabilizer) ? .70f : FullLightingRatio; }
    float RollerScale() const { return 1.f + .1f * GetStacks(EJTSBMUpgrade::RollerWidth); }
    static constexpr float FuelPerKg = 15.f;
    float PoolKg() const { return ReserveSeconds / FuelPerKg; }
    bool CanSpendKg(float Kg) const
    {
        return Kg >= 0 && FMath::IsFinite(ReserveSeconds) && ReserveSeconds >= Kg * FuelPerKg;
    }
    void DebitKg(float Kg)
    {
        check(CanSpendKg(Kg));
        ReserveSeconds -= Kg * FuelPerKg;
        if (!HasFuel()) bPowered = false;
    }
    float OverflowRuntime() const { return FMath::Max(0.f, ReserveSeconds - CapacitySeconds()) / DrainPerSecond(); }
    static FName BasePlanFlag() { return TEXT("Mars_B_BasePlan"); }
    static constexpr int32 ProductCount = 10;
    bool IsListed(int32 Index, bool bHasPlan) const;
    int32 ShopCount(bool bHasPlan) const;
    int32 ShopPosition(int32 Index, bool bHasPlan) const;
    int32 NextProduct(int32 Index, int32 Direction, bool bHasPlan) const;
    bool Owns(int32 Index) const { return Index >= 0 && Index < ProductCount && (PurchasedShopFlags & (1 << Index)); }
    static int32 Price(int32 Index);
    static FName ModuleFlag(int32 Index);
    static FText Product(int32 Index);
    FText PurchaseError(int32 Index, bool bHasScent, bool bHasPlan) const;
    bool Purchase(int32 Index, bool bHasScent, bool bHasPlan);
    int32 ChainTier() const { return GetStacks(EJTSBMUpgrade::BlowerChain); }
    float ChainMultiplier() const;
    float SurgeChance(int32 Count) const;
    int32 RollGrams(FRandomStream& Random, bool& bAmber) const;
    FJTSBMIntakeCue CreditMass(int32 Count, int32 Grams, FRandomStream& Random);
    FJTSBMIntakeCue DepositMass(int32 Count, int32 Grams, FRandomStream& Random);
    int32 GetStacks(EJTSBMUpgrade Upgrade) const;
    static int32 UpgradeWeightKg(int32 Step, int32 Players);
    int32 NextLevelXP() const;
    int32 WeightToNextUpgrade() const;
    FText GetUpgradeProgressText() const;
    float UpgradeProgress() const;
    int32 GetOfferLevel() const;
    EJTSBMUpgrade GetOfferedUpgrade(int32 ChoiceIndex) const;
    float CapacitySeconds() const;
    int32 GetCrewSize() const { return FMath::Clamp(CrewSize, 1, 4); }
    int32 MediumCapacityLevel() const { return 4 + GetCrewSize(); }
    int32 FullCapacityLevel() const { return 8 + 2 * GetCrewSize(); }
    int32 MediumCapacityPicks() const { return MediumCapacityLevel() - 2; }
    int32 FullCapacityPicks() const { return FullCapacityLevel() - 3; }
    int32 AppliedUpgradeCount() const { return FMath::Max(0, Level - PendingOffers.Num()); }
    bool UpdateCrewSize(int32 Players);
    void RefreshCapacityUnlocks();
    float UnlockedCapacityRatio() const;
    float UnlockedCapacitySeconds() const { return CapacitySeconds() * UnlockedCapacityRatio(); }
    void ConsumeFuel(float ElapsedSeconds);
    float ChargePerKilogram() const;
    float BatchChargeBonusPerKilogram() const;
    float DrainPerSecond() const;
    int32 AverageBlockGrams() const;
    TStaticArray<int32, 4> ExcavationChances() const;
    int32 RollExcavationYield(int32 Percentile) const;
    int32 ExcavationFrequency(int32 AddedRanks = 0) const;
    FText GetExcavationOddsText() const;
    float TurnerSpeedBonus() const;
    float ReserveRatio() const;
    float RemainingRuntime() const;
    bool HasFuel() const { return ReserveSeconds > 0.f; }
    bool HasIgnitionCharge() const;
    bool CanIgnite() const;
    EJTSBMLightingTier LightingTier() const;
    FJTSBMIntakeCue Deposit(int32 Count, FRandomStream& Random);
    void GrantUpgradePoint(FRandomStream& Random);
    bool SelectUpgrade(int32 OfferLevel, int32 ChoiceIndex);
    static FText UpgradeName(EJTSBMUpgrade Upgrade);
    FText UpgradeDescription(EJTSBMUpgrade Upgrade) const;
    static FText FormatTime(float Seconds);
    static FText FormatWeight(int32 Grams);
    static FText FormatIntake(const FJTSBMIntakeCue& Cue);
private:
    void FillOffer(FJTSBMUpgradeOffer& Offer, FRandomStream& Random) const;
    EJTSBMUpgrade GetAvailableYieldUpgrade() const;
    int32 GetOfferWeight(EJTSBMUpgrade Upgrade, int32 OfferLevel) const;
    EJTSBMUpgrade DrawUpgrade(FRandomStream& Random, int32 OfferLevel, TConstArrayView<EJTSBMUpgrade> Excluded) const;
};
