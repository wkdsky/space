#include "space/UI/JTSCommunicatorScreen.h"
#include "space/UI/JTSCruiseNavigationWidget.h"
#include "space/UI/JTSFieldGuideWidget.h"
#include "space/UI/FrontEnd/JTSFrontEndSettingsModel.h"
#include "space/Components/JTSDiscoveryComponent.h"
#include "space/Components/JTSHandScannerComponent.h"
#include "space/Core/JTSGameState.h"
#include "space/Modes/JTSGameplayGameModeBase.h"
#include "space/Player/JTSCharacter.h"
#include "space/Ships/JTSSpacecraftActor.h"
#include "space/Systems/JTSLocalProfileSubsystem.h"
#include "space/Systems/JTSVoiceSubsystem.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/NativeWidgetHost.h"
#include "Components/NamedSlot.h"
#include "Materials/MaterialInterface.h"
#include "Widgets/SOverlay.h"
#include "space/World/JTSSpaceWorldManager.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "Engine/Engine.h"
#include "Sound/SoundBase.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/SBoxPanel.h"
#include "Styling/CoreStyle.h"

namespace
{
const FLinearColor CommsInk(.74f,.86f,.95f);
const FLinearColor PanelTint(.017f,.034f,.056f);
TSharedRef<STextBlock> Label(FString Value, int32 Size=23)
{
    return SNew(STextBlock).Text(FText::FromString(Value)).AutoWrapText(true)
        .Font(FCoreStyle::GetDefaultFontStyle("Regular",Size)).ColorAndOpacity(CommsInk);
}
FName IntelKey(FName Id) { return FName(*(TEXT("Region.")+Id.ToString())); }
}

TSharedRef<SWidget> UJTSCommunicatorScreen::Key(FString Caption, TFunction<void()> Action, TAttribute<bool> Enabled)
{
    return SNew(SButton).ButtonStyle(&KeyStyle).IsFocusable(false).ContentPadding(FMargin(12, 8))
        .IsEnabled(Enabled).HAlign(HAlign_Fill)
        .OnClicked_Lambda([Action = MoveTemp(Action)] { Action(); return FReply::Handled(); })
        [Label(Caption, 22)];
}
bool UJTSCommunicatorArchive::UnlockRegionFile(const UObject* Context,FName Id)
{
    auto* World=GEngine ? GEngine->GetWorldFromContextObject(Context,EGetWorldErrorMode::ReturnNull) : nullptr;
    auto* Mode=World ? World->GetAuthGameMode<AJTSGameplayGameModeBase>() : nullptr;
    const auto& Files=GetDefault<UJTSCommunicatorArchive>()->Files;
    return Mode && Files.ContainsByPredicate([Id](const auto& File){ return File.Id==Id; })
        && Mode->GrantImportantItem(IntelKey(Id),FText::GetEmpty());
}

bool UJTSCommunicatorArchive::AppendRegionIntel(const UObject* Context,FName RegionId,FName EntryId)
{
    auto* World=GEngine?GEngine->GetWorldFromContextObject(Context,EGetWorldErrorMode::ReturnNull):nullptr;
    auto* Mode=World?World->GetAuthGameMode<AJTSGameplayGameModeBase>():nullptr;
    const auto* State=World?World->GetGameState<AJTSGameState>():nullptr;
    if(!Mode || !State || EntryId.IsNone() || !State->HasImportantItem(IntelKey(RegionId))) return false;
    const auto* File=GetDefault<UJTSCommunicatorArchive>()->Files.FindByPredicate([RegionId](const auto& F){return F.Id==RegionId;});
    if(!File || !File->Addenda.ContainsByPredicate([EntryId](const auto& Entry){return Entry.EntryId==EntryId;})) return false;
    return Mode->GrantImportantItem(FName(*(IntelKey(RegionId).ToString()+TEXT(".")+EntryId.ToString())),FText::GetEmpty());
}
UJTSCommunicatorDisplay::UJTSCommunicatorDisplay()
{
    SetWidgetClass(UJTSCommunicatorScreen::StaticClass());
    SetWidgetSpace(EWidgetSpace::World);
    SetGeometryMode(EWidgetGeometryMode::Plane);
    SetDrawSize(FVector2D(1080, 670));
    SetRelativeScale3D(FVector(.0292));
    SetRelativeLocation(FVector(1.25, 0, .18));
    SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SetCollisionResponseToAllChannels(ECR_Ignore);
    SetCastShadow(false);
    SetWindowFocusable(false);
    SetBlendMode(EWidgetBlendMode::Opaque);
}

void UJTSCommunicatorDisplay::BeginPlay()
{
    if (GetWorld() && GetWorld()->GetNetMode() != NM_DedicatedServer)
    {
        auto* Material = GlassMaterial.Get();
        if (!Material) Material = GetDefault<UJTSCommunicatorArchive>()->ScreenMaterial.LoadSynchronous();
        if (Material) SetMaterial(0, Material);
    }
    Super::BeginPlay();
}

TSharedRef<SWidget> UJTSCommunicatorScreen::RebuildWidget()
{
    const auto* Config = GetDefault<UJTSCommunicatorArchive>();
    const FSlateColor Border(FLinearColor(.085f,.18f,.27f));
    FSlateSound Hover, Click;
    Hover.SetResourceObject(Config->HoverSound.LoadSynchronous());
    Click.SetResourceObject(Config->ClickSound.LoadSynchronous());
    KeyStyle = FButtonStyle()
        .SetNormal(FSlateRoundedBoxBrush(FSlateColor(PanelTint), 4.f, Border, 1.f))
        .SetHovered(FSlateRoundedBoxBrush(FSlateColor(FLinearColor(.026f,.104f,.17f)), 4.f, FSlateColor(ScreenCyan), 1.5f))
        .SetPressed(FSlateRoundedBoxBrush(FSlateColor(FLinearColor(.035f,.22f,.32f)), 4.f, FSlateColor(ScreenCyan), 2.f))
        .SetDisabled(FSlateRoundedBoxBrush(FSlateColor(FLinearColor(.014f,.023f,.034f)), 4.f, Border, 1.f))
        .SetNormalPadding(FMargin(0))
        .SetPressedPadding(FMargin(0,1,0,0))
        .SetHoveredSound(Hover).SetPressedSound(Click);

    Map = NewObject<UJTSCruiseNavigationWidget>(this);
    Map->SetClipping(EWidgetClipping::ClipToBounds);
    Body = SNew(SBorder).Padding(10).Clipping(EWidgetClipping::ClipToBounds)
        .BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(PanelTint);
    const auto Menu = UseDisplayLayout();
    Open(Page);
    return SNew(SVerticalBox)
        .Clipping(EWidgetClipping::ClipToBounds)
        .Visibility_Lambda([this]{ return bInteractionEnabled ? EVisibility::SelfHitTestInvisible : EVisibility::HitTestInvisible; })
        + SVerticalBox::Slot().AutoHeight()
        [SNew(SBox).Visibility_Lambda([this]{ return bDocked ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
            [BuildTelemetry()]]
        + SVerticalBox::Slot().FillHeight(1)
        [SNew(SOverlay)
        + SOverlay::Slot()
        [SNew(SBorder).Padding(0).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
            .BorderBackgroundColor(ScreenBackground)[Map->TakeWidget()]]
        + SOverlay::Slot().HAlign(HAlign_Left).Padding(12, 122, 12, 12)
        [SNew(SBox)
            .WidthOverride_Lambda([this]{ return FOptionalSize(Page == INDEX_NONE ? ScreenNavWidth + 12.f : 720.f); })
            .Visibility_Lambda([this]{ return bMenuOpen ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; })
            [Menu]]
        + SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(12, 64, 12, 0)
        [SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Regular", 21)).ColorAndOpacity(FSlateColor(ScreenCyan))
            .Visibility_Lambda([this]{ return bInteractionEnabled ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
            .Text_Lambda([this]{
                const auto* Scanner = MapViewer.IsValid() ? MapViewer->FindComponentByClass<UJTSHandScannerComponent>() : nullptr;
                if (!Scanner || !Scanner->CanScan()) return FText::GetEmpty();
                const FText Feedback = Scanner->GetFeedback();
                return Feedback.IsEmpty() ? NSLOCTEXT("JTSHandScanner", "ScanHint", "[F] 扫描") : Feedback;
            })]
        + SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(12, 64, 12, 0)
        [SNew(SBox)
            .Visibility_Lambda([this]{ return bInteractionEnabled ? EVisibility::Visible : EVisibility::Collapsed; })
            [Key(TEXT("菜单"), [this]{ bMenuOpen = !bMenuOpen; Open(INDEX_NONE); })]]]
        + SVerticalBox::Slot().AutoHeight()
        [SNew(SBox).Visibility_Lambda([this]{ return bDocked ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
            [BuildVoiceStrip()]];
}

TSharedRef<SWidget> UJTSCommunicatorScreen::UseDisplayLayout()
{
    const auto* Config = GetDefault<UJTSCommunicatorArchive>();
    if (auto* LayoutClass = Config->DisplayLayout.LoadSynchronous())
    {
        Layout = GetOwningPlayer()
            ? CreateWidget<UUserWidget>(GetOwningPlayer(), LayoutClass)
            : CreateWidget<UUserWidget>(GetWorld(), LayoutClass);
        if (Layout)
        {
            auto* Interactive = Layout->GetWidgetFromName(TEXT("InteractiveLayer"));
            if (Interactive && Cast<UNamedSlot>(Layout->GetWidgetFromName(TEXT("GlanceLayer")))
                && Cast<UNamedSlot>(Layout->GetWidgetFromName(TEXT("Telemetry")))
                && Cast<UNamedSlot>(Layout->GetWidgetFromName(TEXT("TabRail")))
                && Cast<UNamedSlot>(Layout->GetWidgetFromName(TEXT("Workspace")))
                && Cast<UNamedSlot>(Layout->GetWidgetFromName(TEXT("VoiceStrip"))))
            {
                const auto Mount = [this](FName Name, TSharedRef<SWidget> Panel)
                {
                    auto* Host = NewObject<UNativeWidgetHost>(Layout);
                    Host->SetContent(Panel);
                    Layout->SetContentForSlot(Name, Host);
                };
                Mount(TEXT("Telemetry"), SNullWidget::NullWidget);
                Mount(TEXT("TabRail"), BuildNavigation());
                Mount(TEXT("Workspace"), Body.ToSharedRef());
                Mount(TEXT("VoiceStrip"), SNew(SBox)
                    .Visibility_Lambda([this]{ return Page == 3 ? EVisibility::Visible : EVisibility::Collapsed; })
                    [BuildVoiceStrip()]);
                Interactive->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
                return Layout->TakeWidget();
            }
            Layout = nullptr;
        }
    }
    return BuildInteractive();
}

TSharedRef<SWidget> UJTSCommunicatorScreen::BuildNavigation()
{
    auto Nav = SNew(SVerticalBox);
    const TCHAR* Names[] = {TEXT("地图标记"), TEXT("生物图鉴"), TEXT("星球图鉴"), TEXT("系统设置"), TEXT("扫描 / 货舱")};
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Names); ++Index)
    {
        Nav->AddSlot().AutoHeight().Padding(0,0,0,6)
        [SNew(SBorder).Padding(3,0,0,0).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
            .BorderBackgroundColor_Lambda([this,Index]
            {
                if (Index == 2 && HasUnreadIntel()) return ScreenAmber;
                return Index == Page ? ScreenCyan : PanelTint;
            })
            [Key(Names[Index], [this, Index]{ Open(Index); })]];
    }
    return SNew(SBox).WidthOverride(ScreenNavWidth)[Nav];
}

TSharedRef<SWidget> UJTSCommunicatorScreen::BuildTelemetry()
{
    return SNew(SBorder).Padding(12,9).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(PanelTint)
        [SNew(SHorizontalBox)
        + SHorizontalBox::Slot().AutoWidth()[Label(TEXT("远征通讯"), 22)]
        + SHorizontalBox::Slot().FillWidth(1).HAlign(HAlign_Center)
        [SNew(STextBlock).Text_UObject(this, &ThisClass::GetChannel).ColorAndOpacity(FSlateColor(ScreenCyan))
            .Font(FCoreStyle::GetDefaultFontStyle("Bold", 24))]
        + SHorizontalBox::Slot().AutoWidth()
        [SNew(STextBlock).Text_UObject(this, &ThisClass::GetLinkLabel).ColorAndOpacity(FSlateColor(CommsInk))
            .Font(FCoreStyle::GetDefaultFontStyle("Regular", 21))]];
}

TSharedRef<SWidget> UJTSCommunicatorScreen::BuildVoiceStrip()
{
    const auto VoiceReady = TAttribute<bool>::CreateLambda([this]
    {
        const auto* Voice = GetVoice();
        return Voice && Voice->IsVoiceAvailable();
    });
    const auto RadioReady = TAttribute<bool>::CreateLambda([this]
    {
        const auto* Voice = GetVoice();
        return Voice && Voice->IsVoiceAvailable() && Voice->CanUseRadio();
    });
    return SNew(SBorder).Padding(9,6).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(PanelTint)
        [SNew(SHorizontalBox)
        + SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(5,0)
        [SNew(STextBlock).AutoWrapText(true)
            .Font(FCoreStyle::GetDefaultFontStyle("Regular", 19)).ColorAndOpacity(FSlateColor(ScreenCyan))
            .Text_Lambda([this]
            {
                const auto* Voice = GetVoice();
                if (!AnalysisFeedback.IsEmpty() && Page == 4) return AnalysisFeedback;
                if (!Voice || !Voice->IsVoiceAvailable()) return NSLOCTEXT("JTS","CommsVoiceOffline","语音离线");
                if (Voice->IsInputMuted()) return NSLOCTEXT("JTS","CommsVoiceMuted","麦克风静音");
                if (Voice->HasActiveTalkers()) return NSLOCTEXT("JTS","CommsVoiceTraffic","有队员正在通话");
                return NSLOCTEXT("JTS","CommsVoiceReady","麦克风已开启");
            })]
        + SHorizontalBox::Slot().AutoWidth().Padding(4,0)
        [Key(TEXT("近距"), [this]{ if (auto* Voice = GetVoice()) Voice->SetRadioMode(EJTSVoiceRadioMode::Proximity); }, VoiceReady)]
        + SHorizontalBox::Slot().AutoWidth().Padding(4,0)
        [Key(TEXT("电台"), [this]{ if (auto* Voice = GetVoice()) Voice->SetRadioMode(EJTSVoiceRadioMode::Radio); }, RadioReady)]
        + SHorizontalBox::Slot().AutoWidth().Padding(4,0)
        [Key(TEXT("切换麦克风"), [this]{ if (auto* Voice = GetVoice()) Voice->SetInputMuted(!Voice->IsInputMuted()); }, VoiceReady)]];
}

TSharedRef<SWidget> UJTSCommunicatorScreen::BuildInteractive()
{
    return SNew(SVerticalBox)
        .Visibility_Lambda([this]{ return bInteractionEnabled ? EVisibility::SelfHitTestInvisible : EVisibility::HitTestInvisible; })
        + SVerticalBox::Slot().FillHeight(1)
        [SNew(SHorizontalBox)
            + SHorizontalBox::Slot().AutoWidth().Padding(0,0,8,0)[BuildNavigation()]
            + SHorizontalBox::Slot().FillWidth(1)[Body.ToSharedRef()]]
        + SVerticalBox::Slot().AutoHeight().Padding(0,8,0,0)
        [SNew(SBox).Visibility_Lambda([this]{ return Page == 3 ? EVisibility::Visible : EVisibility::Collapsed; })
            [BuildVoiceStrip()]];
}

void UJTSCommunicatorScreen::SetDocked(bool Value)
{
    bDocked = Value;
    SetInteractive(false);
}

void UJTSCommunicatorScreen::SetMapViewer(AJTSCharacter* Viewer)
{
    MapViewer = Viewer;
}

void UJTSCommunicatorScreen::SetInteractive(bool bCanInteract)
{
    const bool bWasInteractive = bInteractionEnabled;
    bInteractionEnabled = bCanInteract && !bDocked;
    if (bWasInteractive && !bInteractionEnabled)
    {
        bMenuOpen = false;
        Open(INDEX_NONE);
        if (Map) Map->ResetSurfaceView();
    }
}

UJTSVoiceSubsystem* UJTSCommunicatorScreen::GetVoice() const
{
    return GetGameInstance() ? GetGameInstance()->GetSubsystem<UJTSVoiceSubsystem>() : nullptr;
}

FText UJTSCommunicatorScreen::GetLinkLabel() const
{
    const auto* Voice = GetVoice();
    if (Voice && Voice->IsVoiceAvailable()) return NSLOCTEXT("JTS","CommsConnected","语音已连接");
    if (Voice && Voice->GetConnectionState() == EJTSVoiceConnectionState::Initializing)
        return NSLOCTEXT("JTS","CommsConnecting","语音连接中");
    return NSLOCTEXT("JTS","CommsOffline","语音离线");
}

FText UJTSCommunicatorScreen::GetChannel() const
{
    const auto* Voice = GetVoice();
    return Voice && Voice->GetRadioMode() == EJTSVoiceRadioMode::Radio
        ? NSLOCTEXT("JTS","CommsRadioChannel","CH-02") : NSLOCTEXT("JTS","CommsProximityChannel","CH-01");
}

TArray<FName> UJTSCommunicatorScreen::GetAvailableIntel(bool bSelectedPlanetOnly) const
{
    TArray<FName> Available;
    const auto* State = GetWorld() ? GetWorld()->GetGameState<AJTSGameState>() : nullptr;
    if (!State) return Available;
    for (const auto& File : GetDefault<UJTSCommunicatorArchive>()->Files)
    {
        if (bSelectedPlanetOnly && File.PlanetId != SelectedAtlasPlanet) continue;
        const FName FileKey = IntelKey(File.Id);
        if (!State->HasImportantItem(FileKey)) continue;
        Available.Add(FileKey);
        for (const auto& Addendum : File.Addenda)
        {
            const FName EntryKey(*(FileKey.ToString() + TEXT(".") + Addendum.EntryId.ToString()));
            if (State->HasImportantItem(EntryKey)) Available.Add(EntryKey);
        }
    }
    return Available;
}

bool UJTSCommunicatorScreen::HasUnreadIntel() const
{
    for (FName Entry : GetAvailableIntel())
    {
        if (!SeenIntel.Contains(Entry)) return true;
    }
    return false;
}
void UJTSCommunicatorScreen::ReleaseSlateResources(bool Children)
{
    Super::ReleaseSlateResources(Children);
    WaypointList.Reset();
    Body.Reset();
    Layout=nullptr;
    Map=nullptr;
}
void UJTSCommunicatorScreen::SetAnalysisFeedback(const FText& Message)
{
    AnalysisFeedback = Message;
    if (CargoGuide) CargoGuide->SetFeedback(Message);
}
void UJTSCommunicatorScreen::Open(int32 Index)
{
    if (!Body || !Map) return;
    if (Page == 3 && Index != 3)
        if (auto* Character = GetOwningPlayerPawn<AJTSCharacter>()) Character->BeginKeyCapture(NAME_None);
    Page=Index;
    Fade=.55f;
    WaypointList.Reset();
    WaypointNames.Reset();
    bGroundSidebar=false;
    Body->SetVisibility(Page == INDEX_NONE ? EVisibility::Collapsed : EVisibility::Visible);
    if (Page == INDEX_NONE)
    {
        Body->SetContent(SNullWidget::NullWidget);
    }
    else if (Page == 0)
    {
        Body->SetContent(SAssignNew(WaypointList, SScrollBox));
        RefreshWaypoints();
    }
    else if(Page==1) Body->SetContent(BuildGuide());
    else if(Page==2) Body->SetContent(BuildArchive());
    else if(Page==3) Body->SetContent(BuildSettings());
    else if(GetOwningPlayer())
    {
        if(!CargoGuide) CargoGuide=CreateWidget<UJTSFieldGuideWidget>(GetOwningPlayer(), UJTSFieldGuideWidget::StaticClass());
        if (CargoGuide)
        {
            CargoGuide->SetFeedback(AnalysisFeedback);
            Body->SetContent(CargoGuide->TakeWidget());
        }
    }
}
void UJTSCommunicatorScreen::NativeTick(const FGeometry& G,float Dt)
{
    Super::NativeTick(G,Dt);
    if(!Body) return;
    Fade=FMath::Min(1.f,Fade+Dt*4);
    Body->SetRenderOpacity(Fade);
    NextRefresh -= Dt;
    if (NextRefresh > 0 || !GetWorld()) return;
    NextRefresh = MapViewer.IsValid() && !MapViewer->IsLocallyControlled() ? 1.f : .2f;
    if (Page == 2 && bInteractionEnabled)
    {
        for (FName Entry : GetAvailableIntel(true)) SeenIntel.Add(Entry);
    }
    auto* PC=GetOwningPlayer();
    if(!PC) PC=GetWorld()->GetFirstPlayerController();
    const auto* State=GetWorld()->GetGameState<AJTSGameState>();
    const auto* Observer = PC ? Cast<AJTSCharacter>(PC->GetPawn()) : nullptr;
    const bool ShowWaypoints=!bDocked || (Observer && Observer->IsBoarded()) || (PC && State && PC->GetPawn()==State->GetActiveSpacecraft());
    Map->UpdateNavigation(AJTSSpaceWorldManager::FindSpaceWorldManager(this),
        State?State->GetActiveSpacecraft():nullptr,MapViewer.Get(),bDocked,ShowWaypoints);
    RefreshWaypoints();
}

TSharedRef<SWidget> UJTSCommunicatorScreen::BuildGuide()
{
    auto Rows=SNew(SScrollBox);
    const auto* Discovery=UJTSDiscoveryComponent::Find(this);
    const auto* Catalog=Discovery?Discovery->GetCatalog():nullptr;
    if(Catalog)
    {
        TMap<FName,TArray<const FJTSAnalysisEntry*>> Groups;
        for(const auto& Entry:Catalog->Entries)
        {
            if(Entry.SpecimenId.IsNone() && !Entry.bHasCreatureLifeStages && Entry.ItemId!=EJTSItemId::MoonAntCorpse) continue;
            const auto* Record=Discovery->GetRecord(Entry.ItemId,Entry.SpecimenId);
            if(!Record || Record->Sources.IsEmpty()) Groups.FindOrAdd(NAME_None).Add(&Entry);
            else for(FName Planet:Record->Sources) Groups.FindOrAdd(Planet).Add(&Entry);
        }
        TArray<FName> Planets;
        Groups.GetKeys(Planets);
        Planets.Sort(FNameLexicalLess());
        for(FName Planet:Planets)
        {
            const auto* Name=Catalog->PlanetNames.Find(Planet);
            Rows->AddSlot().Padding(12,6)[Label(Name?Name->ToString():Planet.IsNone()?TEXT("来源待同步"):Planet.ToString(),18)];
            for(const auto* Entry:Groups[Planet])
            {
                const bool Known=Discovery->Knows(Entry->ItemId,Entry->SpecimenId);
                Rows->AddSlot().Padding(12,2)[Key(Known?Entry->Name.ToString():TEXT("未识别"),[this,ItemId=Entry->ItemId,Species=Entry->SpecimenId,Known]{
                    if(Known) { SelectedGuideItem=ItemId; SelectedSpecies=Species; Open(1); }
                }, Known)];
                if(Known && SelectedGuideItem!=EJTSItemId::None && Entry->ItemId==SelectedGuideItem && Entry->SpecimenId==SelectedSpecies)
                {
                    Rows->AddSlot().Padding(20,6)[Label(Entry->Description.ToString())];
                    for(const auto& Tag:Entry->Tags)
                        Rows->AddSlot().Padding(24,2)[Label(Tag.Label.ToString()+TEXT("  ·  ")+Tag.Explanation.ToString(),18)];
                }
            }
        }
    }
    Rows->AddSlot().Padding(12)[Key(TEXT("扫描档案 / 货舱"),[this]{Open(4);})];
    return Rows;
}
TSharedRef<SWidget> UJTSCommunicatorScreen::BuildArchive()
{
    auto Rows=SNew(SScrollBox);
    const auto& Files = GetDefault<UJTSCommunicatorArchive>()->Files;
    const auto* Discovery = UJTSDiscoveryComponent::Find(this);
    const auto* Catalog = Discovery ? Discovery->GetCatalog() : nullptr;
    TArray<FName> Planets;
    if (Catalog) Catalog->PlanetNames.GetKeys(Planets);
    for (const auto& File : Files) Planets.AddUnique(File.PlanetId);
    Planets.Sort(FNameLexicalLess());
    if (!Planets.Contains(SelectedAtlasPlanet) && !Planets.IsEmpty())
        SelectedAtlasPlanet = Files.IsEmpty() ? Planets[0] : Files[0].PlanetId;
    for (FName Planet : Planets)
    {
        const FText* Name = Catalog ? Catalog->PlanetNames.Find(Planet) : nullptr;
        const FString Title = Name ? Name->ToString() : Planet.IsNone() ? TEXT("其他区域") : Planet.ToString();
        Rows->AddSlot().Padding(8, 2)[Key(Title, [this, Planet]{ SelectedAtlasPlanet = Planet; Open(2); },
            Planet != SelectedAtlasPlanet)];
    }
    if (!Files.ContainsByPredicate([this](const auto& File){ return File.PlanetId == SelectedAtlasPlanet; }))
        Rows->AddSlot().Padding(12, 9)[Label(TEXT("暂无场景记录"), 19)];
    for(const auto& File : Files)
    {
        if (File.PlanetId != SelectedAtlasPlanet) continue;
        auto Unlocked=[this,File]
        {
            const auto* State=GetWorld()?GetWorld()->GetGameState<AJTSGameState>():nullptr;
            return State && State->HasImportantItem(IntelKey(File.Id));
        };
        Rows->AddSlot().Padding(12,9)[SNew(SVerticalBox)
            +SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
                +SHorizontalBox::Slot().FillWidth(1)[Label(File.Label,22)]
                +SHorizontalBox::Slot().AutoWidth()[SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Regular",18))
                    .ColorAndOpacity_Lambda([this,Unlocked]{return Unlocked()?ScreenCyan:FLinearColor(.52f,.62f,.62f);})
                    .Text_Lambda([Unlocked]{return FText::FromString(Unlocked()?TEXT("已解密"):TEXT("信号加密"));})]]
            +SVerticalBox::Slot().AutoHeight().Padding(0,4,0,0)[SNew(STextBlock)
                .ColorAndOpacity_Lambda([Unlocked]{return Unlocked()?CommsInk:FLinearColor(.42f,.52f,.52f);})
                .Font(FCoreStyle::GetDefaultFontStyle("Regular",20)).AutoWrapText(true)
                .Text_Lambda([this,File]{
                    const auto* State=GetWorld()?GetWorld()->GetGameState<AJTSGameState>():nullptr;
                    if(!State || !State->HasImportantItem(IntelKey(File.Id))) return FText::FromString(TEXT("——"));
                    FString Content=File.Brief;
                    for(const auto& Entry:File.Addenda)
                        if(State->HasImportantItem(FName(*(IntelKey(File.Id).ToString()+TEXT(".")+Entry.EntryId.ToString()))))
                            Content+=TEXT("\n")+Entry.Text;
                    return FText::FromString(Content);
                })]];
    }
    return Rows;
}
TSharedRef<SWidget> UJTSCommunicatorScreen::BuildSettings()
{
    auto Rows=SNew(SVerticalBox);
    if(!GetGameInstance()) return Rows;
    if(!Settings) { Settings=NewObject<UJTSFrontEndSettingsModel>(this); Settings->Initialize(GetGameInstance()); }
    const FName Ids[]={TEXT("Master"),TEXT("Music"),TEXT("Effects"),TEXT("Sensitivity"),TEXT("Invert"),TEXT("FOV"),TEXT("Quality")};
    const TCHAR* Names[]={TEXT("主音量"),TEXT("音乐"),TEXT("音效"),TEXT("视角灵敏度"),TEXT("反转Y轴"),TEXT("视野偏移"),TEXT("画质")};
    for(int32 I=0;I<UE_ARRAY_COUNT(Ids);++I)
    {
        FName Id=Ids[I];
        auto Change=[this,Id](int32 D){ Settings->Change(Id,D); if(Id=="Quality"){Settings->ApplyVideo();Settings->KeepVideo();} };
        Rows->AddSlot().AutoHeight().Padding(8,3)[SNew(SHorizontalBox)
            +SHorizontalBox::Slot().FillWidth(1)[Label(Names[I])]
            +SHorizontalBox::Slot().AutoWidth()[Key(TEXT("−"),[Change]{Change(-1);})]
            +SHorizontalBox::Slot().FillWidth(.45f).HAlign(HAlign_Center)[SNew(STextBlock).ColorAndOpacity(ScreenCyan)
                .Font(FCoreStyle::GetDefaultFontStyle("Regular",23)).Text_Lambda([this,Id]{return FText::FromString(Settings->Label(Id));})]
            +SHorizontalBox::Slot().AutoWidth()[Key(TEXT("+"),[Change]{Change(1);})]];
    }
    TWeakObjectPtr<AJTSCharacter> C=GetOwningPlayerPawn<AJTSCharacter>();
    if(C.IsValid())
    {
        Rows->AddSlot().AutoHeight().Padding(8,3)[Label(TEXT("查看终端    /    按住 Alt"), 20)];
        const FName Keys[]={TEXT("Inspect"),TEXT("Interact"),TEXT("Equip"),TEXT("Reload")};
        const TCHAR* Labels[]={TEXT("备用查看键（按住）"),TEXT("交互"),TEXT("装备"),TEXT("装填")};
        for(int32 I=0;I<UE_ARRAY_COUNT(Keys);++I)
        {
            const FName Id=Keys[I];
            const FString Name=Labels[I];
            Rows->AddSlot().AutoHeight().Padding(8,3)[SNew(SButton).ButtonStyle(&KeyStyle).IsFocusable(false)
                .ButtonColorAndOpacity(FLinearColor(.054f,.12f,.13f)).ContentPadding(FMargin(14,7))
                .OnClicked_Lambda([C,Id]{if(C.IsValid()) C->BeginKeyCapture(Id);return FReply::Handled();})
                [SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Regular",20)).ColorAndOpacity(CommsInk)
                    .Text_Lambda([C,Id,Name]{if(!C.IsValid()) return FText::GetEmpty();return FText::FromString(Name+TEXT("    /    ")+(C->GetPendingKeyAction()==Id?TEXT("…"):C->GetTerminalActionKey(Id).GetDisplayName().ToString()));})]];
        }
    }
    return SNew(SScrollBox)+SScrollBox::Slot()[Rows];
}

void UJTSCommunicatorScreen::RefreshWaypoints()
{
    if(!WaypointList || !Map) return;
    const bool Ground=Map->GetNavigationStage()==TEXT("Ground");
    TArray<FString> Names;
    for(const auto& Point:Map->GetSurfaceWaypoints()) Names.AddUnique(Point.Name);
    Names.Sort();
    if(Names==WaypointNames && Ground==bGroundSidebar) return;
    WaypointNames=Names;
    bGroundSidebar=Ground;
    WaypointList->ClearChildren();
    if(Ground)
        WaypointList->AddSlot().Padding(5,6,5,4)[Key(TEXT("定位自身"),[this]{Map->ResetSurfaceView();})];
    if(!Names.IsEmpty())
    {
        WaypointList->AddSlot().Padding(12,6)[Label(TEXT("已知标记"),19)];
        for(const auto& Name:Names)
            WaypointList->AddSlot().Padding(5,2)[Key(Name,[this,Name]{Map->CenterWaypoint(Name);})];
    }
}
