#include "space/UI/JTSBMPanelWidget.h"

#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateNoResource.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
const FLinearColor Ink(.022f, .043f, .058f);
const FLinearColor Surface(.044f, .083f, .105f);
const FLinearColor Cyan(.29f, .88f, .92f);
const FLinearColor White(.90f, .96f, .97f);
const FLinearColor Muted(.57f, .73f, .78f);
const FLinearColor Red(.98f, .24f, .18f);
const FLinearColor Yellow(1.f, .74f, .23f);
const FLinearColor Green(.34f, .90f, .52f);

TSharedRef<STextBlock> Text(int32 Size, const FText& Value = {}, FLinearColor Color = White, bool bBold = false)
{
    return SNew(STextBlock).Text(Value).ColorAndOpacity(Color)
        .Font(FCoreStyle::GetDefaultFontStyle(bBold ? TEXT("Bold") : TEXT("Regular"), Size));
}

const FSlateBrush* WhiteBrush() { return FCoreStyle::Get().GetBrush(TEXT("WhiteBrush")); }
int32 Percent(float Ratio) { return FMath::RoundToInt(Ratio * 100.f); }

const FProgressBarStyle& GaugeStyle()
{
    static const FProgressBarStyle Style = FProgressBarStyle()
        .SetBackgroundImage(FSlateNoResource())
        .SetFillImage(FSlateColorBrush(FLinearColor::White));
    return Style;
}
}

TSharedRef<SWidget> UJTSBMPanelWidget::RebuildWidget()
{
    return SNew(SBorder).BorderImage(WhiteBrush()).BorderBackgroundColor(Ink).Padding(FMargin(27, 20))
    [ SAssignNew(Content, SBox)[ BuildPanel() ] ];
}

void UJTSBMPanelWidget::SetPanel(EJTSBMPanel InPanel)
{
    Panel = InPanel;
    if (Content) Content->SetContent(BuildPanel());
}

TSharedRef<SWidget> UJTSBMPanelWidget::BuildPanel()
{
    Labels.Reset();
    Bars.Reset();
    switch (Panel)
    {
    case EJTSBMPanel::Upgrades: return BuildUpgrades();
    case EJTSBMPanel::Stats: return BuildStats();
    default: return BuildMain();
    }
}

TSharedRef<SWidget> UJTSBMPanelWidget::BuildMain()
{
    Labels = { Text(31, {}, Muted), Text(57, {}, White, true), Text(54, {}, Cyan, true), Text(26, {}, White, true) };
    auto Gauge = SNew(SHorizontalBox);
    const FLinearColor Colors[] = { Red, Yellow, Green };
    const float Widths[] = { .35f, .35f, .30f };
    for (int32 Index = 0; Index < 3; ++Index)
    {
        auto Progress = SNew(SProgressBar).Style(&GaugeStyle()).FillColorAndOpacity(Colors[Index])
            .BorderPadding(FVector2D::ZeroVector).Percent(0.f);
        Bars.Add(Progress);
        Gauge->AddSlot().FillWidth(Widths[Index]).Padding(0, 0, 4, 0)
        [ SNew(SBorder).BorderImage(WhiteBrush()).BorderBackgroundColor(Colors[Index] * .38f).Padding(0)[ Progress ] ];
    }
    Bars.Add(SNew(SProgressBar).Style(&GaugeStyle()).FillColorAndOpacity(Cyan)
        .BorderPadding(FVector2D::ZeroVector).Percent(0.f));

    return SNew(SVerticalBox)
        + SVerticalBox::Slot().AutoHeight()[ Text(32, NSLOCTEXT("BM", "MainTitle", "BM  /  生物电池"), Cyan, true) ]
        + SVerticalBox::Slot().AutoHeight().Padding(0, 8)[ Labels[0].ToSharedRef() ]
        + SVerticalBox::Slot().AutoHeight()
        [
            SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(1)[ Labels[1].ToSharedRef() ]
            + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12, 0)
            [ Text(24, NSLOCTEXT("BM", "Runtime", "倒计时"), Muted) ]
            + SHorizontalBox::Slot().AutoWidth()[ Labels[2].ToSharedRef() ]
        ]
        + SVerticalBox::Slot().AutoHeight().Padding(0, 9, 0, 2)[ SNew(SBox).HeightOverride(25)[ Gauge ] ]
        + SVerticalBox::Slot().AutoHeight()
        [
            SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(.35f)[ Text(21, NSLOCTEXT("BM", "RedScale", "0%  低储能"), Red) ]
            + SHorizontalBox::Slot().FillWidth(.35f)[ Text(21, NSLOCTEXT("BM", "YellowScale", "35%  可启动"), Yellow) ]
            + SHorizontalBox::Slot().FillWidth(.30f)[ Text(21, NSLOCTEXT("BM", "GreenScale", "70%  储能充足"), Green) ]
        ]
        + SVerticalBox::Slot().AutoHeight().Padding(0, 13, 0, 6)[ Labels[3].ToSharedRef() ]
        + SVerticalBox::Slot().AutoHeight()
        [ SNew(SBox).HeightOverride(16)[ SNew(SBorder).BorderImage(WhiteBrush()).BorderBackgroundColor(Ink * .5f)
            .Padding(0)[ Bars[3].ToSharedRef() ] ] ];
}

TSharedRef<SWidget> UJTSBMPanelWidget::BuildUpgrades()
{
    Labels.Add(Text(27, {}, Muted));
    auto Cards = SNew(SHorizontalBox);
    for (int32 Index = 0; Index < 3; ++Index)
    {
        auto Title = Text(34, {}, White, true);
        auto Detail = Text(22, {}, Cyan);
        Detail->SetAutoWrapText(true);
        Labels.Add(Title);
        Labels.Add(Detail);
        Cards->AddSlot().FillWidth(1).Padding(0, 0, 8, 0)
        [
            SNew(SBorder).BorderImage(WhiteBrush()).BorderBackgroundColor(Surface).Padding(FMargin(15, 14))
            [
                SNew(SVerticalBox)
                + SVerticalBox::Slot().AutoHeight()[ Text(28, FText::AsNumber(Index + 1), Yellow, true) ]
                + SVerticalBox::Slot().AutoHeight().Padding(0, 14, 0, 8)[ Title ]
                + SVerticalBox::Slot().FillHeight(1)[ Detail ]
                + SVerticalBox::Slot().AutoHeight()[ Text(24, FText::FromString(TEXT("[E]")), Muted, true) ]
            ]
        ];
    }
    return SNew(SVerticalBox)
        + SVerticalBox::Slot().AutoHeight()[ Text(32, NSLOCTEXT("BM", "UpgradesTitle", "团队升级"), Cyan, true) ]
        + SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 14)[ Labels[0].ToSharedRef() ]
        + SVerticalBox::Slot().FillHeight(1)[ Cards ];
}

TSharedRef<SWidget> UJTSBMPanelWidget::BuildStats()
{
    Labels = { Text(27, {}, White), Text(27, {}, White), Text(24, {}, Cyan), Text(24, {}, Cyan) };
    return SNew(SVerticalBox)
        + SVerticalBox::Slot().AutoHeight()[ Text(32, NSLOCTEXT("BM", "StatsTitle", "团队状态"), Cyan, true) ]
        + SVerticalBox::Slot().AutoHeight().Padding(0, 14, 0, 7)
        [
            SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(1)[ Labels[0].ToSharedRef() ]
            + SHorizontalBox::Slot().FillWidth(1)[ Labels[1].ToSharedRef() ]
        ]
        + SVerticalBox::Slot().AutoHeight().Padding(0, 9)[ Text(23, NSLOCTEXT("BM", "Stacks", "已获得的升级"), Muted) ]
        + SVerticalBox::Slot().AutoHeight()
        [
            SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(1)[ Labels[2].ToSharedRef() ]
            + SHorizontalBox::Slot().FillWidth(1)[ Labels[3].ToSharedRef() ]
        ];
}

void UJTSBMPanelWidget::Refresh(const FJTSBMBatteryState& Battery, bool bSolarPower, bool bWarningPhase)
{
    if (Labels.IsEmpty()) return;
    if (Panel == EJTSBMPanel::Main)
    {
        const float Ratio = Battery.ReserveRatio();
        const bool bLow = Battery.bPowered && Ratio < Battery.IgnitionRatio;
        Labels[0]->SetText(!bSolarPower ? NSLOCTEXT("BM", "NoSolar", "等待地表太阳能供电") : Battery.bPowered
            ? (bLow ? NSLOCTEXT("BM", "PowerLow", "地下供电运行中 · 低电量") : NSLOCTEXT("BM", "Running", "地下供电运行中"))
            : (Battery.CanIgnite() ? NSLOCTEXT("BM", "Ready", "准备就绪 · [E] 启动供电")
                : NSLOCTEXT("BM", "Standby", "待机 · 需跨过 35% 黄线")));
        Labels[1]->SetText(FText::Format(NSLOCTEXT("BM", "Percent", "{0}%"), Percent(Ratio)));
        Labels[1]->SetColorAndOpacity(bLow && bWarningPhase ? Red : White);
        Labels[2]->SetText(FJTSBMBatteryState::FormatTime(Battery.bPowered ? Battery.RemainingRuntime() : 0.f));
        Labels[3]->SetText(FText::Format(NSLOCTEXT("BM", "XP", "Lv.{0}   ·   XP {1}/{2}    【待选 {3}】"),
            Battery.Level, Battery.XP, Battery.NextLevelXP(), Battery.PendingOffers.Num()));
        const float Edges[] = {0.f, Battery.IgnitionRatio, Battery.HighReserveRatio, 1.f};
        for (int32 Index = 0; Index < 3; ++Index)
            Bars[Index]->SetPercent(FMath::Clamp((Ratio - Edges[Index]) / (Edges[Index + 1] - Edges[Index]), 0.f, 1.f));
        Bars[0]->SetFillColorAndOpacity(bLow && bWarningPhase ? FLinearColor(1.f, .08f, .04f) : Red);
        Bars[3]->SetPercent(float(Battery.XP) / Battery.NextLevelXP());
    }
    else if (Panel == EJTSBMPanel::Upgrades)
    {
        Labels[0]->SetText(Battery.PendingOffers.IsEmpty() ? NSLOCTEXT("BM", "WaitingForXP", "投料以解锁下一次选择")
            : FText::Format(NSLOCTEXT("BM", "ChooseOne", "Lv.{0}  ·  选择一项    【待选 {1}】"),
                Battery.GetOfferLevel(), Battery.PendingOffers.Num()));
        for (int32 Index = 0; Index < 3; ++Index)
        {
            const bool bHasChoice = !Battery.PendingOffers.IsEmpty() && Battery.PendingOffers[0].Choices.IsValidIndex(Index);
            const auto Choice = bHasChoice ? Battery.PendingOffers[0].Choices[Index] : EJTSBMUpgrade::Count;
            Labels[1 + Index * 2]->SetText(bHasChoice ? FJTSBMBatteryState::UpgradeName(Choice) : FText::FromString(TEXT("—")));
            Labels[2 + Index * 2]->SetText(FJTSBMBatteryState::UpgradeDescription(Choice));
        }
    }
    else
    {
        Labels[0]->SetText(FText::Format(NSLOCTEXT("BM", "YieldStats", "额外掉落  +{0}%\n推行速度  +{1}%\n投料暴击  {2}%"),
            Percent(Battery.ExtraDropChance()), Percent(Battery.TurnerSpeedMultiplier() - 1.f), Percent(Battery.CritChance())));
        FNumberFormattingOptions Format;
        Format.SetMaximumFractionalDigits(2);
        Labels[1]->SetText(FText::Format(NSLOCTEXT("BM", "PowerStats", "单块储能  +{0}s\n消耗速率  {1}/s\n容量上限  {2}"),
            FText::AsNumber(Battery.ChargePerItem(), &Format), FText::AsNumber(Battery.DrainPerSecond(), &Format),
            FJTSBMBatteryState::FormatTime(Battery.CapacitySeconds())));
        TArray<FString> Stacks;
        for (int32 Index = 0; Index < int32(EJTSBMUpgrade::Count); ++Index)
        {
            const auto Upgrade = EJTSBMUpgrade(Index);
            const int32 Count = Battery.GetStacks(Upgrade);
            if (Count <= 0) continue;
            const FText StackLabel = FText::Format(NSLOCTEXT("BM", "UpgradeStack", "{0} ×{1}"),
                FJTSBMBatteryState::UpgradeName(Upgrade), Count);
            Stacks.Add(Upgrade == EJTSBMUpgrade::DrainRate
                ? FText::Format(NSLOCTEXT("BM", "DrainStack", "{0} (−{1}%耗电)"), StackLabel,
                    Percent(1.f - Battery.DrainPerSecond())).ToString()
                : StackLabel.ToString());
        }
        if (Stacks.IsEmpty()) Stacks.Add(NSLOCTEXT("BM", "NoStacks", "尚未选择升级").ToString());
        const int32 LeftCount = (Stacks.Num() + 1) / 2;
        Labels[2]->SetText(FText::FromString(FString::Join(TArrayView<FString>(Stacks.GetData(), LeftCount), TEXT("\n"))));
        Labels[3]->SetText(FText::FromString(FString::Join(TArrayView<FString>(Stacks.GetData() + LeftCount, Stacks.Num() - LeftCount), TEXT("\n"))));
    }
}
