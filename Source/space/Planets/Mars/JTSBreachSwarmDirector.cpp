#include "space/Planets/Mars/JTSBreachSwarmDirector.h"

#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/Components/JTSMarsRobotCombatComponent.h"
#include "space/Components/JTSMarsRobotMotionComponent.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Systems/JTSExpeditionSubsystem.h"
#include "space/World/Facility/JTSFacilityController.h"
#include "space/World/Facility/JTSInteriorZone.h"
#include "space/World/JTSPlanetAnchor.h"

AJTSBreachSwarmDirector::AJTSBreachSwarmDirector()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("RouteOrigin")));
    PrimaryActorTick.bCanEverTick = false;
}

void AJTSBreachSwarmDirector::BeginPlay()
{
    Super::BeginPlay();
    if (GetNetMode() == NM_Client || !HasAuthority() || !BreachWall || !Planet || !DroneClass || WaveId.IsNone() || Routes.IsEmpty()
        || Routes.Num() > 31) return;
    BreachWall->OnStateChanged.AddDynamic(this, &ThisClass::OnWallChanged);
    OnWallChanged(BreachWall->bActive);
}

void AJTSBreachSwarmDirector::EndPlay(const EEndPlayReason::Type Reason)
{
    GetWorldTimerManager().ClearTimer(SpawnTimer);
    if (BreachWall) BreachWall->OnStateChanged.RemoveDynamic(this, &ThisClass::OnWallChanged);
    Super::EndPlay(Reason);
}

void AJTSBreachSwarmDirector::OnWallChanged(bool bOpen)
{
    if (GetNetMode() == NM_Client || !HasAuthority()) return;
    if (!bOpen)
    {
        GetWorldTimerManager().ClearTimer(SpawnTimer);
        for (auto* Drone : GetWaveDrones()) Drone->Destroy();
        Drones.Reset();
        NextSlot = 0;
        bDeploying = false;
        return;
    }
    if (bDeploying || !Drones.IsEmpty()) return;
    const auto* Expedition = GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>();
    if (!Expedition) return;
    bRestoring = Expedition->GetSnapshot().BreachSwarmDefeatedSlots.Contains(WaveId);
    Drones.SetNum(Routes.Num());
    bDeploying = true;
    GetWorldTimerManager().SetTimer(SpawnTimer, this, &ThisClass::DeployNext, SpawnInterval, true);
    DeployNext();
}

void AJTSBreachSwarmDirector::DeployNext()
{
    auto* Expedition = GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>();
    if (!Expedition || !BreachWall->bActive) return;
    auto& Waves = Expedition->GetMutableSnapshot().BreachSwarmDefeatedSlots;
    const int32 Defeated = Waves.FindRef(WaveId);

    while (NextSlot < Routes.Num())
    {
        if ((Defeated & (1 << NextSlot)) == 0)
        {
            if (!SpawnDrone(NextSlot)) return;
            ++NextSlot;
            if (!Waves.Contains(WaveId))
            {
                Waves.Add(WaveId, 0);
                Expedition->RequestSave();
            }
            if (!bRestoring) break;
        }
        else ++NextSlot;
    }
    if (NextSlot == Routes.Num())
    {
        bDeploying = false;
        GetWorldTimerManager().ClearTimer(SpawnTimer);
    }
}

bool AJTSBreachSwarmDirector::SpawnDrone(int32 Slot)
{
    const FJTSBreachDroneRoute& Route = Routes[Slot];
    if (Route.Waypoints.IsEmpty()) return false;
    const FTransform& Frame = GetActorTransform();
    TArray<FVector> WorldRoute;
    WorldRoute.Reserve(Route.Waypoints.Num());
    for (const FVector& Point : Route.Waypoints) WorldRoute.Add(Frame.TransformPositionNoScale(Point));

    const FVector StationFacing = Frame.TransformVectorNoScale(Route.StationFacing);
    const FVector SpawnPoint = bRestoring ? WorldRoute.Last() : WorldRoute[0];
    const FVector Heading = !bRestoring && WorldRoute.Num() > 1 ? WorldRoute[1] - SpawnPoint : StationFacing;
    FJTSPlanetSurfaceHit Floor;
    if (!AJTSInteriorZone::ProjectFloor(Planet, SpawnPoint, Floor)) return false;

    FActorSpawnParameters Params;
    Params.Owner = this;
    Params.OverrideLevel = GetLevel();
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    const FQuat Rotation = FRotationMatrix::MakeFromZX(Floor.ImpactNormal, Heading).ToQuat();
    const auto Recipe = Slot == Routes.Num()-1 && MediumDroneClass ? MediumDroneClass : DroneClass;
    auto* Drone = GetWorld()->SpawnActor<AJTSPlanetSurfaceCreature>(Recipe, FTransform(Rotation, Floor.ImpactPoint), Params);
    if (!Drone) return false;
    if (!Drone->InitializeForSettlement_Implementation(Planet, WorldRoute.Last(), Floor.ImpactPoint)
        || !Drone->GetMarsRobot() || !Drone->GetMarsRobot()->Combat)
    {
        Drone->Destroy();
        return false;
    }
    Drone->GetMarsRobot()->Combat->SetRoute(MoveTemp(WorldRoute), StationFacing, bRestoring);
    Drones[Slot] = Drone;
    Drone->FindComponentByClass<UJTSHealthComponent>()->OnDeath.AddDynamic(this, &ThisClass::OnDroneDeath);
    return true;
}

void AJTSBreachSwarmDirector::OnDroneDeath(AController*, AActor*)
{
    auto* Expedition = GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>();
    if (!HasAuthority() || !Expedition) return;
    int32& Defeated = Expedition->GetMutableSnapshot().BreachSwarmDefeatedSlots.FindOrAdd(WaveId);
    for (int32 Slot = 0; Slot < Drones.Num(); ++Slot)
        if (IsValid(Drones[Slot]) && !Drones[Slot]->IsAlive()) Defeated |= 1 << Slot;
    Expedition->RequestSave();
}

TArray<AJTSPlanetSurfaceCreature*> AJTSBreachSwarmDirector::GetWaveDrones() const
{
    TArray<AJTSPlanetSurfaceCreature*> Result;
    for (const auto& Drone : Drones)
        if (IsValid(Drone)) Result.Add(Drone);
    return Result;
}
