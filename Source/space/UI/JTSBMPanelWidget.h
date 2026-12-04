#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "space/Core/JTSBMBatteryState.h"
#include "JTSBMPanelWidget.generated.h"

class SProgressBar;
class STextBlock;
class SBox;
class SJTSPowerReserveGauge;

enum class EJTSBMPanel : uint8 { Main, Upgrades, Stats };

UCLASS()
class SPACE_API UJTSBMPanelWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    void SetPanel(EJTSBMPanel InPanel);
    void Refresh(const FJTSBMBatteryState& Battery, bool bSolarPower, bool bWarningPhase);

protected:
    virtual TSharedRef<SWidget> RebuildWidget() override;

private:
    TSharedRef<SWidget> BuildPanel();
    TSharedRef<SWidget> BuildMain();
    TSharedRef<SWidget> BuildUpgrades();
    TSharedRef<SWidget> BuildStats();
    EJTSBMPanel Panel = EJTSBMPanel::Main;
    TSharedPtr<SBox> Content;
    TSharedPtr<SWidget> UpgradeCards;
    TSharedPtr<SJTSPowerReserveGauge> ChargeGauge;
    TArray<TSharedPtr<STextBlock>> Labels;
    TArray<TSharedPtr<SProgressBar>> Bars;
};
