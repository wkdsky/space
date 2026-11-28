#include "space/Components/JTSSecurityCameraTrackerComponent.h"

#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Net/UnrealNetwork.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Player/JTSCharacter.h"
#include "space/World/JTSBreakableObstacle.h"

UJTSSecurityCameraTrackerComponent::UJTSSecurityCameraTrackerComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.bStartWithTickEnabled = false;
    PrimaryComponentTick.bAllowTickOnDedicatedServer = true;
    SetIsReplicatedByDefault(true);
}

void UJTSSecurityCameraTrackerComponent::BeginPlay()
{
    Super::BeginPlay();
    StandbyRotation = GetRelativeRotation();
    SetMobility(EComponentMobility::Movable);

    if (auto* Prop = Cast<AJTSBreakableObstacle>(GetOwner()))
    {
        Prop->OnPropBrokenChanged.AddDynamic(this, &ThisClass::SetPropBroken);
        if (Prop->bPropBroken || Prop->Health->IsDead())
        {
            SetPropBroken(true);
            return;
        }
    }
    if (GetOwner()->HasAuthority())
    {
        GetWorld()->GetTimerManager().SetTimer(ScanTimer, this, &ThisClass::ScanForPlayers, .1f, true);
    }
    OnRep_DesiredAim();
}

void UJTSSecurityCameraTrackerComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    GetWorld()->GetTimerManager().ClearTimer(ScanTimer);
    if (auto* Prop = Cast<AJTSBreakableObstacle>(GetOwner()))
    {
        Prop->OnPropBrokenChanged.RemoveDynamic(this, &ThisClass::SetPropBroken);
    }
    Super::EndPlay(EndPlayReason);
}

void UJTSSecurityCameraTrackerComponent::SetPropBroken(bool bBroken)
{
    bPropOffline = bBroken;
    SetComponentTickEnabled(false);
    if (GetOwner()->HasAuthority())
    {
        GetWorld()->GetTimerManager().ClearTimer(ScanTimer);
        VisiblePlayers.Reset();
        TrackedTarget.Reset();
        DesiredAim = FVector2D::ZeroVector;
        if (!bBroken)
        {
            GetWorld()->GetTimerManager().SetTimer(ScanTimer, this, &ThisClass::ScanForPlayers, .1f, true);
        }
    }

    if (bBroken)
    {
        SetRelativeRotation(FRotator(-BrokenDownPitch, StandbyRotation.Yaw + CurrentAim.X, StandbyRotation.Roll));
    }
    else
    {
        CurrentAim = FVector2D::ZeroVector;
        SetRelativeRotation(StandbyRotation);
        OnRep_DesiredAim();
    }
}

void UJTSSecurityCameraTrackerComponent::ScanForPlayers()
{
    const FVector Origin = GetComponentTransform().TransformPosition(SightOriginOffset);
    const FVector Forward = GetForwardVector();
    const double MinimumDot = FMath::Cos(FMath::DegreesToRadians(ViewHalfAngle));
    TArray<TPair<AJTSCharacter*, FVector>, TInlineAllocator<4>> VisibleNow;
    for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
    {
        const auto* Controller = It->Get();
        auto* Character = Controller ? Cast<AJTSCharacter>(Controller->GetPawn()) : nullptr;
        FVector AimPoint;
        if (IsValid(Character) && FindVisiblePoint(*Character, Origin, Forward, MinimumDot, AimPoint))
        {
            VisibleNow.Emplace(Character, AimPoint);
        }
    }

    // Keep the queue in entry order. The controller list breaks ties within a single scan.
    VisiblePlayers.RemoveAll([&VisibleNow](const TWeakObjectPtr<AJTSCharacter>& Player)
    {
        return !VisibleNow.ContainsByPredicate([&Player](const auto& Entry) { return Entry.Key == Player.Get(); });
    });
    for (const auto& Entry : VisibleNow)
    {
        VisiblePlayers.AddUnique(Entry.Key);
    }

    TrackedTarget = VisiblePlayers.IsEmpty() ? nullptr : VisiblePlayers[0].Get();
    const auto* Target = VisibleNow.FindByPredicate([this](const auto& Entry) { return Entry.Key == TrackedTarget.Get(); });
    const FVector2D NextAim = Target ? GetAimOffset(Target->Value) : FVector2D::ZeroVector;
    if (Target ? !DesiredAim.Equals(NextAim, .05) : DesiredAim != FVector2D::ZeroVector)
    {
        DesiredAim = NextAim;
        GetOwner()->ForceNetUpdate();
        OnRep_DesiredAim();
    }
}

bool UJTSSecurityCameraTrackerComponent::FindVisiblePoint(const AJTSCharacter& Character, const FVector& Origin,
    const FVector& Forward, double MinimumDot, FVector& OutPoint) const
{
    if (Character.IsBoarded() || Character.GetHealthComponent()->IsDead())
    {
        return false;
    }

    FCollisionQueryParams Query(SCENE_QUERY_STAT(SecurityCameraSight), false, GetOwner());
    Query.AddIgnoredActor(&Character);
    const FVector Points[] = {Character.GetPawnViewLocation(), Character.GetCapsuleComponent()->GetComponentLocation()};
    for (const FVector& Point : Points)
    {
        const FVector Offset = Point - Origin;
        const double DistanceSquared = Offset.SizeSquared();
        if (DistanceSquared > UE_SMALL_NUMBER && DistanceSquared <= FMath::Square(ViewDistance)
            && FVector::DotProduct(Offset, Forward) >= MinimumDot * FMath::Sqrt(DistanceSquared)
            && !GetWorld()->LineTraceTestByChannel(Origin, Point, OcclusionChannel, Query))
        {
            OutPoint = Point;
            return true;
        }
    }
    return false;
}

FVector2D UJTSSecurityCameraTrackerComponent::GetAimOffset(const FVector& WorldPoint) const
{
    const FVector Direction = WorldPoint - GetComponentLocation();
    const USceneComponent* Mount = GetAttachParent();
    const FRotator LocalAim = (Mount ? Mount->GetComponentQuat().UnrotateVector(Direction) : Direction).Rotation();
    return FVector2D(
        FMath::Clamp(FMath::FindDeltaAngleDegrees(StandbyRotation.Yaw, LocalAim.Yaw), -double(YawLimit), double(YawLimit)),
        FMath::Clamp(LocalAim.Pitch - StandbyRotation.Pitch, -double(PitchLimit), double(PitchLimit)));
}

void UJTSSecurityCameraTrackerComponent::OnRep_DesiredAim()
{
    if (HasBegunPlay() && !bPropOffline)
    {
        SetComponentTickEnabled(DesiredAim != CurrentAim);
    }
}

void UJTSSecurityCameraTrackerComponent::TickComponent(float DeltaTime, ELevelTick TickType,
    FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
    const FVector2D Delta = DesiredAim - CurrentAim;
    const double Remaining = Delta.Size();
    const double Step = TurnSpeedDegreesPerSecond * DeltaTime;
    CurrentAim = Remaining <= Step ? DesiredAim : CurrentAim + Delta * (Step / Remaining);
    SetRelativeRotation(FRotator(StandbyRotation.Pitch + CurrentAim.Y, StandbyRotation.Yaw + CurrentAim.X, StandbyRotation.Roll));
    if (CurrentAim == DesiredAim)
    {
        SetComponentTickEnabled(false);
    }
}

void UJTSSecurityCameraTrackerComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    // Replicating the pivot transform would bypass the servos on the clients.
    DISABLE_REPLICATED_PRIVATE_PROPERTY(USceneComponent, RelativeRotation);
    DOREPLIFETIME(UJTSSecurityCameraTrackerComponent, DesiredAim);
}
