#include "space/World/Facility/JTSControlTerminal.h"

#include "Components/WidgetComponent.h"
#include "Engine/World.h"
#include "space/Components/JTSFacilityConditionComponent.h"
#include "space/Core/JTSGameState.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SConstraintCanvas.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
const FLinearColor Background(.008f, .023f, .033f);
const FLinearColor Cyan(.17f, .96f, .83f);
const FLinearColor Green(.22f, 1.f, .55f);
const FLinearColor Amber(.91f, .55f, .22f);
const FLinearColor Muted(.64f, .76f, .80f);
const FLinearColor DimTrace(.18f, .105f, .045f);

STextBlock::FArguments TextStyle(int32 Size, const FLinearColor& Color, bool bBold = false)
{
    return STextBlock::FArguments().Font(FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Size))
        .ColorAndOpacity(Color);
}

SBorder::FArguments FillStyle()
{
    return SBorder::FArguments().BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).Padding(0.f);
}
}

void AJTSControlTerminal::InitializeAggregationScreens()
{
    const TWeakObjectPtr<AJTSControlTerminal> Terminal(this);
    const auto Solar = [Terminal] { return Terminal.IsValid() && Terminal->Conditions->IsSatisfied(); };
    const auto Battery = [Terminal]
    {
        const auto* State = Terminal.IsValid() ? Terminal->GetWorld()->GetGameState<AJTSGameState>() : nullptr;
        return State ? State->GetMarsBMBattery() : FJTSBMBatteryState();
    };
    const auto MainOn = [Terminal] { return Terminal.IsValid() && Terminal->IsAggregationScreenOn(); };
    const auto Authorized = [Terminal] { return Terminal.IsValid() && Terminal->IsAggregationAuthorized(); };
    const auto Count = [Terminal] { return Terminal.IsValid() ? Terminal->GetAggregationSourceCount() : 0; };
    const auto BusColor = [Authorized, Count]() -> FSlateColor { return Authorized() ? Green : Count() == 3 ? Cyan : DimTrace; };

    auto Diagram = SNew(SConstraintCanvas);
    Diagram->AddSlot().Alignment(FVector2D::ZeroVector).Offset(FMargin(25, 14, 580, 38))
    [
        SArgumentNew(TextStyle(27, Cyan, true), STextBlock).Text(NSLOCTEXT("JTS", "AggregationDiagramTitle", "BM 主控终端  /  权限汇聚"))
    ];
    for (int32 Index = 0; Index < 3; ++Index)
    {
        const float Y = 65.f + Index * 72.f;
        const auto Earned = [Terminal, Index] { return Terminal.IsValid() && Terminal->HasAggregationSource(Index); };
        const auto TraceColor = [Earned]() -> FSlateColor { return Earned() ? Cyan : DimTrace; };
        const auto NodeColor = [Earned]() -> FSlateColor { return Earned() ? Cyan : Amber; };
        const FText Label = AggregationSourceLabels.IsValidIndex(Index) ? AggregationSourceLabels[Index]
            : AggregationSourceFlags.IsValidIndex(Index) ? FText::FromName(AggregationSourceFlags[Index]) : FText::GetEmpty();
        Diagram->AddSlot().Alignment(FVector2D::ZeroVector).Offset(FMargin(268, Y + 28, 103, 5))[SArgumentNew(FillStyle(), SBorder).BorderBackgroundColor_Lambda(TraceColor)];
        Diagram->AddSlot().Alignment(FVector2D::ZeroVector).Offset(FMargin(25, Y, 243, 60))
        [
            SArgumentNew(FillStyle(), SBorder).BorderBackgroundColor_Lambda([Earned]() -> FSlateColor { return Earned() ? FLinearColor(.022f, .14f, .13f) : FLinearColor(.057f, .04f, .022f); })
        ];
        Diagram->AddSlot().Alignment(FVector2D::ZeroVector).Offset(FMargin(25, Y, 5, 60))[SArgumentNew(FillStyle(), SBorder).BorderBackgroundColor_Lambda(TraceColor)];
        Diagram->AddSlot().Alignment(FVector2D::ZeroVector).Offset(FMargin(41, Y + 4, 218, 29))[SArgumentNew(TextStyle(24, Cyan, true), STextBlock).Text(Label).ColorAndOpacity_Lambda(NodeColor)];
        Diagram->AddSlot().Alignment(FVector2D::ZeroVector).Offset(FMargin(41, Y + 32, 218, 24))
        [
            SArgumentNew(TextStyle(18, Muted), STextBlock).Text_Lambda([Earned]
            {
                return Earned() ? NSLOCTEXT("JTS", "AggregationSourcePresent", "已获取")
                    : NSLOCTEXT("JTS", "AggregationSourceMissing", "未获取");
            }).ColorAndOpacity_Lambda(NodeColor)
        ];
    }
    Diagram->AddSlot().Alignment(FVector2D::ZeroVector).Offset(FMargin(367, 93, 5, 149))[SArgumentNew(FillStyle(), SBorder).BorderBackgroundColor_Lambda(BusColor)];
    Diagram->AddSlot().Alignment(FVector2D::ZeroVector).Offset(FMargin(372, 165, 45, 5))[SArgumentNew(FillStyle(), SBorder).BorderBackgroundColor_Lambda(BusColor)];
    Diagram->AddSlot().Alignment(FVector2D::ZeroVector).Offset(FMargin(417, 135, 198, 65))[SArgumentNew(FillStyle(), SBorder).BorderBackgroundColor(FLinearColor(.045f, .10f, .11f))];
    Diagram->AddSlot().Alignment(FVector2D::ZeroVector).Offset(FMargin(417, 135, 5, 65))[SArgumentNew(FillStyle(), SBorder).BorderBackgroundColor_Lambda(BusColor)];
    Diagram->AddSlot().Alignment(FVector2D::ZeroVector).Offset(FMargin(434, 150, 171, 39))
    [
        SArgumentNew(TextStyle(28, Cyan, true), STextBlock).Text(NSLOCTEXT("JTS", "AggregationTarget", "BR 种子库"))
        .ColorAndOpacity_Lambda([Authorized, Count]() -> FSlateColor { return Authorized() ? Green : Count() == 3 ? Cyan : Muted; })
    ];
    Diagram->AddSlot().Alignment(FVector2D::ZeroVector).Offset(FMargin(25, 286, 590, 2))[SArgumentNew(FillStyle(), SBorder).BorderBackgroundColor(FLinearColor(.07f, .19f, .21f))];
    Diagram->AddSlot().Alignment(FVector2D::ZeroVector).Offset(FMargin(25, 304, 590, 38))
    [
        SArgumentNew(TextStyle(23, Cyan, true), STextBlock).ColorAndOpacity_Lambda([Authorized, Count]() -> FSlateColor
        {
            return Authorized() ? Green : Count() == 3 ? Cyan : Amber;
        }).Text_Lambda([Authorized, Count]
        {
            if (Authorized()) return NSLOCTEXT("JTS", "AggregationGranted", "BR 已授权 · Mars_BR_Authorized · [E] 取回通讯器");
            if (Count() == 3) return NSLOCTEXT("JTS", "AggregationReady", "三线全亮 · 按 [F] 激活 BR");
            return FText::Format(NSLOCTEXT("JTS", "AggregationPending", "待三线汇聚 ({0}/3)"), FText::AsNumber(Count()));
        })
    ];
    Diagram->SetVisibility(TAttribute<EVisibility>::CreateLambda([MainOn]
    {
        return MainOn() ? EVisibility::Visible : EVisibility::Hidden;
    }));
    ScreenContent->SetSlateWidget(SArgumentNew(FillStyle(), SBorder).BorderBackgroundColor_Lambda([MainOn]() -> FSlateColor
    {
        return MainOn() ? Background : FLinearColor::Black;
    })[Diagram]);

    const auto ZoneColor = [Battery]() -> FLinearColor
    {
        const float Ratio = Battery().ReserveRatio();
        if (Ratio >= FJTSBMBatteryState::HighReserveRatio) return Green;
        if (Ratio >= FJTSBMBatteryState::IgnitionRatio) return FLinearColor(1.f, .78f, .24f);
        return FLinearColor(1.f, .28f, .22f);
    };
    const auto MakeMonitor = [Solar](const FText& Title)
    {
        auto Panel = SNew(SConstraintCanvas);
        Panel->AddSlot().Alignment(FVector2D::ZeroVector).Offset(FMargin(22, 17, 320, 38))
        [
            SArgumentNew(TextStyle(28, Cyan, true), STextBlock).Text(Title)
                .ColorAndOpacity_Lambda([Solar]() -> FSlateColor { return Solar() ? Cyan : Muted; })
        ];
        Panel->AddSlot().Alignment(FVector2D::ZeroVector).Offset(FMargin(22, 62, 316, 2))[SArgumentNew(FillStyle(), SBorder).BorderBackgroundColor(FLinearColor(.07f, .19f, .21f))];
        return Panel;
    };
    const auto PoweredOnly = [Solar] { return Solar() ? EVisibility::Visible : EVisibility::Hidden; };
    const auto Standby = NSLOCTEXT("JTS", "AggregationSolarStandby", "待机 · 等待地表太阳能");
    auto Left = MakeMonitor(NSLOCTEXT("JTS", "AggregationReserveTitle", "BM  储能"));
    Left->AddSlot().Alignment(FVector2D::ZeroVector).Offset(FMargin(22, 78, 300, 80))
    [
        SArgumentNew(TextStyle(64, Cyan, true), STextBlock).Text_Lambda([Battery, Solar]
        {
            if (!Solar()) return FText::FromString(TEXT("—"));
            return FText::Format(NSLOCTEXT("JTS", "AggregationReservePct", "{0}%"),
                FText::AsNumber(FMath::FloorToInt(Battery().ReserveRatio() * 100.f)));
        })
    ];
    Left->AddSlot().Alignment(FVector2D::ZeroVector).Offset(FMargin(22, 169, 316, 9))
    [
        SNew(SProgressBar).Visibility_Lambda(PoweredOnly).FillColorAndOpacity_Lambda([ZoneColor]() -> FSlateColor { return ZoneColor(); })
        .Percent_Lambda([Battery]() -> TOptional<float> { return Battery().ReserveRatio(); })
    ];
    Left->AddSlot().Alignment(FVector2D::ZeroVector).Offset(FMargin(22, 199, 316, 39))
    [
        SArgumentNew(TextStyle(28, Muted, true), STextBlock).Visibility_Lambda(PoweredOnly).ColorAndOpacity_Lambda([ZoneColor]() -> FSlateColor { return ZoneColor(); })
        .Text_Lambda([Battery]
        {
            const float Ratio = Battery().ReserveRatio();
            if (Ratio >= FJTSBMBatteryState::HighReserveRatio) return NSLOCTEXT("JTS", "AggregationGreenZone", "绿区");
            if (Ratio >= FJTSBMBatteryState::IgnitionRatio) return NSLOCTEXT("JTS", "AggregationYellowZone", "黄区");
            return NSLOCTEXT("JTS", "AggregationRedZone", "红区");
        })
    ];
    Left->AddSlot().Alignment(FVector2D::ZeroVector).Offset(FMargin(22, 241, 316, 38))
    [
        SArgumentNew(TextStyle(26, Muted), STextBlock).Text_Lambda([Battery, Solar, Standby]
        {
            if (!Solar()) return Standby;
            const auto Sample = Battery();
            if (Sample.bPowered) return NSLOCTEXT("JTS", "AggregationUndergroundPowered", "地下供电中");
            if (Sample.CanIgnite()) return NSLOCTEXT("JTS", "AggregationCanIgnite", "可启动");
            return NSLOCTEXT("JTS", "AggregationBMUnpowered", "未供电");
        })
    ];
    auto Right = MakeMonitor(NSLOCTEXT("JTS", "AggregationCountdownTitle", "BM  供电倒计时"));
    Right->AddSlot().Alignment(FVector2D::ZeroVector).Offset(FMargin(22, 78, 300, 80))
    [
        SArgumentNew(TextStyle(64, Cyan, true), STextBlock).Text_Lambda([Battery, Solar]
        {
            if (!Solar()) return FText::FromString(TEXT("—"));
            const auto Sample = Battery();
            return FJTSBMBatteryState::FormatTime(Sample.bPowered ? Sample.RemainingRuntime() : 0.f);
        })
    ];
    Right->AddSlot().Alignment(FVector2D::ZeroVector).Offset(FMargin(22, 175, 316, 35))
    [
        SArgumentNew(TextStyle(22, Muted), STextBlock).Visibility_Lambda(PoweredOnly).Text_Lambda([Battery]
        {
            const auto Sample = Battery();
            FNumberFormattingOptions Format;
            Format.SetMaximumFractionalDigits(2);
            return FText::Format(NSLOCTEXT("JTS", "AggregationDrain", "电池等级 {0}   ·   耗能 ×{1}"),
                FText::AsNumber(Sample.Level), FText::AsNumber(Sample.DrainPerSecond(), &Format));
        })
    ];
    Right->AddSlot().Alignment(FVector2D::ZeroVector).Offset(FMargin(22, 239, 316, 38))
    [
        SArgumentNew(TextStyle(27, Muted, true), STextBlock).Text_Lambda([Solar, Authorized, Count, Standby]
        {
            if (!Solar()) return Standby;
            if (Authorized()) return NSLOCTEXT("JTS", "AggregationMonitorAuthorized", "BR 已授权");
            if (Count() == 3) return NSLOCTEXT("JTS", "AggregationMonitorReady", "三线齐备");
            return NSLOCTEXT("JTS", "AggregationMonitorPending", "待汇权");
        })
    ];
    LeftScreenContent->SetSlateWidget(SArgumentNew(FillStyle(), SBorder).BorderBackgroundColor(Background)[Left]);
    RightScreenContent->SetSlateWidget(SArgumentNew(FillStyle(), SBorder).BorderBackgroundColor(Background)[Right]);
}
