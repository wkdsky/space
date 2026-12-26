#include "space/Planets/Mars/JTSMarsB4Devices.h"
#include "space/Planets/Mars/JTSMineSettlement.h"

#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/LightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameStateBase.h"
#include "space/Core/JTSGameState.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Components/JTSCreatureTacticsComponent.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Items/JTSItemDefinitionLibrary.h"
#include "space/Items/JTSWorldPickupActor.h"
#include "space/World/Facility/JTSInteriorZone.h"
#include "space/World/JTSPlanetAnchor.h"
#include "space/Player/JTSCharacter.h"
#include "space/Systems/JTSMarsPerceptionSubsystem.h"
#include "space/Systems/JTSExpeditionSubsystem.h"
#include "space/World/Facility/JTSControlTerminal.h"

const FName AJTSWindrowTurner::PowerFlag(TEXT("Mars_Power"));
const FName AJTSWindrowTurner::RestartingFlag(TEXT("Mars_B4_Restarting"));
const FName AJTSWindrowTurner::RestartedFlag(TEXT("Mars_B4_Restarted"));

namespace
{
constexpr float UpdateInterval = .05f;
constexpr float VibrationInterval = .2f;
constexpr float RestartCruiseSeconds = 180.f;
constexpr float JamSeconds = 3.f;
constexpr float BiteRange = 300.f;
constexpr double FirstExcavationDistance = 70.;

const FJTSBMBatteryState* GetBattery(const AActor& Actor)
{
    const auto* Instance = Actor.GetGameInstance();
    const auto* Expedition = Instance ? Instance->GetSubsystem<UJTSExpeditionSubsystem>() : nullptr;
    return Expedition ? &Expedition->GetSnapshot().MarsBMBattery : nullptr;
}
}

AJTSSoilBed::AJTSSoilBed()
{
    Bounds = CreateDefaultSubobject<UBoxComponent>(TEXT("Bounds"));
    SetRootComponent(Bounds);
    Bounds->InitBoxExtent(FVector(1500, 200, 150));
    Bounds->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SoilMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SoilMesh"));
    SoilMesh->SetupAttachment(Bounds);
    SoilMesh->SetCollisionProfileName(TEXT("BlockAll"));
}

void AJTSSoilBed::BeginPlay()
{
    Super::BeginPlay();
    if (auto* Perception = GetWorld()->GetSubsystem<UJTSMarsPerceptionSubsystem>())
        Perception->RegisterSoilZone(this, true);
}

void AJTSSoilBed::EndPlay(EEndPlayReason::Type Reason)
{
    if (auto* Perception = GetWorld()->GetSubsystem<UJTSMarsPerceptionSubsystem>())
        Perception->UnregisterSoilZone(this);
    Super::EndPlay(Reason);
}

AJTSWindrowTurner::AJTSWindrowTurner()
{
    bReplicates = true;
    // The operating state and moving chassis must reach nearby crew while attached to the planet anchor.
    bAlwaysRelevant = true;
    SetReplicateMovement(true);
    SetNetUpdateFrequency(20);
    InteractionBounds = CreateDefaultSubobject<UBoxComponent>(TEXT("InteractionBounds"));
    SetRootComponent(InteractionBounds);
    InteractionBounds->InitBoxExtent(FVector(75, 200, 75));
    InteractionBounds->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    InteractionBounds->SetCollisionResponseToAllChannels(ECR_Ignore);
    InteractionBounds->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
    LeftHandleAnchor = CreateDefaultSubobject<USceneComponent>(TEXT("LeftHandleAnchor"));
    RightHandleAnchor = CreateDefaultSubobject<USceneComponent>(TEXT("RightHandleAnchor"));
    LeftHandleAnchor->SetupAttachment(InteractionBounds);
    RightHandleAnchor->SetupAttachment(InteractionBounds);
    Headlight = CreateDefaultSubobject<USpotLightComponent>(TEXT("Headlight"));
    Headlight->SetupAttachment(InteractionBounds);
    Headlight->SetMobility(EComponentMobility::Movable);
    Headlight->SetRelativeLocation(FVector(70, 0, 62));
    Headlight->SetRelativeRotation(FRotator(-8, 0, 0));
    Headlight->SetVisibility(false);
    HeadlightBeam = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("HeadlightBeam"));
    HeadlightBeam->SetupAttachment(Headlight);
    HeadlightBeam->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    HeadlightBeam->SetCastShadow(false);
    HeadlightBeam->SetVisibility(false);
}

void AJTSWindrowTurner::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    RefreshGripAnchors();
}

void AJTSWindrowTurner::BeginPlay()
{
    Super::BeginPlay();
    bSeatConfigured = bRideable && CanSteer();
    if (bSeatConfigured)
    {
        SteeringWheel = FindComponentByTag<UStaticMeshComponent>(TEXT("SteeringWheel"));
        bRideable = !bSeatEnabled; // Apply even when a late join received the seat before BeginPlay.
    }
    ApplyTurnerUpgrades();
    bTravelReverse = !bRideable && bInitiallyReverse;
    if (CanSteer()) SteeringRoom = AJTSInteriorZone::FindAt(GetWorld(), GetActorLocation());
    RefreshHeadlight();
    if (!HasAuthority()) return;
    TrackParent = GetRootComponent()->GetAttachParent();
    TrackSocket = GetRootComponent()->GetAttachSocketName();
    const double InitialDistance = FMath::Clamp(InitialProgress, 0.f, 1.f) * TravelLength;
    const FVector Center = IsValid(Bed) ? Bed->GetActorLocation() : GetActorLocation();
    TrackCenter = GetActorLocation() - GetActorForwardVector() * FVector::DotProduct(GetActorLocation() - Center, GetActorForwardVector());
    TrackForward = GetActorForwardVector();
    TrackUp = GetActorUpVector();
    PushDistance = InitialDistance;
    NextExcavationDistance = FirstExcavationDistance;
    ExcavationGridOrigin.Reset();
    Phase = bInitiallyReverse ? 2 * TravelLength - InitialDistance : InitialDistance;
    if (!CanSteer()) SetActorLocation(TrackCenter + GetActorForwardVector() * (InitialDistance - TravelLength * .5));
    LastUpdate = GetWorld()->GetTimeSeconds();
    UpdateTurner();
    UpdateTerminal();
    GetWorldTimerManager().SetTimer(UpdateTimer, this, &ThisClass::UpdateTurner, UpdateInterval, true);
}

void AJTSWindrowTurner::EndPlay(EEndPlayReason::Type Reason)
{
    if (HasAuthority() && IsValid(Operator)) Release(*Operator);
    GetWorldTimerManager().ClearTimer(UpdateTimer);
    if (HasAuthority() && Reason == EEndPlayReason::Destroyed) UpdateTerminal();
    Super::EndPlay(Reason);
}

bool AJTSWindrowTurner::HasPower() const
{
    if (Bed && Bed->bReclaim) return true;
    const auto* Perception = GetWorld()->GetSubsystem<UJTSMarsPerceptionSubsystem>();
    return Perception && Perception->HasFacilityFlag(PowerFlag);
}

void AJTSWindrowTurner::ApplyTurnerUpgrades()
{
    if (bSeatConfigured && bRideable != bSeatEnabled)
    {
        bRideable = bSeatEnabled;
        USceneComponent* Mount = bRideable && SteeringWheel.IsValid() ? SteeringWheel.Get() : GetRootComponent();
        LeftHandleAnchor->AttachToComponent(Mount, FAttachmentTransformRules::KeepRelativeTransform);
        RightHandleAnchor->AttachToComponent(Mount, FAttachmentTransformRules::KeepRelativeTransform);
        RefreshGripAnchors();
    }
    if (AppliedRollerScale == RollerWidthScale) return;
    const double Ratio = RollerWidthScale / AppliedRollerScale;
    TInlineComponentArray<UStaticMeshComponent*> Meshes(this);
    for (auto* Mesh : Meshes)
    {
        if (!Mesh->GetName().StartsWith(TEXT("Drum"))) continue;
        if (Mesh->GetAttachParent() && Mesh->GetAttachParent()->GetName().StartsWith(TEXT("Drum"))) continue;
        Mesh->SetRelativeScale3D(Mesh->GetRelativeScale3D() * Ratio);
    }
    AppliedRollerScale = RollerWidthScale;
}

void AJTSWindrowTurner::UpdateTurner()
{
    if (bBidirectional)
    {
        if (const auto* Battery = GetBattery(*this))
        {
            // Do not change grip / capsule attachments in the middle of a drive.
            const auto* Mine = ReclaimMine.Get();
            const bool SeatUnlocked = Mine ? Mine->IsSkillUnlocked(53) : Battery->GetStacks(EJTSBMUpgrade::RidingTurner) > 0;
            const bool Seat = Operator ? bSeatEnabled : bSeatConfigured && SeatUnlocked;
            // Reclaim kits own the authored head and its bounded scale, including #55.
            const float LegacyWidth = Mine ? 1.f : Battery->RollerScale();
            if (Seat != bSeatEnabled || RollerWidthScale != LegacyWidth)
            {
                bSeatEnabled = Seat;
                RollerWidthScale = LegacyWidth;
                ApplyTurnerUpgrades();
                ForceNetUpdate();
            }
        }
    }
    const double Now = GetWorld()->GetTimeSeconds();
    const double Delta = FMath::Max(0., Now - LastUpdate);
    LastUpdate = Now;
    RefreshOperatingState();
    if (!bRunning) return;

    if (bWalkBehind)
    {
        if (!Operator || Operator->GetVelocity().SizeSquared() < 100.) return;
    }
    else MoveAlongBed(Delta);
    if (Now >= NextVibration)
    {
        if (auto* Perception = GetWorld()->GetSubsystem<UJTSMarsPerceptionSubsystem>())
        {
            if (CanSteer())
            {
                const FVector Ground = GetActorLocation() - GetActorUpVector() * 72.;
                Perception->EmitVibration(Ground, 10.f, this, Perception->FindSoilZone(Ground));
            }
            else
            {
                FVector Local = Bed->GetActorTransform().InverseTransformPosition(GetActorLocation());
                Local.Z = 0;
                const FVector Location = Bed->GetActorTransform().TransformPosition(Local);
                Perception->EmitVibration(Location, 10.f, this, Bed);
            }
        }
        NextVibration = Now + VibrationInterval;
    }
}

void AJTSWindrowTurner::RefreshOperatingState()
{
    auto* Perception = GetWorld()->GetSubsystem<UJTSMarsPerceptionSubsystem>();
    const bool bHadAutomatic = bAutomatic;
    const bool bWasRunning = bRunning;
    const bool bWasJammed = bJammed;
    const bool bWasBlocked = bJammerBlocking;
    const bool bPowered = HasPower();
    const double Age = Perception ? Perception->GetFacilityFlagAge(RestartedFlag) : -1;
    bAutomatic = !bWalkBehind
        && (Age >= 0 ? Age < RestartCruiseSeconds : Perception && Perception->HasFacilityFlag(RestartingFlag));
    const bool bInitiallyBlocked = InitialObstructions.ContainsByPredicate([](const AActor* Obstruction)
    {
        if (!IsValid(Obstruction) || Obstruction->IsActorBeingDestroyed()) return false;
        const auto* Health = Obstruction->FindComponentByClass<UJTSHealthComponent>();
        return !Health || !Health->IsDead();
    });
    if (bInitiallyBlocked)
    {
        bJammed = bJammerBlocking = true;
    }
    else if (bJammed)
    {
        const auto* Worm = Jammer.Get();
        const bool bAlive = Worm && Worm->IsAlive();
        const FVector Up = GetActorUpVector();
        bJammerBlocking = bAlive
            && FVector::VectorPlaneProject(Worm->GetActorLocation() - GetActorLocation(), Up).SizeSquared()
                <= FMath::Square(BiteRange + 100.f)
            && FMath::Abs(FVector::DotProduct(Worm->GetActorLocation() - GetActorLocation(), Up)) <= 180.f;
        if ((!bAlive || (bWalkBehind && !bJammerBlocking)) && GetWorld()->GetTimeSeconds() >= JammedUntil)
        {
            bJammed = false;
            Jammer.Reset();
        }
    }
    if (bWalkBehind && Operator
        && (!bPowered || bJammed || !IsValid(Bed) || !Operator->CanOperateWindrowTurner()
            || GetRootComponent()->GetAttachParent() != Operator->GetCapsuleComponent()))
    {
        Release(*Operator);
        return;
    }
    bRunning = bPowered && IsValid(Bed) && !bJammed && (bWalkBehind ? Operator != nullptr : bManualRun || bAutomatic);
    if (!bRunning) ImpactedPlayers.Reset();
    if (bWasRunning != bRunning) UpdateTerminal();
    if (bHadAutomatic != bAutomatic || bWasRunning != bRunning || bWasJammed != bJammed || bWasBlocked != bJammerBlocking)
    {
        OnRep_OperatingState();
        ForceNetUpdate();
    }
}

void AJTSWindrowTurner::UpdateTerminal() const
{
    if (bWalkBehind || !IsValid(Terminal) || Terminal->IsActorBeingDestroyed()) return;
    int32 Count = 0;
    for (TActorIterator<AJTSWindrowTurner> It(GetWorld()); It; ++It)
        if (It->Terminal == Terminal && It->bRunning && !It->IsActorBeingDestroyed()) ++Count;
    Terminal->SetExternalOperatingUnits(Count);
    constexpr float Multipliers[] = {0.f, 1.f, 1.6f, 2.f};
    Terminal->SetExternalSpeedMultiplier(Multipliers[FMath::Min(Count, 3)]);
}

FVector AJTSWindrowTurner::GetPatrolLocation(double PatrolPhase, double Length) const
{
    const double Offset = Length * .5 - FMath::Abs(PatrolPhase - Length);
    return TrackCenter + GetActorForwardVector() * Offset;
}

FVector AJTSWindrowTurner::PredictPatrolLocation(double SecondsAhead) const
{
    if (!bRunning) return GetActorLocation();
    if (CanSteer()) return GetActorLocation() + (Operator ? Operator->GetVelocity() : FVector::ZeroVector) * SecondsAhead;
    if (bWalkBehind)
    {
        const double Direction = (bBidirectional ? bTravelReverse : FVector::DotProduct(TrackForward, GetActorForwardVector()) < 0.) ? -1. : 1.;
        const double Ahead = FMath::Clamp(PushDistance + SecondsAhead * GetEffectiveTravelSpeed() * Direction, 0., double(TravelLength));
        return TrackCenter + TrackForward * (Ahead - TravelLength * .5);
    }
    const double Length = FMath::Max(1.f, TravelLength);
    return GetPatrolLocation(FMath::Fmod(Phase + SecondsAhead * TravelSpeed, 2 * Length), Length);
}

void AJTSWindrowTurner::MoveAlongBed(double DeltaSeconds)
{
    const double Length = FMath::Max(1.f, TravelLength);
    const FVector Forward = GetActorForwardVector();
    const FVector Up = Bed->GetActorUpVector();
    const FVector Previous = GetActorLocation();
    Phase = FMath::Fmod(Phase + DeltaSeconds * TravelSpeed, 2 * Length);
    const bool bNewReverse = Phase >= Length;
    if (bTravelReverse != bNewReverse)
    {
        bTravelReverse = bNewReverse;
        RefreshHeadlight();
        ForceNetUpdate();
    }
    const FVector Next = GetPatrolLocation(Phase, Length);
    const double Step = FVector::DotProduct(Next - Previous, Forward);
    SetActorLocation(Next);
    if (FMath::IsNearlyZero(Step)) return;

    const FVector Travel = Step > 0 ? Forward : -Forward;
    const double LeadingEdge = InteractionBounds->GetScaledBoxExtent().X;
    TSet<TWeakObjectPtr<AJTSCharacter>> Contacts;
    for (TActorIterator<AJTSCharacter> It(GetWorld()); It; ++It)
    {
        AJTSCharacter* Player = *It;
        if (!UJTSMarsPerceptionSubsystem::IsActivePlayer(Player)) continue;
        const FVector Feet = Player->GetActorLocation() - Player->GetActorUpVector() * Player->GetSimpleCollisionHalfHeight();
        if (!UJTSMarsPerceptionSubsystem::Contains(Bed->Bounds, Feet)) continue;
        const FVector Relative = Feet - Previous;
        const double Along = FVector::DotProduct(Relative, Travel);
        if (FMath::Abs(FVector::DotProduct(Relative, GetActorRightVector())) > InteractionBounds->GetScaledBoxExtent().Y
            || Along < -LeadingEdge || Along > FMath::Abs(Step) + LeadingEdge) continue;
        Contacts.Add(Player);
        if (Along >= 0 && !ImpactedPlayers.Contains(Player))
        {
            Player->GetHealthComponent()->ApplyDamage(ImpactDamage, nullptr, this);
            if (!Player->GetHealthComponent()->IsDead())
                Player->GetCharacterMovement()->AddImpulse(Travel * 220 + Up * 90, true);
        }
    }
    ImpactedPlayers = MoveTemp(Contacts);
}

bool AJTSWindrowTurner::IsNearHandle(const APawn* Pawn) const
{
    if (!Pawn) return false;
    if (bRideable)
    {
        const FVector Local = GetActorTransform().InverseTransformPositionNoScale(Pawn->GetActorLocation());
        return FMath::Abs(Local.X) <= 270. && FMath::Abs(Local.Y) <= 205. && FMath::Abs(Local.Z) <= 145.;
    }
    const bool bReverse = bBidirectional && (Pawn == Operator ? bTravelReverse : IsFrontHandleClosest(Pawn));
    const FVector Local = GetActorTransform().InverseTransformPositionNoScale(Pawn->GetActorLocation()) - GetLocalHandle(bReverse);
    const double Along = bReverse ? -Local.X : Local.X;
    const double SideReach = CanSteer() && FMath::Abs(Local.Y) >= 88. ? FMath::Abs(HandleOffset.X) : 62.;
    return Along >= -155. && Along <= SideReach
        && FMath::Abs(Local.Y) <= (CanSteer() ? 185. : 85.) && FMath::Abs(Local.Z) <= 115.;
}

FVector AJTSWindrowTurner::GetLocalHandle(bool bReverse) const
{
    if (!bBidirectional) return HandleOffset;
    return FVector((bReverse ? 1. : -1.) * FMath::Abs(HandleOffset.X), HandleOffset.Y, HandleOffset.Z);
}

bool AJTSWindrowTurner::IsFrontHandleClosest(const APawn* Pawn) const
{
    return Pawn && GetActorTransform().InverseTransformPositionNoScale(Pawn->GetActorLocation()).X > 0.;
}

bool AJTSWindrowTurner::IsAtTravelLimit(bool bReverse) const
{
    return bReverse ? PushDistance <= .01 : PushDistance >= TravelLength - .01;
}

TOptional<FJTSReclaimDrive> AJTSWindrowTurner::GetReclaimDrive() const
{
    if (const auto* Mine = ReclaimMine.Get())
        return FJTSReclaimDrive::Evaluate(TravelSpeed, bRideable, Mine->IsSkillUnlocked(54),
            Mine->GetSkillLevel(6), Mine->GetSkillLevel(57));
    return {};
}

float AJTSWindrowTurner::GetEffectiveTravelSpeed() const
{
    if (const auto Drive = GetReclaimDrive(); Drive.IsSet()) return Drive->Speed;
    if (bBidirectional)
    {
        if (HasAuthority())
        {
            if (const auto* Battery = GetBattery(*this)) return TravelSpeed + Battery->TurnerSpeedBonus();
        }
        else if (const auto* State = GetWorld()->GetGameState<AJTSGameState>())
            return TravelSpeed + State->GetMarsBMBattery().TurnerSpeedBonus();
    }
    return TravelSpeed;
}

FVector AJTSWindrowTurner::GetPushDirection() const
{
    // An attached chassis follows the local capsule before the capsule's rotation is corrected.
    // Drive both peers from the replicated track rather than feeding that transient rotation back into movement.
    return (CanSteer() || TrackForward.IsNearlyZero() ? GetActorForwardVector() : TrackForward) * (bTravelReverse ? -1. : 1.);
}

double AJTSWindrowTurner::GetPushTravelRemaining(const AJTSCharacter& Player) const
{
    if (TrackForward.IsNearlyZero()) return 0.;
    const FVector Direction = Player.GetWindrowPushDirection();
    const bool bReverse = FVector::DotProduct(TrackForward, Direction) < 0.;
    const double GripDepth = FMath::Abs(GetLocalHandle(bReverse).X) + GripStandOff;
    const double Position = HasAuthority() ? PushDistance
        : FVector::DotProduct(Player.GetActorLocation() + Direction * GripDepth - TrackCenter, TrackForward)
            + TravelLength * .5;
    return FMath::Clamp(bReverse ? Position : TravelLength - Position, 0., double(TravelLength));
}

void AJTSWindrowTurner::RecordPushStep(AJTSCharacter& Player, double Step)
{
    if (!HasAuthority() || Operator != &Player || Step <= 0.) return;
    const bool bReverse = FVector::DotProduct(TrackForward, GetPushDirection()) < 0.;
    const double PreviousDistance = PushDistance;
    PushDistance = FMath::Clamp(PushDistance + (bReverse ? -Step : Step), 0., double(TravelLength));
    if (ExcavatedItem != EJTSItemId::None && PushDistance != PreviousDistance) ExcavateAlongTrack(PreviousDistance);
    if (!bBidirectional && IsAtTravelLimit(bReverse))
    {
        Release(Player);
        AddActorLocalRotation(FRotator(0, 180, 0));
    }
}

bool AJTSWindrowTurner::CanGrab(AJTSCharacter* Player) const
{
    return bWalkBehind && !bJammed && !Operator && IsValid(Player) && !Player->GetActiveWindrowTurner()
        && Player->CanOperateWindrowTurner() && CanInteract_Implementation(Player) && HasPower() && IsValid(Bed)
        && (CanSteer() || !bBidirectional || !IsAtTravelLimit(IsFrontHandleClosest(Player)));
}

AJTSWindrowTurner* AJTSWindrowTurner::FindReachablePushHandle(AJTSCharacter& Player)
{
    AJTSWindrowTurner* Nearest = nullptr;
    double NearestDistanceSquared = TNumericLimits<double>::Max();
    const FVector Location = Player.GetActorLocation();
    const FVector Up = Player.GetActorUpVector();
    FVector View = FVector::VectorPlaneProject(Player.GetViewRotation().Vector(), Up).GetSafeNormal();
    if (View.IsNearlyZero()) View = Player.GetActorForwardVector();
    for (TActorIterator<AJTSWindrowTurner> It(Player.GetWorld()); It; ++It)
    {
        if (!It->bWalkBehind || !It->CanInteract_Implementation(&Player)) continue;
        const FVector ToHandle = It->GetHandleAnchor(&Player) - Location;
        const FVector TowardChassis = FVector::VectorPlaneProject(It->GetActorLocation() - Location, Up).GetSafeNormal();
        if (FVector::DotProduct(View, TowardChassis) < .5) continue;
        const double DistanceSquared = ToHandle.SizeSquared();
        if (DistanceSquared >= NearestDistanceSquared) continue;
        Nearest = *It;
        NearestDistanceSquared = DistanceSquared;
    }
    return Nearest;
}

bool AJTSWindrowTurner::TryGrab(AJTSCharacter& Player)
{
    if (!HasAuthority() || !CanGrab(&Player)) return false;

    const bool bReverse = !bRideable && (bBidirectional ? IsFrontHandleClosest(&Player)
        : FVector::DotProduct(TrackForward, GetActorForwardVector()) < 0.);
    const FVector Forward = (CanSteer() ? GetActorForwardVector() : TrackForward) * (bReverse ? -1. : 1.);
    const FVector Up = TrackUp;
    const FVector Grip = GetActorTransform().TransformPositionNoScale(GetLocalHandle(bBidirectional && bReverse));
    const FVector Start = Player.GetActorLocation();
    const FVector CartStart = GetActorLocation();
    FVector Target = Grip - Forward * GripStandOff + Up * FVector::DotProduct(Start - Grip, Up);
    FVector CartOffset = FVector::ZeroVector;
    TOptional<FVector> Approach;
    if (CanSteer() && !bRideable && !FindGripClearance(Player, Forward, Target, CartOffset, Approach)) return false;
    if (bRideable)
    {
        Target = GetActorTransform().TransformPositionNoScale(DriverOffset);
        CartOffset = FVector::ZeroVector;
        Approach = Start + Up * FVector::DotProduct(Target-Start,Up);
    }
    if (!CartOffset.IsNearlyZero()) SetActorLocation(CartStart + CartOffset);
    Player.GetCapsuleComponent()->IgnoreActorWhenMoving(this, true);
    const auto SweepPlayerTo = [&Player](const FVector& Position)
    {
        Player.SetActorLocation(Position, true);
        return Player.GetActorLocation().Equals(Position, 2.);
    };
    if ((Approach.IsSet() && !SweepPlayerTo(Approach.GetValue())) || !SweepPlayerTo(Target))
    {
        Player.SetActorLocation(Start, false, nullptr, ETeleportType::TeleportPhysics);
        if (!CartOffset.IsNearlyZero()) SetActorLocation(CartStart);
        Player.GetCapsuleComponent()->IgnoreActorWhenMoving(this, false);
        return false;
    }

    const FQuat StartRotation = Player.GetActorQuat();
    Player.AlignBodyForAction(Forward, Up);
    if (!AttachToComponent(Player.GetCapsuleComponent(), FAttachmentTransformRules::KeepWorldTransform))
    {
        Player.SetActorLocation(Start, false, nullptr, ETeleportType::TeleportPhysics);
        Player.SetActorRotation(StartRotation, ETeleportType::TeleportPhysics);
        if (!CartOffset.IsNearlyZero()) SetActorLocation(CartStart);
        Player.GetCapsuleComponent()->IgnoreActorWhenMoving(this, false);
        return false;
    }
    bTravelReverse = bReverse;
    Operator = &Player;
    Player.SetActiveWindrowTurner(this, Forward);
    if (ReclaimMine.IsValid()) ReclaimMine->ReadFacility(Player,53);
    RefreshOperatingState();
    ForceNetUpdate();
    return true;
}

void AJTSWindrowTurner::Release(AJTSCharacter& Player)
{
    if (!HasAuthority() || Operator != &Player) return;
    DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
    if (bRideable)
    {
        const auto* Capsule = Player.GetCapsuleComponent();
        FCollisionQueryParams Query(SCENE_QUERY_STAT(TurnerExit), false, &Player);
        Query.AddIgnoredActor(this);
        const auto* Room = ResolveSteeringRoom(GetActorLocation());
        for (const FVector& Local : {FVector(-65,-180,0), FVector(-65,180,0), FVector(-245,0,0),
            FVector(95,-180,0), FVector(95,180,0), FVector(322,0,0)})
        {
            const FVector Above = GetActorTransform().TransformPositionNoScale(Local) + TrackUp * DriverOffset.Z;
            FHitResult Floor;
            if (!Room || !Room->Contains(Above)
                || GetWorld()->SweepTestByChannel(Player.GetActorLocation(), Above, Capsule->GetComponentQuat(),
                    ECC_Pawn, Capsule->GetCollisionShape(), Query)
                || !GetWorld()->LineTraceSingleByChannel(Floor, Above, Above - TrackUp * 260., ECC_Pawn, Query)
                || Floor.ImpactNormal.Dot(TrackUp) < .7) continue;
            const FVector Exit = Floor.ImpactPoint + TrackUp * (Capsule->GetScaledCapsuleHalfHeight() + 2.);
            if (!Room->Contains(Exit) || GetWorld()->SweepTestByChannel(Above, Exit, Capsule->GetComponentQuat(),
                ECC_Pawn, Capsule->GetCollisionShape(), Query)) continue;
            Player.SetActorLocation(Exit, false, nullptr, ETeleportType::TeleportPhysics);
            break;
        }
    }
    Operator = nullptr;
    ResetWheelPresentation();
    if (auto* Parent = TrackParent.Get())
        AttachToComponent(Parent, FAttachmentTransformRules::KeepWorldTransform, TrackSocket);
    if (CanSteer()) Player.AlignBodyForAction(Player.GetActorForwardVector(), TrackUp);
    else SetActorLocation(TrackCenter + TrackForward * (PushDistance - TravelLength * .5));
    Player.SetActiveWindrowTurner(nullptr);
    RefreshOperatingState();
    ForceNetUpdate();
}

void AJTSWindrowTurner::SetOperatorCollision(AJTSCharacter& Player, bool bIgnore)
{
    TInlineComponentArray<UPrimitiveComponent*> Primitives(this);
    for (auto* Primitive : Primitives) Primitive->IgnoreActorWhenMoving(&Player, bIgnore);
}

void AJTSWindrowTurner::RefreshGripAnchors()
{
    if (bRideable)
    {
        LeftHandleAnchor->SetRelativeLocationAndRotation(LeftGripOffset, FRotator::ZeroRotator);
        RightHandleAnchor->SetRelativeLocationAndRotation(RightGripOffset, FRotator::ZeroRotator);
        return;
    }
    const bool bReverse = bBidirectional && bTravelReverse;
    const FVector Center = GetLocalHandle(bReverse);
    auto GetOffset = [bReverse](FVector Offset)
    {
        if (bReverse) { Offset.X *= -1.; Offset.Y *= -1.; }
        return Offset;
    };
    const FRotator GripRotation(0, bReverse ? 180. : 0., 0);
    LeftHandleAnchor->SetRelativeLocationAndRotation(Center + GetOffset(LeftGripOffset), GripRotation);
    RightHandleAnchor->SetRelativeLocationAndRotation(Center + GetOffset(RightGripOffset), GripRotation);
}

void AJTSWindrowTurner::GetGripTransforms(FTransform& Left, FTransform& Right) const
{
    Left = LeftHandleAnchor->GetComponentTransform();
    Right = RightHandleAnchor->GetComponentTransform();
}

void AJTSWindrowTurner::ExcavateAlongTrack(double PreviousDistance)
{
    const double Now = GetWorld()->GetTimeSeconds();
    const double BaseSpacing = FMath::Max(50.f, ExcavationSpacing);
    if (!bBidirectional)
    {
        NextExcavationDistance -= FMath::Abs(PushDistance - PreviousDistance);
        if (NextExcavationDistance <= 0.)
        {
            Excavate(Now, PushDistance, nullptr);
            NextExcavationDistance += BaseSpacing;
        }
        return;
    }

    const FJTSBMBatteryState* Battery = GetBattery(*this);
    const int32 BaseFrequency = FJTSBMBatteryState::BaseExcavationFrequency;
    const int32 Frequency = Battery ? Battery->ExcavationFrequency() : BaseFrequency;
    const int32 SamplesPerBaseInterval = Frequency / BaseFrequency;
    const double Spacing = BaseSpacing / SamplesPerBaseInterval;
    const bool bReverse = PushDistance < PreviousDistance;
    const int32 Direction = bReverse ? -1 : 1;
    if (!ExcavationGridOrigin.IsSet())
        ExcavationGridOrigin = PreviousDistance + Direction * FMath::Min(FirstExcavationDistance, Spacing);
    const double Origin = ExcavationGridOrigin.GetValue();
    const auto GetSampleIndex = [Origin, Spacing, bReverse](double Distance)
    {
        const double Sample = (Distance - Origin) / Spacing;
        return bReverse ? FMath::CeilToInt(Sample - UE_SMALL_NUMBER) : FMath::FloorToInt(Sample + UE_SMALL_NUMBER);
    };
    const int32 Last = GetSampleIndex(PushDistance);
    for (int32 Sample = GetSampleIndex(PreviousDistance); Sample != Last;)
    {
        Sample += Direction;
        const double Distance = Origin + Sample * Spacing;
        Excavate(Now, Distance, Battery);
    }
}

void AJTSWindrowTurner::Excavate(double Now, double Distance, const FJTSBMBatteryState* Battery)
{
    const FVector TrackLocation = TrackCenter + TrackForward * (Distance - TravelLength * .5);
    const auto* Room = AJTSInteriorZone::FindAt(GetWorld(), TrackLocation);
    if (!Room || !Room->Planet || !IsValid(Bed) || !Bed->ConsumeExcavationCell(TrackLocation, Now, SoilRecoverySeconds, TrackForward,
        ExcavationSpacing * FJTSBMBatteryState::BaseExcavationFrequency / (Battery ? Battery->ExcavationFrequency() : FJTSBMBatteryState::BaseExcavationFrequency), RollerWidthScale)) return;

    const FVector Up = Room->GetGravityUp(TrackLocation);
    const FVector Right = FVector::CrossProduct(Up, TrackForward).GetSafeNormal();
    const FVector PushDir = TrackForward * (bTravelReverse ? -1. : 1.);
    const double BedHalfWidth = Bed->Bounds->GetScaledBoxExtent().Y;
    const FCollisionQueryParams SoilQuery(SCENE_QUERY_STAT(BMExcavationSoil), true);
    const int32 DropCount = Battery ? Battery->RollExcavationYield(FMath::RandRange(0, 99)) : 1;
    const FQuat DropRotation = FRotationMatrix::MakeFromXZ(PushDir, Up).ToQuat();
    for (int32 Index = 0; Index < DropCount; ++Index)
    {
        const FVector Outward = Right * (FMath::RandBool() ? 1. : -1.);
        const double Lateral = FMath::Min(BedHalfWidth * .55, FMath::FRandRange(18., 55.));
        const FVector Candidate = TrackLocation - PushDir * FMath::FRandRange(95., 125.) + Outward * Lateral;
        const FVector Landing = Room->ClampToBounds(Candidate, 35.);
        FJTSPlanetSurfaceHit SafeGround;
        if (!AJTSInteriorZone::ProjectFloor(Room->Planet, Landing, SafeGround)
            && !AJTSInteriorZone::ProjectFloor(Room->Planet, TrackLocation, SafeGround))
        {
            FHitResult SoilHit;
            if (!Bed->SoilMesh->LineTraceComponent(SoilHit, Landing + Up * 180., Landing - Up * 180., SoilQuery)) continue;
            SafeGround.ImpactPoint = SoilHit.ImpactPoint;
        }
        const FTransform Pose(DropRotation, SafeGround.ImpactPoint + Up * 32.);
        if (auto* Pickup = SpawnExcavatedPickup(Pose))
        {
            Pickup->StartShortGroundDrop(SafeGround.ImpactPoint, Up, FMath::FRandRange(5.f, 8.f));
        }
    }
}

AJTSWorldPickupActor* AJTSWindrowTurner::SpawnExcavatedPickup(const FTransform& Pose)
{
    auto* Pickup = GetWorld()->SpawnActorDeferred<AJTSWorldPickupActor>(AJTSWorldPickupActor::StaticClass(), Pose,
        this, Operator, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if (!Pickup) return nullptr;
    auto Item = UJTSItemDefinitionLibrary::MakeInstance(ExcavatedItem);
    if (ExcavatedItem == EJTSItemId::Vermicake)
    {
        FRandomStream Roll(FMath::Rand());
        const auto* Battery = GetBattery(*this);
        const FJTSBMBatteryState Base;
        Item.BlockGrams.Add((Battery ? *Battery : Base).RollGrams(Roll, Item.bAmberBlock));
    }
    Pickup->InitializeItemInstance(Item);
    Pickup->FinishSpawning(Pose);
    return Pickup;
}

bool AJTSWindrowTurner::TryJam(AJTSPlanetSurfaceCreature* Worm)
{
    if (!HasAuthority() || !bAllowWormJams || !bRunning || bJammed || !IsValid(Worm) || !Worm->IsAlive()
        || Worm->GetWorld() != GetWorld() || FVector::DistSquared(Worm->GetActorLocation(), GetActorLocation()) > FMath::Square(BiteRange))
        return false;
    Jammer = Worm;
    JammedUntil = GetWorld()->GetTimeSeconds() + JamSeconds;
    bJammed = bJammerBlocking = true;
    RefreshOperatingState();
    return true;
}

bool AJTSWindrowTurner::CanClearJam() const
{
    const auto* State = GetWorld()->GetGameState();
    const double Now = State ? State->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
    return !bJammerBlocking && Now >= JammedUntil;
}

bool AJTSWindrowTurner::CanInteract_Implementation(APawn* Pawn) const
{
    if (!UJTSMarsPerceptionSubsystem::IsActivePlayer(Cast<AJTSCharacter>(Pawn)) || Pawn->GetWorld() != GetWorld()
        || FVector::DistSquared(Pawn->GetActorLocation(), GetActorLocation()) > FMath::Square(420.f)
        || (bWalkBehind && !IsNearHandle(Pawn))) return false;
    FHitResult Hit;
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(WindrowTurnerInteraction), true, Pawn);
    const ECollisionChannel Channel = bWalkBehind ? ECC_Pawn : ECC_Visibility;
    const FVector Handle = GetHandleAnchor(Pawn);
    if (!GetWorld()->LineTraceSingleByChannel(Hit, Pawn->GetPawnViewLocation(), Handle, Channel, Query) || Hit.GetActor() == this)
        return true;
    if (!CanSteer()) return false;
    const FVector Side = GetActorRightVector();
    const double Sign = FMath::Sign(FVector::DotProduct(Pawn->GetActorLocation() - Handle, Side));
    if (!GetWorld()->LineTraceSingleByChannel(Hit, Pawn->GetPawnViewLocation(), Handle + Side * Sign * 48., Channel, Query)
        || Hit.GetActor() == this) return true;
    const FVector SideRail = FMath::Lerp(GetActorLocation(), Handle, .42) + Side * Sign * 78.;
    return !GetWorld()->LineTraceSingleByChannel(Hit, Pawn->GetPawnViewLocation(), SideRail, Channel, Query)
        || Hit.GetActor() == this;
}

bool AJTSWindrowTurner::CanExecuteInteraction_Implementation(APawn* Pawn) const
{
    if (bWalkBehind && !bJammed) return false;
    return CanInteract_Implementation(Pawn) && HasPower() && IsValid(Bed) && (bJammed ? CanClearJam() : !bAutomatic);
}

void AJTSWindrowTurner::Interact_Implementation(APawn* Pawn)
{
    if (!HasAuthority() || !CanExecuteInteraction_Implementation(Pawn)) return;
    LastUpdate = GetWorld()->GetTimeSeconds();
    if (bJammed)
    {
        bJammed = false;
        Jammer.Reset();
    }
    else bManualRun = !bManualRun;
    RefreshOperatingState();
}

FText AJTSWindrowTurner::GetInteractionLabel_Implementation() const
{
    return bRideable ? NSLOCTEXT("BM", "SoilVehicle", "翻土车") : NSLOCTEXT("JTS", "WindrowTurnerLabel", "翻堆机");
}

FText AJTSWindrowTurner::GetInteractionPrompt_Implementation(APawn* Pawn) const
{
    if (bJammed)
    {
        return CanClearJam() ? NSLOCTEXT("JTS", "TurnerReset", "[E] 排除卡机") : FText::GetEmpty();
    }
    if (!HasPower()) return NSLOCTEXT("BM", "TurnerSolarRequired", "需要地表太阳能供电");
    if (bWalkBehind)
    {
        if (bRideable && !Operator && ReclaimMine.IsValid() && ReclaimMine->IsSkillUnlocked(54))
            return FText::FromString(TEXT("[鼠标左键] 驾驶翻土车 · W/S 前进倒车 · A/D 可原地转向"));
        if (bRideable && !Operator) return FText::FromString(TEXT("[鼠标左键] 驾驶翻土车 · W/S 前进倒车 · A/D 转向"));
        if (bRideable && Operator == Pawn) return FText::FromString(TEXT("W/S 前进倒车 · A/D 转向 · [鼠标左键] 下车"));
        if (Operator && Operator == Pawn)
        {
            if (CanSteer()) return NSLOCTEXT("BM", "SteeredTurnerHeld", "[A/D] 转向 · 松开鼠标左键停止");
            return bBidirectional && IsAtTravelLimit(bTravelReverse)
                ? NSLOCTEXT("BM", "TurnerHeldLimit", "已达末端 · 松开鼠标左键")
                : NSLOCTEXT("JTS", "WalkBehindTurnerRelease", "松开鼠标左键下车");
        }
        if (Operator) return NSLOCTEXT("JTS", "WalkBehindTurnerBusy", "队友正在驾驶");
        if (!CanSteer() && bBidirectional && IsAtTravelLimit(IsFrontHandleClosest(Pawn)))
            return NSLOCTEXT("BM", "TurnerOtherHandle", "这侧推不动 · 请绕到车身另一侧握把");
        return NSLOCTEXT("JTS", "WalkBehindTurnerPush", "按住鼠标左键推行");
    }
    if (bAutomatic) return NSLOCTEXT("JTS", "TurnerAutomatic", "自动巡航中");
    return bRunning ? NSLOCTEXT("JTS", "TurnerStop", "[E] 停止翻堆机") : NSLOCTEXT("JTS", "TurnerStart", "[E] 启动翻堆机");
}

FVector AJTSWindrowTurner::GetInteractionPromptAnchor_Implementation() const
{
    return GetHandleAnchor(nullptr);
}

FVector AJTSWindrowTurner::GetHandleAnchor(const APawn* Pawn) const
{
    if (bRideable) return GetActorTransform().TransformPositionNoScale(DriverOffset);
    if (bWalkBehind)
    {
        const bool bReverse = bBidirectional && (Pawn && Pawn == Operator ? bTravelReverse : IsFrontHandleClosest(Pawn));
        return GetActorTransform().TransformPositionNoScale(GetLocalHandle(bReverse));
    }
    return GetActorLocation() + GetActorUpVector() * 35;
}

void AJTSWindrowTurner::OnRep_OperatingState()
{
    RefreshHeadlight();
    OperatingStateChanged();
}

void AJTSWindrowTurner::RefreshHeadlight()
{
    RefreshGripAnchors();
    Headlight->SetRelativeLocation(FVector(bTravelReverse ? -70 : 70, 0, 62));
    Headlight->SetRelativeRotation(FRotator(Headlight->GetRelativeRotation().Pitch, bTravelReverse ? 180 : 0, 0));
    Headlight->SetVisibility(bUseHeadlight && bRunning);
    HeadlightBeam->SetVisibility(bUseHeadlight && bRunning);
}

void AJTSWindrowTurner::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AJTSWindrowTurner, Bed);
    DOREPLIFETIME(AJTSWindrowTurner, bSeatEnabled);
    DOREPLIFETIME(AJTSWindrowTurner, RollerWidthScale);
    DOREPLIFETIME(AJTSWindrowTurner, Operator);
    DOREPLIFETIME(AJTSWindrowTurner, PushDistance);
    DOREPLIFETIME(AJTSWindrowTurner, TrackCenter);
    DOREPLIFETIME(AJTSWindrowTurner, TrackForward);
    DOREPLIFETIME(AJTSWindrowTurner, TrackUp);
    DOREPLIFETIME(AJTSWindrowTurner, bUseHeadlight);
    DOREPLIFETIME(AJTSWindrowTurner, bTravelReverse);
    DOREPLIFETIME(AJTSWindrowTurner, bRunning);
    DOREPLIFETIME(AJTSWindrowTurner, bJammed);
    DOREPLIFETIME(AJTSWindrowTurner, bAutomatic);
    DOREPLIFETIME(AJTSWindrowTurner, bJammerBlocking);
    DOREPLIFETIME(AJTSWindrowTurner, JammedUntil);
}


void AJTSBioFuelCell::BeginPlay()
{
    Super::BeginPlay();
    OnRep_Power();
}

void AJTSBioFuelCell::UpdateDevice()
{
    const double Reserve = PoweredUntil - GetWorld()->GetTimeSeconds();
    const auto* Perception = GetWorld()->GetSubsystem<UJTSMarsPerceptionSubsystem>();
    const bool bStable = !StablePowerFlag.IsNone() && Perception && Perception->HasFacilityFlag(StablePowerFlag);
    const uint8 NewLevel = bStable || Reserve >= SecondsPerItem * 2. ? 3 : Reserve >= SecondsPerItem ? 2 : Reserve > 0. ? 1 : 0;
    constexpr float Speeds[] = {0.f, .8f, 1.25f, 1.7f};
    if (IsValid(Terminal)) Terminal->SetExternalSpeedMultiplier(Speeds[NewLevel]);
    if (NewLevel == OutputLevel) return;
    OutputLevel = NewLevel;
    OnRep_Power();
    ForceNetUpdate();
}

bool AJTSBioFuelCell::CanExecuteInteraction_Implementation(APawn* Pawn) const
{
    if (!CanInteract_Implementation(Pawn) || Feedstock == EJTSItemId::None) return false;
    const auto* Inventory = Pawn->FindComponentByClass<UJTSInventoryComponent>();
    return Inventory && Inventory->GetItemCount(Feedstock) > 0;
}

FVector AJTSBioFuelCell::GetDeviceInteractionPoint() const
{
    return GetActorTransform().TransformPosition(HopperOffset);
}

FVector AJTSBioFuelCell::GetInteractionPromptAnchor_Implementation() const
{
    return GetDeviceInteractionPoint() + GetActorUpVector() * 22.f;
}

void AJTSBioFuelCell::Interact_Implementation(APawn* Pawn)
{
    if (!HasAuthority() || !CanExecuteInteraction_Implementation(Pawn)) return;
    const double Now = GetWorld()->GetTimeSeconds();
    if (PoweredUntil - Now + SecondsPerItem > MaximumReserve) return;
    if (!Pawn->FindComponentByClass<UJTSInventoryComponent>()->TryRemoveItem(Feedstock, 1)) return;
    PoweredUntil = FMath::Max(Now, PoweredUntil) + SecondsPerItem;
    UpdateDevice();
}

FText AJTSBioFuelCell::GetInteractionLabel_Implementation() const
{
    return NSLOCTEXT("JTS", "BioFuelCellLabel", "生物电堆 MFC-04");
}

FText AJTSBioFuelCell::GetInteractionPrompt_Implementation(APawn* Pawn) const
{
    if (CanExecuteInteraction_Implementation(Pawn)) return NSLOCTEXT("JTS", "BioFuelCellFeed", "[E] 投入蠕窝");
    return OutputLevel ? NSLOCTEXT("JTS", "BioFuelCellOnline", "电堆输出中")
        : NSLOCTEXT("JTS", "BioFuelCellEmpty", "需要蠕窝");
}

void AJTSBioFuelCell::OnRep_Power()
{
    const bool bPowered = OutputLevel != 0;
    for (AActor* Indicator : PoweredIndicators)
    {
        if (!IsValid(Indicator)) continue;
        Indicator->SetActorHiddenInGame(!bPowered);
        if (auto* Light = Indicator->FindComponentByClass<ULightComponent>()) Light->SetVisibility(bPowered);
    }
}

void AJTSBioFuelCell::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AJTSBioFuelCell, OutputLevel);
}
