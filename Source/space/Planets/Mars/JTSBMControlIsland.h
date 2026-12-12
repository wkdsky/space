#pragma once

#include "CoreMinimal.h"
#include "space/Core/JTSBMBatteryState.h"
#include "space/Planets/Mars/JTSMarsBioDevices.h"
#include "JTSBMControlIsland.generated.h"

class UWidgetComponent;
class UMaterialInstanceDynamic;
class UJTSExpeditionSubsystem;
class AJTSB3ModuleButton;

UCLASS(Blueprintable)
class SPACE_API AJTSBMControlIsland : public AActor
{
    GENERATED_BODY()

public:
    AJTSBMControlIsland();

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="BM") TArray<TObjectPtr<UWidgetComponent>> MainScreens;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="BM") TObjectPtr<UWidgetComponent> UpgradeScreen;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="BM") TObjectPtr<UWidgetComponent> StandbyScreen;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="BM", meta=(DeprecatedProperty, DeprecationMessage="Use MainScreens or UpgradeScreen")) TObjectPtr<UWidgetComponent> StatsScreen;
    UPROPERTY(EditDefaultsOnly, Category="BM|Presentation") FName CorePresentationTag;
    UPROPERTY(EditInstanceOnly, Category="BM|Presentation") TArray<TObjectPtr<AJTSB3ModuleButton>> B3ExchangeButtons;

    UFUNCTION(BlueprintPure, Category="BM") FJTSBMBatteryState GetBattery() const;
    UFUNCTION(BlueprintPure, Category="BM") float GetReserveRatio() const { return GetBattery().ReserveRatio(); }
    UFUNCTION(BlueprintPure, Category="BM") float GetCountdownSeconds() const;
    UFUNCTION(BlueprintPure, Category="BM") bool HasSolarPower() const;

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(EEndPlayReason::Type Reason) override;

private:
    void AdvanceBattery();
    void RefreshPanels();
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> CoreGlow;
    FTimerHandle BatteryTimer;
    FTimerHandle ScreenTimer;
};

UCLASS(Blueprintable)
class SPACE_API AJTSBMPanelButton : public AJTSMarsInteractableDevice
{
    GENERATED_BODY()

public:
    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category="BM") TObjectPtr<AJTSBMControlIsland> Island;
    // A negative index denotes the power button. Otherwise this is the card's left-to-right index.
    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category="BM", meta=(ClampMin="-1", ClampMax="2")) int32 ChoiceIndex = INDEX_NONE;

    virtual bool CanExecuteInteraction_Implementation(APawn* Pawn) const override;
    virtual void Interact_Implementation(APawn* Pawn) override;
    virtual FText GetInteractionLabel_Implementation() const override;
    virtual FText GetInteractionPrompt_Implementation(APawn* Pawn) const override;
    int32 GetOfferLevel() const;
    void Press(APawn* Pawn, int32 SeenOfferLevel);
};
