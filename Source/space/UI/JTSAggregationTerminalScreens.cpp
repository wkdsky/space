#include "space/World/Facility/JTSControlTerminal.h"

#include "Components/StaticMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SLeafWidget.h"

namespace
{
const FLinearColor Background(.008f, .022f, .034f);
const FLinearColor Grid(.028f, .064f, .086f);
const FLinearColor Structure(.24f, .49f, .55f);
const FLinearColor Shaft(.60f, .80f, .87f);
const FLinearColor Ready(.22f, .94f, .85f);
const FLinearColor Missing(.91f, .32f, .26f);
const FLinearColor Waiting(1.f, .69f, .27f);
const FLinearColor Granted(.45f, 1.f, .53f);
const FVector2D CanvasSize(1920, 1080);

class SAggregationMap final : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SAggregationMap) {}
        SLATE_ARGUMENT(TWeakObjectPtr<AJTSControlTerminal>, Terminal)
    SLATE_END_ARGS()

    void Construct(const FArguments& Args)
    {
        Terminal = Args._Terminal;
        const auto* Source = Terminal.Get();
        if (!Source) return;
        for (const auto& Outline : Source->AggregationPlanOutlines)
            for (const FVector2D& Point : Outline.Points) Bounds += Point;
    }

    virtual FVector2D ComputeDesiredSize(float) const override { return CanvasSize; }

    virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&,
        FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle&, bool) const override
    {
        const auto Canvas = Geometry.ToPaintGeometry();
        const auto* Brush = FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"));
        FSlateDrawElement::MakeBox(Elements, Layer++, Canvas, Brush, ESlateDrawEffect::None, Background);

        const auto* Source = Terminal.Get();
        if (!Source || !Bounds.bIsValid) return Layer;
        const FVector2D Size = Geometry.GetLocalSize();
        const FVector2D Extent = Bounds.GetSize();
        const double Scale = FMath::Min((Size.X - 112.) / Extent.X, (Size.Y - 108.) / Extent.Y);
        const FVector2D Center = Bounds.GetCenter();
        const auto Project = [&](const FVector2D& Point) { return Size * .5 + (Point - Center) * Scale; };
        const auto Line = [&](TArray<FVector2D> Points, const FLinearColor& Color, float Width = 2.f)
        {
            FSlateDrawElement::MakeLines(Elements, Layer, Canvas, MoveTemp(Points), ESlateDrawEffect::None, Color, true, Width);
        };
        const auto Label = [&](const FText& Text, const FVector2D& Position, int32 FontSize, const FLinearColor& Color)
        {
            const auto Font = FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), FontSize);
            const FVector2D TextSize = FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Text, Font);
            const FVector2D TopLeft = Position - TextSize * .5;
            FSlateDrawElement::MakeBox(Elements, Layer, Geometry.ToPaintGeometry(
                TextSize + FVector2D(14, 4), FSlateLayoutTransform(TopLeft - FVector2D(7, 2))),
                Brush, ESlateDrawEffect::None, Background);
            FSlateDrawElement::MakeText(Elements, Layer + 1, Geometry.ToPaintGeometry(TextSize, FSlateLayoutTransform(TopLeft)),
                Text, Font, ESlateDrawEffect::None, Color);
        };

        const FVector2D Min = Project(Bounds.Min);
        const FVector2D Max = Project(Bounds.Max);
        constexpr double GridStep = 1000.;
        for (double X = FMath::CeilToDouble(Bounds.Min.X / GridStep) * GridStep; X < Bounds.Max.X; X += GridStep)
        {
            const double LocalX = Project(FVector2D(X, 0)).X;
            Line({{LocalX, Min.Y}, {LocalX, Max.Y}}, Grid, 1.f);
        }
        for (double Y = FMath::CeilToDouble(Bounds.Min.Y / GridStep) * GridStep; Y < Bounds.Max.Y; Y += GridStep)
        {
            const double LocalY = Project(FVector2D(0, Y)).Y;
            Line({{Min.X, LocalY}, {Max.X, LocalY}}, Grid, 1.f);
        }
        const double ScaleBarEnd = Size.X - 62;
        const double ScaleBarStart = ScaleBarEnd - 2000. * Scale;
        const double ScaleBarY = Size.Y - 36;
        Line({{ScaleBarStart, ScaleBarY - 7}, {ScaleBarStart, ScaleBarY},
            {ScaleBarEnd, ScaleBarY}, {ScaleBarEnd, ScaleBarY - 7}}, Structure);
        Label(NSLOCTEXT("JTS", "FacilityPlanScale", "20 m"), {(ScaleBarStart + ScaleBarEnd) * .5, ScaleBarY - 19}, 20, Shaft);

        const bool bOverlay = Source->HasAggregationOverlay();
        const auto SourceColor = [Source](int32 Index) { return Source->HasAggregationSource(Index) ? Ready : Missing; };
        const FLinearColor Destination = Source->IsAggregationAuthorized() ? Granted
            : Source->GetAggregationSourceCount() == Source->AggregationSourceFlags.Num() ? Waiting : Missing;
        const auto OutlineColor = [&](const FJTSFacilityPlanOutline& Outline)
        {
            if (Outline.bElevatorShaft) return Shaft;
            if (bOverlay && Outline.SourceIndex != INDEX_NONE) return SourceColor(Outline.SourceIndex);
            if (bOverlay && Outline.bDestination) return Destination;
            return Structure;
        };

        Layer += 2;
        for (const auto& Outline : Source->AggregationPlanOutlines)
        {
            if (Outline.Points.Num() < 3) continue;
            TArray<FVector2D> Contour;
            Contour.Reserve(Outline.Points.Num() + 1);
            for (const FVector2D& Point : Outline.Points) Contour.Add(Project(Point));
            Contour.Add(Project(Outline.Points[0]));
            Line(MoveTemp(Contour), OutlineColor(Outline), Outline.bElevatorShaft || !Outline.Label.IsEmpty() ? 3.f : 1.8f);
        }

        ++Layer;
        if (bOverlay)
        {
            for (const auto& Route : Source->AggregationPlanRoutes)
            {
                if (Route.Points.Num() < 2) continue;
                const FLinearColor Color = SourceColor(Route.SourceIndex);
                for (int32 Index = 1; Index < Route.Points.Num(); ++Index)
                {
                    const FVector2D Start = Project(Route.Points[Index - 1]);
                    const FVector2D Delta = Project(Route.Points[Index]) - Start;
                    const double Length = Delta.Size();
                    const FVector2D Direction = Delta.GetSafeNormal();
                    for (double Step = 0.; Step < Length; Step += 18.)
                        Line({Start + Direction * Step, Start + Direction * FMath::Min(Step + 11., Length)}, Color, 2.6f);
                }
                const FVector2D End = Project(Route.Points.Last());
                const FVector2D Direction = (End - Project(Route.Points[Route.Points.Num() - 2])).GetSafeNormal();
                const FVector2D Side(-Direction.Y, Direction.X);
                Line({End - Direction * 10. + Side * 5., End, End - Direction * 10. - Side * 5.}, Color, 2.6f);
            }
        }

        ++Layer;
        for (const auto& Outline : Source->AggregationPlanOutlines)
        {
            if (Outline.Label.IsEmpty()) continue;
            const FLinearColor Color = OutlineColor(Outline);
            Label(Outline.Label, Project(Outline.LabelLocation), Outline.bElevatorShaft ? 23 : 45,
                Color == Structure ? Shaft : Color);
        }
        return Layer + 1;
    }

private:
    TWeakObjectPtr<AJTSControlTerminal> Terminal;
    FBox2D Bounds = FBox2D(ForceInit);
};
}

void AJTSControlTerminal::InitializeAggregationScreens()
{
    ScreenContent->SetDrawSize(CanvasSize);
    ScreenContent->SetSlateWidget(SNew(SAggregationMap).Terminal(this));
    for (UWidgetComponent* Screen : {LeftScreenContent.Get(), RightScreenContent.Get()})
        Screen->SetVisibility(false);
    for (UStaticMeshComponent* Face : {LeftScreen.Get(), RightScreen.Get()})
    {
        Face->SetVisibility(false);
        Face->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    }
}
