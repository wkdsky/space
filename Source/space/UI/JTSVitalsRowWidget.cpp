#include "space/UI/JTSVitalsRowWidget.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Engine/Texture2D.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SLeafWidget.h"

#include <initializer_list>

namespace
{
enum class EIcon { Hunger, Thirst, Nausea };

constexpr float SupplyWidth = 162.f;
constexpr float SupplyHeight = 68.f;
constexpr float SupplyStep = 73.f;
constexpr float SupplyIconSize = 64.f;
constexpr float WarningSize = 32.f;
constexpr float WarningStep = 36.f;

const FLinearColor SupplyFill(.024f, .052f, .088f, .94f);
const FLinearColor SupplyEmptyBorder(.18f, .27f, .36f, .86f);
const FLinearColor FoodBorder(.62f, .42f, .18f, .94f);
const FLinearColor WaterBorder(.18f, .54f, .68f, .94f);

const FLinearColor HungerFill(.15f, .058f, .024f, .95f);
const FLinearColor HungerBorder(.96f, .54f, .18f, .96f);
const FLinearColor ThirstFill(.035f, .082f, .14f, .95f);
const FLinearColor ThirstBorder(.26f, .78f, .96f, .96f);
const FLinearColor NauseaFill(.055f, .115f, .034f, .95f);
const FLinearColor NauseaBorder(.62f, .90f, .24f, .96f);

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
		SLATE_ARGUMENT(UTexture2D*, FoodIcon)
		SLATE_ARGUMENT(UTexture2D*, WaterIcon)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args)
	{
		FoodBrush.SetResourceObject(Args._FoodIcon);
		FoodBrush.DrawAs = ESlateBrushDrawType::Image;
		WaterBrush.SetResourceObject(Args._WaterIcon);
		WaterBrush.DrawAs = ESlateBrushDrawType::Image;
	}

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

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(SupplyWidth, SupplyStep * 2 + WarningSize); }

	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&,
		FSlateWindowElementList& Draw, int32 Layer, const FWidgetStyle&, bool) const override
	{
		static const FSlateRoundedBoxBrush FoodFrame(SupplyFill, 6.f, FoodBorder, 1.25f);
		static const FSlateRoundedBoxBrush WaterFrame(SupplyFill, 6.f, WaterBorder, 1.25f);
		static const FSlateRoundedBoxBrush EmptySupplyFrame(SupplyFill, 6.f, SupplyEmptyBorder, 1.f);
		static const FSlateRoundedBoxBrush HungerFrame(HungerFill, 6.f, HungerBorder, 1.5f);
		static const FSlateRoundedBoxBrush ThirstFrame(ThirstFill, 6.f, ThirstBorder, 1.5f);
		static const FSlateRoundedBoxBrush NauseaFrame(NauseaFill, 6.f, NauseaBorder, 1.5f);
		static const FSlateFontInfo CountFont = FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 32);
		const FPaintGeometry RowGeometry = Geometry.ToPaintGeometry();

		const auto DrawSupplyTile = [&](float Y, const FSlateBrush& Icon, const FSlateRoundedBoxBrush& ActiveFrame,
			const FText& Label, int32 Count)
		{
			const FSlateRoundedBoxBrush& Frame = Count <= 0 ? EmptySupplyFrame : ActiveFrame;
			DrawRoundedBox(Draw, Layer, Geometry, FVector2D(0.f, Y), FVector2D(SupplyWidth, SupplyHeight),
				Frame, SupplyFill);
			if (Icon.GetResourceObject())
			{
				FSlateDrawElement::MakeBox(Draw, Layer + 1,
					Geometry.ToPaintGeometry(FVector2D(SupplyIconSize, SupplyIconSize),
						FSlateLayoutTransform(FVector2D(5.f, Y + 2.f))),
					&Icon, ESlateDrawEffect::None, FLinearColor::White);
			}
			else
			{
				const FSlateFontInfo LabelFont = FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 16);
				FSlateDrawElement::MakeText(Draw, Layer + 1,
					Geometry.ToPaintGeometry(FVector2D(64.f, 26.f), FSlateLayoutTransform(FVector2D(10.f, Y + 23.f))),
					Label, LabelFont, ESlateDrawEffect::None, FLinearColor::White);
			}

			const FText Text = FText::AsNumber(Count);
			const FVector2D TextSize = FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Text, CountFont);
			const FVector2D Position(113.f - TextSize.X * .5f, Y + (SupplyHeight - TextSize.Y) * .5f);
			FSlateDrawElement::MakeText(Draw, Layer + 2,
				Geometry.ToPaintGeometry(TextSize, FSlateLayoutTransform(Position + FVector2D(1.f, 1.f))),
				Text, CountFont, ESlateDrawEffect::None, FLinearColor::Black);
			FSlateDrawElement::MakeText(Draw, Layer + 3,
				Geometry.ToPaintGeometry(TextSize, FSlateLayoutTransform(Position)),
				Text, CountFont, ESlateDrawEffect::None, FLinearColor::White);
		};

		const auto DrawWarningTile = [&](float X, EIcon Icon, const FSlateRoundedBoxBrush& Frame,
			const FLinearColor& FillColor, const FLinearColor& Ink)
		{
			const FVector2D Origin(X, SupplyStep * 2);
			DrawRoundedBox(Draw, Layer, Geometry, Origin, FVector2D(WarningSize, WarningSize), Frame, FillColor);
			DrawIcon(Icon, Draw, Layer + 2, Geometry, RowGeometry, Origin + FVector2D(4.f, 4.f), Ink);
		};

		DrawSupplyTile(0.f, FoodBrush, FoodFrame, NSLOCTEXT("JTS", "FoodSupplyHUD", "食物"), Food);
		DrawSupplyTile(SupplyStep, WaterBrush, WaterFrame, NSLOCTEXT("JTS", "WaterSupplyHUD", "饮水"), Water);

		float X = 0.f;
		if (bHungry) { DrawWarningTile(X, EIcon::Hunger, HungerFrame, HungerFill, HungerInk); X += WarningStep; }
		if (bThirsty) { DrawWarningTile(X, EIcon::Thirst, ThirstFrame, ThirstFill, ThirstInk); X += WarningStep; }
		if (bNauseous) DrawWarningTile(X, EIcon::Nausea, NauseaFrame, NauseaFill, NauseaInk);
		return Layer + 3;
	}

private:
	FSlateBrush FoodBrush;
	FSlateBrush WaterBrush;
	int32 Food = 0;
	int32 Water = 0;
	bool bHungry = false;
	bool bThirsty = false;
	bool bNauseous = false;
};

TSharedRef<SWidget> UJTSVitalsRowWidget::RebuildWidget()
{
	const auto* Defaults = GetDefault<UJTSVitalsRowWidget>();
	FoodTexture = Defaults->FoodIcon.LoadSynchronous();
	WaterTexture = Defaults->WaterIcon.LoadSynchronous();
	SAssignNew(Row, SJTSVitalsRow).FoodIcon(FoodTexture.Get()).WaterIcon(WaterTexture.Get());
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
