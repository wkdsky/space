#include "space/World/Facility/JTSPhysicalElevator.h"
#include "space/UI/JTSWorldScreen.h"
#include "space/Core/JTSGameState.h"
#include "space/Core/JTSMineProgress.h"

#include "Components/StaticMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameStateBase.h"
#include "Net/UnrealNetwork.h"
#include "space/Components/JTSFacilityConditionComponent.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Player/JTSCharacter.h"

AJTSPhysicalElevator::AJTSPhysicalElevator()
{
    bReplicates = true;
    bAlwaysRelevant = true;
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
    PrimaryActorTick.TickGroup = TG_PrePhysics;

    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
    Cabin = CreateDefaultSubobject<USceneComponent>(TEXT("Cabin"));
    Cabin->SetupAttachment(GetRootComponent());
    CabinFloor = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CabinFloor"));
    CabinFloor->SetupAttachment(Cabin);
    CabinFloor->SetCollisionProfileName(TEXT("BlockAllDynamic"));
    CabinFloor->SetCanEverAffectNavigation(false);
    CabinLeft = CreateDefaultSubobject<USceneComponent>(TEXT("CabinLeft"));
    CabinRight = CreateDefaultSubobject<USceneComponent>(TEXT("CabinRight"));
    LowerLeft = CreateDefaultSubobject<USceneComponent>(TEXT("LowerLeft"));
    LowerRight = CreateDefaultSubobject<USceneComponent>(TEXT("LowerRight"));
    UpperLeft = CreateDefaultSubobject<USceneComponent>(TEXT("UpperLeft"));
    UpperRight = CreateDefaultSubobject<USceneComponent>(TEXT("UpperRight"));
    for (auto* Door : {CabinLeft.Get(), CabinRight.Get()}) Door->SetupAttachment(Cabin);
    for (auto* Door : {LowerLeft.Get(), LowerRight.Get(), UpperLeft.Get(), UpperRight.Get()})
        Door->SetupAttachment(GetRootComponent());
    Conditions = CreateDefaultSubobject<UJTSFacilityConditionComponent>(TEXT("Conditions"));
}

void AJTSPhysicalElevator::BeginPlay()
{
    Super::BeginPlay();
    StopOffsets = {FVector::ZeroVector, UpperOffset};
    Doors = {CabinLeft.Get(), CabinRight.Get(), LowerLeft.Get(), LowerRight.Get(), UpperLeft.Get(), UpperRight.Get()};
    // The level owns the panels. Their closed positions also define the optional landing.
    USceneComponent* ThirdLeft = nullptr;
    USceneComponent* ThirdRight = nullptr;
    for (USceneComponent* Child : GetRootComponent()->GetAttachChildren())
    {
        if (!Child || !Child->GetOwner() || Child->GetOwner() == this) continue;
        if (Child->GetOwner()->ActorHasTag(TEXT("LiftThirdLeft"))) ThirdLeft = Child;
        if (Child->GetOwner()->ActorHasTag(TEXT("LiftThirdRight"))) ThirdRight = Child;
    }
    if (ThirdLeft && ThirdRight)
    {
        const double Height = .5 * (ThirdLeft->GetRelativeLocation().Z + ThirdRight->GetRelativeLocation().Z
            - LowerLeft->GetRelativeLocation().Z - LowerRight->GetRelativeLocation().Z);
        if (!FMath::IsNearlyZero(Height) && !FMath::IsNearlyEqual(Height, UpperOffset.Z))
        {
            StopOffsets.Add(FVector(0, 0, Height));
            Doors.Add(ThirdLeft);
            Doors.Add(ThirdRight);
        }
    }
    ElevationOrder.Reset();
    for (int32 I = 0; I < StopOffsets.Num(); ++I) ElevationOrder.Add(I);
    ElevationOrder.Sort([this](int32 A, int32 B) { return StopOffsets[A].Z < StopOffsets[B].Z; });
    ClosedDoorPositions.Reset();
    for (const auto& Door : Doors) ClosedDoorPositions.Add(Door->GetRelativeLocation());

    if (HasAuthority() && StopOffsets.Num() == 3)
    {
        GetWorld()->GameStateSetEvent.AddUObject(this, &ThisClass::BindState);
        BindState(GetWorld()->GetGameState());
    }
    OnRep_Motion();
}

void AJTSPhysicalElevator::EndPlay(EEndPlayReason::Type Reason)
{
    GetWorld()->GameStateSetEvent.RemoveAll(this);
    if (auto* State = BoundState.Get()) State->OnExpeditionStateChanged.RemoveAll(this);
    Super::EndPlay(Reason);
}

void AJTSPhysicalElevator::BindState(AGameStateBase* NewState)
{
    if (auto* State = BoundState.Get()) State->OnExpeditionStateChanged.RemoveAll(this);
    BoundState = Cast<AJTSGameState>(NewState);
    if (auto* State = BoundState.Get())
        State->OnExpeditionStateChanged.AddUniqueDynamic(this, &ThisClass::RefreshAccess);
    RefreshAccess();
}

void AJTSPhysicalElevator::RefreshAccess()
{
    bool bGranted = true;
    if (ActorHasTag(TEXT("NoctisProductionLift")))
    {
        const auto* State = BoundState.Get();
        bGranted = State != nullptr;
        for (int32 I = 1; bGranted && I <= 3; ++I)
            bGranted = State->FacilityFlagIds.Contains(FJTSMineProgress::AuthFlag(I));
    }
    if (Motion.bThirdUnlocked == bGranted) return;
    Motion.bThirdUnlocked = bGranted;
    if (!bGranted)
    {
        constexpr uint8 Keep = 0xffu ^ (1u << 2);
        Motion.CarCalls &= Keep;
        Motion.HallCalls &= Keep;
    }
    PublishState();
}

double AJTSPhysicalElevator::Now() const
{
    const AGameStateBase* State = GetWorld()->GetGameState();
    return State ? State->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
}

FVector AJTSPhysicalElevator::GetStopLocation(int32 Stop) const
{
    const FVector Offset = StopOffsets.IsValidIndex(Stop) ? StopOffsets[Stop] : (Stop == 1 ? UpperOffset : FVector::ZeroVector);
    return GetActorTransform().TransformPosition(Offset);
}

const FText& AJTSPhysicalElevator::GetStopLabel(int32 Stop) const
{
    return Stop == 2 ? ThirdStopLabel : Stop == 1 ? UpperStopLabel : LowerStopLabel;
}

bool AJTSPhysicalElevator::IsStopLocked(int32 Stop) const
{
    return !StopOffsets.IsValidIndex(Stop) || (Stop == 2 && !Motion.bThirdUnlocked);
}

bool AJTSPhysicalElevator::HasPower() const
{
    return Conditions->IsSatisfied();
}

bool AJTSPhysicalElevator::CanRequest(int32 Stop) const
{
    return !IsStopLocked(Stop) && HasPower();
}

bool AJTSPhysicalElevator::IsCallPending(int32 Stop, bool bCabinButton) const
{
    return StopOffsets.IsValidIndex(Stop) && ((bCabinButton ? Motion.CarCalls : Motion.HallCalls) & (1u << Stop)) != 0;
}

bool AJTSPhysicalElevator::IsInsideCabin(const APawn& Pawn) const
{
    const FVector Position = Cabin->GetComponentTransform().InverseTransformPosition(Pawn.GetActorLocation());
    return FBox(FVector(-CabinHalfExtent.X, -CabinHalfExtent.Y, 0.), CabinHalfExtent * FVector(1, 1, 2))
        .IsInsideOrOn(Position);
}

void AJTSPhysicalElevator::Request(int32 Stop, bool bCabinButton)
{
    if (!HasAuthority() || !CanRequest(Stop)) return;
    uint8& Calls = bCabinButton ? Motion.CarCalls : Motion.HallCalls;
    Calls |= 1u << Stop;

    // Register an intermediate request before the car passes it, without changing its trajectory.
    if (Stop == Motion.NextStop && (Motion.Phase == EJTSElevatorPhase::Traveling || Motion.Phase == EJTSElevatorPhase::Closing))
        Motion.ToStop = Stop;

    if (Stop == Motion.FromStop && Motion.Phase != EJTSElevatorPhase::Traveling)
    {
        ClearCallsAtCurrentStop();
        BoardingRemaining = BoardingSeconds;
        if (Motion.Phase == EJTSElevatorPhase::Closing)
        {
            BeginPhase(EJTSElevatorPhase::Opening, DoorOpenness(Now() - Motion.StartedAt));
            return;
        }
    }

    if (Stop != Motion.FromStop && bCabinButton
        && (Motion.Phase == EJTSElevatorPhase::Stopped || Motion.Phase == EJTSElevatorPhase::Opening))
        BoardingRemaining = 0.f;

    if (Motion.Phase == EJTSElevatorPhase::Stopped && !IsThresholdOccupied())
    {
        if (BoardingRemaining <= 0.f && (Motion.HallCalls | Motion.CarCalls) != 0)
        {
            Dispatch();
            return;
        }
    }
    PublishState();
}

void AJTSPhysicalElevator::ClearCallsAtCurrentStop()
{
    const uint8 Keep = ~(1u << Motion.FromStop);
    Motion.HallCalls &= Keep;
    Motion.CarCalls &= Keep;
}

void AJTSPhysicalElevator::Dispatch()
{
    // LOOK in physical elevation order. Stop IDs are stable save/map references, not heights.
    const int32 Index = ElevationOrder.IndexOfByKey(int32(Motion.FromStop));
    if (Index == INDEX_NONE) return;
    int32 Direction = Motion.Direction == 0 ? -1 : Motion.Direction;
    for (int32 Pass = 0; Pass < 2; ++Pass, Direction = -Direction)
    {
        for (int32 I = Index + Direction; ElevationOrder.IsValidIndex(I); I += Direction)
        {
            const int32 Stop = ElevationOrder[I];
            if (!(IsCallPending(Stop, true) || IsCallPending(Stop, false)) || !CanRequest(Stop)) continue;
            Motion.ToStop = Stop;
            Motion.NextStop = ElevationOrder[Index + Direction];
            Motion.Direction = Direction;
            if (Motion.Phase == EJTSElevatorPhase::Traveling) BeginPhase(EJTSElevatorPhase::Traveling);
            else BeginPhase(EJTSElevatorPhase::Closing, 1.f);
            return;
        }
    }
}

float AJTSPhysicalElevator::LegSeconds() const
{
    const double Length = FVector::Dist(StopOffsets[Motion.FromStop], StopOffsets[Motion.NextStop]);
    return FMath::Max(.1f, float(TravelSeconds * Length / FMath::Max(1., UpperOffset.Size())));
}

void AJTSPhysicalElevator::BeginPhase(EJTSElevatorPhase Phase, float InitialOpenness)
{
    Motion.Phase = Phase;
    Motion.InitialOpenness = InitialOpenness;
    Motion.StartedAt = Now();
    PublishState();
}

void AJTSPhysicalElevator::PublishState()
{
    OnRep_Motion();
    ForceNetUpdate();
}

void AJTSPhysicalElevator::OnRep_Motion()
{
    if (!StopOffsets.IsValidIndex(Motion.FromStop) || !StopOffsets.IsValidIndex(Motion.NextStop))
    {
        SetActorTickEnabled(false);
        return;
    }
    UpdatePose();
    const bool bPending = (Motion.HallCalls | Motion.CarCalls) != 0;
    SetActorTickEnabled(Motion.Phase != EJTSElevatorPhase::Stopped
        || (HasAuthority() && (bPending || BoardingRemaining > 0.f)));
    OnStateChanged.Broadcast();
}

bool AJTSPhysicalElevator::IsThresholdOccupied() const
{
    const FBox Threshold(ThresholdCenter - ThresholdHalfExtent, ThresholdCenter + ThresholdHalfExtent);
    const FTransform Pose = Cabin->GetComponentTransform();
    for (TActorIterator<AJTSCharacter> It(GetWorld()); It; ++It)
    {
        if (It->IsBoarded() || It->GetHealthComponent()->IsDead()) continue;
        const UCapsuleComponent& Capsule = *It->GetCapsuleComponent();
        const double Radius = Capsule.GetScaledCapsuleRadius();
        const FVector Axis = Pose.InverseTransformVectorNoScale(Capsule.GetUpVector()).GetAbs();
        const FVector Extent = FVector(Radius) + Axis * (Capsule.GetScaledCapsuleHalfHeight() - Radius);
        if (Threshold.ExpandBy(Extent).IsInsideOrOn(Pose.InverseTransformPosition(It->GetActorLocation()))) return true;
    }
    return false;
}

void AJTSPhysicalElevator::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    UpdatePose();
    if (!HasAuthority()) return;

    const double Elapsed = Now() - Motion.StartedAt;
    switch (Motion.Phase)
    {
        case EJTSElevatorPhase::Closing:
            if (IsThresholdOccupied() || !CanRequest(Motion.ToStop))
            {
                BoardingRemaining = BoardingSeconds;
                BeginPhase(EJTSElevatorPhase::Opening, DoorOpenness(Elapsed));
            }
            else if (Elapsed >= DoorSeconds) BeginPhase(EJTSElevatorPhase::Traveling);
            break;
        case EJTSElevatorPhase::Traveling:
            if (Elapsed >= LegSeconds())
            {
                const uint8 Previous = Motion.FromStop;
                Motion.FromStop = Motion.NextStop;
                if (IsStopLocked(Motion.FromStop))
                {
                    // Authority revoked in transit. Return with both sets of doors closed.
                    Motion.NextStop = Motion.ToStop = Previous;
                    Motion.Direction = -Motion.Direction;
                    BeginPhase(EJTSElevatorPhase::Traveling);
                    break;
                }
                if (Motion.FromStop != Motion.ToStop && CanRequest(Motion.ToStop))
                {
                    Dispatch();
                    break;
                }
                Motion.ToStop = Motion.FromStop;
                ClearCallsAtCurrentStop();
                BoardingRemaining = BoardingSeconds;
                BeginPhase(EJTSElevatorPhase::Opening);
            }
            break;
        case EJTSElevatorPhase::Opening:
            if (Elapsed >= DoorSeconds)
            {
                Motion.NextStop = Motion.ToStop = Motion.FromStop;
                if ((Motion.HallCalls | Motion.CarCalls) == 0) Motion.Direction = 0;
                BeginPhase(EJTSElevatorPhase::Stopped, 1.f);
            }
            break;
        case EJTSElevatorPhase::Stopped:
            if (IsThresholdOccupied()) break;
            BoardingRemaining = FMath::Max(0.f, BoardingRemaining - DeltaSeconds);
            if (BoardingRemaining > 0.f) break;
            if ((Motion.HallCalls | Motion.CarCalls) == 0) SetActorTickEnabled(false);
            else if (HasPower()) Dispatch();
            break;
    }
}

float AJTSPhysicalElevator::DoorOpenness(float Elapsed) const
{
    const float Alpha = FMath::SmoothStep(0.f, FMath::Max(.1f, DoorSeconds), Elapsed);
    if (Motion.Phase == EJTSElevatorPhase::Closing) return Motion.InitialOpenness * (1.f - Alpha);
    if (Motion.Phase == EJTSElevatorPhase::Opening) return FMath::Lerp(Motion.InitialOpenness, 1.f, Alpha);
    return Motion.Phase == EJTSElevatorPhase::Traveling ? 0.f : 1.f;
}

void AJTSPhysicalElevator::UpdatePose()
{
    const float Elapsed = FMath::Max(0., Now() - Motion.StartedAt);
    const float Openness = DoorOpenness(Elapsed);
    const float Alpha = Motion.Phase == EJTSElevatorPhase::Traveling
        ? FMath::SmoothStep(0.f, LegSeconds(), Elapsed) : 0.f;
    Cabin->SetRelativeLocation(FMath::Lerp(StopOffsets[Motion.FromStop], StopOffsets[Motion.NextStop], Alpha));

    SlideDoor(0, Openness);
    SlideDoor(1, Openness);
    for (int32 Stop = 0; Stop < StopOffsets.Num(); ++Stop)
    {
        const float Landing = Motion.FromStop == Stop ? Openness : 0.f;
        SlideDoor(2 + Stop * 2, Landing);
        SlideDoor(3 + Stop * 2, Landing);
    }
}

void AJTSPhysicalElevator::SlideDoor(int32 Index, float Amount)
{
    if (USceneComponent* Panel = Doors[Index].Get())
        Panel->SetRelativeLocation(ClosedDoorPositions[Index] + DoorTravel * (Index % 2 ? Amount : -Amount));
}

void AJTSPhysicalElevator::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AJTSPhysicalElevator, Motion);
}

AJTSPhysicalElevatorButton::AJTSPhysicalElevatorButton()
{
    bReplicates = true;
    Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
    SetRootComponent(Mesh);
    Mesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Mesh->SetCollisionResponseToAllChannels(ECR_Ignore);
    Mesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
    PanelText = CreateDefaultSubobject<UTextRenderComponent>(TEXT("PanelText"));
    CallLight = CreateDefaultSubobject<UTextRenderComponent>(TEXT("CallLight"));
    for (UTextRenderComponent* Text : {PanelText.Get(), CallLight.Get()})
    {
        Text->SetupAttachment(Mesh);
        Text->SetHorizontalAlignment(EHTA_Center);
        Text->SetVerticalAlignment(EVRTA_TextCenter);
    }
    PanelText->SetText(FText::GetEmpty());
    CallLight->SetText(FText::GetEmpty());
}

void AJTSPhysicalElevatorButton::BeginPlay()
{
    Super::BeginPlay();
    JTSWorldScreen::Apply(*PanelText);
    JTSWorldScreen::Apply(*CallLight);
    if (ActorHasTag(TEXT("LiftThirdButton"))) Stop = 2;
    if (IsValid(Elevator))
    {
        Elevator->OnStateChanged.AddUObject(this, &ThisClass::RefreshPanel);
        if (Stop == 2 && Elevator->ThirdStopLabel.IsEmpty())
        {
            Elevator->ThirdStopLabel = ButtonLegend.IsEmpty() ? DisplayName : ButtonLegend;
            Elevator->OnStateChanged.Broadcast();
        }
    }
    RefreshPanel();
}

void AJTSPhysicalElevatorButton::RefreshPanel()
{
    if (!IsValid(Elevator)) return;
    const bool bPending = Elevator->IsCallPending(Stop, bCabinButton);
    const bool bLocked = Elevator->IsStopLocked(Stop);
    PanelText->SetText(bCabinButton ? ButtonLegend : Elevator->GetStopLabel(Elevator->GetStop()));
    const FColor Color = bLocked ? FColor(255, 69, 32) : FColor(100, 255, 191);
    PanelText->SetTextRenderColor((bLocked || bPending || Stop == 2) ? Color : FColor(216, 238, 240));
    CallLight->SetText(bLocked ? INVTEXT("LOCK") : bPending ? INVTEXT("ON") : Stop == 2 ? INVTEXT("OK") : FText::GetEmpty());
    CallLight->SetTextRenderColor(Color);
}

bool AJTSPhysicalElevatorButton::CanInteract_Implementation(APawn* Pawn) const
{
    const auto* Character = Cast<AJTSCharacter>(Pawn);
    return IsValid(Elevator) && Character && !Character->IsBoarded() && !Character->GetHealthComponent()->IsDead()
        && FVector::DistSquared(Pawn->GetActorLocation(), GetActorLocation()) <= FMath::Square(230.f)
        && (!bCabinButton || Elevator->IsInsideCabin(*Pawn));
}

bool AJTSPhysicalElevatorButton::CanExecuteInteraction_Implementation(APawn* Pawn) const
{
    return CanInteract_Implementation(Pawn) && Elevator->CanRequest(Stop);
}

FText AJTSPhysicalElevatorButton::GetInteractionPrompt_Implementation(APawn*) const
{
    if (!IsValid(Elevator)) return FText::GetEmpty();
    if (!Elevator->HasPower()) return NoPowerPrompt.IsEmpty() ? NSLOCTEXT("JTS", "PhysicalLiftNoPower", "电梯停运 · 等待供电") : NoPowerPrompt;
    if (Elevator->IsStopLocked(Stop))
        return NSLOCTEXT("JTS", "PhysicalLiftAccess", "N 层锁定 · 请在 NX 获取 AUTH-N2 / N3 / N4");
    if (Elevator->IsCallPending(Stop, bCabinButton))
        return NSLOCTEXT("JTS", "PhysicalLiftQueued", "已登记");
    if (bCabinButton)
        return FText::Format(NSLOCTEXT("JTS", "PhysicalLiftDestination", "[E] 前往 {0}"), DisplayName);
    if (Elevator->GetStop() == Stop && Elevator->GetPhase() != EJTSElevatorPhase::Traveling)
        return NSLOCTEXT("JTS", "PhysicalLiftHoldDoors", "[E] 保持开门");
    return NSLOCTEXT("JTS", "PhysicalLiftCall", "[E] 呼叫电梯");
}

void AJTSPhysicalElevatorButton::Interact_Implementation(APawn* Pawn)
{
    if (HasAuthority() && CanExecuteInteraction_Implementation(Pawn)) Elevator->Request(Stop, bCabinButton);
}
