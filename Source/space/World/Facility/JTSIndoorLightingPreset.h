#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "JTSIndoorLightingPreset.generated.h"

class UCurveFloat;

UENUM(BlueprintType)
enum class EJTSIndoorLightingTier : uint8
{
    Blackout, Low, Medium, High
};

USTRUCT(BlueprintType)
struct SPACE_API FJTSLightingTierConfig
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Main", meta=(ClampMin="0")) float Multiplier = 1.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Main", meta=(ClampMin="1700", ClampMax="12000")) float Kelvin = 5400.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Main") FLinearColor Tint = FLinearColor::White;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Main", meta=(ClampMin="0")) float EmissiveIntensity = 6.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Main", meta=(ClampMin="0")) float IndirectLightingIntensity = 1.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Main", meta=(ClampMin="0")) float VolumetricScattering = 0.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Emergency", meta=(ClampMin="0")) float EmergencyMultiplier = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Emergency", meta=(ClampMin="2200", ClampMax="2600")) float EmergencyKelvin = 2400.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Emergency", meta=(ClampMin="250", ClampMax="400")) float EmergencyRadius = 325.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Emergency", meta=(ClampMin="0")) float EmergencyEmissive = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Emergency") FLinearColor EmergencyTint = FLinearColor(1.f, .46f, .18f);
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Accent", meta=(ClampMin="0")) float AccentMultiplier = .05f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Accent", meta=(ClampMin="0")) float AccentEmissive = .35f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Transition", meta=(ClampMin="0")) float Seconds = .4f;
    /** Normalized time -> progress toward the new state, including any power cut pulses. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Transition") TObjectPtr<UCurveFloat> TransitionCurve;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Transition") bool bFlicker = false;
    float Progress(float Elapsed) const;
};

UCLASS(BlueprintType)
class SPACE_API UJTSIndoorLightingPreset : public UPrimaryDataAsset
{
    GENERATED_BODY()
public:
    UJTSIndoorLightingPreset();
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tiers") FJTSLightingTierConfig Blackout;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tiers") FJTSLightingTierConfig Low;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tiers") FJTSLightingTierConfig Medium;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Tiers") FJTSLightingTierConfig High;

    UFUNCTION(BlueprintPure, Category="Lighting")
    FJTSLightingTierConfig GetTier(EJTSIndoorLightingTier Tier) const;
};
