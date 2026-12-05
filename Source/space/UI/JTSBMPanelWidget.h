#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "space/Core/JTSBMBatteryState.h"
#include "JTSBMPanelWidget.generated.h"

class SProgressBar;
class STextBlock;
class SBox;
class SJTSPowerReserveGauge;
struct FJTSBMRecyclerState;

enum class EJTSBMPanel : uint8 { Main, Upgrades, Stats, Recycler, Standby };

UCLASS()
class SPACE_API UJTSBMPanelWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    void SetPanel(EJTSBMPanel InPanel);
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
    EJTSBMPanel Panel = EJTSBMPanel::Main;
    TSharedPtr<SBox> Content;
    TSharedPtr<SWidget> UpgradeCards;
    TSharedPtr<SJTSPowerReserveGauge> ChargeGauge;
    TArray<TSharedPtr<STextBlock>> Labels;
    TArray<TSharedPtr<SProgressBar>> Bars;
};
