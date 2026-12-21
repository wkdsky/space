#include "space/World/Facility/JTSControlTerminal.h"

#include "space/UI/JTSBDeckMap.h"
#include "space/UI/JTSRoomSurvey.h"
#include "space/Player/JTSCharacter.h"
#include "space/Core/JTSGameState.h"
#include "space/World/Facility/JTSInteriorZone.h"
#include "space/Planets/Mars/JTSMarsB3Devices.h"
#include "EngineUtils.h"
#include "Components/StaticMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SOverlay.h"
#include "space/UI/SJTSHallRadar.h"
#include "space/UI/SJTSGreenhouseRadar.h"
#include "space/UI/SJTSB3TacticalMap.h"
#include "space/World/JTSRoomAmbushSettlement.h"

namespace
{
const FLinearColor Background(.008f, .022f, .034f);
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
    SLATE_BEGIN_ARGS(SAggregationMap) : _Zone(nullptr), _Viewer(nullptr), _Blank(false) {}
        SLATE_ARGUMENT(TWeakObjectPtr<AJTSControlTerminal>, Terminal)
        SLATE_ARGUMENT(AJTSInteriorZone*, Zone)
        SLATE_ARGUMENT(AJTSCharacter*, Viewer)
        SLATE_ARGUMENT(bool, Blank)
    SLATE_END_ARGS()

    void Construct(const FArguments& Args)
    {
        Terminal = Args._Terminal;
        Zone = Args._Zone;
        Viewer = Args._Viewer;
        bBlank = Args._Blank;
        ForceVolatile(Viewer.IsValid() && !bBlank);
        if (!Terminal.IsValid()) return;
        for (const auto& Outline : Terminal->AggregationPlanOutlines)
            for (const auto& P : Outline.Points) Bounds += P;
        // In the long, otherwise empty BM footprint the two bed edges show
        // where the raised centre aisle runs. Do not expose ambush locations.
        if (auto* BM = JTSBDeckMap::Zone(Terminal->GetWorld(),TEXT("BM")); Viewer.IsValid() && BM)
            for (TActorIterator<AJTSRoomAmbushSettlement> It(BM->GetWorld()); It; ++It)
                if (It->Room == BM)
                    for (const auto& Bed : It->BurrowSurfaces)
                    {
                        auto* Mesh = IsValid(Bed) ? Bed->FindComponentByClass<UStaticMeshComponent>() : nullptr;
                        if (!Mesh) continue;
                        FVector Min, Max;
                        Mesh->GetLocalBounds(Min, Max);
                        auto& Path = Beds.AddDefaulted_GetRef();
                        for (const auto& P : {Min,FVector(Max.X,Min.Y,0),Max,FVector(Min.X,Max.Y,0),Min})
                            Path.Add(JTSBDeckMap::Project(*BM, Mesh->GetComponentTransform().TransformPosition(P)));
                    }
    }

    virtual FVector2D ComputeDesiredSize(float) const override
    {
        return Zone.IsValid() ? FVector2D(420, 410) : CanvasSize;
    }

    virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&,
        FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle&, bool) const override
    {
        const auto Canvas = Geometry.ToPaintGeometry();
        const auto* Brush = FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"));
        FSlateDrawElement::MakeBox(Elements, Layer++, Canvas, Brush, ESlateDrawEffect::None, Background);

        const auto* Source = Terminal.Get();

        const FVector2D Size = Geometry.GetLocalSize();
        const FVector2D Extent = Bounds.GetSize();
        const bool bPortable = Zone.IsValid();

        const auto Line = [&](TArray<FVector2D> Points, const FLinearColor& Color, float Width = 2.f)
        {
            FSlateDrawElement::MakeLines(Elements, Layer, Canvas, MoveTemp(Points), ESlateDrawEffect::None, Color, true, Width);
        };
        const auto Label = [&](const FText& Text, const FVector2D& Position, int32 FontSize, const FLinearColor& Color, float Opacity = 1.f)
        {
            if (Opacity <= 0.f) return;
            const auto Font = FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), FontSize);
            const FVector2D TextSize = FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Text, Font);
            const FVector2D TopLeft = Position - TextSize * .5;
            FSlateDrawElement::MakeBox(Elements, Layer, Geometry.ToPaintGeometry(
                TextSize + FVector2D(14, 4), FSlateLayoutTransform(TopLeft - FVector2D(7, 2))),
                Brush, ESlateDrawEffect::None, Background.CopyWithNewOpacity(Opacity));
            FSlateDrawElement::MakeText(Elements, Layer + 1, Geometry.ToPaintGeometry(TextSize, FSlateLayoutTransform(TopLeft)),
                Text, Font, ESlateDrawEffect::None, Color.CopyWithNewOpacity(Opacity));
        };

        if (bBlank || !Source || !Bounds.bIsValid || Extent.X <= 0. || Extent.Y <= 0.)
        {
            Label(FText::FromString(TEXT("NO DATA")), Size * .5, 25, Shaft);
            return Layer + 1;
        }
        double Scale = FMath::Min((Size.X - (bPortable ? 42. : 112.)) / Extent.X,
            (Size.Y - (bPortable ? 42. : 108.)) / Extent.Y);
        FVector2D Origin = Size*.5 - Bounds.GetCenter()*Scale;
        FVector2D Marker = FVector2D::ZeroVector;
        double Zoom = 0.;
        if (bPortable && Viewer.IsValid() && JTSBDeckMap::Zone(Viewer->GetWorld(),TEXT("Hub")))
        {
            const JTSBDeckMap::FViewport View(*Viewer, Size);
            Scale = View.Scale;
            Origin = View.Origin;
            Zoom = View.Zoom;
            Marker = View.Point(View.Player);
        }
        const auto Project = [&](const FVector2D& Point) { return Origin + Point * Scale; };
        if (Zoom > 0.)
            for (const auto& Bed : Beds)
            {
                TArray<FVector2D> Path;
                for (const auto& P : Bed) Path.Add(Project(P));
                Line(MoveTemp(Path), FLinearColor(.12f,.36f,.38f,.85f*Zoom), 2.f);
            }
        const bool bOverlay = !bPortable && Source->HasAggregationOverlay();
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
            if (bPortable && (Outline.bElevatorShaft || Zoom > .35)) continue;
            const auto Center = Project(Outline.LabelLocation);
            const FLinearColor Color = OutlineColor(Outline);
            if (!bPortable)
            {
                Label(Outline.Label, Center, Outline.bElevatorShaft ? 23 : 45, Color == Structure ? Shaft : Color);
                continue;
            }
            // Crossfade to a clear spot outside the occupied room without sliding text under the arrow.
            const float Opacity = 1. - FMath::SmoothStep(.02,.35,Zoom);
            const float Inside = FMath::SmoothStep(32.,49.,(Marker-Center).Size());
            Label(Outline.Label,Center,16,Shaft,Opacity*Inside);
            if (Inside < 1.f)
            {
                const double Side = Center.Y > Size.Y*.5 ? 1. : -1.;
                double Reach = 0.;
                for (const auto& Point : Outline.Points)
                    Reach = FMath::Max(Reach,(Project(Point).Y-Center.Y)*Side);
                const double Y = FMath::Clamp(Center.Y + Side*(Reach+19.),16.,Size.Y-16.);
                Label(Outline.Label,{Center.X,Y},16,Shaft,Opacity*(1.f-Inside));
            }
        }
        return Layer + 1;
    }

private:
    TWeakObjectPtr<AJTSInteriorZone> Zone;
    TWeakObjectPtr<AJTSCharacter> Viewer;
    bool bBlank = false;
    TArray<TArray<FVector2D>> Beds;
    TWeakObjectPtr<AJTSControlTerminal> Terminal;
    FBox2D Bounds = FBox2D(ForceInit);
};

class SDeckPlayer final : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SDeckPlayer) {}
        SLATE_ARGUMENT(AJTSCharacter*, Viewer)
    SLATE_END_ARGS()
    void Construct(const FArguments& Args)
    {
        Viewer = Args._Viewer;
        SetVisibility(EVisibility::HitTestInvisible);
        ForceVolatile(true);
    }
    FVector2D ComputeDesiredSize(float) const override { return FVector2D(420,410); }
    int32 OnPaint(const FPaintArgs&,const FGeometry& G,const FSlateRect&,FSlateWindowElementList& Out,
        int32 Layer,const FWidgetStyle&,bool) const override
    {
        if (!Viewer.IsValid()) return Layer;
        const JTSBDeckMap::FViewport View(*Viewer,G.GetLocalSize());
        JTSRoomSurvey::Player(Out, Layer, G, View.Point(View.Player), View.Heading, 12.+View.Zoom*2.);
        return Layer+2;
    }
private:
    TWeakObjectPtr<AJTSCharacter> Viewer;
};
}

void AJTSControlTerminal::InitializeAggregationScreens()
{
    JTSBDeckMap::BuildPlan(*this);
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

JTSBDeckMap::EView JTSBDeckMap::Resolve(FName ZoneId, const AJTSGameState* State)
{
    if (ZoneId.IsNone()) return EView::Outside;
    const bool bHall = ZoneId == TEXT("B1");
    const bool bGreenhouse = ZoneId == TEXT("B2");
    const bool bPool = ZoneId == TEXT("B3");
    if (!bHall && !bGreenhouse && !bPool && ZoneId != TEXT("BM") && ZoneId != TEXT("BR")
        && ZoneId != TEXT("Hub") && ZoneId != TEXT("CentralElevator"))
    {
        const FString Id = ZoneId.ToString();
        if (!Id.StartsWith(TEXT("V3Hall_")) && !Id.StartsWith(TEXT("B1_")) && !Id.StartsWith(TEXT("B2_"))
            && !Id.StartsWith(TEXT("B3_")) && !Id.StartsWith(TEXT("BM_")) && !Id.StartsWith(TEXT("BR_")))
            return EView::Outside;
    }
    if (!State || !State->FacilityFlagIds.Contains(FJTSBMBatteryState::BasePlanFlag())) return EView::Blank;
    return EView::Overview;
}

TSharedRef<SWidget> JTSBDeckMap::Portable(AJTSInteriorZone& Root, AJTSCharacter& Viewer, bool bBlank,
    TSharedPtr<SJTSHallRadar>& HallRadar, AJTSIcePoolGrid* Pool)
{
    UWorld* World = Root.GetWorld();
    AJTSControlTerminal* Source = nullptr;
    if (!bBlank)
        for (TActorIterator<AJTSControlTerminal> It(World); It; ++It)
            if (It->bAggregationTerminal) { Source = *It; break; }
    auto Chart = SNew(SOverlay).Clipping(EWidgetClipping::ClipToBoundsAlways);
    Chart->AddSlot()[SNew(SAggregationMap).Terminal(Source).Zone(&Root).Viewer(&Viewer).Blank(bBlank)];
    if (!Source || !Zone(World,TEXT("Hub"))) return Chart;
    // One canvas for the entire deck. Crossing a door never recreates the chart.
    const auto AddLayer = [&](AJTSInteriorZone* Room, TSharedRef<SWidget> Layer)
    {
        Layer->SetVisibility(TAttribute<EVisibility>::CreateLambda(
            [Area=TWeakObjectPtr<AJTSInteriorZone>(Room), Player=TWeakObjectPtr<AJTSCharacter>(&Viewer)]()
            {
                if (!Area.IsValid() || !Player.IsValid() || FollowAmount(*Player) < .5
                    || !Area->Contains(Player->GetActorLocation(),-3700.f)) return EVisibility::Collapsed;
                return FindRoom(Player->GetWorld(),Player->GetActorLocation()) == Area.Get()
                    ? EVisibility::Visible : EVisibility::HitTestInvisible;
            }));
        Chart->AddSlot()[Layer];
    };
    if (auto* Room = Zone(World,TEXT("B1")))
    {
        HallRadar = SNew(SJTSHallRadar).Zone(Room).Character(&Viewer);
        AddLayer(Room, HallRadar.ToSharedRef());
    }
    if (auto* Room = Zone(World,TEXT("B2")))
        AddLayer(Room,SNew(SJTSGreenhouseRadar).Zone(Room).Viewer(&Viewer));
    if (auto* Room = Zone(World,TEXT("B3")); Room && Pool)
        AddLayer(Room,SNew(SJTSB3TacticalMap).Room(Room).Pool(Pool).Viewer(&Viewer));
    Chart->AddSlot()[SNew(SDeckPlayer).Viewer(&Viewer)];
    return Chart;
}

AJTSIcePoolGrid* JTSBDeckMap::FindPool(const AJTSInteriorZone* Room)
{
    for (TActorIterator<AJTSIcePoolGrid> It(Room->GetWorld()); It; ++It)
        if (Room->Contains(It->GetActorLocation())) return *It;
    return nullptr;
}
