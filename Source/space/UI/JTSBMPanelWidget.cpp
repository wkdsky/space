#include "space/UI/JTSBMPanelWidget.h"

#include "space/Components/JTSInventoryComponent.h"
#include "space/Components/JTSDiscoveryComponent.h"
#include "Kismet/GameplayStatics.h"
#include "space/Core/JTSBMRecyclerState.h"
#include "space/Core/JTSGameState.h"
#include "space/Planets/Mars/JTSB3Heating.h"
#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateNoResource.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Widgets/SLeafWidget.h"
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
constexpr int32 RecyclerRows = 5;

TSharedRef<STextBlock> Text(int32 Size, const FText& Value = {}, FLinearColor Color = White, bool bBold = false)
{
    return SNew(STextBlock).Text(Value).ColorAndOpacity(Color)
        .Font(FCoreStyle::GetDefaultFontStyle(bBold ? TEXT("Bold") : TEXT("Regular"), Size));
}

const FSlateBrush* WhiteBrush() { return FCoreStyle::Get().GetBrush(TEXT("WhiteBrush")); }
int32 Percent(float Ratio) { return FMath::RoundToInt(Ratio * 100.f); }
using FBattery = FJTSBMBatteryState;

const FProgressBarStyle& GaugeStyle()
{
    static const FProgressBarStyle Style = FProgressBarStyle()
        .SetBackgroundImage(FSlateNoResource())
        .SetFillImage(FSlateColorBrush(FLinearColor::White));
    return Style;
}
}

class SJTSPowerReserveGauge : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SJTSPowerReserveGauge) {}
    SLATE_END_ARGS()

    void Construct(const FArguments&) {}

    void SetReserve(float InCharge, float InCapacity, int32 InMediumLevel, int32 InFullLevel, const FBattery& Source)
    {
        if (Charge == InCharge && Capacity == InCapacity && MediumLevel == InMediumLevel && FullLevel == InFullLevel
            && MediumAt == Source.MediumThreshold() && FullAt == Source.FullThreshold()) return;
        MediumAt = Source.MediumThreshold();
        FullAt = Source.FullThreshold();
        Charge = InCharge;
        Capacity = InCapacity;
        MediumLevel = InMediumLevel;
        FullLevel = InFullLevel;
        Invalidate(EInvalidateWidgetReason::Paint);
    }

    virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(900, 185); }

    virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&,
        FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle&, bool) const override
    {
        constexpr float Top = 48.f;
        constexpr float Bottom = 104.f;
        constexpr float Inset = 8.f;
        const float Width = FMath::Max(1.f, float(Geometry.GetLocalSize().X) - 2.f * Inset);
        const auto X = [Width](float Fraction) { return Inset + Width * Fraction; };
        const auto Box = [&](int32 Offset, float Left, float Y, float W, float H, const FLinearColor& Tint)
        {
            if (W <= 0.f) return;
            FSlateDrawElement::MakeBox(Elements, Layer + Offset,
                Geometry.ToPaintGeometry(FVector2D(W, H), FSlateLayoutTransform(FVector2D(Left, Y))),
                WhiteBrush(), ESlateDrawEffect::None, Tint);
        };
        const auto Caption = [&](float Fraction, float Y, const FText& Value, const FLinearColor& Tint)
        {
            const auto Font = FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 30);
            const FVector2D Size = FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Value, Font);
            const double Left = FMath::Clamp(double(X(Fraction)) - Size.X * .5, 0., FMath::Max(0., Geometry.GetLocalSize().X - Size.X));
            FSlateDrawElement::MakeText(Elements, Layer + 3,
                Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(FVector2D(Left, Y))), Value, Font, ESlateDrawEffect::None, Tint);
        };
        const auto BandTint = [this](float Fraction)
        {
            if (Fraction >= FullAt && Capacity >= 1.f) return Green;
            return Fraction >= MediumAt ? Cyan : Yellow;
        };

        Box(0, X(0.f), Top - 2.f, Width, Bottom - Top + 4.f, Surface);
        Box(1, X(0.f), Top - 2.f, Width * Capacity, 2.f, Muted);
        Box(1, X(0.f), Bottom, Width * Capacity, 2.f, Muted);
        constexpr int32 CellCount = 40;
        for (int32 Index = 0; Index < CellCount; ++Index)
        {
            const float Start = float(Index) / CellCount;
            const float CellWidth = Width / CellCount - 2.f;
            const bool bUnlocked = Start < Capacity;
            const auto Tint = Charge < FBattery::IgnitionRatio ? Red : BandTint(Start);
            Box(1, X(Start) + 1.f, Top + 4.f, CellWidth, Bottom - Top - 8.f,
                bUnlocked ? FLinearColor(.11f, .19f, .22f) : FLinearColor(.039f, .059f, .070f));
            Box(2, X(Start) + 1.f, Top + 4.f, FMath::Min(CellWidth, Width * (Charge - Start)), Bottom - Top - 8.f,
                Tint * FLinearColor(.68f, .75f, .79f, 1.f));
            if (!bUnlocked && Index % 2 == 0)
                Box(2, X(Start) + 1.f, Bottom - 13.f, CellWidth, 4.f, FLinearColor(.15f, .22f, .25f));
        }

        const auto Threshold = [&](float At, const FText& Label, const FLinearColor& Tint)
        {
            const auto DisplayTint = At <= Capacity ? Tint : Muted * FLinearColor(.60f, .60f, .60f, 1.f);
            Box(3, X(At) - 2.f, 37.f, 4.f, Bottom - 35.f, DisplayTint);
            Caption(At, 1.f, FText::Format(NSLOCTEXT("BM", "LightingThreshold", "{0}% {1}"), Percent(At), Label), DisplayTint);
        };
        Threshold(FBattery::IgnitionRatio, NSLOCTEXT("BM", "IgnitionThreshold", "启动"), Yellow);
        Threshold(MediumAt, NSLOCTEXT("BM", "MediumLightAccessThreshold", "中亮 · 权限"), Cyan);
        Threshold(FullAt, NSLOCTEXT("BM", "FullLightThreshold", "全亮"), Green);

        const auto CapacityBoundary = [&](float At, int32 UnlockLevel)
        {
            const auto Tint = Capacity == At ? White : Muted;
            Box(3, X(At) - 2.f, Bottom - 2.f, 4.f, 12.f, Tint);
            const FText Label = UnlockLevel > 0 && At <= Capacity
                ? FText::Format(NSLOCTEXT("BM", "CapacityBoundaryUnlocked", "{0}%  ·  已解锁"), Percent(At))
                : FText::Format(NSLOCTEXT("BM", "CapacityBoundary", "{0}%  ·  Lv.{1}"), Percent(At), UnlockLevel);
            const bool bLower = At == FBattery::MediumCapacityRatio;
            if (bLower) Box(3, X(At) - 1.f, Bottom + 8.f, 2.f, 38.f, Tint);
            Caption(At, bLower ? 149.f : 115.f, Label, Tint);
        };
        Caption(0.f, 115.f, NSLOCTEXT("BM", "ZeroCapacityMark", "0%"), Muted);
        CapacityBoundary(FBattery::StartingCapacityRatio, 0);
        CapacityBoundary(FBattery::MediumCapacityRatio, MediumLevel);
        CapacityBoundary(1.f, FullLevel);
        if (Charge > 0.f) Box(4, X(Charge) - 2.f, Top + 3.f, 4.f, Bottom - Top - 6.f, White);
        return Layer + 4;
    }

private:
    float MediumAt = FBattery::MediumLightingRatio, FullAt = FBattery::FullLightingRatio;
    float Charge = 0.f;
    float Capacity = FBattery::StartingCapacityRatio;
    int32 MediumLevel = FBattery().MediumCapacityLevel();
    int32 FullLevel = FBattery().FullCapacityLevel();
};

TSharedRef<SWidget> UJTSBMPanelWidget::RebuildWidget()
{
    return SNew(SBorder).BorderImage(WhiteBrush()).BorderBackgroundColor(Ink).Padding(FMargin(42, 35))
    [ SAssignNew(Content, SBox)[ BuildPanel() ] ];
}

void UJTSBMPanelWidget::SetPanel(EJTSBMPanel InPanel)
{
    Panel = InPanel;
    if (Content) Content->SetContent(BuildPanel());
}

void UJTSBMPanelWidget::SetB3Exchange(const TArray<TObjectPtr<AJTSB3ModuleButton>>& Buttons)
{
    ExchangeButtons.Reset(Buttons.Num());
    for (AJTSB3ModuleButton* Button : Buttons)
        if (IsValid(Button)) ExchangeButtons.Add(Button);
    SetPanel(EJTSBMPanel::B3Exchange);
}

TSharedRef<SWidget> UJTSBMPanelWidget::BuildPanel()
{
    Labels.Reset();
    Bars.Reset();
    UpgradeCards.Reset();
    ChargeGauge.Reset();
    switch (Panel)
    {
    case EJTSBMPanel::Upgrades: return BuildUpgrades();
    case EJTSBMPanel::Stats: return BuildStats();
    case EJTSBMPanel::Recycler: return BuildRecycler();
    case EJTSBMPanel::Standby: return BuildStandby();
    case EJTSBMPanel::B3Exchange: return BuildB3Exchange();
    default: return BuildMain();
    }
}

TSharedRef<SWidget> UJTSBMPanelWidget::BuildRecycler()
{
    auto Body = SNew(SVerticalBox);
    auto Active = Text(42, NSLOCTEXT("BM", "RecyclerIdle", "等待投料"), White, true);
    auto Output = Text(34, FText::GetEmpty(), Cyan, true);
    auto Wait = Text(30, FText::GetEmpty(), Muted, true);
    auto Bar = SNew(SProgressBar).Style(&GaugeStyle()).FillColorAndOpacity(Green);
    Labels.Append({Active, Output, Wait});
    Bars.Add(Bar);

    Body->AddSlot().AutoHeight().Padding(0, 0, 0, 12)
    [
        SNew(SHorizontalBox)
        + SHorizontalBox::Slot().FillWidth(1)[Text(39, NSLOCTEXT("BM", "RecyclerName", "生物回收装置"), Green, true)]
        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Output]
    ];
    Body->AddSlot().AutoHeight().Padding(0, 0, 0, 15)
    [
        SNew(SBorder).BorderImage(WhiteBrush()).BorderBackgroundColor(Surface).Padding(FMargin(20, 10))
        [
            SNew(SVerticalBox)
            + SVerticalBox::Slot().AutoHeight()[Active]
            + SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)[SNew(SBox).HeightOverride(12)[Bar]]
        ]
    ];
    Body->AddSlot().AutoHeight().Padding(0, 0, 0, 4)[Wait];
    for (int32 Index = 0; Index < RecyclerRows; ++Index)
    {
        auto Row = Text(30);
        Labels.Add(Row);
        Body->AddSlot().AutoHeight().Padding(0, 0, 0, 2)[Row];
    }
    return Body;
}

TSharedRef<SWidget> UJTSBMPanelWidget::BuildStandby()
{
    return SNew(SBorder).BorderImage(WhiteBrush()).BorderBackgroundColor(Surface)
        .HAlign(HAlign_Center).VAlign(VAlign_Center)
        [Text(46, NSLOCTEXT("BM", "AuxiliaryStandby", "待配置"), Muted, true)];
}

TSharedRef<SWidget> UJTSBMPanelWidget::BuildB3Exchange()
{
    Labels = { Text(32, {}, Cyan), Text(31, {}, White), Text(48, {}, White, true),
        Text(40, {}, Yellow, true), Text(32), Text(30), Text(40, {}, Cyan, true) };
    auto Body = SNew(SVerticalBox);
    for (int I = 0; I < Labels.Num(); ++I)
        Body->AddSlot().FillHeight(I == 2 ? 1.4 : 1).VAlign(VAlign_Center).HAlign(HAlign_Center)[Labels[I].ToSharedRef()];
    return SNew(SBorder).BorderImage(WhiteBrush()).BorderBackgroundColor_Lambda([this]
        { return Labels.IsValidIndex(5) ? Labels[5]->GetColorAndOpacity() : FSlateColor(Cyan); })
        .Padding(5)[SNew(SBorder).BorderImage(WhiteBrush()).BorderBackgroundColor(Ink).Padding(6)[Body]];
}

void UJTSBMPanelWidget::RefreshRecycler(const FJTSBMRecyclerState& State, float Progress, double ServerTime)
{
    if (Panel != EJTSBMPanel::Recycler || Labels.Num() < 3 + RecyclerRows || Bars.IsEmpty()) return;
    const auto Name = [this](const FJTSBMCorpseBatch& Batch)
    {
        return UJTSDiscoveryComponent::CreatureName(this, Batch.Species, Batch.LifeStage, true);
    };
    Labels[0]->SetText(State.Queue.IsEmpty() ? NSLOCTEXT("BM", "RecyclerIdle", "等待投料")
        : FText::Format(NSLOCTEXT("BM", "RecyclerActive", "{0}    {1}%"), Name(State.Queue[0]), Percent(Progress)));
    Bars[0]->SetPercent(Progress);
    Labels[1]->SetText(FText::Format(NSLOCTEXT("BM", "RecyclerOutputs", "食物 {0}   ·   水 {1}"), State.Food, State.Water));

    struct FWaitingRow { FJTSBMCorpseBatch Batch; int64 Count; };
    TArray<FWaitingRow, TInlineAllocator<12>> Waiting;
    int64 Total = 0;
    for (int32 Index = 0; Index < State.Queue.Num(); ++Index)
    {
        const auto& Batch = State.Queue[Index];
        const int32 Count = Batch.Count - (Index == 0 ? 1 : 0);
        if (Count <= 0) continue;
        auto* Row = Waiting.FindByPredicate([&Batch](const auto& Entry) { return Entry.Batch.IsSameKind(Batch); });
        if (Row) Row->Count += Count;
        else Waiting.Add({Batch, Count});
        Total += Count;
    }
    const int32 Pages = FMath::Max(1, FMath::DivideAndRoundUp(Waiting.Num(), RecyclerRows));
    const int32 Page = int32(FMath::Max(0., ServerTime) / 5.) % Pages;
    Labels[2]->SetText(Pages == 1 ? FText::Format(NSLOCTEXT("BM", "RecyclerWaiting", "待处理  {0}"), Total)
        : FText::Format(NSLOCTEXT("BM", "RecyclerWaitingPages", "待处理  {0}    ·    {1}/{2}"), Total, Page + 1, Pages));
    for (int32 Index = 0; Index < RecyclerRows; ++Index)
    {
        const int32 RowIndex = Page * RecyclerRows + Index;
        Labels[3 + Index]->SetText(Waiting.IsValidIndex(RowIndex)
            ? FText::Format(NSLOCTEXT("BM", "RecyclerQueuedCorpse", "{0}  ×{1}"), Name(Waiting[RowIndex].Batch), Waiting[RowIndex].Count)
            : FText::GetEmpty());
    }
}

TSharedRef<SWidget> UJTSBMPanelWidget::BuildMain()
{
    Labels = { Text(40, {}, Muted), Text(132, {}, White, true), Text(72, {}, Cyan, true),
        Text(34, {}, White), Text(35, {}, Cyan, true), Text(32, {}, Cyan), Text(34, {}, White,true), Text(34, {}, Cyan,true) };
    Bars.Add(SNew(SProgressBar).Style(&GaugeStyle()).FillColorAndOpacity(Cyan)
        .BorderPadding(FVector2D::ZeroVector).Percent(0.f));

    return SNew(SVerticalBox)
        + SVerticalBox::Slot().AutoHeight()
        [
            SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(1.f)[ Text(54, NSLOCTEXT("BM", "MainTitle", "BM  /  生物电池"), Cyan, true) ]
            + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[ Labels[4].ToSharedRef() ]
        ]
        + SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)[ Labels[0].ToSharedRef() ]
        + SVerticalBox::Slot().AutoHeight()
        [
            SNew(SHorizontalBox)
            + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 14, 0)
            [ Text(32, NSLOCTEXT("BM", "OutputStrength", "发电强度"), Muted) ]
            + SHorizontalBox::Slot().FillWidth(1)[ Labels[1].ToSharedRef() ]
            + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12, 0)
            [ Text(32, NSLOCTEXT("BM", "Runtime", "可供电时长"), Muted) ]
            + SHorizontalBox::Slot().AutoWidth()[ Labels[2].ToSharedRef() ]
        ]
        + SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 3)[ SAssignNew(ChargeGauge, SJTSPowerReserveGauge) ]
        + SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)[ Labels[5].ToSharedRef() ]
        + SVerticalBox::Slot().AutoHeight()[ Labels[6].ToSharedRef() ]
        + SVerticalBox::Slot().AutoHeight()[ Labels[7].ToSharedRef() ]
        + SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 6)[ Labels[3].ToSharedRef() ]
        + SVerticalBox::Slot().AutoHeight()
        [ SNew(SBox).HeightOverride(28)[ SNew(SBorder).BorderImage(WhiteBrush()).BorderBackgroundColor(Ink * .5f)
            .Padding(0)[ Bars[0].ToSharedRef() ] ] ];
}

TSharedRef<SWidget> UJTSBMPanelWidget::BuildUpgrades()
{
    Labels.Add(Text(46, {}, White));
    auto Cards = SNew(SHorizontalBox);
    UpgradeCards = Cards;
    Bars.Add(SNew(SProgressBar).Style(&GaugeStyle()).FillColorAndOpacity(Cyan)
        .BorderPadding(FVector2D::ZeroVector));
    for (int32 Index = 0; Index < 3; ++Index)
    {
        auto Title = Text(45, {}, White, true);
        Title->SetAutoWrapText(true);
        auto Detail = Text(34, {}, Cyan);
        Detail->SetAutoWrapText(true);
        Labels.Add(Title);
        Labels.Add(Detail);
        Cards->AddSlot().FillWidth(1).Padding(0, 0, 8, 0)
        [
            SNew(SBorder).BorderImage(WhiteBrush()).BorderBackgroundColor(Surface).Padding(FMargin(26, 25))
            [
                SNew(SVerticalBox)
                + SVerticalBox::Slot().AutoHeight()[ Text(48, FText::AsNumber(Index + 1), Yellow, true) ]
                + SVerticalBox::Slot().AutoHeight().Padding(0, 14, 0, 8)[ Title ]
                + SVerticalBox::Slot().FillHeight(1)[ Detail ]
                + SVerticalBox::Slot().AutoHeight()[ Text(37, FText::FromString(TEXT("[E]")), Muted, true) ]
            ]
        ];
    }
    return SNew(SVerticalBox)
        + SVerticalBox::Slot().AutoHeight()[ Text(57, NSLOCTEXT("BM", "UpgradesTitle", "团队升级"), Cyan, true) ]
        + SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 14)[ Labels[0].ToSharedRef() ]
        + SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 16)
        [ SNew(SBox).HeightOverride(16)[ SNew(SBorder).BorderImage(WhiteBrush()).BorderBackgroundColor(Surface)
            .Padding(0)[ Bars[0].ToSharedRef() ] ] ]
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
    const auto* State = GetWorld() ? GetWorld()->GetGameState<AJTSGameState>() : nullptr;
    const bool bHasPlan = State && State->FacilityFlagIds.Contains(Battery.BasePlanFlag());
    if (Panel == EJTSBMPanel::B3Exchange)
    {
        const int I = Battery.IsListed(Battery.ShopCursorIndex, bHasPlan) ? Battery.ShopCursorIndex : 0;
        int32 OwnedCount = 0;
        for (int32 Index = 0; Index < Battery.ProductCount; ++Index)
            OwnedCount += Battery.IsListed(Index, bHasPlan) && Battery.Owns(Index);
        const auto* Pawn = UGameplayStatics::GetPlayerPawn(this,0);
        const auto* Inv = Pawn ? Pawn->FindComponentByClass<UJTSInventoryComponent>() : nullptr;
        const auto Error = Battery.PurchaseError(I,Inv && Inv->GetItemCount(EJTSItemId::WormKingPheromone) > 0, bHasPlan);
        auto After = Battery;
        const bool Affordable = After.Purchase(I,true,bHasPlan);
        const bool Low = After.ReserveRatio() < After.MediumThreshold();
        const bool Owned = Battery.Owns(I);
        const bool Short = Battery.PoolKg() < Battery.Price(I);
        const auto Color = Owned ? Green : !Error.IsEmpty() ? (Short ? Muted : Red)
            : !After.HasFuel() ? Red : Low || I==9 ? Yellow : Cyan;
        Labels[0]->SetText(FText::FromString(FString::Printf(TEXT("物资 %.2f kg    电量 %d%%    续航 +%s"),
            Battery.PoolKg(), Percent(Battery.ReserveRatio()), *Battery.FormatTime(Battery.OverflowRuntime()).ToString())));
        Labels[1]->SetText(FText::FromString(FString::Printf(TEXT("已购 %d / %d       %s       %02d / %02d"),
            OwnedCount, Battery.ShopCount(bHasPlan),
            Battery.bWormKingDefeated ? TEXT("◆ 蠕王信息密钥已开放") : TEXT("通讯器模块"), Battery.ShopPosition(I,bHasPlan), Battery.ShopCount(bHasPlan))));
        Labels[1]->SetColorAndOpacity(Battery.bWormKingDefeated ? Yellow : Cyan);
        Labels[2]->SetText(Battery.Product(I));
        Labels[3]->SetColorAndOpacity(Short && !Owned ? Muted : Yellow);
        Labels[3]->SetText(FText::FromString(FString::Printf(TEXT("%d kg%s"),Battery.Price(I), I==9 ? TEXT("  +  蠕王信息素 ×1") : TEXT(""))));
        Labels[4]->SetText(Affordable ? FText::FromString(FString::Printf(TEXT("购买后    续航 +%s    电量 %d%%"),
            *Battery.FormatTime(After.OverflowRuntime()).ToString(), Percent(After.ReserveRatio()))) : FText::GetEmpty());
        Labels[5]->SetColorAndOpacity(Color);
        Labels[5]->SetText(!Error.IsEmpty() ? Error : FText::FromString(!After.HasFuel() ? TEXT("警告 · 购买后断电")
            : Low ? TEXT("注意 · 购买后电量低于中亮门槛") : TEXT("可兑换 · 全队共享")));
        Labels[6]->SetText(FText::FromString(TEXT("<                 OK                 >")));
        return;
    }
    if (Panel == EJTSBMPanel::Main)
    {
        const float Ratio = Battery.ReserveRatio();
        const float Capacity = Battery.UnlockedCapacityRatio();
        const auto Tier = Battery.LightingTier();
        const bool bNearCutoff = Battery.bPowered && Battery.RemainingRuntime() < 10.f;
        FText Status = FText::Format(NSLOCTEXT("BM", "StandbyThreshold", "待机 · 投料达到 {0}% 自动供电"), Percent(Battery.IgnitionRatio));
        if (!bSolarPower) Status = NSLOCTEXT("BM", "NoSolar", "等待地表太阳能供电");
        else if (Tier >= EJTSBMLightingTier::Medium)
        {
            const float ReadWindow = Battery.RemainingRuntime()
                - Battery.MediumThreshold() * Battery.CapacitySeconds() / Battery.DrainPerSecond();
            Status = FText::Format(Tier == EJTSBMLightingTier::Full
                ? NSLOCTEXT("BM", "FullLightingReadWindow", "供电中 · 全亮    权限可读 {0}")
                : NSLOCTEXT("BM", "MediumLightingReadWindow", "供电中 · 中亮    权限可读 {0}"),
                FBattery::FormatTime(ReadWindow));
        }
        else if (Tier == EJTSBMLightingTier::Low) Status = NSLOCTEXT("BM", "OperatingLowLighting", "供电中 · 低亮");
        else if (Battery.CanIgnite()) Status = NSLOCTEXT("BM", "Ready", "已手动关闭 · [E] 恢复供电");
        FString Rows, Modules;
        for (int I=0; I<5; ++I) Rows += I < Battery.ChainTier() ? TEXT("■ ") : TEXT("□ ");
        for (int I=0; I<Battery.ProductCount; ++I)
        {
            if (!Battery.IsListed(I,bHasPlan)) continue;
            if (I%3==0) Modules += I==9 ? TEXT("    ◆ 信息钥 ") : FString::Printf(TEXT("    B%d "), 1+I/3);
            Modules += Battery.Owns(I) ? TEXT("■") : TEXT("□");
        }
        Labels[6]->SetText(FText::FromString(FString::Printf(TEXT("%.2f kg   +%s    风机 %s  链条 %s"),
            Battery.PoolKg(), *Battery.FormatTime(Battery.OverflowRuntime()).ToString(), *Rows,
            Battery.ChainMultiplier() ? *FString::Printf(TEXT("▶ %.1f×"), Battery.ChainMultiplier()) : TEXT("停止"))));
        Labels[7]->SetText(FText::FromString(FString::Printf(TEXT("待选 %d%s"),Battery.PendingOffers.Num(),*Modules)));
        Labels[7]->SetColorAndOpacity(Battery.bWormKingDefeated ? Yellow : Cyan);
        Labels[0]->SetText(Status);
        Labels[1]->SetText(Battery.HasFuel() && Ratio < .01f
            ? NSLOCTEXT("BM", "BelowOnePercent", "<1%")
            : FText::Format(NSLOCTEXT("BM", "Percent", "{0}%"), FMath::FloorToInt(Ratio * 100.f + .0001f)));
        Labels[1]->SetColorAndOpacity(bNearCutoff && bWarningPhase ? Red : White);
        Labels[2]->SetText(FJTSBMBatteryState::FormatTime(Battery.RemainingRuntime()));
        Labels[3]->SetText(Battery.PendingOffers.IsEmpty() ? Battery.GetUpgradeProgressText()
            : FText::Format(NSLOCTEXT("BM", "PendingUpgrades", "团队 Lv.{0}   ·   待选 {1}"),
                Battery.Level, Battery.PendingOffers.Num()));
        Labels[4]->SetText(FText::Format(NSLOCTEXT("BM", "CrewUnlockedCapacity", "{0} 人小队  ·  输出上限 {1}%"),
            Battery.GetCrewSize(), Percent(Capacity)));
        const bool bNeedsMedium = Battery.CapacityStage == EJTSBMCapacityStage::Starting;
        const int32 NeededLevel = bNeedsMedium ? Battery.MediumCapacityLevel() : Battery.FullCapacityLevel();
        const int32 NeededPicks = bNeedsMedium ? Battery.MediumCapacityPicks() : Battery.FullCapacityPicks();
        Labels[5]->SetText(Battery.CapacityStage == EJTSBMCapacityStage::Full
            ? NSLOCTEXT("BM", "CapacityFullyUnlocked", "已解锁全部容量")
            : FText::Format(bNeedsMedium
                ? NSLOCTEXT("BM", "MediumCapacityGoal", "中档扩容  ·  Lv.{0}  ·  已应用 {1}/{2} 项升级")
                : NSLOCTEXT("BM", "FullCapacityGoal", "全亮扩容  ·  Lv.{0}  ·  已应用 {1}/{2} 项升级"),
                NeededLevel, FMath::Min(NeededPicks, Battery.AppliedUpgradeCount()), NeededPicks));
        ChargeGauge->SetReserve(Ratio, Capacity, Battery.MediumCapacityLevel(), Battery.FullCapacityLevel(), Battery);
        Bars[0]->SetPercent(Battery.UpgradeProgress());
    }
    else if (Panel == EJTSBMPanel::Upgrades)
    {
        const bool bHasOffer = !Battery.PendingOffers.IsEmpty();
        Labels[0]->SetText(!bHasOffer ? Battery.GetUpgradeProgressText()
            : FText::Format(NSLOCTEXT("BM", "ChooseOne", "Lv.{0}  ·  选择一项    【待选 {1}】"),
                Battery.GetOfferLevel(), Battery.PendingOffers.Num()));
        UpgradeCards->SetVisibility(bHasOffer ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
        Bars[0]->SetVisibility(bHasOffer ? EVisibility::Collapsed : EVisibility::HitTestInvisible);
        Bars[0]->SetPercent(Battery.UpgradeProgress());
        for (int32 Index = 0; Index < 3; ++Index)
        {
            const auto Choice = Battery.GetOfferedUpgrade(Index);
            Labels[1 + Index * 2]->SetText(FJTSBMBatteryState::UpgradeName(Choice));
            Labels[2 + Index * 2]->SetText(Battery.UpgradeDescription(Choice));
        }
    }
    else
    {
        FNumberFormattingOptions Format;
        Format.SetMaximumFractionalDigits(3);
        Labels[0]->SetText(FText::Format(NSLOCTEXT("BM", "ExcavationFrequencyStats", "单块均重  {0}\n挖掘频率  {1}   行驶速度  +{2} 米/秒\n{3}"),
            FJTSBMBatteryState::FormatWeight(Battery.AverageBlockGrams()),
            Battery.ExcavationFrequency(), FText::AsNumber(Battery.TurnerSpeedBonus() / 100.f, &Format),
            Battery.GetExcavationOddsText()));
        Labels[1]->SetText(FText::Format(NSLOCTEXT("BM", "WeightPowerStats", "发电  {0} 电量/千克\n批量发电  +{1} 电量/千克\n耗电  {2} 电量/秒"),
            FText::AsNumber(Battery.ChargePerKilogram(), &Format),
            FText::AsNumber(Battery.BatchChargeBonusPerKilogram(), &Format), FText::AsNumber(Battery.DrainPerSecond(), &Format)));
        TArray<FString> Stacks;
        for (int32 Index = 0; Index < int32(EJTSBMUpgrade::Count); ++Index)
        {
            const auto Upgrade = EJTSBMUpgrade(Index);
            const int32 Count = Battery.GetStacks(Upgrade);
            const FText Name = FJTSBMBatteryState::UpgradeName(Upgrade);
            if (Count <= 0 || Name.IsEmpty()) continue;
            const FText StackLabel = FText::Format(NSLOCTEXT("BM", "UpgradeStack", "{0} ×{1}"),
                Name, Count);
            Stacks.Add(StackLabel.ToString());
        }
        if (Stacks.IsEmpty()) Stacks.Add(NSLOCTEXT("BM", "NoStacks", "尚未选择升级").ToString());
        const int32 LeftCount = (Stacks.Num() + 1) / 2;
        Labels[2]->SetText(FText::FromString(FString::Join(TArrayView<FString>(Stacks.GetData(), LeftCount), TEXT("\n"))));
        Labels[3]->SetText(FText::FromString(FString::Join(TArrayView<FString>(Stacks.GetData() + LeftCount, Stacks.Num() - LeftCount), TEXT("\n"))));
    }
}
