#include "space/Planets/Mars/JTSBMControlIsland.h"

#include "Components/WidgetComponent.h"
#include "Engine/GameInstance.h"
#include "space/Core/JTSGameState.h"
#include "space/Systems/JTSExpeditionSubsystem.h"
#include "space/Systems/JTSMarsPerceptionSubsystem.h"
#include "space/UI/JTSBMPanelWidget.h"
#include "space/Planets/Mars/JTSMarsB4Devices.h"

AJTSBMControlIsland::AJTSBMControlIsland()
{
    bReplicates = true;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
    auto Configure = [this](UWidgetComponent* Screen, FVector2D Size)
    {
        Screen->SetupAttachment(GetRootComponent());
        Screen->SetWidgetClass(UJTSBMPanelWidget::StaticClass());
        Screen->SetDrawSize(Size);
        Screen->SetBlendMode(EWidgetBlendMode::Opaque);
        Screen->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Screen->SetRedrawTime(.12f);
        Screen->SetTickMode(ETickMode::Automatic);
    };
    for (const FName Name : { FName(TEXT("MainFront")), FName(TEXT("MainBack")), FName(TEXT("MainLeft")), FName(TEXT("MainRight")) })
    {
        auto* Screen = CreateDefaultSubobject<UWidgetComponent>(Name);
        Configure(Screen, FVector2D(840, 420));
        MainScreens.Add(Screen);
    }
    UpgradeScreen = CreateDefaultSubobject<UWidgetComponent>(TEXT("UpgradeScreen"));
    Configure(UpgradeScreen, FVector2D(840, 420));
    StatsScreen = CreateDefaultSubobject<UWidgetComponent>(TEXT("StatsScreen"));
    Configure(StatsScreen, FVector2D(840, 420));
}

void AJTSBMControlIsland::BeginPlay()
{
    Super::BeginPlay();
    if (HasAuthority())
    {
        AdvanceBattery();
        GetWorldTimerManager().SetTimer(BatteryTimer, this, &ThisClass::AdvanceBattery, .05f, true);
    }
    if (GetNetMode() == NM_DedicatedServer) return;
    auto Setup = [](UWidgetComponent* Screen, EJTSBMPanel Panel)
    {
        Screen->InitWidget();
        if (auto* Widget = Cast<UJTSBMPanelWidget>(Screen->GetUserWidgetObject())) Widget->SetPanel(Panel);
    };
    for (UWidgetComponent* Screen : MainScreens) Setup(Screen, EJTSBMPanel::Main);
    Setup(UpgradeScreen, EJTSBMPanel::Upgrades);
    Setup(StatsScreen, EJTSBMPanel::Stats);
    RefreshPanels();
    GetWorldTimerManager().SetTimer(ScreenTimer, this, &ThisClass::RefreshPanels, .15f, true);
}

void AJTSBMControlIsland::EndPlay(EEndPlayReason::Type Reason)
{
    GetWorldTimerManager().ClearTimer(BatteryTimer);
    GetWorldTimerManager().ClearTimer(ScreenTimer);
    Super::EndPlay(Reason);
}

void AJTSBMControlIsland::AdvanceBattery()
{
    if (auto* Expedition = GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>()) Expedition->AdvanceMarsBMBattery();
}

void AJTSBMControlIsland::RefreshPanels()
{
    const auto Battery = GetBattery();
    const bool bSolar = HasSolarPower();
    const bool bFlash = FMath::Fmod(GetWorld()->GetTimeSeconds(), .8) < .4;
    auto Refresh = [&](UWidgetComponent* Screen)
    {
        if (auto* Widget = Cast<UJTSBMPanelWidget>(Screen->GetUserWidgetObject())) Widget->Refresh(Battery, bSolar, bFlash);
    };
    for (UWidgetComponent* Screen : MainScreens) Refresh(Screen);
    Refresh(UpgradeScreen);
    Refresh(StatsScreen);
}

FJTSBMBatteryState AJTSBMControlIsland::GetBattery() const
{
    const auto* State = GetWorld() ? GetWorld()->GetGameState<AJTSGameState>() : nullptr;
    return State ? State->GetMarsBMBattery() : FJTSBMBatteryState();
}

float AJTSBMControlIsland::GetCountdownSeconds() const
{
    const auto Battery = GetBattery();
    return Battery.bPowered ? Battery.RemainingRuntime() : 0.f;
}

bool AJTSBMControlIsland::HasSolarPower() const
{
    const auto* Perception = GetWorld()->GetSubsystem<UJTSMarsPerceptionSubsystem>();
    return Perception && Perception->HasFacilityFlag(AJTSWindrowTurner::PowerFlag);
}

int32 AJTSBMPanelButton::GetOfferLevel() const
{
    return ChoiceIndex >= 0 && IsValid(Island) ? Island->GetBattery().GetOfferLevel() : 0;
}

bool AJTSBMPanelButton::CanExecuteInteraction_Implementation(APawn* Pawn) const
{
    if (!IsValid(Island) || !Island->HasSolarPower() || !CanInteract_Implementation(Pawn)) return false;
    const auto Battery = Island->GetBattery();
    return ChoiceIndex < 0 ? Battery.CanIgnite()
        : !Battery.PendingOffers.IsEmpty() && Battery.PendingOffers[0].Choices.IsValidIndex(ChoiceIndex);
}

void AJTSBMPanelButton::Interact_Implementation(APawn* Pawn) { Press(Pawn, GetOfferLevel()); }

void AJTSBMPanelButton::Press(APawn* Pawn, int32 SeenOfferLevel)
{
    if (!HasAuthority() || !CanExecuteInteraction_Implementation(Pawn)) return;
    auto* Expedition = GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>();
    if (!Expedition) return;
    if (ChoiceIndex < 0) Expedition->TryIgniteMarsBMBattery();
    else Expedition->TrySelectMarsBMUpgrade(SeenOfferLevel, ChoiceIndex);
}

FText AJTSBMPanelButton::GetInteractionLabel_Implementation() const
{
    return ChoiceIndex < 0 ? NSLOCTEXT("BM", "PowerButton", "BM 生物电池")
        : FText::Format(NSLOCTEXT("BM", "ChoiceButton", "升级选项 {0}"), ChoiceIndex + 1);
}

FText AJTSBMPanelButton::GetInteractionPrompt_Implementation(APawn* Pawn) const
{
    if (!IsValid(Island) || !Island->HasSolarPower()) return NSLOCTEXT("BM", "SolarRequired", "等待地表太阳能供电");
    const auto Battery = Island->GetBattery();
    if (ChoiceIndex >= 0)
    {
        if (Battery.PendingOffers.IsEmpty() || !Battery.PendingOffers[0].Choices.IsValidIndex(ChoiceIndex))
            return NSLOCTEXT("BM", "NoCards", "投料以获得团队升级");
        return FText::Format(NSLOCTEXT("BM", "SelectCard", "[E] 选择：{0}"),
            FJTSBMBatteryState::UpgradeName(Battery.PendingOffers[0].Choices[ChoiceIndex]));
    }
    if (Battery.bPowered) return NSLOCTEXT("BM", "PowerRunning", "地下供电运行中");
    if (Battery.CanIgnite()) return NSLOCTEXT("BM", "Ignite", "[E] 启动地下供电");
    return FText::Format(NSLOCTEXT("BM", "NeedCharge", "待机 · 距 35% 黄线还差 {0}%"),
        FMath::CeilToInt((FJTSBMBatteryState::IgnitionRatio - Battery.ReserveRatio()) * 100.f));
}
