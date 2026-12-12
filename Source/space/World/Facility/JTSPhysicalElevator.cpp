#include "space/World/Facility/JTSPhysicalElevator.h"
#include "space/UI/JTSWorldScreen.h"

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
    for (const auto* Door : {CabinLeft.Get(), CabinRight.Get(), LowerLeft.Get(), LowerRight.Get(), UpperLeft.Get(), UpperRight.Get()})
        ClosedDoorPositions.Add(Door->GetRelativeLocation());
    OnRep_Motion();
}

double AJTSPhysicalElevator::Now() const
{
    const AGameStateBase* State = GetWorld()->GetGameState();
    return State ? State->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
}

FVector AJTSPhysicalElevator::GetStopLocation(int32 Stop) const
{
    return GetActorTransform().TransformPosition(Stop == 0 ? FVector::ZeroVector : UpperOffset);
}

bool AJTSPhysicalElevator::HasPower() const
{
    return Conditions->IsSatisfied();
}

bool AJTSPhysicalElevator::CanRequest(int32 Stop) const
{
    return Stop >= 0 && Stop <= 1 && HasPower();
}

bool AJTSPhysicalElevator::IsCallPending(int32 Stop, bool bCabinButton) const
{
    return Stop >= 0 && Stop <= 1 && ((bCabinButton ? Motion.CarCalls : Motion.HallCalls) & (1u << Stop)) != 0;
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
    // At either end of a two-stop line, LOOK can only dispatch toward the opposite landing.
    Motion.ToStop = 1 - Motion.FromStop;
    Motion.Direction = Motion.ToStop > Motion.FromStop ? 1 : -1;
    BeginPhase(EJTSElevatorPhase::Closing, 1.f);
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
    if (ClosedDoorPositions.Num() == 6) UpdatePose();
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
            if (IsThresholdOccupied() || !HasPower())
            {
                BoardingRemaining = BoardingSeconds;
                BeginPhase(EJTSElevatorPhase::Opening, DoorOpenness(Elapsed));
            }
            else if (Elapsed >= DoorSeconds) BeginPhase(EJTSElevatorPhase::Traveling);
            break;
        case EJTSElevatorPhase::Traveling:
            if (Elapsed >= TravelSeconds)
            {
                Motion.FromStop = Motion.ToStop;
                ClearCallsAtCurrentStop();
                BoardingRemaining = BoardingSeconds;
                BeginPhase(EJTSElevatorPhase::Opening);
            }
            break;
        case EJTSElevatorPhase::Opening:
            if (Elapsed >= DoorSeconds)
            {
                Motion.ToStop = Motion.FromStop;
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
    float Level = Motion.FromStop;
    if (Motion.Phase == EJTSElevatorPhase::Traveling)
    {
        Level = FMath::Lerp(float(Motion.FromStop), float(Motion.ToStop),
            FMath::SmoothStep(0.f, FMath::Max(.1f, TravelSeconds), Elapsed));
    }

    Cabin->SetRelativeLocation(UpperOffset * Level);
    const float LowerOpenness = Motion.FromStop == 0 ? Openness : 0.f;
    const float UpperOpenness = Motion.FromStop == 1 ? Openness : 0.f;
    SlideDoor(CabinLeft, 0, -1.f, Openness);
    SlideDoor(CabinRight, 1, 1.f, Openness);
    SlideDoor(LowerLeft, 2, -1.f, LowerOpenness);
    SlideDoor(LowerRight, 3, 1.f, LowerOpenness);
    SlideDoor(UpperLeft, 4, -1.f, UpperOpenness);
    SlideDoor(UpperRight, 5, 1.f, UpperOpenness);
}

void AJTSPhysicalElevator::SlideDoor(USceneComponent* Panel, int32 Index, float Direction, float Amount)
{
    Panel->SetRelativeLocation(ClosedDoorPositions[Index] + DoorTravel * (Direction * Amount));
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
    if (IsValid(Elevator)) Elevator->OnStateChanged.AddUObject(this, &ThisClass::RefreshPanel);
    RefreshPanel();
}

void AJTSPhysicalElevatorButton::RefreshPanel()
{
    if (!IsValid(Elevator)) return;
    const bool bPending = Elevator->IsCallPending(Stop, bCabinButton);
    const FText& Floor = Elevator->GetStop() == 0 ? Elevator->LowerStopLabel : Elevator->UpperStopLabel;
    PanelText->SetText(bCabinButton ? ButtonLegend : Floor);
    const FColor ActiveColor(100, 255, 191);
    PanelText->SetTextRenderColor(bPending ? ActiveColor : FColor(216, 238, 240));
    CallLight->SetText(bPending ? INVTEXT("ON") : FText::GetEmpty());
    CallLight->SetTextRenderColor(ActiveColor);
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
