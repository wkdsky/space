#pragma once

#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Engine/NetDriver.h"
#include "Engine/PackageMapClient.h"
#include "space/Planets/Mars/JTSBreachSwarmDirector.h"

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
