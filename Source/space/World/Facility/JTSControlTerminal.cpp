#include "space/World/Facility/JTSControlTerminal.h"
#include "space/UI/JTSWorldScreen.h"
#include "space/Planets/Mars/JTSBMControlIsland.h"
#include "Components/StaticMeshComponent.h"
#include "Components/LightComponent.h"
#include "Components/WidgetComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/Light.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameStateBase.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "space/Components/JTSFacilityConditionComponent.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Core/JTSGameState.h"
#include "space/Player/JTSCharacter.h"
#include "space/Player/JTSPlayerController.h"
#include "space/Systems/JTSExpeditionSubsystem.h"
#include "space/Systems/JTSMarsPerceptionSubsystem.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
constexpr double CradleInsertSeconds = .95;
constexpr double CradleReleaseSeconds = .95;
constexpr double CradleSeatSeconds = .43;
constexpr double CradleOpenSeconds = .46;
}

AJTSControlTerminal::AJTSControlTerminal()
{
    bReplicates = true;
    // The terminal and its credential state must reach crew even when attached to a distant planet anchor.
    bAlwaysRelevant = true;
    SetCanBeDamaged(true);
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
    Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
    ScreenMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ScreenMesh"));
    LeftScreen = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LeftScreen"));
    RightScreen = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RightScreen"));
    CradleDeviceMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CradleDeviceMesh"));
    StatusLight = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("StatusLight"));
    for (auto* Part : {Mesh.Get(), ScreenMesh.Get(), LeftScreen.Get(), RightScreen.Get(), CradleDeviceMesh.Get(), StatusLight.Get()})
    {
        Part->SetupAttachment(GetRootComponent());
        Part->SetCollisionProfileName(TEXT("BlockAll"));
    }
    StatusLight->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    LeftClamp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LeftClamp"));
    RightClamp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RightClamp"));
    CradleTray = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CradleTray"));
    for (auto* MovingPart : {LeftClamp.Get(), RightClamp.Get(), CradleTray.Get()})
    {
        MovingPart->SetupAttachment(GetRootComponent());
        MovingPart->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    }
    ScreenContent = CreateDefaultSubobject<UWidgetComponent>(TEXT("ScreenContent"));
    LeftScreenContent = CreateDefaultSubobject<UWidgetComponent>(TEXT("LeftScreenContent"));
    RightScreenContent = CreateDefaultSubobject<UWidgetComponent>(TEXT("RightScreenContent"));
    ScreenContent->SetDrawSize(FVector2D(480, 270));
    LeftScreenContent->SetDrawSize(FVector2D(320, 224));
    RightScreenContent->SetDrawSize(FVector2D(320, 224));
    for (UWidgetComponent* Panel : {ScreenContent.Get(), LeftScreenContent.Get(), RightScreenContent.Get()})
    {
        Panel->SetupAttachment(GetRootComponent());
        Panel->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Panel->SetManuallyRedraw(true);
        Panel->SetBlendMode(EWidgetBlendMode::Opaque);
        Panel->SetCastShadow(false);
    }
    Conditions = CreateDefaultSubobject<UJTSFacilityConditionComponent>(TEXT("Conditions"));
}

void AJTSControlTerminal::BeginPlay()
{
    Super::BeginPlay();
    LeftClampOpen = LeftClamp->GetRelativeLocation();
    RightClampOpen = RightClamp->GetRelativeLocation();
    DeviceSeated = CradleDeviceMesh->GetRelativeLocation();
    TraySeated = CradleTray->GetRelativeLocation();
    if (HasStatusScreens() && GetNetMode() != NM_DedicatedServer)
        InitializeScreen();
    if (bAggregationTerminal)
    {
        if (GetNetMode() != NM_DedicatedServer)
            GetWorldTimerManager().SetTimer(AggregationRefreshTimer, this, &ThisClass::RefreshScreenContent, .25f, true);
    }
    else if (HasAuthority() && GetGameInstance())
        if (auto* Expedition = GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>())
        {
            bRestarted = Expedition->GetSnapshot().FacilityFlagIds.Contains(RestartedFlag);
            bPreheated = Expedition->GetSnapshot().FacilityFlagIds.Contains(PreheatedFlag);
            Expedition->ClearFacilityFlag(RestartingFlag);
        }
    if (HasStatusScreens())
    {
        GetWorld()->GameStateSetEvent.AddUObject(this, &ThisClass::BindGameState);
        BindGameState(GetWorld()->GetGameState());
    }
    RefreshVisuals();
}

bool AJTSControlTerminal::CanInteract_Implementation(APawn* Pawn) const
{
    const auto* Character = Cast<AJTSCharacter>(Pawn);
    return Character && !Character->IsBoarded() && !Character->GetHealthComponent()->IsDead()
        && FVector::DistSquared(Character->GetActorLocation(), GetActorLocation()) <= FMath::Square(350.f);
}

bool AJTSControlTerminal::HasRequiredReadPower() const
{
    if (!bRequiresMediumBMBattery) return true;
    const auto* State = GetWorld() ? GetWorld()->GetGameState<AJTSGameState>() : nullptr;
    return State && State->FacilityFlagIds.Contains(UJTSMarsPerceptionSubsystem::UndergroundPowerFlag)
        && State->GetMarsBMLightingTier() >= EJTSBMLightingTier::Medium;
}

bool AJTSControlTerminal::CanExecuteInteraction_Implementation(APawn* Pawn) const
{
    if (!CanInteract_Implementation(Pawn)) return false;
    const auto* Inventory = Pawn->FindComponentByClass<UJTSInventoryComponent>();
    if (!Inventory) return false;
    if (bAggregationTerminal)
        return DockedItem.IsEmpty() ? Conditions->IsSatisfied() && FindInsertionSlot(*Inventory) != INDEX_NONE
            : CanRetrieve(*Inventory);
    if (bContactlessActivation)
        return !bRestarted && !bContactlessRead && !CredentialId.IsNone() && Conditions->IsSatisfied() && HasRequiredReadPower()
            && Inventory->FindCarriedItem(EJTSItemId::PortableCommunicator).IsValid();
    if (!DockedItem.IsEmpty())
        return (!IsSlotLocked() || !HasRequiredReadPower()) && (!bMechanicalCradle || GetCradleAge() >= CradleReleaseSeconds)
            && Inventory->CanAddItemInstance(DockedItem);
    if (bMechanicalCradle && bRestarted) return false;
    const bool bExternalPowerReady = ExternalPowerRequiredPrompt.IsEmpty() || Speed > 0.f;
    return !CredentialId.IsNone() && Conditions->IsSatisfied()
        && ((bExternalPowerReady && (bRestarted || HasRequiredReadPower()) && FindInsertionSlot(*Inventory) != INDEX_NONE)
            || CanPreheat(Inventory));
}

int32 AJTSControlTerminal::FindInsertionSlot(const UJTSInventoryComponent& Inventory) const
{
    if (Inventory.GetActiveItemId() == EJTSItemId::PortableCommunicator) return Inventory.GetSelectedQuickbarSlot();
    if (!bMechanicalCradle && !bAggregationTerminal) return INDEX_NONE;
    const FGuid Id = Inventory.FindCarriedItem(EJTSItemId::PortableCommunicator);
    if (!Id.IsValid()) return INDEX_NONE;
    return Inventory.GetItemSlots().IndexOfByPredicate([Id](const FJTSItemInstance& Item) { return Item.InstanceId == Id; });
}

double AJTSControlTerminal::GetCradleAge() const
{
    const auto* State = GetWorld()->GetGameState();
    const double Now = State ? State->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
    return FMath::Max(0., Now - CradleTransitionTime);
}

bool AJTSControlTerminal::IsCradleSeated() const
{
    return !bMechanicalCradle || GetCradleAge() >= CradleSeatSeconds;
}

bool AJTSControlTerminal::CanRetrieve(const UJTSInventoryComponent& Inventory) const
{
    return IsCradleSeated() && Inventory.CanAddItemInstance(DockedItem);
}

bool AJTSControlTerminal::CanPreheat(const UJTSInventoryComponent* Inventory) const
{
    return !bAggregationTerminal && Inventory && !PreheatedFlag.IsNone() && !bPreheated && !bRestarted && DockedItem.IsEmpty()
        && Inventory->GetItemCount(EJTSItemId::PortableCommunicator)==0;
}

float AJTSControlTerminal::GetInteractionHoldDuration_Implementation(APawn* Pawn) const
{
    return !bContactlessActivation && CanPreheat(Pawn?Pawn->FindComponentByClass<UJTSInventoryComponent>():nullptr)?5.f:0.f;
}

float AJTSControlTerminal::GetReadDuration() const
{
    return FMath::Max(.1f,ReadSeconds*(bPreheated && !bContactlessActivation?.75f:1.f));
}

FText AJTSControlTerminal::GetInteractionLabel_Implementation() const
{
    if (bAggregationTerminal && !TrackingLabel.IsEmpty()) return TrackingLabel;
    return bContactlessActivation ? NSLOCTEXT("JTS", "ContactlessTerminal", "控制终端")
        : NSLOCTEXT("JTS", "UndergroundTerminal", "主控终端");
}

FVector AJTSControlTerminal::GetCommunicatorDockLocation() const
{
    return CradleTray->GetComponentLocation();
}

FVector AJTSControlTerminal::GetInteractionPromptAnchor_Implementation() const
{
    return bAggregationTerminal ? GetCommunicatorDockLocation() + GetActorUpVector() * 19.f
        : IInteractable::GetInteractionPromptAnchor_Implementation();
}

FText AJTSControlTerminal::GetInteractionPrompt_Implementation(APawn* Pawn) const
{
    const auto RequiredReserve = [this]
    {
        const auto* GS = GetWorld()->GetGameState<AJTSGameState>();
        return FMath::RoundToInt((GS ? GS->GetMarsBMBattery().MediumThreshold() : FJTSBMBatteryState::MediumLightingRatio) * 100.f);
    };
    if (bAggregationTerminal && !DockedItem.IsEmpty())
    {
        if (!IsCradleSeated())
            return NSLOCTEXT("JTS", "AggregationSeating", "正在放置通讯器");
        const bool bCanRetrieve = CanExecuteInteraction_Implementation(Pawn);
        if (CanExecuteSecondaryInteraction(Pawn))
            return bCanRetrieve
                ? NSLOCTEXT("JTS", "AggregationReadyPrompt", "[F] 激活 BR 权限 · [E] 取回通讯器")
                : NSLOCTEXT("JTS", "AggregationReadyFullPrompt", "[F] 激活 BR 权限 · 背包已满");
        if (!bCanRetrieve) return NSLOCTEXT("JTS", "TerminalFull", "背包已满");
        return IsAggregationAuthorized()
            ? NSLOCTEXT("JTS", "TerminalReady", "权限已写入 · [E] 取回通讯器")
            : NSLOCTEXT("JTS", "AggregationRetrievePrompt", "[E] 取回通讯器");
    }
    if (!bRestarted && !PendingPrerequisiteFlag.IsNone() && !PendingPrerequisitePrompt.IsEmpty() && GetWorld())
    {
        const auto* Perception = GetWorld()->GetSubsystem<UJTSMarsPerceptionSubsystem>();
        if (Perception && Perception->HasUndergroundPower() && !Perception->HasFacilityFlag(PendingPrerequisiteFlag))
            return PendingPrerequisitePrompt;
    }
    if (bContactlessActivation && !bAggregationTerminal)
    {
        if (bRestarted) return NSLOCTEXT("JTS", "ContactlessOnline", "控制终端（状态：在线）");
        if (bContactlessRead) return NSLOCTEXT("JTS", "ContactlessReading", "控制终端（状态：激活中）");
        const auto* Inventory = Pawn ? Pawn->FindComponentByClass<UJTSInventoryComponent>() : nullptr;
        if (!Inventory || !Inventory->FindCarriedItem(EJTSItemId::PortableCommunicator).IsValid())
            return NSLOCTEXT("JTS", "ContactlessDormant", "控制终端（状态：休眠）");
        return CanExecuteInteraction_Implementation(Pawn) ? NSLOCTEXT("JTS", "ContactlessActivate", "[E] 激活")
            : NSLOCTEXT("JTS", "ContactlessNoPower", "控制终端（状态：等待供电）");
    }
    if (!DockedItem.IsEmpty())
    {
        if (IsSlotLocked() && !HasRequiredReadPower())
            return FText::Format(CanExecuteInteraction_Implementation(Pawn)
                ? NSLOCTEXT("JTS", "BMBadgePowerPauseRetrieve", "读卡暂停 · BM 电量需达 {0}% · [E] 取回通讯器")
                : NSLOCTEXT("JTS", "BMBadgePowerPause", "读卡暂停 · BM 电量需达 {0}%"), RequiredReserve());
        if (IsSlotLocked())
        {
            FText State=bReadPaused
                ?NSLOCTEXT("JTS","TerminalInterference","干扰暂停 · 槽位已锁定")
                :NSLOCTEXT("JTS","TerminalRead","读取中 · 槽位已锁定");
            if (Conditions->IsSatisfied() && Speed <= 0.f && !ExternalPowerRequiredPrompt.IsEmpty())
                State = ExternalPowerRequiredPrompt;
            if (ExternalOperatingUnits != INDEX_NONE)
            {
                if (!Conditions->IsSatisfied())
                    State = NSLOCTEXT("JTS", "TerminalPowerPause", "主电源离线 · 读取暂停 · 槽位已锁定");
                else if (ExternalOperatingUnits == 0)
                    State = NSLOCTEXT("JTS", "TerminalTurnerPause", "翻堆机运转 0 台 · 读取暂停 · 槽位已锁定");
                else
                    State = FText::Format(NSLOCTEXT("JTS", "TerminalTurnerCount", "{0} · 翻堆机运转 {1} 台"),
                        State, FText::AsNumber(ExternalOperatingUnits));
            }
            return FText::Format(NSLOCTEXT("JTS","TerminalProgress","{0} · {1}%"),State,
                FText::AsNumber(FMath::Clamp(FMath::FloorToInt(100.f*ElapsedSeconds/GetReadDuration()),0,100)));
        }
        if (bMechanicalCradle && GetCradleAge() < CradleReleaseSeconds)
            return NSLOCTEXT("JTS", "TerminalReleasingDevice", "正在释放通讯器");
        if (!CanExecuteInteraction_Implementation(Pawn)) return NSLOCTEXT("JTS", "TerminalFull", "背包已满");
        if (bReleasedOffline) return NSLOCTEXT("JTS", "TerminalRetrieveOffline", "[E] 取回通讯器");
        return NSLOCTEXT("JTS", "TerminalReady", "权限已写入 · [E] 取回通讯器");
    }
    if (!bAggregationTerminal && bMechanicalCradle && bRestarted) return NSLOCTEXT("JTS", "ContactlessOnline", "控制终端（状态：在线）");
    if (!Conditions->IsSatisfied()) return NSLOCTEXT("JTS", "TerminalOffline", "等待主电源");
    if (!bAggregationTerminal && Speed <= 0.f && !ExternalPowerRequiredPrompt.IsEmpty())
        return ExternalPowerRequiredPrompt;
    const auto* Inventory=Pawn?Pawn->FindComponentByClass<UJTSInventoryComponent>():nullptr;
    if (!bRestarted && !HasRequiredReadPower() && !CanPreheat(Inventory))
        return FText::Format(NSLOCTEXT("JTS", "BMBadgeNeedsMediumPower", "读卡需要 BM 中档供电 · 电量至少 {0}%"), RequiredReserve());
    if (Inventory && FindInsertionSlot(*Inventory) != INDEX_NONE)
    {
        const auto* State = GetWorld()->GetGameState<AJTSGameState>();
        if (bAggregationTerminal && State && !State->FacilityFlagIds.Contains(FJTSBMBatteryState::BasePlanFlag()))
            return NSLOCTEXT("JTS", "InsertForPlan", "[E] 插入通讯器 · 同步 B 层地图");
        return NSLOCTEXT("JTS","TerminalInsert","[E] 插入通讯器");
    }
    if (CanPreheat(Inventory)) return NSLOCTEXT("JTS","TerminalPreheat","[长按 E] 自检预热 · 5 秒");
    return bPreheated && !bRestarted?NSLOCTEXT("JTS","TerminalPreheated","已预热 · 请手持移动通讯器")
        :NSLOCTEXT("JTS","TerminalNeedsDevice","请手持移动通讯器");
}

void AJTSControlTerminal::Interact_Implementation(APawn* Pawn)
{
    if (!HasAuthority() || !CanExecuteInteraction_Implementation(Pawn) || !GetGameInstance()) return;
    auto* Expedition = GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>();
    if (!Expedition) return;
    auto* Inventory = Pawn->FindComponentByClass<UJTSInventoryComponent>();
    if (bAggregationTerminal)
    {
        if (!DockedItem.IsEmpty())
        {
            int32 Remaining = DockedItem.StackCount;
            if (!Inventory->TryAddItem(DockedItem, Remaining) || Remaining) return;
            DockedItem.Clear();
        }
        else
        {
            const int32 Slot = FindInsertionSlot(*Inventory);
            if (!Inventory->TryExtractItemAtSlot(Slot, Inventory->GetItemAtSlot(Slot).InstanceId, DockedItem)) return;
            CradleTransitionTime = GetWorld()->GetTimeSeconds();
            if (IsAggregationAuthorized()) DockedItem.CredentialIds.AddUnique(AggregationGrantFlag);
        }
        SaveAggregationDock();
        // Save the dock first. Publishing progression also restores its contents on the server.
        if (DockedItem.ItemId == EJTSItemId::PortableCommunicator && IsAggregationScreenOn()
            && Expedition->SetFacilityFlag(FJTSBMBatteryState::BasePlanFlag()))
        {
            for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
                if (auto* PC = Cast<AJTSPlayerController>(It->Get()))
                    PC->ClientShowBMShopUnlocks();
        }
        RefreshVisuals();
        ForceNetUpdate();
        return;
    }
    if (bContactlessActivation)
    {
        ReadingInventory = Inventory;
        ReadingItemId = Inventory->FindCarriedItem(EJTSItemId::PortableCommunicator);
        bContactlessRead = true;
        ElapsedSeconds = 0.f;
        PausedUntil = 0;
        StartRead();
        RefreshVisuals();
        ForceNetUpdate();
        return;
    }
    if (CanPreheat(Inventory))
    {
        bPreheated=Expedition->SetFacilityFlag(PreheatedFlag)
            || Expedition->GetSnapshot().FacilityFlagIds.Contains(PreheatedFlag);
        RefreshVisuals();
        ForceNetUpdate();
        return;
    }
    if (!DockedItem.IsEmpty())
    {
        int32 Remaining = DockedItem.StackCount;
        if (!Inventory->TryAddItem(DockedItem, Remaining) || Remaining) return;
        GetWorldTimerManager().ClearTimer(ReadTimer);
        DockedItem.Clear();
        bReleasedOffline = false;
        if (bReadPaused && !bRestarted)
        {
            bReadPaused = false;
            ElapsedSeconds = 0.f;
        }
        Expedition->ClearFacilityFlag(RestartingFlag);
    }
    else
    {
        const int32 Slot = FindInsertionSlot(*Inventory);
        if (!Inventory->TryExtractItemAtSlot(Slot, Inventory->GetItemAtSlot(Slot).InstanceId, DockedItem)) return;
        if (bMechanicalCradle) CradleTransitionTime = GetWorld()->GetTimeSeconds();
        if (bRestarted || Expedition->GetSnapshot().FacilityFlagIds.Contains(RestartedFlag)) FinishRead();
        else
        {
            ElapsedSeconds = 0.f;
            PausedUntil = 0.;
            StartRead();
        }
    }
    RefreshVisuals();
    ForceNetUpdate();
}

void AJTSControlTerminal::StartRead()
{
    GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>()->SetFacilityFlag(RestartingFlag);
    LastUpdate = GetWorld()->GetTimeSeconds() + (bMechanicalCradle ? CradleInsertSeconds : 0.);
    RefreshPause();
    GetWorldTimerManager().SetTimer(ReadTimer, this, &ThisClass::AdvanceRead, .1f, true);
}

void AJTSControlTerminal::CancelContactlessRead()
{
    GetWorldTimerManager().ClearTimer(ReadTimer);
    ReadingInventory.Reset();
    ReadingItemId.Invalidate();
    bContactlessRead = false;
    bReadPaused = false;
    ElapsedSeconds = 0.f;
    GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>()->ClearFacilityFlag(RestartingFlag);
    RefreshVisuals();
    ForceNetUpdate();
}

void AJTSControlTerminal::AdvanceRead()
{
    if (!IsActivating()) return;
    if (bContactlessActivation)
    {
        const auto* Inventory = ReadingInventory.Get();
        const auto* Character = Inventory ? Cast<AJTSCharacter>(Inventory->GetOwner()) : nullptr;
        if (!Character || Character->GetHealthComponent()->IsDead()
            || !Inventory->FindCarriedItem(EJTSItemId::PortableCommunicator, ReadingItemId).IsValid())
        {
            CancelContactlessRead();
            return;
        }
    }
    const double Now = GetWorld()->GetTimeSeconds();
    if (Now < LastUpdate) return;
    const double Delta = FMath::Max(0., Now - FMath::Max(LastUpdate, PausedUntil));
    LastUpdate = Now;
    RefreshPause();
    if (bReadPaused) return;
    const float Duration = GetReadDuration();
    ElapsedSeconds = FMath::Min(Duration, float(ElapsedSeconds + Delta * Speed));
    RefreshScreenContent();
    if (ElapsedSeconds >= Duration) FinishRead();
}

void AJTSControlTerminal::FinishRead()
{
    auto* Expedition = GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>();
    GetWorldTimerManager().ClearTimer(ReadTimer);
    if (bContactlessActivation)
    {
        auto* Inventory = ReadingInventory.Get();
        if (!Inventory || !Inventory->RecordCarriedItemCredential(EJTSItemId::PortableCommunicator, ReadingItemId, CredentialId))
        {
            CancelContactlessRead();
            return;
        }
        bContactlessRead = false;
        ReadingInventory.Reset();
        ReadingItemId.Invalidate();
    }
    else
    {
        DockedItem.CredentialIds.AddUnique(CredentialId);
        if (bMechanicalCradle) CradleTransitionTime = GetWorld()->GetTimeSeconds();
    }
    bRestarted = true;
    bReadPaused = false;
    Expedition->ClearFacilityFlag(RestartingFlag);
    Expedition->SetFacilityFlag(RestartedFlag);
    Expedition->RecordImportantItem(CredentialId);
    RefreshVisuals();
    ForceNetUpdate();
}

void AJTSControlTerminal::SetExternalSpeedMultiplier(float Multiplier)
{
    if (!HasAuthority() || !FMath::IsFinite(Multiplier)) return;
    Multiplier = FMath::Max(0.f, Multiplier);
    if (Speed == Multiplier) return;
    AdvanceRead();
    Speed = Multiplier;
    RefreshPause();
    ForceNetUpdate();
}

void AJTSControlTerminal::SetExternalOperatingUnits(int32 RunningUnits)
{
    if (!HasAuthority() || ExternalOperatingUnits == RunningUnits) return;
    ExternalOperatingUnits = FMath::Max(0, RunningUnits);
    ForceNetUpdate();
}

float AJTSControlTerminal::TakeDamage(float Damage, const FDamageEvent& Event, AController* InstigatorController, AActor* Causer)
{
    const float Applied = Super::TakeDamage(Damage, Event, InstigatorController, Causer);
    if (HasAuthority() && bPauseOnDamage && Applied > 0.f && IsActivating())
    {
        AdvanceRead();
        PausedUntil = GetWorld()->GetTimeSeconds() + FMath::Max(0.f, DamagePauseSeconds);
        RefreshPause();
    }
    return Applied;
}

void AJTSControlTerminal::RefreshVisuals()
{
    const bool Occupied = !DockedItem.IsEmpty();
    const bool bReading = Occupied || bContactlessRead;
    if (HasAuthority())
        if (auto* Perception = GetWorld()->GetSubsystem<UJTSMarsPerceptionSubsystem>())
        {
            if (bAggregationTerminal ? Conditions->IsSatisfied() : (bReading || bRestarted))
                Perception->RegisterLightSource(this, EJTSMarsLight::TerminalScreen, 2200.f);
            else Perception->UnregisterLightSource(this);
        }
    CradleDeviceMesh->SetVisibility(Occupied);
    CradleDeviceMesh->SetCollisionEnabled(Occupied && !bMechanicalCradle ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
    if (bMechanicalCradle && GetNetMode() != NM_DedicatedServer)
    {
        if (!GetWorldTimerManager().IsTimerActive(CradlePresentationTimer))
            GetWorldTimerManager().SetTimer(CradlePresentationTimer, this, &ThisClass::UpdateCradlePresentation, 1.f / 30.f, true);
        UpdateCradlePresentation();
    }
    auto* Material = bRestarted ? ReadyMaterial.Get() : bReading ? ReadingMaterial.Get() : IdleMaterial.Get();
    if (bReadPaused && PausedMaterial) Material=PausedMaterial.Get();
    if (!bContactlessActivation && !Occupied && !bRestarted && bPreheated && PreheatedMaterial) Material=PreheatedMaterial.Get();
    if (Material)
    {
        if (!bMechanicalCradle) StatusLight->SetMaterial(0, Material);
        if (!HasStatusScreens())
            for (auto* Part : {LeftScreen.Get(), ScreenMesh.Get(), RightScreen.Get()})
                Part->SetMaterial(0, Material);
    }
    if (HasStatusScreens())
    {
        RefreshScreenContent();
        for (ALight* Light : OnlineLights)
            if (IsValid(Light) && Light->GetLightComponent())
                Light->GetLightComponent()->SetVisibility(bRestarted);
    }
}

void AJTSControlTerminal::UpdateCradlePresentation()
{
    const double Age = GetCradleAge();
    const auto Ease = [](double Alpha) { return FMath::SmoothStep(0., 1., Alpha); };
    double Closure = 0.;
    double InsertionHeight = 0.;
    double ReleaseHeight = 0.;
    const bool bOccupied = !DockedItem.IsEmpty();
    if (bOccupied && bAggregationTerminal)
    {
        const double Seat = Ease(Age / CradleSeatSeconds);
        InsertionHeight = DeviceLift * (1. - Seat);
        Closure = .5 * Seat;
    }
    else if (IsSlotLocked())
    {
        InsertionHeight = DeviceLift * (1. - Ease(Age / CradleSeatSeconds));
        Closure = Ease((Age - CradleSeatSeconds) / (CradleInsertSeconds - CradleSeatSeconds));
    }
    else if (bOccupied)
    {
        Closure = 1. - Ease(Age / CradleOpenSeconds);
        ReleaseHeight = DeviceLift * Ease((Age - CradleOpenSeconds) / (CradleReleaseSeconds - CradleOpenSeconds));
    }

    LeftClamp->SetRelativeLocation(LeftClampOpen + FVector(ClampTravel * Closure, 0, 0));
    RightClamp->SetRelativeLocation(RightClampOpen - FVector(ClampTravel * Closure, 0, 0));
    CradleTray->SetRelativeLocation(TraySeated + FVector(0, 0, ReleaseHeight));
    CradleDeviceMesh->SetRelativeLocation(DeviceSeated + FVector(0, 0, InsertionHeight + ReleaseHeight));
    UMaterialInterface* Indicator = (bAggregationTerminal ? IsAggregationAuthorized() : bRestarted)
        ? ReadyMaterial.Get() : IdleMaterial.Get();
    if (IsSlotLocked() && Closure >= .99)
        Indicator = bReadPaused && PausedMaterial ? PausedMaterial.Get() : ReadingMaterial.Get();
    if (Indicator) StatusLight->SetMaterial(0, Indicator);

    if (!bOccupied || Age >= (bAggregationTerminal ? CradleSeatSeconds : FMath::Max(CradleInsertSeconds, CradleReleaseSeconds)))
        GetWorldTimerManager().ClearTimer(CradlePresentationTimer);
}

void AJTSControlTerminal::RefreshScreenContent()
{
    if (!HasStatusScreens() || GetNetMode() == NM_DedicatedServer) return;
    if (bAggregationTerminal)
    {
        if (auto* Island = Cast<AJTSBMControlIsland>(GetAttachParentActor()))
        {
            const bool bShowMap = IsAggregationScreenOn();
            for (UWidgetComponent* Display : Island->MainScreens)
                if (IsValid(Display)) Display->SetVisibility(!bShowMap);
            ScreenContent->SetVisibility(bShowMap);
            if (!bShowMap) return;
        }
        if (const auto& Widget = ScreenContent->GetSlateWidget()) Widget->Invalidate(EInvalidateWidgetReason::Paint);
        ScreenContent->RequestRedraw();
        return;
    }
    for (UWidgetComponent* Panel : {ScreenContent.Get(), LeftScreenContent.Get(), RightScreenContent.Get()})
        Panel->RequestRedraw();
}

void AJTSControlTerminal::InitializeScreen()
{
    for (UWidgetComponent* Panel : {ScreenContent.Get(), LeftScreenContent.Get(), RightScreenContent.Get()})
        JTSWorldScreen::Apply(*Panel);

    if (bAggregationTerminal)
    {
        InitializeAggregationScreens();
        return;
    }
    const TWeakObjectPtr<AJTSControlTerminal> Terminal(this);
    const FLinearColor Signal(.28f, .95f, .87f, 1.f);
    const FLinearColor Muted(.79f, .90f, 1.f, 1.f);
    const auto Progress = [Terminal]() -> TOptional<float>
    {
        if (!Terminal.IsValid()) return 0.f;
        return Terminal->IsOnline() ? 1.f : FMath::Clamp(Terminal->ElapsedSeconds / Terminal->GetReadDuration(), 0.f, 1.f);
    };
    ScreenContent->SetSlateWidget(
        SNew(SBorder)
        .BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
        .BorderBackgroundColor(FLinearColor(.008f, .024f, .041f, 1.f))
        .Padding(FMargin(26.f, 18.f))
        [
            SNew(SVerticalBox)
            + SVerticalBox::Slot().AutoHeight()
            [
                SNew(STextBlock).Text(NSLOCTEXT("JTS", "TerminalPanelTitle", "控制终端"))
                .Font(FCoreStyle::GetDefaultFontStyle("Bold", 41)).ColorAndOpacity(Signal)
            ]
            + SVerticalBox::Slot().AutoHeight().Padding(0.f, 18.f, 0.f, 0.f)
            [
                SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
                .HAlign(HAlign_Left)
                [
                    SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold", 54)).ColorAndOpacity(Muted)
                    .Text_Lambda([Terminal]()
                    {
                        if (!Terminal.IsValid()) return FText::GetEmpty();
                        if (Terminal->bRestarted) return NSLOCTEXT("JTS", "TerminalScreenOnline", "在线");
                        if (!Terminal->HasRequiredReadPower())
                        {
                            const auto* GS = Terminal->GetWorld()->GetGameState<AJTSGameState>();
                            const float At = GS ? GS->GetMarsBMBattery().MediumThreshold() : FJTSBMBatteryState::MediumLightingRatio;
                            return FText::Format(NSLOCTEXT("JTS", "BMBadgeScreenNeedsPower", "BM 电量需达 {0}%"),
                                FMath::RoundToInt(At * 100.f));
                        }
                        if (!Terminal->IsActivating()) return NSLOCTEXT("JTS", "TerminalScreenDormant", "休眠");
                        return Terminal->bReadPaused ? NSLOCTEXT("JTS", "TerminalScreenPausedStatus", "激活暂停")
                            : NSLOCTEXT("JTS", "TerminalScreenActivatingStatus", "正在激活");
                    })
                ]
            ]
            + SVerticalBox::Slot().FillHeight(1.f)[SNew(SSpacer)]
            + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0.f, 0.f, 0.f, 7.f)
            [
                SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold", 34)).ColorAndOpacity(Signal)
                .Text_Lambda([Progress]()
                {
                    return FText::Format(NSLOCTEXT("JTS", "TerminalScreenPercent", "{0}%"),
                        FText::AsNumber(FMath::FloorToInt(100.f * Progress().GetValue())));
                })
            ]
            + SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 24.f)
            [
                SNew(SProgressBar).FillColorAndOpacity(Signal).Percent_Lambda(Progress)
            ]
        ]);

    const auto MakeMonitor = [Terminal, Signal, Muted, Progress](FText Title, const TArray<FText>& Labels, bool bNetwork)
    {
        auto Rows = SNew(SVerticalBox);
        Rows->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
        [SNew(STextBlock).Text(Title).Font(FCoreStyle::GetDefaultFontStyle("Bold", 38)).ColorAndOpacity(Signal)];
        for (int32 Index = 0; Index < Labels.Num(); ++Index)
        {
            Rows->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 2.f)
            [SNew(STextBlock).Text(Labels[Index]).Font(FCoreStyle::GetDefaultFontStyle("Regular", 23)).ColorAndOpacity(Muted)];
            Rows->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, Index + 1 < Labels.Num() ? 6.f : 0.f)
            [
                SNew(SBox).HeightOverride(7.f)
                [
                    SNew(SProgressBar).FillColorAndOpacity(Signal)
                    .Percent_Lambda([Terminal, Progress, bNetwork, Index]() -> TOptional<float>
                    {
                        if (!Terminal.IsValid()) return 0.f;
                        const bool bOnline = Terminal->IsOnline();
                        if (Index == 0) return bNetwork ? Progress().GetValue() : (Terminal->Conditions->IsSatisfied() ? 1.f : 0.f);
                        if (Index == 1) return bNetwork ? (bOnline ? 1.f : 0.f) : (bOnline ? .84f : 0.f);
                        return bNetwork ? (Terminal->IsActivating() || bOnline ? 1.f : 0.f) : .26f;
                    })
                ]
            ];
        }
        return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
            .BorderBackgroundColor(FLinearColor(.008f, .024f, .041f, 1.f)).Padding(FMargin(16.f, 12.f))[Rows];
    };
    LeftScreenContent->SetSlateWidget(MakeMonitor(NSLOCTEXT("JTS", "TerminalPowerMonitor", "POWER"),
        {NSLOCTEXT("JTS", "TerminalMainBus", "MAIN BUS"), NSLOCTEXT("JTS", "TerminalRoomBank", "ROOM BANK"),
            NSLOCTEXT("JTS", "TerminalReserve", "RESERVE")}, false));
    RightScreenContent->SetSlateWidget(MakeMonitor(NSLOCTEXT("JTS", "TerminalNetworkMonitor", "NETWORK"),
        {NSLOCTEXT("JTS", "TerminalReader", "READER"), NSLOCTEXT("JTS", "TerminalPermit", "PERMIT"),
            NSLOCTEXT("JTS", "TerminalUplink", "UPLINK")}, true));
}

void AJTSControlTerminal::RefreshPause()
{
    const bool bNext=IsActivating() && (GetWorld()->GetTimeSeconds()<PausedUntil || Speed<=0
        || !Conditions->IsSatisfied() || !HasRequiredReadPower());
    if (bNext==bReadPaused) return;
    bReadPaused=bNext;
    RefreshVisuals();
    ForceNetUpdate();
}

void AJTSControlTerminal::RecordDockedItemCredential(EJTSItemId ItemId, FName InCredentialId, bool bGrant)
{
    if (!HasAuthority() || DockedItem.IsEmpty() || DockedItem.ItemId != ItemId
        || InCredentialId.IsNone() || DockedItem.CredentialIds.Contains(InCredentialId) == bGrant) return;
    if (bGrant) DockedItem.CredentialIds.Add(InCredentialId);
    else DockedItem.CredentialIds.Remove(InCredentialId);
    if (bAggregationTerminal)
    {
        SaveAggregationDock();
        RefreshScreenContent();
    }
    ForceNetUpdate();
}

void AJTSControlTerminal::ApplyGrantedCompletion()
{
    auto* Expedition = GetGameInstance() ? GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>() : nullptr;
    if (!HasAuthority() || bAggregationTerminal || !Expedition || RestartedFlag.IsNone()) return;
    const bool bOnline = Expedition->GetSnapshot().FacilityFlagIds.Contains(RestartedFlag);
    if (bOnline == bRestarted) return;

    GetWorldTimerManager().ClearTimer(ReadTimer);
    ReadingInventory.Reset();
    ReadingItemId.Invalidate();
    bContactlessRead = false;
    bReadPaused = false;
    PausedUntil = 0;
    ElapsedSeconds = bOnline ? GetReadDuration() : 0.f;
    bRestarted = bOnline;
    bReleasedOffline = !bOnline && !DockedItem.IsEmpty();
    if (bMechanicalCradle && !DockedItem.IsEmpty()) CradleTransitionTime = GetWorld()->GetTimeSeconds();
    Expedition->ClearFacilityFlag(RestartingFlag);
    RefreshVisuals();
    ForceNetUpdate();
}

bool AJTSControlTerminal::RevokeDockedItem(EJTSItemId ItemId)
{
    if (!HasAuthority() || DockedItem.IsEmpty() || DockedItem.ItemId!=ItemId) return false;
    GetWorldTimerManager().ClearTimer(ReadTimer);
    DockedItem.Clear();
    bReleasedOffline = false;
    if (bAggregationTerminal) SaveAggregationDock();
    PausedUntil=0;
    bReadPaused=false;
    if (!bRestarted) ElapsedSeconds=0;
    if (!bAggregationTerminal)
        if (auto* Expedition=GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>())
            Expedition->ClearFacilityFlag(RestartingFlag);
    RefreshVisuals();
    ForceNetUpdate();
    return true;
}

void AJTSControlTerminal::EndPlay(EEndPlayReason::Type Reason)
{
    if (auto* World=GetWorld())
    {
        World->GetTimerManager().ClearTimer(ReadTimer);
        World->GetTimerManager().ClearTimer(CradlePresentationTimer);
        World->GetTimerManager().ClearTimer(AggregationRefreshTimer);
        World->GameStateSetEvent.RemoveAll(this);
        if (auto* State = BoundGameState.Get())
        {
            State->OnExpeditionStateChanged.RemoveAll(this);
            State->OnMarsBMBatteryChanged.RemoveAll(this);
        }
        if (HasAuthority())
            if (auto* Perception = World->GetSubsystem<UJTSMarsPerceptionSubsystem>()) Perception->UnregisterLightSource(this);
    }
    Super::EndPlay(Reason);
}

void AJTSControlTerminal::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AJTSControlTerminal, DockedItem);
    DOREPLIFETIME(AJTSControlTerminal, CradleTransitionTime);
    DOREPLIFETIME(AJTSControlTerminal, ElapsedSeconds);
    DOREPLIFETIME(AJTSControlTerminal, bRestarted);
    DOREPLIFETIME(AJTSControlTerminal, bReleasedOffline);
    DOREPLIFETIME(AJTSControlTerminal, bPreheated);
    DOREPLIFETIME(AJTSControlTerminal, bReadPaused);
    DOREPLIFETIME(AJTSControlTerminal, bContactlessRead);
    DOREPLIFETIME(AJTSControlTerminal, ExternalOperatingUnits);
    DOREPLIFETIME(AJTSControlTerminal, Speed);
}
