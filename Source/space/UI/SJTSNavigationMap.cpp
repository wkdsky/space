#include "space/UI/SJTSNavigationMap.h"
#include "space/Ships/JTSCruiseAssist.h"
#include "space/Ships/JTSSpacecraftActor.h"
#include "space/UI/JTSCruiseNavigationWidget.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Brushes/SlateRoundedBoxBrush.h"

namespace
{
	const FLinearColor Ink(0.72f, 0.88f, 0.98f, 0.95f);
	const FLinearColor InkDim(0.48f, 0.68f, 0.82f, 0.72f);
	const FLinearColor PanelFill(0.025f, 0.045f, 0.075f, 0.78f);
	const FLinearColor PanelEdge(0.45f, 0.78f, 0.95f, 0.85f);

	FLinearColor PaletteColor(int32 PaletteIndex)
	{
		switch (PaletteIndex)
		{
		case 0: return FLinearColor(0.45f, 0.86f, 1.0f, 1.0f);
		case 1: return FLinearColor(0.95f, 0.48f, 0.32f, 1.0f);
		default: return FLinearColor(0.96f, 0.78f, 0.38f, 1.0f);
		}
	}

	const FSlateBrush* WhiteBrush()
	{
		return FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"));
	}

	void FillQuad(
		FSlateWindowElementList& OutDrawElements,
		int32 LayerId,
		const FGeometry& Geometry,
		const FVector2D& Origin,
		const FVector2D& Size,
		const FLinearColor& Color)
	{
		FSlateDrawElement::MakeBox(
			OutDrawElements,
			LayerId,
			Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(Origin)),
			WhiteBrush(),
			ESlateDrawEffect::None,
			Color);
	}

	void StrokeLine(
		FSlateWindowElementList& OutDrawElements,
		int32 LayerId,
		const FGeometry& Geometry,
		const FVector2D& From,
		const FVector2D& To,
		const FLinearColor& Color,
		float Thickness)
	{
		TArray<FVector2D> Points;
		Points.Add(From);
		Points.Add(To);
		FSlateDrawElement::MakeLines(
			OutDrawElements,
			LayerId,
			Geometry.ToPaintGeometry(),
			Points,
			ESlateDrawEffect::None,
			Color,
			true,
			Thickness);
	}

	void StrokeCircle(
		FSlateWindowElementList& OutDrawElements,
		int32 LayerId,
		const FGeometry& Geometry,
		const FVector2D& Center,
		float Radius,
		const FLinearColor& Color,
		float Thickness)
	{
		constexpr int32 Segments = 128;
		TArray<FVector2D> Points;
		Points.Reserve(Segments + 1);
		for (int32 Index = 0; Index <= Segments; ++Index)
		{
			const float Angle = (static_cast<float>(Index) / static_cast<float>(Segments)) * 2.0f * PI;
			Points.Add(Center + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Radius);
		}
		FSlateDrawElement::MakeLines(
			OutDrawElements,
			LayerId,
			Geometry.ToPaintGeometry(),
			Points,
			ESlateDrawEffect::None,
			Color,
			true,
			Thickness);
	}

	void StrokeEllipse(
		FSlateWindowElementList& OutDrawElements,
		int32 LayerId,
		const FGeometry& Geometry,
		const FVector2D& Center,
		const FVector2D& Radii,
		const FLinearColor& Color,
		float Thickness)
	{
		constexpr int32 Segments = 64;
		TArray<FVector2D> Points;
		Points.Reserve(Segments + 1);
		for (int32 Index = 0; Index <= Segments; ++Index)
		{
			const float Angle = (static_cast<float>(Index) / Segments) * 2.0f * PI;
			Points.Add(Center + FVector2D(FMath::Cos(Angle) * Radii.X, FMath::Sin(Angle) * Radii.Y));
		}
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId, Geometry.ToPaintGeometry(),
			Points, ESlateDrawEffect::None, Color, true, Thickness);
	}

	void StrokeRoundedRect(
		FSlateWindowElementList& OutDrawElements,
		int32 LayerId,
		const FGeometry& Geometry,
		const FVector2D& Origin,
		const FVector2D& Size,
		float Radius,
		const FLinearColor& Color,
		float Thickness)
	{
		constexpr int32 CornerSteps = 6;
		TArray<FVector2D> Points;
		Points.Reserve(CornerSteps * 4 + 1);
		const FVector2D Corners[4] = {
			Origin + FVector2D(Radius, Radius),
			Origin + FVector2D(Size.X - Radius, Radius),
			Origin + FVector2D(Size.X - Radius, Size.Y - Radius),
			Origin + FVector2D(Radius, Size.Y - Radius)
		};
		const float StartAngles[4] = { PI, PI * 1.5f, 0.0f, PI * 0.5f };
		for (int32 Corner = 0; Corner < 4; ++Corner)
		{
			for (int32 Step = 0; Step < CornerSteps; ++Step)
			{
				const float Angle = StartAngles[Corner] + (PI * 0.5f) * (static_cast<float>(Step) / static_cast<float>(CornerSteps));
				Points.Add(Corners[Corner] + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Radius);
			}
		}
		const FVector2D ClosingPoint = Points[0];
		Points.Add(ClosingPoint);
		FSlateDrawElement::MakeLines(
			OutDrawElements,
			LayerId,
			Geometry.ToPaintGeometry(),
			Points,
			ESlateDrawEffect::None,
			Color,
			true,
			Thickness);
	}
}


namespace
{
	FLinearColor Opacity(FLinearColor Color, float Alpha) { Color.A *= FMath::Clamp(Alpha, 0.0f, 1.0f); return Color; }
	float Ease(float T) { T = FMath::Clamp(T, 0.0f, 1.0f); return T * T * (3.0f - 2.0f * T); }
	void Mesh(FSlateWindowElementList& Elements, int32 Layer, const FGeometry& Geometry,
		const TArray<FVector2D>& Points, const TArray<FLinearColor>& Colors, const TArray<SlateIndex>& Indices)
	{
		if (Points.IsEmpty() || Indices.IsEmpty()) return;
		TArray<FSlateVertex> Vertices;
		Vertices.Reserve(Points.Num());
		for (int32 I = 0; I < Points.Num(); ++I)
			Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Geometry.GetAccumulatedRenderTransform(),
				FVector2f(Points[I]), FVector2f::ZeroVector, Colors[I].ToFColor(true)));
		FSlateDrawElement::MakeCustomVerts(Elements, Layer, WhiteBrush()->GetRenderingResource(), Vertices, Indices, nullptr, 0, 0);
	}
	void Disc(FSlateWindowElementList& Elements, int32 Layer, const FGeometry& Geometry,
		const FVector2D& Center, float Radius, const FLinearColor& Color)
	{
		TArray<FVector2D> Points; TArray<FLinearColor> Colors; TArray<SlateIndex> Indices;
		Points.Add(Center); Colors.Add(Color);
		for (int32 I = 0; I <= 128; ++I)
		{
			const float Angle = 2 * PI * I / 128;
			Points.Add(Center + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Radius); Colors.Add(Color);
			if (I > 0) { Indices.Add(0); Indices.Add(I); Indices.Add(I + 1); }
		}
		Mesh(Elements, Layer, Geometry, Points, Colors, Indices);
	}
	void Arrow(FSlateWindowElementList& Elements, int32 Layer, const FGeometry& Geometry,
		const FVector2D& Position, FVector2D Direction, float Radius, const FLinearColor& Color)
	{
		if (!Direction.Normalize()) Direction = FVector2D(0, -1);
		const FVector2D Side(-Direction.Y, Direction.X);
		TArray<FVector2D> Points = { Position + Direction * Radius, Position - Direction * Radius * 0.7 + Side * Radius * 0.65,
			Position - Direction * Radius * 0.4, Position - Direction * Radius * 0.7 - Side * Radius * 0.65 };
		TArray<FLinearColor> Colors; Colors.Init(Color, 4);
		Mesh(Elements, Layer, Geometry, Points, Colors, {0, 1, 2, 0, 2, 3});
	}
}

void SJTSCruiseNavigation::SetFullScreenGroundMap(bool bFullScreen)
{
	if (bFullScreenGroundMap == bFullScreen) return;
	bFullScreenGroundMap = bFullScreen;
	ResetSurfaceView();
	Invalidate(EInvalidateWidgetReason::Paint);
}

void SJTSCruiseNavigation::ResetSurfaceView()
{
	SurfacePan = FVector2D::ZeroVector;
	SurfaceScale = bFullScreenGroundMap ? 2.f : 1.f;
	SelectedWaypoint.Reset();
}

FVector2D SJTSCruiseNavigation::GetGroundCenter(const FVector2D& Size) const
{
	return FVector2D(Size.X * .5, Size.Y * .5 - (bFullScreenGroundMap ? 0. : 10.));
}

double SJTSCruiseNavigation::GetGroundRadius(const FVector2D& Size) const
{
	// The terrain capture is square. Crop its vertical extent to fill the glass without stretching it.
	const double Span = bFullScreenGroundMap ? FMath::Max(Size.X, Size.Y) : FMath::Min(Size.X - 48, Size.Y - 172);
	return FMath::Max(1., Span * .5);
}

FVector2D SJTSCruiseNavigation::GetGroundMarkerOffset(const FVector2D& Position, const FVector2D& Size, double Edge) const
{
	const double Radius = GetGroundRadius(Size);
	const FVector2D Limit = bFullScreenGroundMap ? Size * (.5 * Edge) : FVector2D(Radius * Edge);
	const FVector2D Offset = Position * Radius;
	const double Extent = FMath::Max(FMath::Abs(Offset.X) / FMath::Max(1., Limit.X),
		FMath::Abs(Offset.Y) / FMath::Max(1., Limit.Y));
	return Offset / FMath::Max(1., Extent);
}

void SJTSCruiseNavigation::SetSurfaceTexture(UObject* Resource)
{
	SurfaceBrush.SetResourceObject(Resource);
	SurfaceBrush.DrawAs = ESlateBrushDrawType::Image;
	SurfaceBrush.Mirroring = ESlateBrushMirrorType::NoMirror;
	SurfaceBrush.ImageSize = FVector2D(512, 512);
	Invalidate(EInvalidateWidgetReason::Paint);
}

void SJTSCruiseNavigation::SetPresentation(const FJTSNavigationMapFrame& InFrame)
{
	if (!bInitialized)
	{
		GlobalBlend = InFrame.Stage == EJTSNavigationMapStage::Interstellar ? 1.f : 0.f;
		Zoom = static_cast<float>(InFrame.Stage);
		GroundBlend = InFrame.bGroundMap ? 1 : 0;
		bInitialized = true;
	}
	if (Frame.Stage != InFrame.Stage || InFrame.SystemId != Frame.SystemId)
	{
		ChartHits.Reset();
		DepartingMoons.Reset();
		DepartureAnchor = FVector2D::ZeroVector;
		if (InFrame.Stage == EJTSNavigationMapStage::Interstellar && Frame.SystemId == InFrame.SystemId)
		{
			// Even an uncharted system collapses towards its last primary, never into the ship.
			for (const auto& Contact : Frame.Systems)
			{
				if (Contact.bPrimary) DepartureAnchor = Contact.LocalPosition;
				else DepartingMoons.Add(Contact.LocalPosition);
			}
		}
	}
	Frame = InFrame;
	if (Frame.bGroundMap)
	{
		GroundFrame = Frame;
		ChartHits.Reset();
	}
	Invalidate(EInvalidateWidgetReason::Paint);
}

void SJTSCruiseNavigation::Tick(const FGeometry& Geometry, double CurrentTime, float DeltaTime)
{
	SLeafWidget::Tick(Geometry, CurrentTime, DeltaTime);
	// Editor/background frame throttling can clamp DeltaTime; presentation follows Slate's real clock.
	const double Elapsed = LastTickTime > 0 ? FMath::Max(0.0, CurrentTime - LastTickTime) : DeltaTime;
	LastTickTime = CurrentTime;
	const float OldZoom = Zoom, OldGround = GroundBlend, OldBlend = GlobalBlend;
	GlobalBlend = FJTSNavigationMapModel::AdvanceZoom(GlobalBlend,
		Frame.Stage == EJTSNavigationMapStage::Interstellar ? 1. : 0., Elapsed, Frame.TransitionSeconds);
	if (GlobalBlend >= 1.f) DepartingMoons.Reset();
	Zoom = FJTSNavigationMapModel::AdvanceZoom(Zoom, static_cast<double>(Frame.Stage), Elapsed, Frame.TransitionSeconds);
	GroundBlend = FMath::FInterpConstantTo(GroundBlend, Frame.bGroundMap ? 1.0f : 0.0f, static_cast<float>(Elapsed), 2.5f);
	if (OldZoom != Zoom || OldGround != GroundBlend || OldBlend != GlobalBlend) Invalidate(EInvalidateWidgetReason::Paint);
}

int32 SJTSCruiseNavigation::OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect,
	FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const
{
	const FVector2D Size = Geometry.GetLocalSize();
	const FLinearColor Tint = Style.GetColorAndOpacityTint();
	if (!Frame.bGroundMap)
	{
		Elements.PushClip(FSlateClippingZone(Geometry));
		PaintFlight(Elements, Layer, Geometry, Tint);
		Elements.PopClip();
		return Layer + 27;
	}
	FillQuad(Elements, Layer, Geometry, FVector2D::ZeroVector, Size, PanelFill * Tint);
	if (bFullScreenGroundMap && GroundBlend > 0)
	{
		Elements.PushClip(FSlateClippingZone(Geometry));
		PaintGround(Elements, Layer + 14, Geometry, Opacity(Tint, Ease(GroundBlend)));
		Elements.PopClip();
		return Layer + 27;
	}
	StrokeRoundedRect(Elements, Layer + 1, Geometry, FVector2D(2, 2), Size - FVector2D(4, 4), 12, PanelEdge * Tint, 1.5f);
	const auto TitleFont = FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 22);
	const auto SmallFont = FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 18);
	const FString StageName = TEXT("地表定位");
	const FString Context = TEXT("视角朝上 / 地形");
	DrawText(Elements, Layer + 2, Geometry, TitleFont, StageName, FVector2D(24, 16), Ink * Tint, ETextJustify::Left);
	DrawText(Elements, Layer + 2, Geometry, SmallFont, Context, FVector2D(Size.X - 24, 20), InkDim * Tint, ETextJustify::Right);
	for (int32 I = 0; I < 3; ++I)
	{
		const float Weight = FMath::Max(0.0f, 1.0f - FMath::Abs(Zoom - I));
		FillQuad(Elements, Layer + 1, Geometry, FVector2D(20 + I * (Size.X - 40) / 3, 52),
			FVector2D((Size.X - 48) / 3, 2), Opacity(PanelEdge * Tint, 0.2f + Weight * 0.8f));
	}
	Elements.PushClip(FSlateClippingZone(Geometry.ToPaintGeometry(FVector2D(Size.X - 24, Size.Y - 148), FSlateLayoutTransform(FVector2D(12, 64)))));
	if (GroundBlend > 0) PaintGround(Elements, Layer + 14, Geometry, Opacity(Tint, Ease(GroundBlend)));
	Elements.PopClip();
	StrokeLine(Elements, Layer + 25, Geometry, FVector2D(20, Size.Y - 78), FVector2D(Size.X - 20, Size.Y - 78), Opacity(InkDim * Tint, 0.6f), 1);
	if (Frame.bGroundMap)
	{
		DrawText(Elements, Layer + 26, Geometry, TitleFont, SelectedWaypoint.IsEmpty() ? (Frame.bIndoor ? Frame.InteriorName : Frame.PlanetName) : SelectedWaypoint, FVector2D(24, Size.Y - 63), Ink * Tint, ETextJustify::Left);
		DrawText(Elements, Layer + 26, Geometry, SmallFont, Frame.Coordinates, FVector2D(Size.X - 24, Size.Y - 61), Ink * Tint, ETextJustify::Right);
		DrawText(Elements, Layer + 26, Geometry, SmallFont, TEXT("● 玩家   △ 飞船"), FVector2D(24, Size.Y - 31), InkDim * Tint, ETextJustify::Left);
		const FString Range = Frame.bHasShip ? FString::Printf(TEXT("飞船 %.0f m"), Frame.ShipSurfaceDistance / 100) : TEXT("飞船信号未连接");
		DrawText(Elements, Layer + 26, Geometry, SmallFont, Range, FVector2D(Size.X - 24, Size.Y - 31), InkDim * Tint, ETextJustify::Right);
	}
	return Layer + 27;
}

void SJTSCruiseNavigation::PaintFlight(FSlateWindowElementList& Elements, int32 Layer,
	const FGeometry& Geometry, const FLinearColor& Tint) const
{
	ChartHits.Reset();
	const FVector2D Size = Geometry.GetLocalSize();
	const FVector2D Center(Size.X * .5, (Size.Y - 54) * .5);
	const double Radius = FMath::Min(Size.X * .41, Size.Y * .326);
	const FLinearColor Base = FLinearColor(.006f, .016f, .033f, .94f) * Tint;
	const FLinearColor Aqua = FLinearColor(.21f, .98f, .83f) * Tint;
	const FLinearColor White = FLinearColor(.86f, .95f, 1.f) * Tint;
	const FLinearColor Muted = FLinearColor(.41f, .65f, .78f) * Tint;
	const FLinearColor Amber = FLinearColor(1.f, .63f, .22f) * Tint;
	const auto Title = FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 22);
	const auto Font = FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 19);
	const auto Small = FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 17);
	const auto Text = [&](int32 Z, const FSlateFontInfo& Face, const FString& Value, FVector2D P,
		FLinearColor Color, ETextJustify::Type Align = ETextJustify::Left)
	{
		DrawText(Elements, Layer + Z, Geometry, Face, Value, P, Color, Align);
	};
	const auto Line = [&](int32 Z, FVector2D A, FVector2D B, FLinearColor Color, float Width)
	{
		StrokeLine(Elements, Layer + Z, Geometry, A, B, Color, Width);
	};
	const auto Ring = [&](int32 Z, FVector2D P, float R, FLinearColor Color, float Width)
	{
		StrokeCircle(Elements, Layer + Z, Geometry, P, R, Color, Width);
	};
	const auto Unit = [](double Degrees)
	{
		const double A = FMath::DegreesToRadians(Degrees);
		return FVector2D(FMath::Sin(A), -FMath::Cos(A));
	};

	// Ship-up bearing dial. Range controls radius only, including during stage changes.
	static const FSlateRoundedBoxBrush Back(FLinearColor::White, 18.f);
	FSlateDrawElement::MakeBox(Elements, Layer, Geometry.ToPaintGeometry(), &Back, ESlateDrawEffect::None, Base);
	StrokeRoundedRect(Elements, Layer + 1, Geometry, FVector2D(2), Size - FVector2D(4), 17, Opacity(Muted, .52f), 1.5f);
	FillQuad(Elements, Layer + 1, Geometry, FVector2D(22, 19), FVector2D(5, 25), Aqua);
	const bool bGlobal = Frame.Stage == EJTSNavigationMapStage::Interstellar;
	const double Wide = Ease(GlobalBlend);
	const float Reveal = bGlobal ? Wide : 1. - Wide;
	const auto* Primary = Frame.Systems.FindByPredicate([](const auto& C) { return C.bActive && C.bPrimary; });
	const FVector2D Anchor = Primary ? FMath::Lerp(Primary->LocalPosition, Primary->Position, Wide) : DepartureAnchor;
	Text(10, Title, bGlobal ? FString(TEXT("星际航图")) : Frame.SystemTitle(), FVector2D(39, 13), White);
	FString Header = bGlobal ? FString::Printf(TEXT("%d 个星域"), Frame.Systems.Num())
		: FString::Printf(TEXT("%d 个天体"), Frame.Systems.Num());
	if (Frame.Stage == EJTSNavigationMapStage::Surface)
	{
		const double Meters = FMath::Max(0.f, Frame.Altitude) / 100.;
		Header = Meters < 1000. ? FString::Printf(TEXT("高度  %.0f m"), Meters)
			: FString::Printf(TEXT("高度  %.2f km"), Meters / 1000.);
	}
	else if (Frame.DriverShip.IsValid() && !Frame.Systems.IsEmpty())
		Header = Frame.bAutoCruise ? TEXT("G  解除巡航") : TEXT("G  锁定    Alt  点选");
	Text(10, Font, Header, FVector2D(Size.X - 22, 16), Frame.bAutoCruise ? Aqua : Muted, ETextJustify::Right);

	// Keep the heading cone behind chart symbols and text.
	Disc(Elements, Layer + 1, Geometry, Center, Radius, FLinearColor(.012f,.043f,.068f,.72f) * Tint);
	Mesh(Elements, Layer + 2, Geometry,
		{Center, Center + Unit(-6) * Radius, Center + Unit(6) * Radius},
		{Opacity(Aqua,.025f), Opacity(Aqua,.22f), Opacity(Aqua,.22f)}, {0,1,2});
	for (int32 Side : {-1,1})
	{
		TArray<FVector2D> Arc;
		for (int32 I = -16; I <= 16; ++I) Arc.Add(Center + Unit(Side * 90 + I) * (Radius + 7.));
		FSlateDrawElement::MakeLines(Elements, Layer + 2, Geometry.ToPaintGeometry(), Arc,
			ESlateDrawEffect::None, Opacity(Muted,.52f), true, 2.5f);
	}
	// The dial stays fixed as the range rings expand on arrival and contract on departure.
	if (Wide > 0. && Wide < 1.)
		Ring(2, Center, Radius * (1. - Wide), Opacity(Aqua, .55f * FMath::Sin(PI * Wide)), 2.f);
	if (!Primary && bGlobal && Wide < 1. && !DepartureAnchor.IsNearlyZero())
		Disc(Elements, Layer + 3, Geometry, Center + DepartureAnchor * Radius, 9.f, Opacity(Muted, 1. - Wide));
	for (const FVector2D& Offset : DepartingMoons)
	{
		const FVector2D Point = Center + FMath::Lerp(Offset, Anchor, Wide) * Radius;
		Disc(Elements, Layer + 3, Geometry, Point, 5.f, Opacity(Muted, 1. - Wide));
	}
	for (double Fraction : {.36, .68, 1.})
		Ring(2, Center, Radius * Fraction, Opacity(Muted, Fraction == 1. ? .48f : .23f), 1.5f);
	for (int32 I = 0; I < 72; ++I)
	{
		const FVector2D Axis = Unit(I * 5.);
		const bool bMajor = I % 6 == 0;
		Line(2, Center + Axis * (Radius - (bMajor ? 12 : 5)), Center + Axis * Radius,
			Opacity(Muted, bMajor ? .85f : .42f), bMajor ? 2.4f : 1.4f);
		if (I % 18 == 0)
			Line(2, Center + Axis * 32., Center + Axis * (Radius - 15.), Opacity(Muted, .28f), 1.4f);
	}
	const FVector2D Nose = Center - FVector2D(0, Radius);
	for (double Sign : {-1., 1.})
	{
		Line(3, Nose + FVector2D(Sign * 11, 7), Nose - FVector2D(0, 5), Aqua, 3);
		Line(2, Center + FVector2D(Sign * 5, -30), Center + Unit(Sign * 6) * (Radius - 12), Opacity(Aqua,.44f), 1.5f);
	}
	Line(2, Center - FVector2D(0, 32), Nose + FVector2D(0, 11), Opacity(Aqua, .50f), 2.f);
	Ring(3, Center, 30, Opacity(Aqua,.38f), 1.6f);
	Arrow(Elements, Layer + 5, Geometry, Center, FVector2D(0,-1), 19, White);
	for (double Side : {-1.,1.})
	{
		const FVector2D Wing = Center + FVector2D(14. * Side, 0);
		Line(5, Wing - FVector2D(0, 8), Wing + FVector2D(0, 12), Muted, 3.f);
		Line(6, Wing + FVector2D(0, 14), Wing + FVector2D(0, 18), Aqua, 4.f);
	}

	const bool bFocus = Frame.Systems.IsValidIndex(Frame.RouteIndex);
	const auto* Focus = bFocus ? &Frame.Systems[Frame.RouteIndex] : nullptr;
	const auto AlphaFor = [&](const FJTSNavigationMapSystem& C) { return &C == Primary ? 1.f : Reveal; };
	TArray<int32, TInlineAllocator<8>> Order;
	if (Focus) Order.Add(Frame.RouteIndex);
	for (int32 I = 0; I < Frame.Systems.Num(); ++I)
		if (Frame.RouteIndex != I) Order.Add(I);
	TArray<FBox2D> Occupied;
	Occupied.Emplace(Center - FVector2D(36), Center + FVector2D(36));
	Occupied.Emplace(Nose - FVector2D(14, 7), Nose + FVector2D(14, 10));
	// Keep exact bearings. Coincident targets share a point, with independent clickable labels.
	TArray<FVector2D, TInlineAllocator<8>> Points;
	for (int32 I : Order)
	{
		const auto& Contact = Frame.Systems[I];
		// Only the primary bridges both charts. Secondary labels use their final slots
		// while the corresponding dots move, so layout never chases the animation.
		const FVector2D Offset = &Contact == Primary ? Anchor : bGlobal ? Contact.Position : Contact.LocalPosition;
		const FVector2D P = Center + Offset * Radius;
		Points.Add(P);
		Occupied.Emplace(P - FVector2D(17), P + FVector2D(17));
		if (&Contact == Focus)
		{
			const FVector2D Axis = Offset.GetSafeNormal();
			for (double D = 34.; D < Offset.Size() * Radius - 16.; D += 13.)
				Line(3, Center + Axis * D, Center + Axis * (D + 6.), Opacity(Aqua, AlphaFor(Contact)), 2.5f);
		}
	}
	const auto FormatRange = [](const FJTSNavigationMapSystem& Contact)
	{
		if (Contact.DistanceKm < 1.) return FString::Printf(TEXT("%.0f m"), Contact.DistanceKm * 1000.);
		return Contact.DistanceKm >= 1.e7 ? UJTSCruiseNavigationWidget::FormatAstronomicalRange(Contact.RangeCentimeters)
			: FJTSNavigationMapModel::DistanceText(Contact.DistanceKm);
	};
	const auto Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	for (int32 K = 0; K < Order.Num(); ++K)
	{
		const auto& Contact = Frame.Systems[Order[K]];
		const bool bSelected = &Contact == Focus;
		const float Alpha = AlphaFor(Contact);
		const bool bInteractive = Alpha > .72f;
		const bool bSun = Contact.Symbol == EJTSChartSymbol::Stellar;
		const FVector2D P = Points[K];
		const FVector2D Dot = &Contact == Primary ? P : bGlobal
			? Center + Contact.Position * (Radius * (1.1 - .1 * Wide))
			: Center + FMath::Lerp(Contact.LocalPosition, Anchor, Wide) * Radius;
		const FLinearColor Color = Opacity(bSelected ? Aqua : bSun ? Amber : PaletteColor(Contact.Palette) * Tint, Alpha);
		bool bShared = false, bCovered = false;
		int32 Neighbors = 0;
		for (int32 J = 0; J < Points.Num(); ++J)
		{
			if (J == K) continue;
			const double D2 = FVector2D::DistSquared(P, Points[J]);
			bShared |= D2 < 32 * 32;
			// A fading contact must never obscure the primary during a scope change.
			const auto& Other = Frame.Systems[Order[J]];
			const bool bBridging = Primary && Reveal < 1.f && (&Contact == Primary || &Other == Primary);
			bCovered |= (bBridging ? &Other == Primary : J < K) && D2 < 20 * 20;
			if (J < K && D2 < 32 * 32) ++Neighbors;
		}
		if (!bCovered)
		{
			const float R = Contact.bPrimary ? 9.f : 5.f;
			Disc(Elements, Layer + 5, Geometry, Dot, R, bSun ? Opacity(Amber, Alpha) : Color);
			if (bSun)
			{
				for (int32 I = 0; I < 8; ++I)
				{
					const FVector2D Ray = Unit(I * 45.);
					Line(6, Dot + Ray * 12., Dot + Ray * 17., Opacity(Amber, Alpha), 2.2f);
				}
			}
			else if (Contact.Symbol == EJTSChartSymbol::JupiterBands)
				for (int32 Y : {-3, 2}) Line(6, Dot + FVector2D(-8, Y), Dot + FVector2D(8, Y), Opacity(Base,Alpha), 1.8f);
			if (Contact.bPrimary && !bSun)
				StrokeEllipse(Elements, Layer + 6, Geometry, Dot, FVector2D(18, 5), Opacity(Color, Wide), 1.8f);
			if (bSelected || bShared || !Contact.bPrimary)
				Ring(6, Dot, bSun ? 20 : bSelected ? 15 : 10, Opacity(Color, bSelected ? 1.f : .55f), bSelected ? 2.6f : 1.5f);
			if (bInteractive) ChartHits.Add({FBox2D(Dot - FVector2D(16), Dot + FVector2D(16)), Contact.Target});
		}
		const FString Pitch = Contact.IsLevel() ? TEXT("同高")
			: FString::Printf(TEXT("%s%.0f°"), Contact.Elevation > 0 ? TEXT("上") : TEXT("下"), FMath::Abs(Contact.Elevation));
		const FVector2D NameSize = Measure->Measure(Contact.Name, Font);
		const FVector2D PitchSize = Measure->Measure(Pitch, Small);
		const FString Range = FormatRange(Contact);
		const FVector2D RangeSize = Measure->Measure(Range, Small);
		FVector2D Extent(FMath::Max(NameSize.X + PitchSize.X + 28, RangeSize.X + 16),
			FMath::Max(NameSize.Y, PitchSize.Y) + RangeSize.Y + 5);
		const double Side = (P.X < Center.X - 12. ? -1. : 1.) * (Neighbors % 2 ? -1. : 1.);
		const FVector2D Desired = P + FVector2D(Side * (Extent.X * .5 + 28.), -Extent.Y * .5);
		auto Box = FJTSNavigationMapModel::PlaceLabel(Size, Desired, Extent, Occupied);
		const bool bCompact = !Box.bIsValid;
		if (bCompact)
		{
			// Keep the name selectable. Selecting it restores full detail in the first slot.
			Extent = NameSize + FVector2D(18, 5);
			Box = FJTSNavigationMapModel::PlaceLabel(Size, Desired, Extent, Occupied);
			if (!Box.bIsValid) continue;
		}
		Occupied.Add(Box);
		if (bInteractive) ChartHits.Add({Box, Contact.Target});
		const FVector2D Edge = Box.GetClosestPointTo(P);
		Line(4, Dot + (Edge - Dot).GetSafeNormal() * 13., Edge, Opacity(Color, .74f * Alpha), 1.7f);
		static const FSlateRoundedBoxBrush Plate(FLinearColor::White, 6.f);
		FSlateDrawElement::MakeBox(Elements, Layer + 7, Geometry.ToPaintGeometry(Extent, FSlateLayoutTransform(Box.Min)),
			&Plate, ESlateDrawEffect::None, Opacity(bSelected ? FLinearColor(.014f,.125f,.139f) * Tint : Base, Alpha));
		Line(8, Box.Min + FVector2D(2, 8), FVector2D(Box.Min.X + 2, Box.Max.Y - 8), Color, 2.5f);
		Text(8, Font, Contact.Name, Box.Min + FVector2D(9, 2), Opacity(bSelected ? Aqua : White, Alpha));
		if (bCompact) continue;
		Text(8, Small, Range, Box.Min + FVector2D(9, NameSize.Y + 1), Opacity(bSelected ? White : Muted, Alpha));
		Text(8, Small, Pitch, Box.Min + FVector2D(NameSize.X + 19, 4), Opacity(Contact.IsLevel() ? Aqua :
			Contact.Elevation > 0 ? Muted : Amber, Alpha));
	}

	const double Y = Size.Y - 108;
	Line(9, FVector2D(22, Y), FVector2D(Size.X - 22, Y), Opacity(Muted, .4f), 1.5f);
	if (!Focus)
	{
		Text(10, Title, TEXT("暂无导航坐标"), FVector2D(Center.X, Y + 33), Muted, ETextJustify::Center);
		return;
	}
	const double Right = Size.X - 22.;
	const FString Range = FormatRange(*Focus);
	Line(9, FVector2D(144, Y + 60), FVector2D(144, Y + 87), Opacity(Muted,.45f), 1.5f);
	Line(9, FVector2D(310, Y + 60), FVector2D(310, Y + 87), Opacity(Muted,.45f), 1.5f);
	Text(10, Title, bGlobal ? Focus->Name + TEXT("星域") : Focus->Name, FVector2D(22, Y + 8), Aqua);
	Text(10, Font, Range, FVector2D(Right, Y + 11), White, ETextJustify::Right);
	const bool bDirect = Focus->TravelAlignment >= FMath::Cos(FMath::DegreesToRadians(2.f));
	const bool bApproach = Focus->TravelAlignment > .01f;
	const bool bAway = Focus->TravelAlignment < -.01f;
	const FString Motion = !Focus->bMoving ? TEXT("静止") : bAway ? TEXT("远离") : !bApproach ? TEXT("横移")
		: bDirect ? TEXT("直飞") : TEXT("接近");
	const FString Heading = Focus->IsAligned() ? TEXT("已对准") : FMath::Abs(Focus->Elevation) > 89.9f ? TEXT("垂直")
		: FMath::Abs(Focus->Bearing) < .5f ? TEXT("正前") : FMath::Abs(Focus->Bearing) > 179.5f ? TEXT("正后")
		: FString::Printf(TEXT("%s %.0f°"), Focus->Bearing > 0 ? TEXT("右") : TEXT("左"), FMath::Abs(Focus->Bearing));
	const FString Pitch = Focus->IsLevel() ? TEXT("同一水平") : FString::Printf(TEXT("%s %.1f°"),
		Focus->Elevation > 0 ? TEXT("抬头") : TEXT("低头"), FMath::Abs(Focus->Elevation));
	Text(10, Font, Heading, FVector2D(22, Y + 59), Focus->IsAligned() ? Aqua : White);
	Text(10, Font, Pitch, FVector2D(164, Y + 59), Focus->IsLevel() ? Aqua : White);
	FString Travel = Motion;
	if (bDirect && Focus->ClosingKmPerSecond > 0.)
	{
		const FString Eta = FJTSNavigationMapModel::EtaText(Focus->DistanceKm, Focus->ClosingKmPerSecond);
		const FString WithEta = Travel + TEXT("  ") + Eta;
		if (Measure->Measure(WithEta, Font).X <= Right - 320.) Travel = WithEta;
	}
	Text(10, Font, Travel, FVector2D(Right, Y + 59), bAway ? Amber : bApproach ? Aqua : Muted, ETextJustify::Right);
}

void SJTSCruiseNavigation::PaintGround(FSlateWindowElementList& Elements, int32 Layer,
	const FGeometry& Geometry, const FLinearColor& Tint) const
{
	const auto& Data = GroundFrame;
	if (!Data.Terrain) return;
	const FVector2D Size = Geometry.GetLocalSize();
	const FVector2D Center = GetGroundCenter(Size);
	const double Reach = GetGroundRadius(Size);
    for (const auto& W:Data.Waypoints)
    {
        DrawText(Elements,Layer+8,Geometry,FCoreStyle::GetDefaultFontStyle(TEXT("Regular"),16),
            FString::Printf(TEXT("◆ %s %.0fm"),*W.Name,W.Meters),
            Center+GetGroundMarkerOffset(W.Position, Size, .88),Ink*Tint,ETextJustify::Center);
    }
	const FVector2D Origin = Center - FVector2D(Reach, Reach);
	if (SurfaceBrush.GetResourceObject())
		FSlateDrawElement::MakeBox(Elements, Layer, Geometry.ToPaintGeometry(FVector2D(Reach * 2, Reach * 2),
			FSlateLayoutTransform(Origin)), &SurfaceBrush, ESlateDrawEffect::IgnoreTextureAlpha, Tint);
	if (!bFullScreenGroundMap)
		StrokeRoundedRect(Elements, Layer + 1, Geometry, Origin, FVector2D(Reach * 2, Reach * 2), 2, Opacity(InkDim * Tint, 0.5f), 1);
	const auto Font = FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 18);
	const FVector2D Player = Center + GetGroundMarkerOffset(Data.PlayerPosition, Size, .94);
	if (Data.bHasShip)
	{
		const FVector2D Ship = Center + GetGroundMarkerOffset(Data.ShipPosition, Size, .91);
		StrokeLine(Elements, Layer + 3, Geometry, Player, Ship, Opacity(PaletteColor(2) * Tint, 0.5f), 1);
		StrokeCircle(Elements, Layer + 4, Geometry, Ship, 17, Opacity(PaletteColor(2) * Tint, 0.3f), 1);
		Arrow(Elements, Layer + 5, Geometry, Ship, Data.ShipPosition.Size() > 1 ? Ship - Center : Data.ShipHeading, 12, PaletteColor(2) * Tint);
		if (FVector2D::Distance(Player, Ship) > 36)
		{
			const FString ShipLabel = bFullScreenGroundMap
				? FString::Printf(TEXT("飞船 %.0f m"), Data.ShipSurfaceDistance / 100.0)
				: TEXT("飞船");
			DrawText(Elements, Layer + 5, Geometry, Font, ShipLabel, Ship + FVector2D(0, 20), PaletteColor(2) * Tint, ETextJustify::Center);
		}
	}
	if (Data.bPlayerOnFoot)
	{
		Disc(Elements, Layer + 6, Geometry, Player, 7, Ink * Tint);
		StrokeCircle(Elements, Layer + 6, Geometry, Player, 13, Opacity(Ink * Tint, 0.65f), 1.6f);
		Arrow(Elements, Layer + 6, Geometry, Player + Data.PlayerHeading * 24, Data.PlayerHeading, 7, Ink * Tint);
	}
	const FVector2D Compass = bFullScreenGroundMap ? FVector2D(42, 38) : Origin + FVector2D(28, 36);
	Disc(Elements, Layer + 7, Geometry, Compass, 24, Opacity(PanelFill * Tint, .9f));
	Arrow(Elements, Layer + 8, Geometry, Compass, Data.NorthHeading, 12, Ink * Tint);
	DrawText(Elements, Layer + 8, Geometry, Font, TEXT("N"), Compass + FVector2D(0, 24), Ink * Tint, ETextJustify::Center);
	const FVector2D ScaleStart = bFullScreenGroundMap ? FVector2D(24, Size.Y - 23) : Origin + FVector2D(12, Reach * 2 - 26);
	const double ScalePixels = Reach * (bFullScreenGroundMap ? .25 : .5);
	StrokeLine(Elements, Layer + 7, Geometry, ScaleStart, ScaleStart + FVector2D(ScalePixels, 0), Ink * Tint, 2);
	DrawText(Elements, Layer + 7, Geometry, Font, FString::Printf(TEXT("%.0f m"), Data.GroundHalfWidth * ScalePixels / Reach / 100.),
		ScaleStart + FVector2D(0, -27), Ink * Tint, ETextJustify::Left);
	if (bFullScreenGroundMap)
	{
		const FString Location = SelectedWaypoint.IsEmpty() ? (Data.bIndoor ? Data.InteriorName : Data.PlanetName) : SelectedWaypoint;
		const auto SmallFont = FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 18);
		DrawText(Elements, Layer + 9, Geometry, Font, Location, FVector2D(Size.X - 24, Size.Y - 57), Ink * Tint, ETextJustify::Right);
		DrawText(Elements, Layer + 9, Geometry, SmallFont, Data.Coordinates, FVector2D(Size.X - 24, Size.Y - 31), Ink * Tint, ETextJustify::Right);
	}
	if (!SurfaceBrush.GetResourceObject())
		DrawText(Elements, Layer + 7, Geometry, Font, TEXT("地表扫描中"), Center, InkDim * Tint, ETextJustify::Center);
}

void SJTSCruiseNavigation::DrawText(
		FSlateWindowElementList& OutDrawElements,
		int32 LayerId,
		const FGeometry& Geometry,
		const FSlateFontInfo& Font,
		const FString& Text,
		const FVector2D& Position,
		const FLinearColor& Color,
		ETextJustify::Type Justify) const
	{
		FVector2D DrawPosition = Position;
		if (Justify != ETextJustify::Left)
		{
			const FVector2D Measured = FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Text, Font);
			DrawPosition.X -= Justify == ETextJustify::Center ? Measured.X * 0.5f : Measured.X;
		}
		FSlateDrawElement::MakeText(
			OutDrawElements,
			LayerId,
			Geometry.ToPaintGeometry(FVector2D(360.0f, 56.0f), FSlateLayoutTransform(DrawPosition)),
			Text,
			Font,
			ESlateDrawEffect::None,
			Color);
	}

FReply SJTSCruiseNavigation::OnMouseButtonDown(const FGeometry& G,const FPointerEvent& E)
{
	if (E.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
	if (!Frame.bGroundMap)
	{
		if (!Frame.DriverShip.IsValid()) return FReply::Unhandled();
		const FVector2D Local = G.AbsoluteToLocal(E.GetScreenSpacePosition());
		for (const auto& Hit : ChartHits)
			if (Hit.Target.IsValid() && Hit.Bounds.IsInside(Local))
			{
				JTSCruiseAssist::Toggle(Frame.DriverShip.Get(), Hit.Target.Get());
				return FReply::Handled();
			}
		return FReply::Unhandled();
	}
    LastPointer=PointerOrigin=G.AbsoluteToLocal(E.GetScreenSpacePosition());
    return FReply::Handled().CaptureMouse(SharedThis(this));
}
FReply SJTSCruiseNavigation::OnMouseMove(const FGeometry& G,const FPointerEvent& E)
{
    if(!HasMouseCapture()) return FReply::Unhandled();
    const FVector2D P=G.AbsoluteToLocal(E.GetScreenSpacePosition());
    const double Reach=GetGroundRadius(G.GetLocalSize());
    SurfacePan=(SurfacePan-(P-LastPointer)*SurfaceScale/Reach);
    if(SurfacePan.Size()>6.) SurfacePan=SurfacePan.GetSafeNormal()*6.;
    LastPointer=P;
    return FReply::Handled();
}
FReply SJTSCruiseNavigation::OnMouseButtonUp(const FGeometry& G,const FPointerEvent& E)
{
    if(!HasMouseCapture() || E.GetEffectingButton()!=EKeys::LeftMouseButton) return FReply::Unhandled();
    const auto P=G.AbsoluteToLocal(E.GetScreenSpacePosition());
    if(FVector2D::Distance(P,PointerOrigin)<6)
    {
        const auto Size=G.GetLocalSize();
        const FVector2D Center=GetGroundCenter(Size);
        double Nearest=36.;
        SelectedWaypoint.Reset();
        for(const auto& W:GroundFrame.Waypoints)
        {
            const double D=FVector2D::Distance(P,Center+GetGroundMarkerOffset(W.Position, Size, .88));
            if(D<Nearest) { Nearest=D; SelectedWaypoint=FString::Printf(TEXT("%s  ·  %.0f m"),*W.Name,W.Meters); }
        }
    }
    return FReply::Handled().ReleaseMouseCapture();
}
FReply SJTSCruiseNavigation::OnMouseWheel(const FGeometry&,const FPointerEvent& E)
{
    if(!Frame.bGroundMap) return FReply::Unhandled();
    SurfaceScale=FMath::Clamp(SurfaceScale*FMath::Pow(.8f,E.GetWheelDelta()),.25f,4.f);
    return FReply::Handled();
}
