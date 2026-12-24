#include "JTSSpaceDebugWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/Border.h"
#include "Components/CheckBox.h"
#include "space/Systems/JTSCoordinateSettings.h"
#include "space/World/JTSPlanetAnchor.h"
#include "space/World/JTSSpaceWorldManager.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/UniformGridPanel.h"
#include "Components/UniformGridSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/LocalPlayer.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Core/JTSGameState.h"
#include "space/Items/JTSItemDefinitionLibrary.h"
#include "space/Player/JTSCharacter.h"
#include "space/Player/JTSPlayerController.h"
#include "space/Player/JTSPlayerState.h"
#include "space/Ships/JTSSpacecraftActor.h"
#include "space/Systems/JTSDebugViewSubsystem.h"
#include "space/World/JTSSpaceDebugTravelManager.h"

namespace
{
	constexpr float ButtonHeight = 46.f;
	constexpr int32 ButtonFontSize = 17;
	constexpr int32 SectionFontSize = 18;

	UTextBlock* MakeLabel(UWidgetTree* Tree, const FText& Text, int32 Size = ButtonFontSize)
	{
		auto* Label=Tree->ConstructWidget<UTextBlock>();Label->SetText(Text);
		auto Font=Label->GetFont();Font.Size=Size;Label->SetFont(Font);
		Label->SetColorAndOpacity(FSlateColor(FLinearColor(.78f,.85f,.90f)));return Label;
	}
	void SetButtonState(UButton* Button, UTextBlock* Label, bool Active)
	{
		const FLinearColor Fill=Active?FLinearColor(.035f,.28f,.22f):FLinearColor(.035f,.065f,.085f);
		const FLinearColor Edge=Active?FLinearColor(.16f,.85f,.6f):FLinearColor(.17f,.25f,.30f);
		FButtonStyle Style;
		Style.SetNormal(FSlateRoundedBoxBrush(Fill,6.f,Edge,1.f));
		Style.SetHovered(FSlateRoundedBoxBrush(Fill+FLinearColor(.04f,.06f,.07f,0),6.f,Edge*1.3f,1.f));
		Style.SetPressed(FSlateRoundedBoxBrush(Fill*.75f,6.f,Edge,1.f));
		Style.SetDisabled(FSlateRoundedBoxBrush(Fill,6.f,Edge,1.f));
		Style.SetNormalPadding(FMargin(5,3));Style.SetPressedPadding(FMargin(5,4,5,2));
		Button->SetStyle(Style);Button->SetRenderOpacity(Button->GetIsEnabled()||Active?1.f:.65f);
		Label->SetColorAndOpacity(FSlateColor(Active?FLinearColor(.65f,1.f,.83f):FLinearColor(.78f,.85f,.90f)));
	}
	UTextBlock* Section(UWidgetTree* Tree, UVerticalBox* Content, const FText& Name)
	{
		auto* Label = MakeLabel(Tree, Name, SectionFontSize);
		Content->AddChildToVerticalBox(Label)->SetPadding(FMargin(3, 12, 0, 6));
		return Label;
	}
}

void UJTSDebugPlanetButton::Configure(AJTSPlayerController* Controller,FName InPlanetId,bool Default)
{ Player=Controller;PlanetId=InPlanetId;bSetDefault=Default;InitIsFocusable(false);OnClicked.AddUniqueDynamic(this,&ThisClass::Activate); }
void UJTSDebugPlanetButton::Activate()
{ if (Player.IsValid()) Player->ServerRequestDebugPlanet(PlanetId,bSetDefault); }
void UJTSDebugProgressionButton::Configure(AJTSPlayerController* Controller, FName InId, bool bStageShortcut)
{
	Player=Controller; Id=InId; bApplyStageShortcut=bStageShortcut; VermicakeDelta=0;
	InitIsFocusable(false);
	OnClicked.AddUniqueDynamic(this,&ThisClass::Activate);
}

void UJTSDebugProgressionButton::ConfigureVermicake(AJTSPlayerController* Controller, int32 Delta)
{
	Configure(Controller, NAME_None);
	VermicakeDelta = Delta;
}

void UJTSDebugProgressionButton::MakeSwitch(UWidgetTree* Tree, UTextBlock* Label)
{
	auto* Row = Tree->ConstructWidget<UHorizontalBox>();
	SetContent(Row);
	auto* Title = Row->AddChildToHorizontalBox(Label);
	Title->SetVerticalAlignment(VAlign_Center);
	Title->SetPadding(FMargin(0, 0, 6, 0));

	auto* Size = Tree->ConstructWidget<USizeBox>();
	Size->SetWidthOverride(36);
	Size->SetHeightOverride(20);
	Row->AddChildToHorizontalBox(Size)->SetVerticalAlignment(VAlign_Center);
	SwitchTrack = Tree->ConstructWidget<UBorder>();
	Size->SetContent(SwitchTrack);
	auto* Knob = Tree->ConstructWidget<UBorder>();
	Knob->SetBrush(FSlateRoundedBoxBrush(FLinearColor::White, 8.f));
	SwitchTrack->SetContent(Knob);
	UpdateSwitch(false);
}

void UJTSDebugProgressionButton::UpdateSwitch(bool bOn)
{
	if (!SwitchTrack) return;
	SwitchTrack->SetBrush(FSlateRoundedBoxBrush(bOn ? FLinearColor(.02f,.68f,.42f) : FLinearColor(.14f,.22f,.27f), 10.f));
	SwitchTrack->SetPadding(bOn ? FMargin(18,2,2,2) : FMargin(2,2,18,2));
}

void UJTSDebugProgressionButton::ConfigureCoordinate(AJTSPlayerController* Controller, FName CoordinateId)
{
	Configure(Controller, CoordinateId);
	bCoordinate = true;
}

void UJTSDebugProgressionButton::RefreshCoordinate(const AJTSGameState* State, bool bCanEdit)
{
	const bool bReset = Id.IsNone();
	const bool bActive = State && (bReset ? !State->HasDebugNavigationOverrides() : State->HasNavigationCoordinate(Id));
	SetIsEnabled(State && bCanEdit && (!bReset || !bActive));
	if (bReset)
	{
		auto* Label = CastChecked<UTextBlock>(GetContent());
		Label->SetText(bActive ? NSLOCTEXT("SpaceDebug", "NormalChart", "正常进度")
			: NSLOCTEXT("SpaceDebug", "ResetChart", "恢复正常"));
		SetButtonState(this, Label, bActive);
		return;
	}
	auto* Check = CastChecked<UCheckBox>(GetContent());
	Check->SetIsChecked(bActive);
	SetButtonState(this, CastChecked<UTextBlock>(Check->GetContent()), bActive);
}

void UJTSDebugProgressionButton::Activate()
{
	if (!Player.IsValid() || !GetIsEnabled()) return;
	if (bCoordinate)
	{
		const auto* Check = Cast<UCheckBox>(GetContent());
		Player->ServerSetDebugNavigationCoordinate(Id, Check && !Check->IsChecked());
	}
	else if (VermicakeDelta != 0) Player->ServerRequestDebugVermicake(VermicakeDelta);
	else if (bApplyStageShortcut) Player->ServerRequestDebugStageShortcut(Id);
	else Player->ServerRequestDebugAccessPermit(Id);
	if (auto* Panel = GetTypedOuter<UJTSSpaceDebugWidget>()) Panel->Refresh();
}

TSharedRef<SWidget> UJTSSpaceDebugWidget::RebuildWidget()
{
	if (Content) return Super::RebuildWidget();
	auto* Root=WidgetTree->ConstructWidget<UCanvasPanel>();WidgetTree->RootWidget=Root;
	Root->SetVisibility(ESlateVisibility::SelfHitTestInvisible);Root->SetClipping(EWidgetClipping::ClipToBounds);
	Sidebar=WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(),TEXT("DebugSidebar"));
	Sidebar->SetBrush(FSlateRoundedBoxBrush(FLinearColor(.009f,.019f,.03f,.97f),12.f,FLinearColor(.13f,.22f,.27f),1.f));
	Sidebar->SetPadding(FMargin(15,12));
	auto* BodySlot=Root->AddChildToCanvas(Sidebar);BodySlot->SetAnchors(FAnchors(0,0,1,1));BodySlot->SetOffsets(FMargin(0,0,TabWidth,0));
	auto* Body=WidgetTree->ConstructWidget<UVerticalBox>();Sidebar->SetContent(Body);
	auto* Header=WidgetTree->ConstructWidget<UHorizontalBox>();Body->AddChildToVerticalBox(Header)->SetPadding(FMargin(0,0,0,4));
	auto* TitleSlot = Header->AddChildToHorizontalBox(MakeLabel(WidgetTree, NSLOCTEXT("SpaceDebug","SidebarTitle","调试"), 23));
	TitleSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	TitleSlot->SetVerticalAlignment(VAlign_Center);
	auto* Close=WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(),TEXT("DebugSidebarClose"));
	auto* CloseLabel=MakeLabel(WidgetTree,FText::FromString(TEXT("×")),23);Close->SetContent(CloseLabel);SetButtonState(Close,CloseLabel,false);
	Close->OnClicked.AddUniqueDynamic(this,&ThisClass::ToggleSidebar);
	auto* CloseBox = WidgetTree->ConstructWidget<USizeBox>();
	CloseBox->SetWidthOverride(ButtonHeight);
	CloseBox->SetHeightOverride(ButtonHeight);
	CloseBox->SetContent(Close);
	Header->AddChildToHorizontalBox(CloseBox);
	auto* Scroll=WidgetTree->ConstructWidget<UScrollBox>();Body->AddChildToVerticalBox(Scroll)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	Content=WidgetTree->ConstructWidget<UVerticalBox>();Scroll->AddChild(Content);
	Body->AddChildToVerticalBox(MakeLabel(WidgetTree,NSLOCTEXT("SpaceDebug","SidebarControls","按住 Alt 操作"),16))->SetPadding(FMargin(0,10,0,0));
	SidebarTab=WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(),TEXT("DebugSidebarToggle"));
	SidebarTabLabel=MakeLabel(WidgetTree,FText::FromString(TEXT("调\n试")),19);SidebarTabLabel->SetJustification(ETextJustify::Center);SidebarTab->SetContent(SidebarTabLabel);
	SetButtonState(SidebarTab,SidebarTabLabel,false);SidebarTab->OnClicked.AddUniqueDynamic(this,&ThisClass::ToggleSidebar);
	SidebarTab->SetToolTipText(NSLOCTEXT("SpaceDebug","SidebarTabTip","按住 Alt 点击展开"));
	auto* TabSlot=Root->AddChildToCanvas(SidebarTab);TabSlot->SetAnchors(FAnchors(1,.5f));TabSlot->SetPosition(FVector2D(-TabWidth,-52));TabSlot->SetSize(FVector2D(TabWidth,104));
	Sidebar->SetVisibility(ESlateVisibility::Collapsed);Refresh();return Super::RebuildWidget();
}
void UJTSSpaceDebugWidget::NativeConstruct() { Super::NativeConstruct();Refresh(); }
void UJTSSpaceDebugWidget::NativeTick(const FGeometry& Geometry,float Dt)
{
	Super::NativeTick(Geometry,Dt);
	SidebarAlpha=FMath::FInterpConstantTo(SidebarAlpha,bSidebarOpen?1.f:0.f,Dt,6.f);
	if (Sidebar)
	{
		Sidebar->SetVisibility(SidebarAlpha>0||bSidebarOpen?ESlateVisibility::SelfHitTestInvisible:ESlateVisibility::Collapsed);
		Sidebar->SetRenderTranslation(FVector2D((1.f-SidebarAlpha)*SidebarWidth,0));Sidebar->SetRenderOpacity(SidebarAlpha);
	}
	RefreshElapsed+=Dt;if (RefreshElapsed>=.2f) { RefreshElapsed=0;Refresh(); }
}
void UJTSSpaceDebugWidget::ToggleSidebar()
{
	bSidebarOpen=!bSidebarOpen;
	SidebarTabLabel->SetText(bSidebarOpen?FText::FromString(TEXT("›")):FText::FromString(TEXT("调\n试")));
	Refresh();
}
bool UJTSSpaceDebugWidget::IsPointerOverPanel(const FVector2D& Position) const
{
	return (SidebarTab && SidebarTab->IsVisible() && SidebarTab->GetCachedGeometry().IsUnderLocation(Position))
		|| (Sidebar && Sidebar->IsVisible() && SidebarAlpha>.01f && Sidebar->GetCachedGeometry().IsUnderLocation(Position));
}
void UJTSSpaceDebugWidget::ToggleDarkVisibility()
{ if (auto* Local=GetOwningLocalPlayer()) if (auto* View=Local->GetSubsystem<UJTSDebugViewSubsystem>()) View->SetDarkVisibilityEnabled(!View->IsDarkVisibilityEnabled());Refresh(); }
void UJTSSpaceDebugWidget::ToggleInvulnerability()
{ if (auto* PC=Cast<AJTSPlayerController>(GetOwningPlayer())) PC->ServerSetDebugInvulnerable(!PC->IsDebugInvulnerable());Refresh(); }
void UJTSSpaceDebugWidget::ToggleOneHitKill()
{ if (auto* PC=Cast<AJTSPlayerController>(GetOwningPlayer())) PC->ServerSetDebugOneHitKill(!PC->IsDebugOneHitKillEnabled());Refresh(); }
void UJTSSpaceDebugWidget::MaxAbilities()
{ if (auto* PC=Cast<AJTSPlayerController>(GetOwningPlayer())) PC->ServerRequestDebugMaxAbilities();Refresh(); }
void UJTSSpaceDebugWidget::ReturnToShip()
{ if (auto* PC=Cast<AJTSPlayerController>(GetOwningPlayer())) PC->ServerRequestDebugReturnToShip();Refresh(); }

void UJTSSpaceDebugWidget::GrantMarsBMUpgradePoint()
{
	if (auto* PC = Cast<AJTSPlayerController>(GetOwningPlayer())) PC->ServerRequestDebugMarsBMUpgradePoint();
	Refresh();
}

void UJTSSpaceDebugWidget::BuildPanel(const AJTSSpaceDebugTravelManager& Debug)
{
	Content->ClearChildren();Buttons.Reset();PlanetLabels.Reset();PermitButtons.Reset();PermitLabels.Reset();
	StageButtons.Reset();StageLabels.Reset();MarsBMUpgradeButton = nullptr;
	VermicakeButtons.Reset();
	Section(WidgetTree,Content,NSLOCTEXT("SpaceDebug","AssistanceSection","辅助"));
	auto* Toggles=WidgetTree->ConstructWidget<UUniformGridPanel>();Toggles->SetSlotPadding(FMargin(2));Content->AddChildToVerticalBox(Toggles);
	const auto AddToggle=[&](FName Name,const FText& Text,int32 Index,TObjectPtr<UTextBlock>& Label)
	{
		auto* Button=WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(),Name);Label=MakeLabel(WidgetTree,Text);Label->SetJustification(ETextJustify::Center);Button->SetContent(Label);
		auto* Size=WidgetTree->ConstructWidget<USizeBox>();Size->SetHeightOverride(ButtonHeight);Size->SetContent(Button);Toggles->AddChildToUniformGrid(Size,Index/3,Index%3);return Button;
	};
	DarkVisibilityButton=AddToggle(TEXT("DarkVisibilityToggle"),NSLOCTEXT("SpaceDebug","NightVision","夜视"),0,DarkVisibilityLabel);DarkVisibilityButton->OnClicked.AddUniqueDynamic(this,&ThisClass::ToggleDarkVisibility);
	InvulnerabilityButton=AddToggle(TEXT("PlayerInvulnerabilityToggle"),NSLOCTEXT("SpaceDebug","Invulnerability","无敌"),1,InvulnerabilityLabel);InvulnerabilityButton->OnClicked.AddUniqueDynamic(this,&ThisClass::ToggleInvulnerability);
	OneHitKillButton=AddToggle(TEXT("OneHitKillToggle"),NSLOCTEXT("SpaceDebug","OneHitKill","秒杀"),2,OneHitKillLabel);OneHitKillButton->OnClicked.AddUniqueDynamic(this,&ThisClass::ToggleOneHitKill);
	MaxAbilitiesButton=AddToggle(TEXT("MaxAbilitiesButton"),NSLOCTEXT("SpaceDebug","MaxAbilities","能力点满"),3,MaxAbilitiesLabel);
	MaxAbilitiesButton->OnClicked.AddUniqueDynamic(this,&ThisClass::MaxAbilities);
	ReturnToShipButton=AddToggle(TEXT("ReturnToShipButton"),NSLOCTEXT("SpaceDebug","ReturnToShip","回飞船"),4,ReturnToShipLabel);
	ReturnToShipButton->OnClicked.AddUniqueDynamic(this,&ThisClass::ReturnToShip);
	Section(WidgetTree,Content,NSLOCTEXT("SpaceDebug","PermitSection","许可"));
	auto* PC=Cast<AJTSPlayerController>(GetOwningPlayer());
	for (const auto& Entry:Debug.GetAccessPermits())
	{
		auto* Button=WidgetTree->ConstructWidget<UJTSDebugProgressionButton>(UJTSDebugProgressionButton::StaticClass(),*FString::Printf(TEXT("DebugPermit_%s"),*Entry.ItemId.ToString()));Button->Configure(PC,Entry.ItemId);
		auto* Label=MakeLabel(WidgetTree,Entry.DisplayName);Button->SetContent(Label);Button->SetToolTipText(NSLOCTEXT("SpaceDebug","ProgramPermitTip","获得许可并写入通讯器"));
		auto* Size=WidgetTree->ConstructWidget<USizeBox>();Size->SetHeightOverride(ButtonHeight);Size->SetContent(Button);Content->AddChildToVerticalBox(Size)->SetPadding(FMargin(2,2));
		PermitButtons.Add(Button);PermitLabels.Add(Label);
	}
	UHorizontalBox* Row = nullptr;
	FText LastTitle;
	int32 Columns = 0;
	auto AddCell = [&](UButton* Button, int32 Width)
	{
		if (!Row || Columns != Width || Row->GetChildrenCount() >= Width)
		{
			Row = WidgetTree->ConstructWidget<UHorizontalBox>();
			Content->AddChildToVerticalBox(Row);
			Columns = Width;
		}
		auto* Size = WidgetTree->ConstructWidget<USizeBox>();
		Size->SetHeightOverride(ButtonHeight);
		Size->SetContent(Button);
		auto* Cell = Row->AddChildToHorizontalBox(Size);
		Cell->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		Cell->SetPadding(FMargin(2));
	};
	Section(WidgetTree, Content, NSLOCTEXT("SpaceDebug", "ChartSection", "导航坐标"));
	CoordinateButtons.Reset();
	TMap<FName, FText> Names;
	if (const auto* WorldManager = AJTSSpaceWorldManager::FindSpaceWorldManager(this))
	{
		TArray<AJTSPlanetAnchor*> Planets;
		WorldManager->GetRegisteredPlanets(Planets);
		for (const auto* Planet : Planets)
		{
			if (!IsValid(Planet)) continue;
			Names.Add(Planet->GetPlanetId(), Planet->GetNavigationDisplayName());
			for (const auto& Background : Planet->GetBackgroundNavigation())
				if (!Background.CoordinateId.IsNone()) Names.Add(Background.CoordinateId, Background.DisplayName);
		}
	}
	const auto AddCoordinate = [&](FName Id)
	{
		auto* Button = WidgetTree->ConstructWidget<UJTSDebugProgressionButton>(UJTSDebugProgressionButton::StaticClass(),
			*FString::Printf(TEXT("DebugCoordinate_%s"), *Id.ToString()));
		Button->ConfigureCoordinate(PC, Id);
		if (Id.IsNone())
			Button->SetContent(MakeLabel(WidgetTree, FText::GetEmpty()));
		else
		{
			auto* Check = WidgetTree->ConstructWidget<UCheckBox>();
			Check->SetVisibility(ESlateVisibility::HitTestInvisible);
			Check->SetContent(MakeLabel(WidgetTree, Names.Contains(Id) ? Names[Id] : FText::FromName(Id)));
			Button->SetContent(Check);
		}
		Button->SetToolTipText(NSLOCTEXT("SpaceDebug", "ChartTip", "仅模拟全队导航显示，不改变存档和任务进度"));
		CoordinateButtons.Add(Button);
		AddCell(Button, 3);
	};
	AddCoordinate(NAME_None);
	for (FName Id : GetDefault<UJTSCoordinateSettings>()->CoordinateGatedPlanetIds)
		if (!Id.IsNone()) AddCoordinate(Id);
	Row = nullptr;
	for (const auto& Entry : Debug.GetStageShortcuts())
	{
		const FText Title = Entry.SectionTitle.IsEmpty() ? NSLOCTEXT("SpaceDebug","StageSection","跳关") : Entry.SectionTitle;
		if (!LastTitle.EqualTo(Title))
		{
			Section(WidgetTree, Content, Title);
			LastTitle = Title;
			Row = nullptr;
		}
		auto* Button = WidgetTree->ConstructWidget<UJTSDebugProgressionButton>(UJTSDebugProgressionButton::StaticClass(),
			*FString::Printf(TEXT("DebugStage_%s"), *Entry.Id.ToString()));
		Button->Configure(PC, Entry.Id, true);
		auto* Label = MakeLabel(WidgetTree, Entry.DisplayName);
		if (!Entry.ToggleCredential.IsNone()) Button->MakeSwitch(WidgetTree, Label);
		else Button->SetContent(Label);
		AddCell(Button, Entry.ToggleCredential.IsNone() ? 2 : 3);
		StageButtons.Add(Button);
		StageLabels.Add(Label);
	}
	if (Debug.ContainsDestination(TEXT("Mars")))
	{
		MarsBMUpgradeButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("DebugBMUpgrade"));
		MarsBMUpgradeButton->SetContent(MakeLabel(WidgetTree, FText::GetEmpty()));
		MarsBMUpgradeButton->OnClicked.AddDynamic(this, &ThisClass::GrantMarsBMUpgradePoint);
		AddCell(MarsBMUpgradeButton, 2);
	}
	VermicakeCount = Section(WidgetTree, Content, FText::GetEmpty());
	Row = nullptr;
	for (const int32 Delta : AJTSPlayerController::DebugVermicakeDeltas)
	{
		auto* Button = WidgetTree->ConstructWidget<UJTSDebugProgressionButton>(UJTSDebugProgressionButton::StaticClass(),
			*FString::Printf(TEXT("DebugVermicake%+d"), Delta));
		Button->ConfigureVermicake(PC, Delta);
		const FText Action = Delta > 0 ? NSLOCTEXT("SpaceDebug", "BMFeed", "投料 +{0}")
			: NSLOCTEXT("SpaceDebug", "BagRemove", "背包 -{0}");
		Button->SetContent(MakeLabel(WidgetTree, FText::Format(Action, FText::AsNumber(FMath::Abs(Delta)))));
		AddCell(Button, UE_ARRAY_COUNT(AJTSPlayerController::DebugVermicakeDeltas));
		VermicakeButtons.Add(Button);
	}
    {
        using namespace JTSReclaimDebug;
        ReclaimButtons.Reset();
        ReclaimCount=Section(WidgetTree,Content,FText::GetEmpty());
        Row=nullptr;
        auto AddReclaim=[&](FName Id,const TCHAR* Text,int32 Width)
        {
            auto* Button=WidgetTree->ConstructWidget<UJTSDebugProgressionButton>(
                UJTSDebugProgressionButton::StaticClass(),Id);
            Button->Configure(PC,Id,true);
            Button->SetContent(MakeLabel(WidgetTree,FText::FromString(Text)));
            AddCell(Button,Width);
            ReclaimButtons.Add(Id,Button);
        };
        AddReclaim(HubJump,TEXT("传送 · B 层电梯井"),2);
        AddReclaim(BedJump,TEXT("传送 · 复垦区"),2);
        AddReclaim(Scent,TEXT("蠕王信息素"),2);
        AddReclaim(Rail,TEXT("BM 矿车"),2);
        AddReclaim(Less,TEXT("虫 −1"),4);
        AddReclaim(More,TEXT("虫 +1"),4);
        AddReclaim(MinusFive,TEXT("虫 −5"),4);
        AddReclaim(Five,TEXT("虫 +5"),4);
        AddReclaim(CakeDown,TEXT("蠕窝 −1"),4);
        AddReclaim(CakeUp,TEXT("蠕窝 +1"),4);
        AddReclaim(CakeMinusTen,TEXT("蠕窝 −10"),4);
        AddReclaim(CakeTen,TEXT("蠕窝 +10"),4);
        AddReclaim(PlowDown,TEXT("翻土机 −"),2);
        AddReclaim(PlowUp,TEXT("翻土机 +"),2);
        AddReclaim(ChainDown,TEXT("吹风链条 −"),2);
        AddReclaim(ChainUp,TEXT("吹风链条 +"),2);
    }
	Section(WidgetTree,Content,NSLOCTEXT("SpaceDebug","PlanetSection","星球"));
	for (const auto& Entry:Debug.GetDestinations())
	{
		auto* PlanetRow=WidgetTree->ConstructWidget<UHorizontalBox>();Content->AddChildToVerticalBox(PlanetRow)->SetPadding(FMargin(2,2));
		for (int32 Action=0;Action<2;++Action)
		{
			auto* Button=WidgetTree->ConstructWidget<UJTSDebugPlanetButton>();Button->Configure(PC,Entry.PlanetId,Action==1);
			auto* Label=MakeLabel(WidgetTree,Action?FText::FromString(TEXT("★")):Entry.DisplayName);Label->SetJustification(ETextJustify::Center);Button->SetContent(Label);
			Button->SetToolTipText(Action?NSLOCTEXT("SpaceDebug","DefaultSidebarTip","设为下次默认星球"):NSLOCTEXT("SpaceDebug","TravelSidebarTip","全队与飞船前往"));
			auto* Size=WidgetTree->ConstructWidget<USizeBox>();Size->SetHeightOverride(ButtonHeight);if (Action) Size->SetWidthOverride(ButtonHeight);Size->SetContent(Button);
			auto* PlanetRowSlot=PlanetRow->AddChildToHorizontalBox(Size);PlanetRowSlot->SetPadding(FMargin(Action?6:0,0,0,0));if (!Action) PlanetRowSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			Buttons.Add(Button);PlanetLabels.Add(Label);
		}
	}
	StatusText=MakeLabel(WidgetTree,FText::GetEmpty());StatusText->SetAutoWrapText(true);Content->AddChildToVerticalBox(StatusText)->SetPadding(FMargin(0,14,0,0));
}
void UJTSSpaceDebugWidget::Refresh()
{
	if (!Manager.IsValid()) Manager=AJTSSpaceDebugTravelManager::Find(this);
	const auto* Debug=Manager.Get();const bool Available=Debug&&Debug->IsAvailable();
	auto* Local=GetOwningLocalPlayer();auto* View=Local?Local->GetSubsystem<UJTSDebugViewSubsystem>():nullptr;
	if (!Available && View) View->SetDarkVisibilityEnabled(false);
	SetRenderOpacity(Available?1.f:0.f);if (SidebarTab) SidebarTab->SetVisibility(Available?ESlateVisibility::Visible:ESlateVisibility::Collapsed);
	if (!Available) { bSidebarOpen=false;SidebarAlpha=0;if (Sidebar) Sidebar->SetVisibility(ESlateVisibility::Collapsed);return; }
	if (!Content) return;
	if (Buttons.Num()!=Debug->GetDestinations().Num()*2 || PermitButtons.Num()!=Debug->GetAccessPermits().Num()
		|| StageButtons.Num()!=Debug->GetStageShortcuts().Num() || !StatusText) BuildPanel(*Debug);
	auto* PC=Cast<AJTSPlayerController>(GetOwningPlayer());const auto* State=GetWorld()->GetGameState<AJTSGameState>();
	DarkVisibilityButton->SetIsEnabled(View&&View->CanUseDarkVisibility());SetButtonState(DarkVisibilityButton,DarkVisibilityLabel,View&&View->IsDarkVisibilityEnabled());
	InvulnerabilityButton->SetIsEnabled(PC!=nullptr);SetButtonState(InvulnerabilityButton,InvulnerabilityLabel,PC&&PC->IsDebugInvulnerable());
	OneHitKillButton->SetIsEnabled(PC!=nullptr);SetButtonState(OneHitKillButton,OneHitKillLabel,PC&&PC->IsDebugOneHitKillEnabled());
	const auto* PlayerState = PC ? PC->GetPlayerState<AJTSPlayerState>() : nullptr;
	MaxAbilitiesButton->SetIsEnabled(PlayerState != nullptr);
	SetButtonState(MaxAbilitiesButton, MaxAbilitiesLabel, PlayerState && PlayerState->AreAbilityRanksMaxed());
	const auto* Ship = State ? State->GetActiveSpacecraft() : nullptr;
	ReturnToShipButton->SetIsEnabled(PC && Ship && Ship->IsLanded());
	SetButtonState(ReturnToShipButton, ReturnToShipLabel, false);
	for (const auto& Button : CoordinateButtons)
		Button->RefreshCoordinate(State, Debug->CanUse(PC));
	for (int32 I=0;I<PermitButtons.Num();++I)
	{
		const auto& Entry=Debug->GetAccessPermits()[I];PermitButtons[I]->SetIsEnabled(Debug->CanUse(PC));SetButtonState(PermitButtons[I],PermitLabels[I],State&&State->HasImportantItem(Entry.ItemId));
	}
    const auto Bed=Debug->GetReclaimState();
	for (int32 Index = 0; Index < StageButtons.Num(); ++Index)
	{
		const auto& Entry = Debug->GetStageShortcuts()[Index];
		const bool bActive = State && Entry.IsActive(*State);
		StageButtons[Index]->SetIsEnabled(State && Debug->CanUse(PC) && !Entry.IsLocked(*State));
		StageButtons[Index]->UpdateSwitch(bActive);
		if (Entry.Id == JTSReclaimDebug::Stage)
        {
            StageButtons[Index]->SetIsEnabled(State && Debug->CanUse(PC) && Bed.bRailAvailable && !bActive);
            StageLabels[Index]->SetText(bActive ? FText::FromString(TEXT("复垦区已开启")) : Entry.DisplayName);
        }
        else if (!Entry.EncounterId.IsNone())
			StageLabels[Index]->SetText(bActive ? NSLOCTEXT("SpaceDebug", "BossCleared", "BR Boss 已通关") : Entry.DisplayName);
		SetButtonState(StageButtons[Index], StageLabels[Index], bActive);
	}
	for (int32 I=0;I<Buttons.Num();++I)
	{
		Buttons[I]->SetIsEnabled(Debug->CanUse(PC));const FName Id=Debug->GetDestinations()[I/2].PlanetId;
		SetButtonState(Buttons[I],PlanetLabels[I],I%2?Debug->GetDefaultPlanetId()==Id:State&&FName(*State->GetCurrentPlanetId())==Id);
	}
	const auto Battery = State ? State->GetMarsBMBattery() : FJTSBMBatteryState{};
	if (MarsBMUpgradeButton)
	{
		MarsBMUpgradeButton->SetIsEnabled(State && Debug->CanUse(PC));
		auto* Label = CastChecked<UTextBlock>(MarsBMUpgradeButton->GetContent());
		Label->SetText(FText::Format(NSLOCTEXT("SpaceDebug","BMLevel","BM 等级 {0}    +1"),
			FText::AsNumber(Battery.Level)));
		SetButtonState(MarsBMUpgradeButton, Label, false);
	}
	const auto* Character = PC ? PC->ResolveExpeditionCharacter() : nullptr;
	const auto* Inventory = IsValid(Character) ? Character->GetInventoryComponent() : nullptr;
	constexpr auto ItemId = EJTSItemId::Vermicake;
	const int32 Count = Inventory ? Inventory->GetItemCount(ItemId) : 0;
	VermicakeCount->SetText(FText::Format(NSLOCTEXT("SpaceDebug", "BMFeedstock", "BM 中央终端  {0} kg    背包 {1} × {2}"),
		FText::FromString(FString::Printf(TEXT("%.2f"), Battery.PoolKg())),
		UJTSItemDefinitionLibrary::GetItemDisplayName(ItemId), FText::AsNumber(Count)));
	const bool bCanAdjust = Debug->CanUse(PC);
    if (ReclaimCount)
    {
        using namespace JTSReclaimDebug;
        const bool bScent=Inventory && Inventory->GetItemCount(EJTSItemId::WormKingPheromone)>0;
        ReclaimCount->SetText(FText::FromString(FString::Printf(
            TEXT("复垦区   土壤蠕虫 %d   蠕窝 %d   翻土 T%d   吹风 %d/5"),Bed.Worms,Bed.Cakes,Bed.Plow,Battery.ChainTier())));
        for (const auto& Pair:ReclaimButtons)
        {
            const FName Id=Pair.Key;
            auto* Button=Pair.Value.Get();
            auto* Label=CastChecked<UTextBlock>(Button->GetContent());
            bool Enabled=bCanAdjust && State;
            if (Id==Scent)
            {
                Enabled&=Inventory!=nullptr;
                Label->SetText(FText::FromString(bScent ? TEXT("蠕王信息素 · 已有") : TEXT("蠕王信息素 · 未获得")));
            }
            if (Id==Rail)
            {
                Enabled&=Bed.bRailAvailable;
                Label->SetText(FText::FromString(!Bed.bRailAvailable ? TEXT("BM 矿车 · 未加载") :
                    !Bed.bRail ? TEXT("BM 矿车 · 关") : Bed.bBreach ? TEXT("BM 矿车 · 开") : TEXT("矿车已开 · 待破墙")));
            }
            if (Id==Less || Id==MinusFive) Enabled&=Bed.Worms>0;
            if (Id==CakeUp || Id==CakeTen) Enabled&=Bed.bField;
            if (Id==CakeDown || Id==CakeMinusTen) Enabled&=Bed.Cakes>0;
            if (Id==HubJump || Id==BedJump) Enabled&=Bed.bRailAvailable;
            if (Id==PlowDown) Enabled&=Bed.Plow>1;
            if (Id==PlowUp) Enabled&=Bed.Plow<4;
            if (Id==ChainDown) Enabled&=Battery.ChainTier()>0;
            if (Id==ChainUp) Enabled&=Battery.ChainTier()<5;
            Button->SetIsEnabled(Enabled);
            SetButtonState(Button,Label,(Id==Scent && bScent) || (Id==Rail && Bed.bRail));
        }
    }
	for (int32 Index = 0; Index < VermicakeButtons.Num(); ++Index)
	{
		auto* Button = VermicakeButtons[Index].Get();
		Button->SetIsEnabled(bCanAdjust && (AJTSPlayerController::DebugVermicakeDeltas[Index] > 0 ? State != nullptr : Count > 0));
		SetButtonState(Button, CastChecked<UTextBlock>(Button->GetContent()), false);
	}
	StatusText->SetText(Debug->GetStatus());StatusText->SetVisibility(Debug->GetStatus().IsEmpty()?ESlateVisibility::Collapsed:ESlateVisibility::HitTestInvisible);
}
