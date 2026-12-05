#include "space/UI/JTSVitalsRowWidget.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SLeafWidget.h"

#include <initializer_list>

namespace
{
enum class EIcon { Food, Water, Hunger, Thirst, Nausea };

constexpr float TileSize = 44.f;
constexpr float TileStep = 48.f;

const FLinearColor SupplyFill(.024f, .052f, .088f, .94f);
const FLinearColor SupplyEmptyBorder(.18f, .27f, .36f, .86f);
const FLinearColor FoodBorder(.62f, .42f, .18f, .94f);
const FLinearColor WaterBorder(.18f, .54f, .68f, .94f);
const FLinearColor CountStripFill(.012f, .028f, .050f, .82f);

const FLinearColor HungerFill(.15f, .058f, .024f, .95f);
const FLinearColor HungerBorder(.96f, .54f, .18f, .96f);
const FLinearColor ThirstFill(.035f, .082f, .14f, .95f);
const FLinearColor ThirstBorder(.26f, .78f, .96f, .96f);
const FLinearColor NauseaFill(.055f, .115f, .034f, .95f);
const FLinearColor NauseaBorder(.62f, .90f, .24f, .96f);

const FLinearColor FoodInk(.98f, .68f, .26f, 1.f);
const FLinearColor FoodEmptyInk(.56f, .47f, .36f, .82f);
const FLinearColor WaterInk(.30f, .85f, .98f, 1.f);
const FLinearColor WaterEmptyInk(.38f, .56f, .64f, .82f);
const FLinearColor HungerInk(1.f, .62f, .22f, 1.f);
const FLinearColor ThirstInk(.36f, .88f, 1.f, 1.f);
const FLinearColor NauseaInk(.72f, .94f, .32f, 1.f);

void DrawRoundedBox(FSlateWindowElementList& Draw, int32 Layer, const FGeometry& Geometry,
	const FVector2D& Pos, const FVector2D& Size, const FSlateRoundedBoxBrush& Brush, const FLinearColor& FillColor)
{
	FSlateDrawElement::MakeBox(Draw, Layer,
		Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(Pos)),
		&Brush, ESlateDrawEffect::None, FillColor);
}

void DrawIcon(EIcon Icon, FSlateWindowElementList& Draw, int32 Layer, const FGeometry& Geometry,
	const FPaintGeometry& RowGeometry, const FVector2D& Origin, const FLinearColor& Ink)
{
	static const FSlateRoundedBoxBrush SolidPill(FLinearColor::White, 5.f);

	const auto Line = [&](std::initializer_list<FVector2D> Points, float Thickness = 2.0f,
		const FLinearColor* OverrideColor = nullptr)
	{
		TArray<FVector2D> Path;
		Path.Reserve(Points.size());
		for (const FVector2D& Point : Points) Path.Add(Origin + Point);
		FSlateDrawElement::MakeLines(Draw, Layer, RowGeometry, Path, ESlateDrawEffect::None,
			OverrideColor ? *OverrideColor : Ink, true, Thickness);
	};

	const FLinearColor SoftFill(Ink.R, Ink.G, Ink.B, Ink.A * .24f);
	const FLinearColor Highlight(FMath::Min(1.f, Ink.R + .25f), FMath::Min(1.f, Ink.G + .25f),
		FMath::Min(1.f, Ink.B + .25f), Ink.A * .92f);

	switch (Icon)
	{
	case EIcon::Food:
		// Stylized survival drumstick / ration pack with warm inner fill and bone handle.
		DrawRoundedBox(Draw, Layer, Geometry, Origin + FVector2D(4.f, 4.f), FVector2D(13.f, 11.f), SolidPill, SoftFill);
		Line({{6, 5}, {13, 4}, {17, 7}, {17, 12}, {13, 15}, {7, 15}, {4, 12}, {4, 8}, {6, 5}}, 2.0f);
		Line({{16, 12}, {20, 16}}, 2.2f);
		Line({{19, 17}, {21, 15}}, 2.0f);
		Line({{18, 15}, {20, 18}}, 2.0f);
		Line({{8, 8}, {12, 8}}, 1.5f, &Highlight);
		break;

	case EIcon::Water:
		// Subnautica-inspired water droplet with subtle body tint and inner specular highlight.
		DrawRoundedBox(Draw, Layer, Geometry, Origin + FVector2D(6.5f, 9.5f), FVector2D(11.f, 10.f), SolidPill, SoftFill);
		Line({{12, 2}, {7, 9}, {6, 14}, {8, 18}, {12, 20}, {16, 18}, {18, 14}, {17, 9}, {12, 2}}, 2.0f);
		Line({{9.5f, 11.5f}, {9.f, 15.f}, {11.f, 17.f}}, 1.6f, &Highlight);
		break;

	case EIcon::Hunger:
		// Empty plate + fork with downward warning chevron.
		DrawRoundedBox(Draw, Layer, Geometry, Origin + FVector2D(10.f, 6.f), FVector2D(12.f, 12.f), SolidPill, SoftFill);
		Line({{3, 4}, {3, 10}, {5, 12}, {7, 10}, {7, 4}}, 1.9f);
		Line({{5, 4}, {5, 21}}, 1.9f);
		Line({{16, 6}, {20, 8}, {22, 12}, {20, 16}, {16, 18}, {12, 16}, {10, 12}, {12, 8}, {16, 6}}, 1.9f);
		Line({{13, 19.5f}, {16, 22.5f}, {19, 19.5f}}, 2.0f, &Highlight);
		break;

	case EIcon::Thirst:
		// Cracked water drop with alert highlight to clearly distinguish from Water supply slot.
		DrawRoundedBox(Draw, Layer, Geometry, Origin + FVector2D(6.5f, 10.f), FVector2D(11.f, 10.f), SolidPill, SoftFill);
		Line({{12, 2}, {6.5f, 10}, {5.5f, 15}, {8, 19.5f}, {12, 21.5f}, {16, 19.5f}, {18.5f, 15}, {17.5f, 10}, {12, 2}}, 2.0f);
		Line({{14, 7.5f}, {10.5f, 12.5f}, {14, 13.5f}, {10, 19.5f}}, 2.1f, &Highlight);
		break;

	case EIcon::Nausea:
		// Queasy sick face with dizzy eyes and wavy mouth (Project Zomboid / Minecraft nausea cue).
		DrawRoundedBox(Draw, Layer, Geometry, Origin + FVector2D(4.f, 4.f), FVector2D(16.f, 16.f), SolidPill, SoftFill);
		Line({{12, 3}, {17, 4.5f}, {20, 9}, {20, 15}, {17, 19.5f}, {12, 21}, {7, 19.5f}, {4, 15}, {4, 9}, {7, 4.5f}, {12, 3}}, 2.0f);
		// Dizzy X / swirl eyes
		Line({{7.5f, 9.f}, {10.f, 11.5f}}, 1.8f, &Highlight);
		Line({{10.f, 9.f}, {7.5f, 11.5f}}, 1.8f, &Highlight);
		Line({{14.f, 9.f}, {16.5f, 11.5f}}, 1.8f, &Highlight);
		Line({{16.5f, 9.f}, {14.f, 11.5f}}, 1.8f, &Highlight);
		// Queasy wavy mouth
		Line({{7.5f, 16.f}, {9.5f, 14.5f}, {12.f, 16.5f}, {14.5f, 14.5f}, {16.5f, 16.f}}, 2.0f, &Highlight);
		break;
	}
}
}

class SJTSVitalsRow : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SJTSVitalsRow) {}
	SLATE_END_ARGS()

	void Construct(const FArguments&) {}

	void SetVitals(int32 InFood, int32 InWater, bool bInHungry, bool bInThirsty, bool bInNauseous)
	{
		if (Food == InFood && Water == InWater && bHungry == bInHungry && bThirsty == bInThirsty && bNauseous == bInNauseous)
			return;
		Food = InFood;
		Water = InWater;
		bHungry = bInHungry;
		bThirsty = bInThirsty;
		bNauseous = bInNauseous;
		Invalidate(EInvalidateWidgetReason::Paint);
	}

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(238.f, TileSize); }

	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&,
		FSlateWindowElementList& Draw, int32 Layer, const FWidgetStyle&, bool) const override
	{
		static const FSlateRoundedBoxBrush FoodFrame(SupplyFill, 6.f, FoodBorder, 1.25f);
		static const FSlateRoundedBoxBrush WaterFrame(SupplyFill, 6.f, WaterBorder, 1.25f);
		static const FSlateRoundedBoxBrush EmptySupplyFrame(SupplyFill, 6.f, SupplyEmptyBorder, 1.f);
		static const FSlateRoundedBoxBrush CountStripBrush(CountStripFill, 3.f);
		static const FSlateRoundedBoxBrush HungerFrame(HungerFill, 6.f, HungerBorder, 1.5f);
		static const FSlateRoundedBoxBrush ThirstFrame(ThirstFill, 6.f, ThirstBorder, 1.5f);
		static const FSlateRoundedBoxBrush NauseaFrame(NauseaFill, 6.f, NauseaBorder, 1.5f);
		static const FSlateFontInfo CountFont = FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 11);
		const FPaintGeometry RowGeometry = Geometry.ToPaintGeometry();

		const auto DrawSupplyTile = [&](float X, EIcon Icon, const FSlateRoundedBoxBrush& ActiveFrame,
			const FLinearColor& ActiveInk, const FLinearColor& EmptyInk, int32 Count)
		{
			const bool bEmpty = Count <= 0;
			const FSlateRoundedBoxBrush& Frame = bEmpty ? EmptySupplyFrame : ActiveFrame;
			DrawRoundedBox(Draw, Layer, Geometry, FVector2D(X, 0.f), FVector2D(TileSize, TileSize), Frame, SupplyFill);
			DrawRoundedBox(Draw, Layer + 1, Geometry, FVector2D(X + 3.f, 26.f), FVector2D(TileSize - 6.f, 15.f),
				CountStripBrush, CountStripFill);
			DrawIcon(Icon, Draw, Layer + 2, Geometry, RowGeometry, FVector2D(X + 10.f, 2.f), bEmpty ? EmptyInk : ActiveInk);

			const FText Text = FText::AsNumber(Count);
			const FVector2D Size = FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Text, CountFont);
			const FVector2D Position(X + (TileSize - Size.X) * .5f, 33.5f - Size.Y * .5f);
			const FLinearColor TextColor = bEmpty ? FLinearColor(.58f, .67f, .75f, .92f) : FLinearColor(.97f, .99f, 1.f, 1.f);
			FSlateDrawElement::MakeText(Draw, Layer + 2,
				Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(Position + FVector2D(1.f, 1.f))),
				Text, CountFont, ESlateDrawEffect::None, FLinearColor(0.f, 0.f, 0.f, .75f));
			FSlateDrawElement::MakeText(Draw, Layer + 3,
				Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(Position)),
				Text, CountFont, ESlateDrawEffect::None, TextColor);
		};

		const auto DrawWarningTile = [&](float X, EIcon Icon, const FSlateRoundedBoxBrush& Frame,
			const FLinearColor& FillColor, const FLinearColor& Ink)
		{
			DrawRoundedBox(Draw, Layer, Geometry, FVector2D(X, 0.f), FVector2D(TileSize, TileSize), Frame, FillColor);
			DrawIcon(Icon, Draw, Layer + 2, Geometry, RowGeometry, FVector2D(X + 10.f, 10.f), Ink);
		};

		DrawSupplyTile(0.f, EIcon::Food, FoodFrame, FoodInk, FoodEmptyInk, Food);
		DrawSupplyTile(TileStep, EIcon::Water, WaterFrame, WaterInk, WaterEmptyInk, Water);

		float X = 98.f;
		if (bHungry) { DrawWarningTile(X, EIcon::Hunger, HungerFrame, HungerFill, HungerInk); X += TileStep; }
		if (bThirsty) { DrawWarningTile(X, EIcon::Thirst, ThirstFrame, ThirstFill, ThirstInk); X += TileStep; }
		if (bNauseous) DrawWarningTile(X, EIcon::Nausea, NauseaFrame, NauseaFill, NauseaInk);
		return Layer + 3;
	}

private:
	int32 Food = 0;
	int32 Water = 0;
	bool bHungry = false;
	bool bThirsty = false;
	bool bNauseous = false;
};

TSharedRef<SWidget> UJTSVitalsRowWidget::RebuildWidget()
{
	SAssignNew(Row, SJTSVitalsRow);
	return Row.ToSharedRef();
}

void UJTSVitalsRowWidget::ReleaseSlateResources(bool bReleaseChildren)
{
	Super::ReleaseSlateResources(bReleaseChildren);
	Row.Reset();
}

void UJTSVitalsRowWidget::SetVitals(int32 Food, int32 Water, bool bHungry, bool bThirsty, bool bNauseous)
{
	if (Row) Row->SetVitals(Food, Water, bHungry, bThirsty, bNauseous);
}
