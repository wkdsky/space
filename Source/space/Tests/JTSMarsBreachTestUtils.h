#pragma once

#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Engine/NetDriver.h"
#include "Engine/PackageMapClient.h"
#include "space/Planets/Mars/JTSBreachSwarmDirector.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/Components/JTSMarsRobotMotionComponent.h"
#include "space/Components/JTSMarsRobotCombatComponent.h"
#include "space/Characters/JTSPlanetBoss.h"
#include "space/Components/JTSBossStasisCombatComponent.h"
#include "space/Components/JTSBossStasisPresentationComponent.h"
#include "space/Components/JTSCreatureTacticsComponent.h"
#include "space/Items/JTSExpeditionKeyPickup.h"
#include "space/Modes/JTSSpaceWorldGameMode.h"
#include "Engine/StaticMesh.h"
#include "Components/SkeletalMeshComponent.h"

// The optional editor loadout suppresses disk saves. Use normal expedition rules in these
// isolated save-slot tests and restore the editor's defaults when the latent command ends.
using FMarsTestLoadoutGuard = TGuardValue<TArray<EJTSItemId>>;
inline TSharedPtr<FMarsTestLoadoutGuard> UseMarsExpeditionLoadout()
{
    auto* Mode = GetMutableDefault<AJTSSpaceWorldGameMode>();
    const auto* Property = FindFProperty<FArrayProperty>(Mode->GetClass(), TEXT("EditorTestStartingItemIds"));
    if (!Property) return nullptr;
    auto* Items = Property->ContainerPtrToValuePtr<TArray<EJTSItemId>>(Mode);
    return MakeShared<FMarsTestLoadoutGuard>(*Items, TArray<EJTSItemId>());
}

inline FVector MarsGuardApproach(const AJTSBreachSwarmDirector& Director, const AJTSPlanetSurfaceCreature& Guard)
{
    // Approach through the surveyed entry lane, leaving enough room to close to blade range.
    const auto& Lane = Director.Routes.Last().Waypoints;
    const FVector Point = Director.GetActorTransform().TransformPositionNoScale(Lane[FMath::Max(0, Lane.Num()-3)]);
    return Point + Guard.GetActorUpVector()*90;
}

inline bool MarsWaveAtStations(const AJTSBreachSwarmDirector& Director)
{
    const auto Drones = Director.GetWaveDrones();
    if (Drones.Num() != Director.Routes.Num()) return false;
    for (int32 I = 0; I < Drones.Num(); ++I)
    {
        const auto* Motion = Drones[I]->GetMarsRobot();
        const auto& Points = Director.Routes[I].Waypoints;
        if (!Motion || !Motion->Combat || Motion->Combat->IsEngaged() || Points.IsEmpty()) return false;
        const FVector Point = Director.GetActorTransform().TransformPositionNoScale(Points.Last());
        if (FVector::Dist(Drones[I]->GetActorLocation(), Point) >= 80.) return false;
    }
    return true;
}

inline bool CheckMarsGuardHit(const AJTSPlanetSurfaceCreature& Guard, const FVector& Start, float Health, float Before)
{
    const auto* Motion = Guard.GetMarsRobot();
    return Health <= 0 || (Health < Before && Motion && Motion->Combat && Motion->Combat->IsEngaged()
        && FVector::Dist(Guard.GetActorLocation(), Start) > 75.);
}

inline bool IsMarsCollarOnNeck(const AJTSPlanetBoss* Boss)
{
    const auto* View = Boss->FindComponentByClass<UJTSBossStasisPresentationComponent>();
    const auto* Rules = Boss->FindComponentByClass<UJTSBossStasisCombatComponent>();
    return Rules && !Rules->IsCollarDetached() && View && View->IsVisible() && View->GetAttachParent() == Boss->Mesh
        && View->GetAttachSocketName() == View->CollarSocket && Boss->Mesh->IsBoneHiddenByName(Boss->Mesh->GetSocketBoneName(View->CollarSocket));
}

inline bool IsMarsCollarLanded(const AJTSPlanetBoss* Boss, const AJTSExpeditionKeyPickup* Drop)
{
    const auto* View = Boss->FindComponentByClass<UJTSBossStasisPresentationComponent>();
    const auto* Rules = Boss->FindComponentByClass<UJTSBossStasisCombatComponent>();
    return Rules && Rules->IsCollarDetached() && Boss->Combat->GetActionElapsed() >= 3.8f
        && View && !View->IsVisible() && !View->GetAttachParent() && Boss->Mesh->IsVisible()
        && Boss->Mesh->IsBoneHiddenByName(Boss->Mesh->GetSocketBoneName(View->CollarSocket))
        && Drop && Drop->Mesh->IsVisible() && Drop->Mesh->GetStaticMesh() == View->GetStaticMesh()
        && Drop->Mesh->GetComponentLocation().Equals(Rules->GetCollarLanding().GetLocation(), 1.);
}

// The conveyor settlements use the same drone Blueprint as the breach wave.
// Resolve replicated actors to their authority instance to include restored directors too.
inline bool IsMarsBreachWaveDrone(const AActor& Drone, const UWorld& AuthorityWorld)
{
    if (Drone.HasAuthority()) return Cast<AJTSBreachSwarmDirector>(Drone.GetOwner()) != nullptr;
    const auto* ClientDriver = Drone.GetWorld()->GetNetDriver();
    const auto* ServerDriver = AuthorityWorld.GetNetDriver();
    if (!ClientDriver || !ServerDriver || !ClientDriver->GetNetGuidCache() || !ServerDriver->GetNetGuidCache()) return false;
    const FNetworkGUID Guid = ClientDriver->GetNetGuidCache()->GetNetGUID(&Drone);
    if (!Guid.IsValid()) return false;
    const auto* AuthorityDrone = Cast<AActor>(ServerDriver->GetNetGuidCache()->GetObjectFromNetGUID(Guid, true));
    return AuthorityDrone && Cast<AJTSBreachSwarmDirector>(AuthorityDrone->GetOwner());
}
#endif
