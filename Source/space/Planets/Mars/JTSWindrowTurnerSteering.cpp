#include "space/Planets/Mars/JTSMarsB4Devices.h"

#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Math/RotationMatrix.h"
#include "space/Items/JTSWorldPickupActor.h"
#include "space/Player/JTSCharacter.h"
#include "space/Systems/JTSExpeditionSubsystem.h"
#include "space/Systems/JTSMarsPerceptionSubsystem.h"
#include "space/World/Facility/JTSInteriorZone.h"
#include "space/World/JTSPlanetAnchor.h"

namespace
{
const FName SteeringTag(TEXT("SteerableTurner"));
const FName ChassisBoundsTag(TEXT("TurnerChassis"));
const FName FrontOutletTag(TEXT("TurnerDischargeFront"));
const FName RearOutletTag(TEXT("TurnerDischargeRear"));
constexpr double GripClearanceStep = 8.;
constexpr double MaxGripClearance = 184.;
constexpr double SoilCellSize = 50.;
constexpr double WheelHalfTrackCm = 88.;
constexpr double WheelRadiusCm = 39.5;
}

bool AJTSWindrowTurner::HasChassisBounds() const
{
    TInlineComponentArray<UBoxComponent*> Boxes(this);
    return Boxes.ContainsByPredicate([](const UBoxComponent* Box) { return Box->ComponentHasTag(ChassisBoundsTag); });
}

bool AJTSWindrowTurner::CanSteer() const
{
    return bWalkBehind && bBidirectional && (ActorHasTag(SteeringTag) || HasChassisBounds());
}

AJTSInteriorZone* AJTSWindrowTurner::ResolveSteeringRoom(const FVector& Point) const
{
    if (auto* Room = SteeringRoom.Get(); IsValid(Room) && Room->Contains(Point)) return Room;
    auto* Found = AJTSInteriorZone::FindAt(GetWorld(), Point);
    if (!Found) Found = AJTSInteriorZone::FindAt(GetWorld(), GetActorLocation());
    if (Found) SteeringRoom = Found;
    return SteeringRoom.Get();
}

void AJTSWindrowTurner::ResetWheelPresentation()
{
    bHasWheelSample = false;
}

void AJTSWindrowTurner::UpdateWheelPresentation()
{
    if (!bWheelVisualsCached)
    {
        bWheelVisualsCached = true;
        TInlineComponentArray<UStaticMeshComponent*> Meshes(this);
        for (UStaticMeshComponent* Mesh : Meshes)
        {
            if (!IsValid(Mesh) || Mesh->Mobility != EComponentMobility::Movable) continue;
            const FString Name = Mesh->GetName();
            if (Name.StartsWith(TEXT("Wheel0")) || Name.StartsWith(TEXT("WheelHub0")))
                WheelVisuals.Add({Mesh, -1.f});
            else if (Name.StartsWith(TEXT("Wheel1")) || Name.StartsWith(TEXT("WheelHub1")))
                WheelVisuals.Add({Mesh, 1.f});
        }
    }

    const FVector Location = GetActorLocation();
    const FVector Forward = GetActorForwardVector();
    if (!bHasWheelSample)
    {
        LastWheelLocation = Location;
        LastWheelForward = Forward;
        bHasWheelSample = true;
        return;
    }

    const FVector Up = GetTrackUp();
    const FVector PlanarLast = FVector::VectorPlaneProject(LastWheelForward, Up).GetSafeNormal();
    const FVector PlanarCurrent = FVector::VectorPlaneProject(Forward, Up).GetSafeNormal();
    const double ForwardDist = FVector::DotProduct(Location - LastWheelLocation, LastWheelForward);
    const double YawRad = (!PlanarLast.IsNearlyZero() && !PlanarCurrent.IsNearlyZero())
        ? FMath::Atan2(FVector::DotProduct(FVector::CrossProduct(PlanarLast, PlanarCurrent), Up),
            FVector::DotProduct(PlanarLast, PlanarCurrent))
        : 0.;

    LastWheelLocation = Location;
    LastWheelForward = Forward;

    if (bRideable && SteeringWheel.IsValid())
    {
        const double WheelTurn = FMath::Abs(ForwardDist) > .05 ? FMath::Clamp(225. * YawRad / ForwardDist, -1., 1.) : 0.;
        const double NextAngle = FMath::FInterpTo(SteeringAngle, WheelTurn * .65, GetWorld()->GetDeltaSeconds(), 12.);
        SteeringWheel->AddLocalRotation(FQuat(FVector::ZAxisVector, NextAngle - SteeringAngle));
        SteeringAngle = NextAngle;
    }
    if (WheelVisuals.IsEmpty()) return;
    if (FMath::IsNearlyZero(ForwardDist, .01) && FMath::IsNearlyZero(YawRad, 1e-4)) return;

    const double LeftDist = ForwardDist + YawRad * WheelHalfTrackCm;
    const double RightDist = ForwardDist - YawRad * WheelHalfTrackCm;
    for (const FWheelVisual& Wheel : WheelVisuals)
    {
        if (auto* Mesh = Wheel.Mesh.Get())
        {
            const double Dist = Wheel.SideSign < 0.f ? LeftDist : RightDist;
            const float SpinDegrees = float(-FMath::RadiansToDegrees(Dist / WheelRadiusCm));
            Mesh->AddLocalRotation(FRotator(0.f, SpinDegrees, 0.f));
        }
    }
}

bool AJTSSoilBed::ConsumeExcavationCell(const FVector& Location, double Now, double RecoverySeconds,
    FVector Travel, double Spacing, double WidthScale)
{
    if (!HasAuthority()) return false;
    // Cover the swath between samples. A frequency upgrade shortens both the stride and its
    // footprint, so shifting a return trip by half a stride cannot find untouched soil.
    const FVector Local = GetActorTransform().InverseTransformPositionNoScale(Location);
    const FVector Along = GetActorTransform().InverseTransformVectorNoScale(Travel).GetSafeNormal2D(UE_SMALL_NUMBER, FVector::ForwardVector);
    const FVector Across(-Along.Y, Along.X, 0.);
    const FIntPoint Cell(FMath::RoundToInt(Local.X / SoilCellSize), FMath::RoundToInt(Local.Y / SoilCellSize));
    const double HalfLength = FMath::Max(SoilCellSize, Spacing) * .5;
    const double HalfWidth = WheelHalfTrackCm * WidthScale + SoilCellSize * .5;
    const int32 Radius = FMath::CeilToInt((HalfWidth + HalfLength) / SoilCellSize);
    const double Recovery = FMath::Max(1., RecoverySeconds);
    double Yield = 0.;
    int32 Cells = 0;
    for (int32 Y = -Radius; Y <= Radius; ++Y)
    for (int32 X = -Radius; X <= Radius; ++X)
    {
        const FIntPoint Key = Cell + FIntPoint(X,Y);
        const FVector Delta(Key.X * SoilCellSize - Local.X, Key.Y * SoilCellSize - Local.Y, 0.);
        const double Distance = Delta.Dot(Along);
        if ((X || Y) && (Distance < -HalfLength || Distance >= HalfLength || FMath::Abs(Delta.Dot(Across)) > HalfWidth)) continue;
        auto& Soil = ExcavatedCells.FindOrAdd(Key);
        // Reserve the first third of the rest period for a complete fallow interval.
        const double Rest = FMath::Max(0., Now - Soil.LastPass);
        const double Recovered = FMath::Max(0., (Rest / Recovery * 3. - 1.) * .5);
        const double Fatigue = FMath::Max(0., Soil.Fatigue - Recovered);
        Yield += 1. - Fatigue;
        ++Cells;
        Soil.LastPass = Now;
        Soil.Fatigue = FMath::Min(1., Fatigue + .25);
    }
    auto& Sample = ExcavatedCells.FindChecked(Cell);
    if (Yield <= UE_SMALL_NUMBER) { Sample.Progress = 0.; return false; }
    if (Yield == Cells) Sample.Progress = (GetTypeHash(Cell) & 255u) / 256.;
    Sample.Progress += Yield / Cells;
    if (Sample.Progress < 1.) return false;
    Sample.Progress -= 1.;
    return true;
}

bool AJTSWindrowTurner::CanMoveChassis(const AJTSCharacter* Player, const FTransform& Start, const FTransform& Destination) const
{
    const auto* Room = ResolveSteeringRoom(Start.GetLocation());
    if (!Room) return false;
    if (!Room->Contains(Destination.GetLocation()))
    {
        if (Room->Contains(Start.GetLocation())) return false;
        const double StartOut = FVector::DistSquared(Start.GetLocation(), Room->ClampToBounds(Start.GetLocation()));
        const double DestOut = FVector::DistSquared(Destination.GetLocation(), Room->ClampToBounds(Destination.GetLocation()));
        if (DestOut >= StartOut) return false;
    }

    FCollisionQueryParams Query(SCENE_QUERY_STAT(WindrowChassis), false, this);
    if (Player) Query.AddIgnoredActor(Player);
    TInlineComponentArray<UBoxComponent*> Boxes(this);
    const FTransform ChassisTransform = GetActorTransform();
    bool bHasBounds = false;
    for (const UBoxComponent* Box : Boxes)
    {
        if (!Box->ComponentHasTag(ChassisBoundsTag)) continue;
        bHasBounds = true;
        const FTransform Relative = Box->GetComponentTransform().GetRelativeTransform(ChassisTransform);
        const FTransform From = Relative * Start;
        const FTransform To = Relative * Destination;
        const FCollisionShape Shape = FCollisionShape::MakeBox(Box->GetScaledBoxExtent());
        if (GetWorld()->SweepTestByChannel(From.GetLocation(), To.GetLocation(), From.GetRotation(), ECC_Pawn, Shape, Query)
            || GetWorld()->OverlapBlockingTestByChannel(To.GetLocation(), To.GetRotation(), ECC_Pawn, Shape, Query)) return false;
    }
    return bHasBounds;
}

bool AJTSWindrowTurner::FindGripClearance(AJTSCharacter& Player, const FVector& Forward, FVector& Target, FVector& CartOffset,
    TOptional<FVector>& Approach) const
{
    const UCapsuleComponent& Capsule = *Player.GetCapsuleComponent();
    const FVector Start = Player.GetActorLocation();
    const FQuat Rotation = Capsule.GetComponentQuat();
    const FCollisionShape Shape = FCollisionShape::MakeCapsule(Capsule.GetScaledCapsuleRadius(),
        Capsule.GetScaledCapsuleHalfHeight() - 1.f);
    const FCollisionResponseParams Responses(Capsule.GetCollisionResponseToChannels());
    FCollisionQueryParams Query(SCENE_QUERY_STAT(WindrowGripClearance), false, &Player);
    Query.AddIgnoredActor(this);
    const auto IsBlocked = [&](const FVector& From, const FVector& To)
    {
        return GetWorld()->SweepTestByChannel(From, To, Rotation, ECC_Pawn, Shape, Query, Responses);
    };

    const FTransform CartStart = GetActorTransform();
    const auto* Room = ResolveSteeringRoom(CartStart.GetLocation());
    if (!Room) return false;
    for (double Distance = 0.; Distance <= MaxGripClearance; Distance += GripClearanceStep)
    {
        const FVector Offset = Forward * Distance;
        const FVector Stand = Target + Offset;
        if (!Room->Contains(Stand) || GetWorld()->OverlapBlockingTestByChannel(Stand, Rotation, ECC_Pawn, Shape, Query, Responses)) continue;
        TOptional<FVector> SideStep;
        if (IsBlocked(Start, Stand))
        {
            // Clear the obstacle along the push axis before stepping sideways onto the grip.
            const FVector LateralApproach = Start + Forward * FVector::DotProduct(Stand - Start, Forward);
            if (!Room->Contains(LateralApproach) || IsBlocked(Start, LateralApproach) || IsBlocked(LateralApproach, Stand)) continue;
            SideStep = LateralApproach;
        }
        FTransform CartEnd = CartStart;
        CartEnd.AddToTranslation(Offset);
        if (Distance > 0. && !CanMoveChassis(Player, CartStart, CartEnd)) break;
        Target = Stand;
        CartOffset = Offset;
        Approach = SideStep;
        return true;
    }
    return false;
}

void AJTSWindrowTurner::RecordSteeredStep(AJTSCharacter& Player, double Step, const FTransform& Pose)
{
    if (!HasAuthority() || Operator != &Player || Step == 0.) return;
    if (bRideable && bTravelReverse != (Step < 0.))
    {
        bTravelReverse = Step < 0.;
        RefreshHeadlight();
        ForceNetUpdate();
    }
    // The mine consumes accepted travel, excluding grip clearance, pivot swing and network corrections.
    if (ReclaimMine.IsValid()) ReclaimTravel += FMath::Abs(Step);
    else if (ExcavatedItem != EJTSItemId::None) ExcavateWhileSteering(FMath::Abs(Step), Pose);
}

double AJTSWindrowTurner::TakeReclaimTravel()
{
    const double Travel = ReclaimTravel;
    ReclaimTravel = 0.;
    return Travel;
}

void AJTSWindrowTurner::ExcavateWhileSteering(double Step, const FTransform& Pose)
{
    NextExcavationDistance -= Step;
    if (NextExcavationDistance > 0.) return;

    const FVector Position = Pose.GetLocation();
    const auto* Room = ResolveSteeringRoom(Position);
    if (!Room) return;

    const FVector Up = Room->GetGravityUp(Position);
    FJTSPlanetSurfaceHit Soil;
    auto* SoilBed = AJTSInteriorZone::ProjectFloor(Room->Planet, Position, Soil) ? Cast<AJTSSoilBed>(Soil.HitActor.Get()) : nullptr;
    if (!SoilBed || Soil.HitComponent.Get() != SoilBed->SoilMesh.Get())
    {
        SoilBed = nullptr;
        if (const auto* Perception = GetWorld()->GetSubsystem<UJTSMarsPerceptionSubsystem>())
        {
            if (auto* ZoneBed = Cast<AJTSSoilBed>(Perception->FindSoilZone(Position - Up * 72.)))
            {
                FHitResult SoilHit;
                if (ZoneBed->SoilMesh->LineTraceComponent(SoilHit, Position + Up * 120., Position - Up * 220.,
                    FCollisionQueryParams(SCENE_QUERY_STAT(BMExcavationSoilFallback), false)))
                {
                    SoilBed = ZoneBed;
                    Soil.ImpactPoint = SoilHit.ImpactPoint;
                    Soil.ImpactNormal = SoilHit.ImpactNormal;
                    Soil.HitActor = ZoneBed;
                    Soil.HitComponent = ZoneBed->SoilMesh;
                }
            }
        }
    }
    if (!SoilBed)
    {
        NextExcavationDistance = SoilCellSize;
        return;
    }

    const auto* Instance = GetGameInstance();
    const auto* Expedition = Instance ? Instance->GetSubsystem<UJTSExpeditionSubsystem>() : nullptr;
    const auto* Battery = Expedition ? &Expedition->GetSnapshot().MarsBMBattery : nullptr;
    const int32 Samples = Battery ? Battery->ExcavationFrequency() / FJTSBMBatteryState::BaseExcavationFrequency : 1;
    const double Spacing = FMath::Max(50.f, ExcavationSpacing) / FMath::Max(1, Samples);

    const FName OutletTag = bTravelReverse ? FrontOutletTag : RearOutletTag;
    TInlineComponentArray<UBoxComponent*> Boxes(this);
    const auto* OutletEntry = Boxes.FindByPredicate([OutletTag](const UBoxComponent* Box) { return Box->ComponentHasTag(OutletTag); });
    const FTransform Chute = OutletEntry
        ? (*OutletEntry)->GetComponentTransform().GetRelativeTransform(GetActorTransform()) * Pose
        : FTransform(FRotator(0., bTravelReverse ? 0. : 180., 0.), FVector(bTravelReverse ? 112. : -112., 0., -35.)) * Pose;
    const FVector ChuteUp = Room->GetGravityUp(Chute.GetLocation());
    const FVector ChuteForward = FVector::VectorPlaneProject(Chute.GetRotation().GetAxisX(), ChuteUp).GetSafeNormal();
    const FVector Across = FVector::VectorPlaneProject(Chute.GetRotation().GetAxisY(), ChuteUp).GetSafeNormal();
    const double HalfWidth = OutletEntry ? (*OutletEntry)->GetScaledBoxExtent().Y : 15.;
    const int32 DropCount = Battery ? Battery->RollExcavationYield(FMath::RandRange(0, 99)) : 1;
    const double Now = GetWorld()->GetTimeSeconds();
    FCollisionQueryParams Query(SCENE_QUERY_STAT(WindrowChute), false, this);
    Query.AddIgnoredActor(Operator.Get());

    bool bExcavated = false;
    for (int32 Index = 0; Index < DropCount; ++Index)
    {
        double LateralOffset = FMath::FRandRange(-HalfWidth, HalfWidth);
        double ForwardOffset = 0.;
        if (DropCount > 1)
        {
            const double Alpha = double(Index) / double(DropCount - 1) * 2. - 1.;
            LateralOffset = Alpha * HalfWidth * 1.35 + FMath::FRandRange(-4., 4.);
            ForwardOffset = FMath::FRandRange(-10., 10.);
        }
        FVector Origin = Chute.GetLocation() + Across * LateralOffset + ChuteForward * ForwardOffset;
        FJTSPlanetSurfaceHit Floor;
        const auto CanDropAt = [&](const FVector& Point)
        {
            bool bHitFloor = AJTSInteriorZone::ProjectFloor(Room->Planet, Point, Floor);
            if (!bHitFloor)
            {
                FHitResult SoilHit;
                if (SoilBed->SoilMesh->LineTraceComponent(SoilHit, Point + ChuteUp * 120., Point - ChuteUp * 220.,
                    FCollisionQueryParams(SCENE_QUERY_STAT(WindrowChuteSoil), false)))
                {
                    bHitFloor = true;
                    Floor.ImpactPoint = SoilHit.ImpactPoint;
                    Floor.ImpactNormal = SoilHit.ImpactNormal;
                    Floor.HitActor = SoilBed;
                    Floor.HitComponent = SoilBed->SoilMesh;
                }
            }
            return bHitFloor
                && FVector::DotProduct(Point - Floor.ImpactPoint, ChuteUp) > 8.
                && !GetWorld()->LineTraceTestByChannel(Point, Floor.ImpactPoint + ChuteUp * 6., ECC_Pawn, Query);
        };
        if (!CanDropAt(Origin))
        {
            Origin = Chute.GetLocation() - Across * LateralOffset + ChuteForward * ForwardOffset;
            if (!CanDropAt(Origin))
            {
                Origin = Chute.GetLocation();
                if (!CanDropAt(Origin)) continue;
            }
        }
        if (!bExcavated && !SoilBed->ConsumeExcavationCell(Soil.ImpactPoint, Now, SoilRecoverySeconds, ChuteForward, Spacing, RollerWidthScale))
        {
            NextExcavationDistance += Spacing;
            return;
        }
        bExcavated = true;
        const FQuat Rotation = FRotationMatrix::MakeFromXZ(Chute.GetRotation().GetAxisX(), ChuteUp).ToQuat();
        if (auto* Pickup = SpawnExcavatedPickup(FTransform(Rotation, Origin)))
            Pickup->StartShortGroundDrop(Floor.ImpactPoint, ChuteUp, FMath::FRandRange(5.f, 8.f));
    }
    NextExcavationDistance += bExcavated ? Spacing : SoilCellSize * .5;
}
