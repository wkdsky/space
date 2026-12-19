#include "space/Planets/Mars/JTSBMControlIsland.h"

#include "Components/WidgetComponent.h"
#include "Components/MeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/GameInstance.h"
#include "space/Core/JTSGameState.h"
#include "space/Systems/JTSExpeditionSubsystem.h"
#include "space/Systems/JTSMarsPerceptionSubsystem.h"
#include "space/UI/JTSBMPanelWidget.h"
#include "space/UI/JTSWorldScreen.h"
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
    auto* Main = CreateDefaultSubobject<UWidgetComponent>(TEXT("MainFront"));
    Configure(Main, FVector2D(1536, 768));
    MainScreens.Add(Main);
    UpgradeScreen = CreateDefaultSubobject<UWidgetComponent>(TEXT("UpgradeScreen"));
    Configure(UpgradeScreen, FVector2D(1280, 640));
    StandbyScreen = CreateDefaultSubobject<UWidgetComponent>(TEXT("StandbyScreen"));
    Configure(StandbyScreen, FVector2D(1120, 600));
}

void AJTSBMControlIsland::BeginPlay()
{
    Super::BeginPlay();
    if (HasAuthority())
    {
        AdvanceBattery();
        GetWorldTimerManager().SetTimer(BatteryTimer, this, &ThisClass::AdvanceBattery, .05f, true);
    }
    // Older instances serialized the four-screen array as native component references.
    MainScreens.Reset(1);
    if (auto* Front = Cast<UWidgetComponent>(GetDefaultSubobjectByName(TEXT("MainFront"))))
        MainScreens.Add(Front);
    if (GetNetMode() == NM_DedicatedServer) return;
    auto Setup = [](UWidgetComponent* Screen, EJTSBMPanel Panel)
    {
        if (!IsValid(Screen)) return;
        JTSWorldScreen::Apply(*Screen);
        Screen->InitWidget();
        // World widgets in Automatic mode may sleep indefinitely after leaving the view.
        Screen->SetManuallyRedraw(true);
        Screen->SetRedrawTime(0.f);
        if (auto* Widget = Cast<UJTSBMPanelWidget>(Screen->GetUserWidgetObject())) Widget->SetPanel(Panel);
    };
    for (UWidgetComponent* Screen : MainScreens) Setup(Screen, EJTSBMPanel::Main);
    Setup(UpgradeScreen, EJTSBMPanel::Upgrades);
    Setup(StandbyScreen, EJTSBMPanel::Standby);
    if (StandbyScreen && !B3ExchangeButtons.IsEmpty())
    {
        StandbyScreen->SetVisibility(true);
        StandbyScreen->SetHiddenInGame(false);
        if (auto* Widget = Cast<UJTSBMPanelWidget>(StandbyScreen->GetUserWidgetObject()))
            Widget->SetB3Exchange(B3ExchangeButtons);
    }
    if (!CorePresentationTag.IsNone())
    {
        TInlineComponentArray<UMeshComponent*> Meshes(this);
        for (UMeshComponent* Mesh : Meshes)
            if (Mesh->ComponentHasTag(CorePresentationTag))
            {
                CoreGlow = Mesh->CreateDynamicMaterialInstance(0);
                break;
            }
    }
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
        if (IsValid(Screen))
            if (auto* Widget = Cast<UJTSBMPanelWidget>(Screen->GetUserWidgetObject()))
            {
                Widget->Refresh(Battery, bSolar, bFlash);
                Screen->RequestRenderUpdate();
            }
    };
    for (UWidgetComponent* Screen : MainScreens) Refresh(Screen);
    Refresh(UpgradeScreen);
    Refresh(StandbyScreen);
    if (CoreGlow)
    {
        const float Pulse = .5f + .5f * FMath::Sin(GetWorld()->GetTimeSeconds() * (Battery.bPowered ? 4.f : 1.8f));
        CoreGlow->SetScalarParameterValue(TEXT("CoreOutput"),
            bSolar ? (Battery.bPowered ? 3.5f : 1.15f) + .85f * Pulse + Battery.ReserveRatio() : .42f);
    }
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
    return ChoiceIndex == INDEX_NONE ? (Battery.bPowered || Battery.CanIgnite())
        : Battery.GetOfferedUpgrade(ChoiceIndex) != EJTSBMUpgrade::Count;
}

void AJTSBMPanelButton::Interact_Implementation(APawn* Pawn) { Press(Pawn, GetOfferLevel()); }

void AJTSBMPanelButton::Press(APawn* Pawn, int32 SeenOfferLevel)
{
    if (!HasAuthority() || !CanExecuteInteraction_Implementation(Pawn)) return;
    auto* Expedition = GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>();
    if (!Expedition) return;
    if (ChoiceIndex == INDEX_NONE && Island->GetBattery().bPowered) Expedition->StopMarsBMBattery();
    else if (ChoiceIndex == INDEX_NONE) Expedition->TryIgniteMarsBMBattery();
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
        const auto Upgrade = Battery.GetOfferedUpgrade(ChoiceIndex);
        if (Upgrade == EJTSBMUpgrade::Count) return Battery.GetUpgradeProgressText();
        return FText::Format(NSLOCTEXT("BM", "SelectCard", "[E] 选择：{0}"),
            FJTSBMBatteryState::UpgradeName(Upgrade));
    }
    if (Battery.bPowered) return NSLOCTEXT("BM", "PowerRunning", "[E] 关闭地下供电");
    if (Battery.CanIgnite()) return NSLOCTEXT("BM", "Ignite", "[E] 启动地下供电");
    return FText::Format(NSLOCTEXT("BM", "NeedIgnitionCharge", "待机 · 投料达到 {0}% 自动供电"),
        FMath::RoundToInt(FJTSBMBatteryState::IgnitionRatio * 100.f));
}
