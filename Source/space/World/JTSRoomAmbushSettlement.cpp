#include "space/World/JTSRoomAmbushSettlement.h"

#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "TimerManager.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/Components/JTSCreatureTacticsComponent.h"
#include "space/Player/JTSCharacter.h"
#include "space/Systems/JTSMarsPerceptionSubsystem.h"
#include "space/World/Facility/JTSInteriorZone.h"
#include "space/World/JTSPlanetAnchor.h"

UStaticMeshComponent* AJTSRoomAmbushSettlement::FindBurrowSurface(const FVector& Point) const
{
    if (!IsValid(Room) || !Room->Contains(Point)) return nullptr;
    FJTSPlanetSurfaceHit Hit;
    if (!AJTSInteriorZone::ProjectFloor(Room->Planet, Point, Hit)
        || !BurrowSurfaces.Contains(Hit.HitActor) || FVector::DistSquared(Point, Hit.ImpactPoint) > FMath::Square(8.))
        return nullptr;
    return Cast<UStaticMeshComponent>(Hit.HitComponent);
}

bool AJTSRoomAmbushSettlement::AcceptSpawnPoint_Implementation(FVector GroundPoint, AJTSPlanetAnchor* Planet) const
{
    return Super::AcceptSpawnPoint_Implementation(GroundPoint, Planet) && FindBurrowSurface(GroundPoint) != nullptr;
}

void AJTSRoomAmbushSettlement::ConfigureSpawnedEnemy_Implementation(AActor* Enemy)
{
    auto* Tactics = Enemy->FindComponentByClass<UJTSCreatureTacticsComponent>();
    if (!Tactics || !Tactics->ConfigureRoomWorm(Room, nullptr))
    {
        Enemy->Destroy();
        return;
    }
    if (!GetWorldTimerManager().IsTimerActive(AmbushTimer))
        GetWorldTimerManager().SetTimer(AmbushTimer, this, &ThisClass::CheckAmbushes, .12f, true);
}

void AJTSRoomAmbushSettlement::Deactivate()
{
    if (GetWorld()) GetWorldTimerManager().ClearTimer(AmbushTimer);
    ActiveWorm.Reset();
    PendingRelocations.Reset();
    NextAmbushAt = 0.;
    Super::Deactivate();
}

void AJTSRoomAmbushSettlement::CheckAmbushes()
{
    if (!IsValid(Room)) return;
    const double Now = GetWorld()->GetTimeSeconds();
    auto* Active = ActiveWorm.Get();
    if (Active && Active->IsAlive()
        && Active->FindComponentByClass<UJTSCreatureTacticsComponent>()->Posture != EJTSCreaturePosture::Rest) return;

    TArray<AJTSCharacter*> Players;
    for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
    {
        auto* Player = Cast<AJTSCharacter>(It->Get() ? It->Get()->GetPawn() : nullptr);
        if (UJTSMarsPerceptionSubsystem::IsActivePlayer(Player) && Room->Contains(Player->GetActorLocation()))
            Players.Add(Player);
    }
    if (!ActiveWorm.IsExplicitlyNull())
    {
        if (Active && Active->IsAlive() && !Relocate(*Active, Players)) PendingRelocations.Add(Active);
        ActiveWorm.Reset();
        NextAmbushAt = Now + RearmDelay;
    }
    if (Players.IsEmpty() || Now < NextAmbushAt) return;
    PendingRelocations.RemoveAll([&](const TWeakObjectPtr<AJTSPlanetSurfaceCreature>& Entry)
    {
        auto* Worm = Entry.Get();
        return !Worm || !Worm->IsAlive() || Relocate(*Worm, Players);
    });

    AJTSPlanetSurfaceCreature* Chosen = nullptr;
    AJTSCharacter* Target = nullptr;
    UStaticMeshComponent* ChosenSurface = nullptr;
    double Best = FMath::Square(TriggerRadius);
    for (const auto& Entry : SpawnedEnemies)
    {
        auto* Worm = Cast<AJTSPlanetSurfaceCreature>(Entry.Get());
        if (!Worm || !Worm->IsAlive() || PendingRelocations.Contains(Worm)) continue;
        auto* Surface = FindBurrowSurface(Worm->GetActorLocation());
        if (!Surface) continue;
        const FVector Up = Worm->GetActorUpVector();
        for (auto* Player : Players)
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
        ActiveWorm = Chosen;
}

bool AJTSRoomAmbushSettlement::Relocate(AJTSPlanetSurfaceCreature& Worm, const TArray<AJTSCharacter*>& Players)
{
    TArray<FJTSPlanetSurfaceFrame> Available;
    for (const AActor* Site : SpawnAnchors)
    {
        if (!IsValid(Site)) continue;
        FJTSPlanetSurfaceFrame Frame;
        if (!AJTSInteriorZone::GroundFrame(Room->Planet, Site->GetActorLocation(), Site->GetActorForwardVector(), Frame)
            || !Room->Contains(Frame.Location + Frame.Up * 40.f, 100.f) || !FindBurrowSurface(Frame.Location)) continue;
        const FVector Point = Frame.Location;
        if (FVector::DistSquared(Point, Worm.GetActorLocation()) < FMath::Square(650.)
            || Players.ContainsByPredicate([&](const AJTSCharacter* Player)
            {
                return FVector::DistSquared(Point, Player->GetActorLocation()) < FMath::Square(TriggerRadius + 230.);
            })
            || SpawnedEnemies.ContainsByPredicate([&](const TWeakObjectPtr<AActor>& Entry)
            {
                const auto* Resident = Cast<AJTSPlanetSurfaceCreature>(Entry.Get());
                return Resident && Resident != &Worm && Resident->IsAlive()
                    && FVector::DistSquared(Point, Resident->GetActorLocation()) < FMath::Square(440.);
            })) continue;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(BurrowSiteClearance), false, &Worm);
        if (GetWorld()->OverlapBlockingTestByChannel(Point + Frame.Up * 92.f, FQuat::Identity, ECC_Visibility,
            FCollisionShape::MakeSphere(48.f), Query)) continue;
        Available.Add(Frame);
    }
    if (Available.IsEmpty()) return false;
    const auto& Next = Available[FMath::RandHelper(Available.Num())];
    Worm.SetActorLocationAndRotation(Next.Location, Next.Transform.GetRotation(), false, nullptr, ETeleportType::TeleportPhysics);
    Worm.ForceNetUpdate();
    return true;
}
