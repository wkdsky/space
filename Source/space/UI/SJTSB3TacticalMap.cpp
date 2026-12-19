#include "space/UI/SJTSB3TacticalMap.h"

#include "EngineUtils.h"
#include "space/UI/JTSRoomSurvey.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "InputCoreTypes.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "space/Planets/Mars/JTSB3Heating.h"
#include "space/Planets/Mars/JTSMarsB3Devices.h"
#include "space/Player/JTSCharacter.h"

namespace
{
const FLinearColor Edge(.12f,.49f,.65f);
const FLinearColor Cyan(.32f,.86f,1.f);
const FLinearColor Ladder(.28f,.91f,.57f);
const FLinearColor Cooling(1.f,.66f,.19f);

struct FMapProjection
{
    explicit FMapProjection(FVector2D Size)
        : Scale(FMath::Max(.01, FMath::Min((Size.X-54.)/3600., (Size.Y-42.)/4400.))),
          Origin(Size.X*.5, Size.Y*.5 - 400.*Scale) {}
    FVector2D Point(FVector2D Local) const { return Origin + Local*Scale; }
    double Scale;
    FVector2D Origin;
};
}

void SJTSB3TacticalMap::Construct(const FArguments& Args)
{
    Pool = Args._Pool;
    Viewer = Args._Viewer;
    ForceVolatile(true);
}

bool SJTSB3TacticalMap::HasCondenserAccess() const
{
    return Pool.IsValid() && JTSB3Progression::Has(Pool->GetWorld(), EJTSB3Module::Terrain)
        && JTSB3Progression::Has(Pool->GetWorld(), EJTSB3Module::Condenser);
}

int32 SJTSB3TacticalMap::OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&,
    FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle&, bool) const
{
    if (!Pool.IsValid()) return Layer;
    const FMapProjection Map(Geometry.GetLocalSize());
    const auto* Brush = FCoreStyle::Get().GetBrush("WhiteBrush");
    const auto Line = [&](TArray<FVector2D> Points, FLinearColor Tint, float Weight = 1.4f)
    {
        FSlateDrawElement::MakeLines(Elements, Layer+2, Geometry.ToPaintGeometry(), Points,
            ESlateDrawEffect::None, Tint, true, Weight);
    };
    const auto Rect = [&](FVector2D TopLeft, FVector2D Size, FLinearColor Tint)
    {
        FSlateDrawElement::MakeBox(Elements, Layer, Geometry.ToPaintGeometry(FVector2f(Size),
            FSlateLayoutTransform(FVector2f(TopLeft))), Brush, ESlateDrawEffect::None, Tint);
    };
    const auto Text = [&](FVector2D Point, const FText& Value, FLinearColor Tint, int32 Size)
    {
        FSlateDrawElement::MakeText(Elements, Layer+3, Geometry.ToPaintGeometry(FVector2f(150,35),
            FSlateLayoutTransform(FVector2f(Point))), Value, FCoreStyle::GetDefaultFontStyle("Regular", Size),
            ESlateDrawEffect::None, Tint);
    };
    const auto Ring = [&](FVector2D Point, float Radius, int32 Sides, float Portion, FLinearColor Color, float Weight)
    {
        TArray<FVector2D> Path;
        const int32 Steps = FMath::Max(1, FMath::CeilToInt(Sides*Portion));
        for (int32 I = 0; I <= Steps; ++I)
        {
            const double Angle = 2.*PI*Portion*I/Steps - PI*.5;
            Path.Add(Point + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle))*Radius);
        }
        Line(MoveTemp(Path), Color, Weight);
    };
    const auto Fill = [&](const TArray<FVector2D>& Points, FLinearColor Tint)
    {
        TArray<FSlateVertex> Vertices;
        TArray<SlateIndex> Indices;
        for (const FVector2D& Point : Points)
            Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Geometry.GetAccumulatedRenderTransform(),
                FVector2f(Point), FVector2f(.5f, .5f), Tint.ToFColor(true)));
        for (int32 I = 1; I + 1 < Points.Num(); ++I)
            Indices.Append({0, static_cast<SlateIndex>(I), static_cast<SlateIndex>(I + 1)});
        FSlateDrawElement::MakeCustomVerts(Elements, Layer+2, Brush->GetRenderingResource(), Vertices, Indices,
            nullptr, 0, 0);
    };

    const bool bTerrain = JTSB3Progression::Has(Pool->GetWorld(), EJTSB3Module::Terrain);
    if (bTerrain)
    {
        Rect(Map.Point({-1800,-1800}), FVector2D(3600,3600)*Map.Scale, FLinearColor(.014f,.075f,.109f));
        Rect(Map.Point({-600,-600}), FVector2D(1200,1200)*Map.Scale, FLinearColor(.008f,.023f,.043f));
        Rect(Map.Point({-1800,1800}), FVector2D(3600,800)*Map.Scale, FLinearColor(.046f,.097f,.108f));
        Rect(Map.Point({-360,-360}), FVector2D(720,720)*Map.Scale, FLinearColor(.18f,.36f,.42f));
        for (double U : {-1800., -600., 600., 1800.})
        {
            const FLinearColor Tint = FMath::Abs(U) == 1800. ? Edge : Edge*.60f;
            Line({Map.Point({U,-1800}), Map.Point({U,1800})}, Tint, 1.5f);
            Line({Map.Point({-1800,U}), Map.Point({1800,U})}, Tint, 1.5f);
        }
        Line({Map.Point({-1800,1800}),Map.Point({-1800,2600}),Map.Point({1800,2600}),Map.Point({1800,1800})}, Edge);
        if (HasCondenserAccess())
        {
            for (int32 Zone = 0; Zone < FJTSB3VoronoiIce::ZoneCount; ++Zone)
            {
                if (Zone == FJTSB3VoronoiIce::OpenWaterZone) continue;
                const FVector2D Point = Map.Point(FJTSB3VoronoiIce::ZoneCenter(Zone));
                const double Age = Pool->GetCondenserAge(Zone);
                const double Remaining = FMath::Max(0., FJTSB3VoronoiIce::CooldownSeconds - Age);
                const FLinearColor Tint = Remaining > 0. ? Cooling : Zone == Hovered ? FLinearColor::White : Cyan;
                Ring(Point, 17, 38, 1, Remaining > 0. ? FLinearColor(.29f,.22f,.13f) : Tint, 3.5f);
                if (Remaining > 0.)
                {
                    Ring(Point, 17, 38, FMath::Clamp(Remaining / FJTSB3VoronoiIce::CooldownSeconds, .02, 1.), Tint, 4.f);
                    Text(Point+FVector2D(23,6), FText::Format(NSLOCTEXT("MarsB3", "CooldownSeconds", "{0}s"),
                        FMath::CeilToInt(Remaining)), Cooling, 17);
                }
                for (int32 Blade = 0; Blade < 3; ++Blade)
                {
                    const double Angle = PI*Blade/3.;
                    const FVector2D Ray(FMath::Cos(Angle)*8., FMath::Sin(Angle)*8.);
                    Line({Point - Ray, Point + Ray}, Tint, 1.8f);
                }
                Text(Point+FVector2D(23,-18), FText::FromString(FString::Printf(TEXT("C%d"),Zone+1)), Tint, 17);
            }
        }
        for (TActorIterator<AJTSB3HeatingValve> It(Pool->GetWorld()); It; ++It)
        {
            const FVector Local = Pool->GetActorTransform().InverseTransformPosition(It->GetMeshLocation());
            if (FMath::Abs(Local.X) > 1820. || Local.Y < -1820. || Local.Y > 1900. || FMath::Abs(Local.Z) > 500.) continue;
            const FLinearColor Color = It->GetGear() == AJTSB3HeatingValve::FinalGear ? Ladder : Cooling;
            const FVector2D Point = Map.Point(FVector2D(Local));
            TArray<FVector2D> Hexagon;
            for (int32 Side = 0; Side < 6; ++Side)
            {
                const double Angle = Side*PI/3. - PI*.5;
                Hexagon.Add(Point + FVector2D(FMath::Cos(Angle),FMath::Sin(Angle))*12.);
            }
            Fill(Hexagon, Color);
        }
        const auto DrawLadder = [&](FVector2D Position)
        {
            const FVector2D P = Map.Point(Position);
            for (double X : {-6.,6.}) Line({P+FVector2D(X,-9),P+FVector2D(X,9)}, Ladder, 2.8f);
            for (double Y : {-6.,0.,6.}) Line({P+FVector2D(-6,Y),P+FVector2D(6,Y)}, Ladder, 2.8f);
        };
        for (TActorIterator<AJTSPoolLadder> It(Pool->GetWorld()); It; ++It)
            if (It->Pool == Pool.Get() && It->bUseFixedLanding)
                DrawLadder(FVector2D(Pool->GetActorTransform().InverseTransformPosition(It->GetActorLocation())));
    }
    if (Viewer.IsValid() && JTSB3Progression::Has(Pool->GetWorld(), EJTSB3Module::Biology))
        for (TActorIterator<AJTSPlanetSurfaceCreature> It(Pool->GetWorld()); It; ++It)
        {
            const FVector Position = It->GetActorLocation();
            if (It->IsAlive() && JTSRoomSurvey::InRange(Viewer->GetActorLocation(), Position)
                && Pool->ContainsTacticalLocation(Position))
            {
                const auto Point = Map.Point(FVector2D(Pool->GetActorTransform().InverseTransformPosition(Position)));
                JTSRoomSurvey::Dot(Elements, Layer+2, Geometry, Point, 13.f, FLinearColor::Red);
            }
        }
    for (TActorIterator<AJTSCharacter> It(Pool->GetWorld()); It; ++It)
        if (*It == Viewer.Get() || (bTerrain && Pool->ContainsTacticalLocation(It->GetActorLocation())))
        {
            const FVector Local = Pool->GetActorTransform().InverseTransformPosition(It->GetActorLocation());
            const FVector2D Direction = FVector2D(Pool->GetActorTransform().InverseTransformVectorNoScale(
                It->GetActorForwardVector())).GetSafeNormal();
            const FVector2D Point = Map.Point(FVector2D(Local));
            const FVector2D Side(-Direction.Y, Direction.X);
            Fill({Point+Direction*14,Point-Direction*7+Side*7,Point-Direction*7-Side*7},
                *It == Viewer.Get() ? FLinearColor::White : FLinearColor(1.f,.78f,.35f));
        }
    if (Hovered != INDEX_NONE && HasCondenserAccess())
    {
        const double Remaining = FMath::Max(0., FJTSB3VoronoiIce::CooldownSeconds - Pool->GetCondenserAge(Hovered));
        Text(FVector2D(9, Geometry.GetLocalSize().Y-25),
            Remaining > 0 ? FText::Format(NSLOCTEXT("MarsB3", "Cooling", "冷凝器冷却 {0} 秒"), FMath::CeilToInt(Remaining))
                : NSLOCTEXT("MarsB3", "FreezeClick", "点击启动复冰"), Cyan, 18);
    }
    return Layer+3;
}

int32 SJTSB3TacticalMap::PickCondenser(const FGeometry& Geometry, const FVector2D& Pointer) const
{
    if (!HasCondenserAccess()) return INDEX_NONE;
    const FMapProjection Map(Geometry.GetLocalSize());
    for (int32 Zone = 0; Zone < FJTSB3VoronoiIce::ZoneCount; ++Zone)
        if (Zone != FJTSB3VoronoiIce::OpenWaterZone
            && FVector2D::DistSquared(Pointer, Map.Point(FJTSB3VoronoiIce::ZoneCenter(Zone))) <= FMath::Square(22.))
            return Zone;
    return INDEX_NONE;
}

FReply SJTSB3TacticalMap::OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
    const int32 Zone = PickCondenser(Geometry, Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()));
    if (Zone == INDEX_NONE || Event.GetEffectingButton() != EKeys::LeftMouseButton || !Viewer.IsValid())
        return FReply::Unhandled();
    Viewer->RequestB3Condenser(Pool.Get(), Zone);
    return FReply::Handled();
}

FReply SJTSB3TacticalMap::OnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event)
{
    Hovered = PickCondenser(Geometry, Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()));
    Invalidate(EInvalidateWidgetReason::Paint);
    return FReply::Unhandled();
}

void SJTSB3TacticalMap::OnMouseLeave(const FPointerEvent& Event)
{
    SLeafWidget::OnMouseLeave(Event);
    Hovered = INDEX_NONE;
    Invalidate(EInvalidateWidgetReason::Paint);
}
