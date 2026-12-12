#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "space/Core/JTSBMBatteryState.h"
#include "JTSBMPanelWidget.generated.h"

class SProgressBar;
class STextBlock;
class SBox;
class SJTSPowerReserveGauge;
class AJTSB3ModuleButton;
struct FJTSBMRecyclerState;

enum class EJTSBMPanel : uint8 { Main, Upgrades, Stats, Recycler, Standby, B3Exchange };

UCLASS()
class SPACE_API UJTSBMPanelWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    void SetPanel(EJTSBMPanel InPanel);
    void SetB3Exchange(const TArray<TObjectPtr<AJTSB3ModuleButton>>& Buttons);
    void Refresh(const FJTSBMBatteryState& Battery, bool bSolarPower, bool bWarningPhase);
    void RefreshRecycler(const FJTSBMRecyclerState& State, float Progress, double ServerTime);

protected:
    virtual TSharedRef<SWidget> RebuildWidget() override;

private:
    TSharedRef<SWidget> BuildPanel();
    TSharedRef<SWidget> BuildMain();
    TSharedRef<SWidget> BuildUpgrades();
    TSharedRef<SWidget> BuildStats();
    TSharedRef<SWidget> BuildRecycler();
    TSharedRef<SWidget> BuildStandby();
    TSharedRef<SWidget> BuildB3Exchange();
    EJTSBMPanel Panel = EJTSBMPanel::Main;
    TSharedPtr<SBox> Content;
    TSharedPtr<SWidget> UpgradeCards;
    TSharedPtr<SJTSPowerReserveGauge> ChargeGauge;
    TArray<TSharedPtr<STextBlock>> Labels;
    TArray<TSharedPtr<SProgressBar>> Bars;
    TArray<TWeakObjectPtr<AJTSB3ModuleButton>> ExchangeButtons;
};
