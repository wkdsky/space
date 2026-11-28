#pragma once

#include "CoreMinimal.h"
#include "JTSBMBatteryState.generated.h"

UENUM(BlueprintType)
enum class EJTSBMUpgrade : uint8
{
    ExtraDropChance, TurnerSpeed, CritChance, BatchDepositBonus, DrainRate, Capacity, TurnerShockStun,
    Count UMETA(Hidden)
};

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
    UPROPERTY(BlueprintReadOnly) int32 Multiplier = 1;
};

USTRUCT(BlueprintType)
struct SPACE_API FJTSBMBatteryState
{
    GENERATED_BODY()

    static constexpr float IgnitionRatio = .35f;
    static constexpr float HighReserveRatio = .70f;

    UPROPERTY(BlueprintReadOnly) float ReserveSeconds = 0.f;
    UPROPERTY(BlueprintReadOnly) bool bPowered = false;
    UPROPERTY(BlueprintReadOnly) int32 Level = 0;
    UPROPERTY(BlueprintReadOnly) int32 XP = 0;
    UPROPERTY(BlueprintReadOnly) TArray<FJTSBMUpgradeOffer> PendingOffers;
    UPROPERTY(BlueprintReadOnly) TArray<int32> UpgradeStacks;

    int32 GetStacks(EJTSBMUpgrade Upgrade) const;
    int32 NextLevelXP() const;
    int32 GetOfferLevel() const;
    float CapacitySeconds() const;
    float ChargePerItem() const;
    float DrainPerSecond() const;
    float CritChance() const;
    float ExtraDropChance() const;
    float TurnerSpeedMultiplier() const;
    float ReserveRatio() const;
    float RemainingRuntime() const;
    bool CanIgnite() const;
    FJTSBMIntakeCue Deposit(int32 Count, FRandomStream& Random);
    bool SelectUpgrade(int32 OfferLevel, int32 ChoiceIndex);
    static FText UpgradeName(EJTSBMUpgrade Upgrade);
    static FText UpgradeDescription(EJTSBMUpgrade Upgrade);
    static FText FormatTime(float Seconds);
    static FText FormatIntake(const FJTSBMIntakeCue& Cue);
};
