#include "space/World/JTSRoomAmbushSettlement.h"

#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "TimerManager.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/Components/JTSCreatureTacticsComponent.h"
#include "space/Player/JTSCharacter.h"
#include "space/Systems/JTSMarsPerceptionSubsystem.h"
#include "space/World/Facility/JTSInteriorZone.h"
#include "space/World/JTSPlanetAnchor.h"

namespace
{
constexpr double BurrowInset = 90.;

double GetAmbushDuration()
{
    return FMath::FRandRange(54., 66.);
}

FVector ClosestSoilPoint(const UStaticMeshComponent& Mesh, const FVector& Position, double Inset)
{
    FVector Min, Max;
    Mesh.GetLocalBounds(Min, Max);
    const FTransform& Frame = Mesh.GetComponentTransform();
    const FVector Scale = Frame.GetScale3D().GetAbs();
    const FVector Local = Frame.InverseTransformPosition(Position);
    const double X = FMath::Min(Inset / FMath::Max(Scale.X, UE_SMALL_NUMBER), (Max.X - Min.X) * .5);
    const double Y = FMath::Min(Inset / FMath::Max(Scale.Y, UE_SMALL_NUMBER), (Max.Y - Min.Y) * .5);
    return Frame.TransformPosition(FVector(FMath::Clamp(Local.X, Min.X + X, Max.X - X),
        FMath::Clamp(Local.Y, Min.Y + Y, Max.Y - Y), Max.Z));
}
}

UStaticMeshComponent* AJTSRoomAmbushSettlement::FindBurrowSurface(const FVector& Point) const
{
    if (!IsValid(Room) || !Room->Contains(Point)) return nullptr;
    FJTSPlanetSurfaceHit Hit;
    if (!AJTSInteriorZone::ProjectFloor(Room->Planet, Point, Hit)
        || !BurrowSurfaces.Contains(Hit.HitActor) || FVector::DistSquared(Point, Hit.ImpactPoint) > FMath::Square(8.))
        return nullptr;
    return Cast<UStaticMeshComponent>(Hit.HitComponent);
}

bool AJTSRoomAmbushSettlement::IsBurrowPointClear(const FVector& Point, const AActor* IgnoreActor) const
{
    const FVector Up = Room->GetGravityUp(Point);
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(BurrowSiteClearance), false, IgnoreActor);
    return Room->Contains(Point + Up * 45., BurrowInset)
        && !GetWorld()->OverlapBlockingTestByChannel(Point + Up * 92., FQuat::Identity, ECC_Visibility,
            FCollisionShape::MakeSphere(48.f), Query);
}

bool AJTSRoomAmbushSettlement::IsNearBurrowSoil(const FVector& Point, double Distance) const
{
    return BurrowSurfaces.ContainsByPredicate([&](const AActor* Bed)
    {
        const auto* Mesh = IsValid(Bed) ? Bed->FindComponentByClass<UStaticMeshComponent>() : nullptr;
        return Mesh && FVector::DistSquared(Point, ClosestSoilPoint(*Mesh, Point, 0.)) <= FMath::Square(Distance);
    });
}

bool AJTSRoomAmbushSettlement::FindRetreatPoint(const FVector& Position, FVector& Ground) const
{
    if (FindBurrowSurface(Position))
    {
        Ground = Position;
        return true;
    }
    double Best = TNumericLimits<double>::Max();
    for (const AActor* Bed : BurrowSurfaces)
    {
        const auto* Mesh = IsValid(Bed) ? Bed->FindComponentByClass<UStaticMeshComponent>() : nullptr;
        if (!Mesh) continue;
        const FVector Edge = ClosestSoilPoint(*Mesh, Position, BurrowInset);
        for (const double Offset : {0., -190., 190.})
        {
            const FVector Point = ClosestSoilPoint(*Mesh, Edge + Mesh->GetForwardVector() * Offset, BurrowInset);
            const double Distance = FVector::DistSquared(Position, Point);
            if (Distance >= Best || !FindBurrowSurface(Point) || !IsBurrowPointClear(Point, nullptr)) continue;
            Best = Distance;
            Ground = Point;
        }
    }
    return Best < TNumericLimits<double>::Max();
}

bool AJTSRoomAmbushSettlement::AcceptSpawnPoint_Implementation(FVector GroundPoint, AJTSPlanetAnchor* Planet) const
{
    return Super::AcceptSpawnPoint_Implementation(GroundPoint, Planet) && FindBurrowSurface(GroundPoint)
        && IsBurrowPointClear(GroundPoint, nullptr);
}

void AJTSRoomAmbushSettlement::ConfigureSpawnedEnemy_Implementation(AActor* Enemy)
{
    auto* Tactics = Enemy->FindComponentByClass<UJTSCreatureTacticsComponent>();
    if (!Tactics || !Tactics->ConfigureRoomWorm(Room, nullptr, this))
    {
        Enemy->Destroy();
        return;
    }
    NextRelocationAt.Add(Enemy, GetWorld()->GetTimeSeconds() + GetAmbushDuration());
    if (!GetWorldTimerManager().IsTimerActive(AmbushTimer))
        GetWorldTimerManager().SetTimer(AmbushTimer, this, &ThisClass::CheckAmbushes, .12f, true);
}

void AJTSRoomAmbushSettlement::Deactivate()
{
    if (GetWorld()) GetWorldTimerManager().ClearTimer(AmbushTimer);
    NextRelocationAt.Reset();
    NextAmbushAt = 0.;
    Super::Deactivate();
}

bool AJTSRoomAmbushSettlement::CanTriggerAmbush(const AJTSCharacter* Player) const
{
    if (!IsValid(Player) || !IsValid(Room) || !Room->Contains(Player->GetActorLocation())) return false;
    // At a ledge a proximity test can see the bed below a raised path. Only the
    // actual walkable support under this player's capsule can wake a buried adult.
    const auto* Movement = Player->GetCharacterMovement();
    if (!Movement || !Movement->IsMovingOnGround() || !Movement->CurrentFloor.IsWalkableFloor()) return false;
    const auto* Base = Cast<UPrimitiveComponent>(Player->GetMovementBaseObject());
    return (!Base || BurrowSurfaces.Contains(Base->GetOwner()))
        && BurrowSurfaces.Contains(Movement->CurrentFloor.HitResult.GetActor());
}

void AJTSRoomAmbushSettlement::CheckAmbushes()
{
    if (!IsValid(Room)) return;
    const double Now = GetWorld()->GetTimeSeconds();
    for (auto It = NextRelocationAt.CreateIterator(); It; ++It)
    {
        const auto* Worm = Cast<AJTSPlanetSurfaceCreature>(It.Key().Get());
        if (!Worm || !Worm->IsAlive()) It.RemoveCurrent();
    }

    TArray<AJTSCharacter*> Players;
    for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
    {
        auto* Player = Cast<AJTSCharacter>(It->Get() ? It->Get()->GetPawn() : nullptr);
        if (UJTSMarsPerceptionSubsystem::IsActivePlayer(Player) && Room->Contains(Player->GetActorLocation()))
            Players.Add(Player);
    }

    // Relocation still avoids everyone in the room, including people on the walkway.
    const auto Triggers = Players.FilterByPredicate([this](const AJTSCharacter* Player) { return CanTriggerAmbush(Player); });
    AJTSPlanetSurfaceCreature* Chosen = nullptr;
    AJTSCharacter* Target = nullptr;
    UStaticMeshComponent* ChosenSurface = nullptr;
    double Best = FMath::Square(TriggerRadius);
    for (const auto& Entry : SpawnedEnemies)
    {
        auto* Worm = Cast<AJTSPlanetSurfaceCreature>(Entry.Get());
        if (!Worm || !Worm->IsAlive()) continue;
        auto* Tactics = Worm->FindComponentByClass<UJTSCreatureTacticsComponent>();
        if (!Tactics || Tactics->Posture != EJTSCreaturePosture::Rest) continue;

        double& RelocationAt = NextRelocationAt.FindOrAdd(Entry);
        if (Now >= RelocationAt)
        {
            RelocationAt = Now + (Relocate(*Worm, Players) ? GetAmbushDuration() : 2.);
        }
        if (Triggers.IsEmpty() || Now < NextAmbushAt) continue;

        auto* Surface = FindBurrowSurface(Worm->GetActorLocation());
        if (!Surface) continue;
        const FVector Up = Worm->GetActorUpVector();
        for (auto* Player : Triggers)
        {
            const FVector Feet = Player->GetActorLocation()
                - Player->GetActorUpVector() * Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
            const FVector Delta = Feet - Worm->GetActorLocation();
            const double Height = FVector::DotProduct(Delta, Up);
            const double Distance = FVector::VectorPlaneProject(Delta, Up).SizeSquared();
            if (FMath::Abs(Height) > 115. || Distance >= Best) continue;
            Best = Distance;
            Chosen = Worm;
            Target = Player;
            ChosenSurface = Surface;
        }
    }
    if (Chosen && Chosen->FindComponentByClass<UJTSCreatureTacticsComponent>()->StartRoomAmbush(Target, *ChosenSurface))
    {
        NextRelocationAt.FindOrAdd(Chosen) = Now;
        NextAmbushAt = Now + RearmDelay;
    }
}

bool AJTSRoomAmbushSettlement::Relocate(AJTSPlanetSurfaceCreature& Worm, const TArray<AJTSCharacter*>& Players)
{
    if (BurrowSurfaces.IsEmpty()) return false;
    for (int32 Attempt = 0; Attempt < 24; ++Attempt)
    {
        const AActor* Bed = BurrowSurfaces[FMath::RandHelper(BurrowSurfaces.Num())];
        const auto* Mesh = IsValid(Bed) ? Bed->FindComponentByClass<UStaticMeshComponent>() : nullptr;
        if (!Mesh) continue;
        FVector Min, Max;
        Mesh->GetLocalBounds(Min, Max);
        const FTransform& Surface = Mesh->GetComponentTransform();
        const FVector Sample = Surface.TransformPosition(FVector(
            FMath::FRandRange(Min.X, Max.X), FMath::FRandRange(Min.Y, Max.Y), Max.Z));
        const FVector Point = ClosestSoilPoint(*Mesh, Sample, BurrowInset);
        if (FVector::DistSquared(Point, Worm.GetActorLocation()) < FMath::Square(650.)
            || Players.ContainsByPredicate([&](const AJTSCharacter* Player)
            {
                return FVector::DistSquared(Point, Player->GetActorLocation()) < FMath::Square(TriggerRadius + 230.);
            })
            || SpawnedEnemies.ContainsByPredicate([&](const TWeakObjectPtr<AActor>& Entry)
            {
                const auto* Resident = Cast<AJTSPlanetSurfaceCreature>(Entry.Get());
                return Resident && Resident != &Worm && Resident->IsAlive()
                    && FVector::DistSquared(Point, Resident->GetActorLocation()) < FMath::Square(MinimumSpacing);
            })) continue;
        const FVector Facing = Mesh->GetForwardVector().RotateAngleAxis(FMath::FRandRange(0., 360.), Room->GetGravityUp(Point));
        FJTSPlanetSurfaceFrame Frame;
        if (!AJTSInteriorZone::GroundFrame(Room->Planet, Point, Facing, Frame) || !FindBurrowSurface(Frame.Location)
            || !IsBurrowPointClear(Frame.Location, &Worm)) continue;
        Worm.SetActorLocationAndRotation(Frame.Location, Frame.Transform.GetRotation(), false, nullptr, ETeleportType::TeleportPhysics);
        Worm.ForceNetUpdate();
        return true;
    }
    return false;
}
