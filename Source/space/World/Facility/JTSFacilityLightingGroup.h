#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "space/Core/JTSBMBatteryState.h"
#include "JTSFacilityLightingGroup.generated.h"

class AGameStateBase;
class AJTSGameState;
class ALight;
class AStaticMeshActor;
class ULightComponent;
class UJTSFacilityConditionComponent;

USTRUCT(BlueprintType)
struct FJTSFacilityLightBank
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lighting") TArray<TObjectPtr<ALight>> Lights;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lighting") TArray<TObjectPtr<AStaticMeshActor>> Emitters;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lighting", meta=(ClampMin="0")) float StartupDelay = 0.f;
};

USTRUCT()
struct FJTSFacilityLightingState
{
    GENERATED_BODY()

    UPROPERTY() bool bInitialized = false;
    UPROPERTY() EJTSBMLightingTier Tier = EJTSBMLightingTier::Off;
    UPROPERTY() EJTSBMLightingTier PreviousTier = EJTSBMLightingTier::Off;
    UPROPERTY() double TransitionServerTime = -1.;
};

/** Applies replicated facility conditions to a set of map-authored lights. */
UCLASS()
class SPACE_API AJTSFacilityLightingGroup : public AActor
{
    GENERATED_BODY()

public:
    AJTSFacilityLightingGroup();

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Lighting")
    TObjectPtr<UJTSFacilityConditionComponent> Conditions;

    UPROPERTY(EditInstanceOnly, Category="Lighting")
    TArray<TObjectPtr<ALight>> Lights;

    UPROPERTY(EditInstanceOnly, Category="Lighting|Transition") bool bAnimateCircuit = false;
    UPROPERTY(EditInstanceOnly, Category="Lighting|Transition") TArray<FJTSFacilityLightBank> MainBanks;
    UPROPERTY(EditInstanceOnly, Category="Lighting|Transition") FJTSFacilityLightBank EmergencyBank;
    UPROPERTY(EditInstanceOnly, Category="Lighting|Transition", meta=(ClampMin="0")) float MainRiseSeconds = .18f;
    UPROPERTY(EditInstanceOnly, Category="Lighting|Transition", meta=(ClampMin="0")) float BlackoutSeconds = .22f;
    UPROPERTY(EditInstanceOnly, Category="Lighting|Transition", meta=(ClampMin="0")) float EmergencyRiseSeconds = .20f;
    UPROPERTY(EditInstanceOnly, Category="Lighting|Transition", meta=(ClampMin="0", ClampMax="35")) int32 EmissivePowerDataIndex = 0;
    UPROPERTY(EditInstanceOnly, Category="Lighting|Charge Tiers") bool bUseBMBatteryLightingTiers = false;
    // Authored subset of the main banks. Its lights and matching emitters come online at medium power.
    UPROPERTY(EditInstanceOnly, Category="Lighting|Charge Tiers") FJTSFacilityLightBank MediumPowerFixtures;
    // X controls the main fixtures. Y controls the fixtures that join at medium power.
    UPROPERTY(EditInstanceOnly, Category="Lighting|Charge Tiers") FVector2D LowPowerBrightness = FVector2D(.22, 0.);
    UPROPERTY(EditInstanceOnly, Category="Lighting|Charge Tiers") FVector2D MediumPowerBrightness = FVector2D(.60, .22);
    UPROPERTY(EditInstanceOnly, Category="Lighting|Charge Tiers", meta=(ClampMin="0", ClampMax="1")) float FullPowerBrightness = 1.f;
    UPROPERTY(EditInstanceOnly, Category="Lighting|Transition", meta=(ClampMin="0", ClampMax="1")) float EmergencyBrightness = 1.f;

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(EEndPlayReason::Type Reason) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
    void BindGameState(AGameStateBase* NewState);
    void InitializeCircuit();
    EJTSBMLightingTier ResolveLightingTier() const;
    FVector2f GetBrightness(EJTSBMLightingTier Tier) const;
    void CacheBank(const FJTSFacilityLightBank& Bank);
    void ApplyBank(const FJTSFacilityLightBank& Bank, float Fraction, float DeferredFraction);
    UFUNCTION() void RefreshLights();
    UFUNCTION() void PresentCircuit();

    UPROPERTY(ReplicatedUsing=PresentCircuit) FJTSFacilityLightingState CircuitState;
    FJTSFacilityLightingState ClientBatteryPresentation;
    TWeakObjectPtr<AJTSGameState> GameState;
    TMap<TWeakObjectPtr<ULightComponent>, float> RatedIntensities;
    FTimerHandle InitializationTimer;
    FTimerHandle TransitionTimer;
    bool bPresentationReady = false;
};
