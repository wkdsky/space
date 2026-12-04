#include "space/World/Facility/JTSFacilityPowerReveal.h"

#include "Camera/CameraComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Math/RotationMatrix.h"
#include "TimerManager.h"
#include "space/Components/JTSFacilityConditionComponent.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Core/JTSGameState.h"
#include "space/Player/JTSCharacter.h"
#include "space/Player/JTSPlayerController.h"
#include "space/Systems/JTSExpeditionSubsystem.h"
#include "space/World/Facility/JTSFacilityController.h"
#include "space/World/Facility/JTSInteriorZone.h"

AJTSFacilityPowerReveal::AJTSFacilityPowerReveal()
{
    bReplicates = true;
    bAlwaysRelevant = true;
    PrimaryActorTick.bCanEverTick = false;
    SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
    SetRootComponent(SceneRoot);
    Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
    Camera->SetupAttachment(SceneRoot);
    Camera->SetFieldOfView(StartFieldOfView);
    Conditions = CreateDefaultSubobject<UJTSFacilityConditionComponent>(TEXT("Conditions"));
}

void AJTSFacilityPowerReveal::BeginPlay()
{
    Super::BeginPlay();
    if (!HasAuthority()) return;

    if (Conditions->Requirements.IsEmpty())
    {
        if (Source) Source->OnRuntimeActivated.AddDynamic(this, &ThisClass::OnPowerChanged);
        InitialStateTimer = GetWorldTimerManager().SetTimerForNextTick(this, &ThisClass::ReceiveInitialState);
    }
    else
    {
        GetWorld()->GameStateSetEvent.AddUObject(this, &ThisClass::BindGameState);
        BindGameState(GetWorld()->GetGameState());
    }
}

void AJTSFacilityPowerReveal::BindGameState(AGameStateBase* NewState)
{
    if (auto* State = GameState.Get()) State->OnExpeditionStateChanged.RemoveAll(this);
    GameState = Cast<AJTSGameState>(NewState);
    bInitialStateReceived = false;
    GetWorldTimerManager().ClearTimer(InitialStateTimer);
    if (auto* State = GameState.Get())
    {
        State->OnExpeditionStateChanged.AddUniqueDynamic(this, &ThisClass::OnConditionsChanged);
        InitialStateTimer = GetWorldTimerManager().SetTimerForNextTick(this, &ThisClass::ReceiveInitialState);
    }
}

void AJTSFacilityPowerReveal::ReceiveInitialState()
{
    // GameMode hydrates the progression state during map startup. Consume completed legacy saves silently.
    EvaluateConditions(false);
    bInitialStateReceived = true;
}

void AJTSFacilityPowerReveal::OnConditionsChanged()
{
    if (bInitialStateReceived) EvaluateConditions(true);
}

void AJTSFacilityPowerReveal::EvaluateConditions(bool bPlayReveal)
{
    if (bRevealConsumed || CompletedFlag.IsNone() || Conditions->Requirements.IsEmpty()) return;
    auto* Instance = GetGameInstance();
    auto* Expedition = Instance ? Instance->GetSubsystem<UJTSExpeditionSubsystem>() : nullptr;
    if (!Expedition) return;

    if (Expedition->GetSnapshot().FacilityFlagIds.Contains(CompletedFlag))
    {
        bRevealConsumed = true;
    }
    else if (Conditions->IsSatisfied())
    {
        const TArray<AJTSCharacter*> Audience = GetAudience();
        if (AudienceZone && (Audience.IsEmpty() || !bPlayReveal))
        {
            if (!GetWorldTimerManager().IsTimerActive(AudienceTimer))
                GetWorldTimerManager().SetTimer(AudienceTimer, this, &ThisClass::CheckPendingAudience, .25f, true);
            return;
        }
        // SetFacilityFlag synchronously broadcasts another state change and schedules a save.
        bRevealConsumed = true;
        if (Expedition->SetFacilityFlag(CompletedFlag) && bPlayReveal) MulticastReveal(Audience);
    }
    GetWorldTimerManager().ClearTimer(AudienceTimer);
}

void AJTSFacilityPowerReveal::CheckPendingAudience()
{
    EvaluateConditions(true);
}

void AJTSFacilityPowerReveal::OnPowerChanged(bool bActive)
{
    if (HasAuthority() && bInitialStateReceived && bActive) MulticastReveal(GetAudience());
}

bool AJTSFacilityPowerReveal::CanView(const AJTSCharacter* Pawn) const
{
    return IsValid(Pawn) && !Pawn->IsBoarded() && !Pawn->GetHealthComponent()->IsDead();
}

bool AJTSFacilityPowerReveal::IsInAudience(const AJTSCharacter* Pawn) const
{
    if (!CanView(Pawn)) return false;
    const FVector Location = Pawn->GetActorLocation();
    return FVector::DistSquared(Location, GetActorLocation()) <= FMath::Square(AudienceRadius)
        && (!AudienceZone || AudienceZone->Contains(Location))
        && (!bRequireInterior || AudienceZone || AJTSInteriorZone::FindAt(GetWorld(), Location));
}

TArray<AJTSCharacter*> AJTSFacilityPowerReveal::GetAudience() const
{
    TArray<AJTSCharacter*> Audience;
    for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
    {
        const auto* PC = It->Get();
        auto* Pawn = PC ? Cast<AJTSCharacter>(PC->GetPawn()) : nullptr;
        if (IsInAudience(Pawn)) Audience.Add(Pawn);
    }
    return Audience;
}

void AJTSFacilityPowerReveal::MulticastReveal_Implementation(const TArray<AJTSCharacter*>& Audience)
{
    if (GetNetMode() == NM_DedicatedServer || !LocalViews.IsEmpty()) return;

    for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
    {
        auto* PC = Cast<AJTSPlayerController>(It->Get());
        if (!PC || !PC->IsLocalController() || !PC->PlayerCameraManager) continue;
        auto* Pawn = Cast<AJTSCharacter>(PC->GetPawn());
        // Pawn movement and the reveal RPC can arrive on different actor channels.
        if (!Audience.Contains(Pawn) || !CanView(Pawn)) continue;

        AActor* PreviousTarget = PC->GetViewTarget();
        if (PreviousTarget && PreviousTarget->IsA<AJTSFacilityPowerReveal>()) continue;
        LocalViews.Add({PC, Pawn, PreviousTarget});
    }
    if (LocalViews.IsEmpty()) return;

    // The multicast and replicated lamp facts travel on separate actor channels.
    // Capture the audience now, then wait briefly for the sign's state to catch up.
    ReceivedAt = GetWorld()->GetTimeSeconds();
    bWaitingForConditions = !Conditions->Requirements.IsEmpty() && !Conditions->IsSatisfied();
    if (!bWaitingForConditions) StartLocalReveal();
    if (!LocalViews.IsEmpty()) GetWorldTimerManager().SetTimer(CameraTimer, this, &ThisClass::Advance, .02f, true);
}

void AJTSFacilityPowerReveal::StartLocalReveal()
{
    bWaitingForConditions = false;
    LocalViews.RemoveAll([this](const FLocalView& View)
    {
        const auto* PC = View.Controller.Get();
        return !PC || PC->GetPawn() != View.Pawn.Get() || !CanView(View.Pawn.Get())
            || PC->GetViewTarget() != View.PreviousTarget.Get();
    });
    if (LocalViews.IsEmpty()) return;

    StartedAt = GetWorld()->GetTimeSeconds();
    UpdateCamera(0.f);
    if (PowerOnSound) UGameplayStatics::PlaySound2D(this, PowerOnSound, SoundVolume);
    for (const FLocalView& View : LocalViews)
    {
        auto* PC = View.Controller.Get();
        if (!Notice.IsEmpty()) PC->ShowExpeditionNotice(Notice, NoticeVerticalAnchor);
        PC->SetIgnoreMoveInput(true);
        PC->SetIgnoreLookInput(true);
        PC->SetViewTargetWithBlend(this, .55f, VTBlend_Cubic, 1.f, true);
    }
}

void AJTSFacilityPowerReveal::UpdateCamera(float Alpha)
{
    const float Smooth = FMath::SmoothStep(0.f, 1.f, Alpha);
    Camera->SetRelativeLocation(FMath::Lerp(CameraStart, CameraEnd, Smooth));
    const FVector Aim = GetActorTransform().TransformPosition(Focus) - Camera->GetComponentLocation();
    Camera->SetWorldRotation(FRotationMatrix::MakeFromXZ(Aim, GetActorUpVector()).Rotator());
    Camera->SetFieldOfView(FMath::Lerp(StartFieldOfView, EndFieldOfView, Smooth));
}

void AJTSFacilityPowerReveal::Advance()
{
    const double Now = GetWorld()->GetTimeSeconds();
    if (bWaitingForConditions)
    {
        if (Conditions->IsSatisfied()) StartLocalReveal();
        else if (Now - ReceivedAt >= 2.0) LocalViews.Reset();
    }
    else
    {
        const float Alpha = FMath::Clamp(float(Now - StartedAt) / FMath::Max(1.f, Duration), 0.f, 1.f);
        UpdateCamera(Alpha);
        LocalViews.RemoveAll([this, Alpha](const FLocalView& View)
        {
            const auto* PC = View.Controller.Get();
            const bool bCanContinue = PC && PC->GetPawn() == View.Pawn.Get() && CanView(View.Pawn.Get())
                && PC->GetViewTarget() == this;
            if (bCanContinue && Alpha < 1.f) return false;
            Restore(View, bCanContinue);
            return true;
        });
    }

    if (LocalViews.IsEmpty()) GetWorldTimerManager().ClearTimer(CameraTimer);
}

void AJTSFacilityPowerReveal::Restore(const FLocalView& View, bool bBlend)
{
    if (auto* PC = View.Controller.Get())
    {
        PC->SetIgnoreMoveInput(false);
        PC->SetIgnoreLookInput(false);
        // GetViewTarget also reports an incoming blend. Leave any newer camera selection in control.
        if (PC->GetViewTarget() == this)
        {
            AActor* Target = PC->GetPawn() == View.Pawn.Get() ? View.PreviousTarget.Get() : nullptr;
            if (!IsValid(Target)) Target = PC->GetPawn();
            PC->SetViewTargetWithBlend(IsValid(Target) ? Target : PC, bBlend ? .6f : 0.f, VTBlend_Cubic, 1.f, true);
        }
    }
}

void AJTSFacilityPowerReveal::EndPlay(EEndPlayReason::Type Reason)
{
    if (!bWaitingForConditions)
    {
        for (const FLocalView& View : LocalViews) Restore(View, false);
    }
    LocalViews.Reset();
    GetWorldTimerManager().ClearTimer(CameraTimer);
    GetWorldTimerManager().ClearTimer(InitialStateTimer);
    GetWorldTimerManager().ClearTimer(AudienceTimer);
    GetWorld()->GameStateSetEvent.RemoveAll(this);
    if (auto* State = GameState.Get()) State->OnExpeditionStateChanged.RemoveAll(this);
    if (Source) Source->OnRuntimeActivated.RemoveDynamic(this, &ThisClass::OnPowerChanged);
    Super::EndPlay(Reason);
}
