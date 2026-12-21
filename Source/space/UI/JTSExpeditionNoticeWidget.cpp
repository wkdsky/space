#include "space/UI/JTSExpeditionNoticeWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/TextBlock.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ScaleBox.h"
#include "Components/ScaleBoxSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "space/Core/JTSBMBatteryState.h"

namespace
{
constexpr float RowDelay = .48f;
constexpr float RowDuration = 4.8f;
}

void UJTSExpeditionNoticeWidget::BuildShopRows(UCanvasPanel* Root)
{
	// Leave the crosshair, interaction prompts and the top-right map clear.
	auto* Fit = WidgetTree->ConstructWidget<UScaleBox>();
	Fit->SetStretch(EStretch::ScaleToFit);
	Fit->SetStretchDirection(EStretchDirection::DownOnly);
	auto* Area = Root->AddChildToCanvas(Fit);
	Area->SetAnchors(FAnchors(.027f, .26f, .46f, .69f));
	Area->SetOffsets(FMargin(0));
	ShopRows = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("BMShopUnlocks"));
	auto* FitSlot = CastChecked<UScaleBoxSlot>(Fit->AddChild(ShopRows));
	FitSlot->SetHorizontalAlignment(HAlign_Left);
	FitSlot->SetVerticalAlignment(VAlign_Center);

	const FLinearColor Gold(1.f, .67f, .13f);
	const FJTSBMBatteryState Catalog;
	for (int32 I = 0; I < Catalog.ProductCount; ++I)
	{
		if (Catalog.IsListed(I, false) || !Catalog.IsListed(I, true)) continue;
		auto* Row = WidgetTree->ConstructWidget<UBorder>();
		Row->SetBrushColor(FLinearColor(.009f, .021f, .033f, .82f));
		Row->SetPadding(FMargin(0));
		Row->SetRenderOpacity(0.f);
		ShopRows->AddChildToVerticalBox(Row)->SetPadding(FMargin(0, 2));
		auto* Line = WidgetTree->ConstructWidget<UHorizontalBox>();
		Row->SetContent(Line);
		auto* Stripe = WidgetTree->ConstructWidget<UBorder>();
		Stripe->SetBrushColor(Gold);
		Stripe->SetPadding(FMargin(1.5f, 0));
		Line->AddChildToHorizontalBox(Stripe)->SetVerticalAlignment(VAlign_Fill);

		auto AddLabel = [&](const FText& Value, FLinearColor Color, int32 Size)
		{
			auto* Label = WidgetTree->ConstructWidget<UTextBlock>();
			Label->SetText(Value);
			FSlateFontInfo Font = Label->GetFont();
			Font.TypefaceFontName = TEXT("Bold");
			Font.Size = Size;
			Font.OutlineSettings.OutlineSize = 2;
			Font.OutlineSettings.OutlineColor = FLinearColor(0.f, .003f, .008f, .96f);
			Label->SetFont(Font);
			Label->SetColorAndOpacity(FSlateColor(Color));
			Label->SetShadowOffset(FVector2D(0, 1.5));
			Label->SetShadowColorAndOpacity(FLinearColor(0, 0, 0, .7f));
			auto* Cell = Line->AddChildToHorizontalBox(Label);
			Cell->SetVerticalAlignment(VAlign_Center);
			Cell->SetPadding(FMargin(13, 6, 0, 6));
			return Cell;
		};
		AddLabel(Catalog.Product(I), Gold, 19)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		AddLabel(NSLOCTEXT("JTS", "AddedToBMShop", "已添加到商店"), FLinearColor(.92f, .97f, 1.f), 16)
			->SetPadding(FMargin(18, 6, 16, 6));
	}
}

TSharedRef<SWidget> UJTSExpeditionNoticeWidget::RebuildWidget()
{
	SetVisibility(ESlateVisibility::HitTestInvisible);
	if (bBMShopUnlocks && !WidgetTree->RootWidget)
	{
		auto* Root = WidgetTree->ConstructWidget<UCanvasPanel>();
		WidgetTree->RootWidget = Root;
		BuildShopRows(Root);
	}
	else if (!WidgetTree->RootWidget)
	{
		auto* Root = WidgetTree->ConstructWidget<UCanvasPanel>(); WidgetTree->RootWidget = Root;
		auto* Panel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("NoticePanel"));
		Panel->SetBrushColor(FLinearColor(.012f, .022f, .035f, .76f));
		Panel->SetPadding(FMargin(36, 22));
		auto* PanelSlot = Root->AddChildToCanvas(Panel);
		PanelSlot->SetAnchors(FAnchors(.5f, VerticalAnchor)); PanelSlot->SetAlignment(FVector2D(.5f)); PanelSlot->SetAutoSize(true);
		auto* Text = WidgetTree->ConstructWidget<UTextBlock>();
		Text->SetText(PendingMessage); Text->SetJustification(ETextJustify::Center);
		auto Font = Text->GetFont(); Font.Size = 24; Text->SetFont(Font);
		Text->SetColorAndOpacity(FSlateColor(FLinearColor(.80f, .94f, 1)));
		Panel->SetContent(Text);
	}
	return Super::RebuildWidget();
}
void UJTSExpeditionNoticeWidget::NativeTick(const FGeometry& Geometry, float Dt)
{
	Super::NativeTick(Geometry, Dt); Age += Dt;
	if (ShopRows)
	{
		for (int32 I = 0; I < ShopRows->GetChildrenCount(); ++I)
		{
			auto* Row = ShopRows->GetChildAt(I);
			const float T = Age - I * RowDelay;
			const float Enter = FMath::InterpEaseOut(0.f, 1.f, FMath::Clamp(T / .26f, 0.f, 1.f), 3.f);
			const float Leave = FMath::SmoothStep(RowDuration - .42f, RowDuration, T);
			Row->SetRenderOpacity(Enter * (1.f - Leave));
			Row->SetRenderTranslation(FVector2D(-28.f * (1.f - Enter) - 10.f * Leave, 0));
		}
		if (Age >= RowDuration + RowDelay * (ShopRows->GetChildrenCount() - 1)) RemoveFromParent();
		return;
	}
	SetRenderOpacity(FMath::Min(FMath::Clamp(Age / .18f, 0.f, 1.f), FMath::Clamp((4.2f - Age) / .6f, 0.f, 1.f)));
	if (Age >= 4.2f) RemoveFromParent();
}
