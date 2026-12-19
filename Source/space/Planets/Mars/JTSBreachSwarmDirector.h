#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "JTSBreachSwarmDirector.generated.h"

class AJTSFacilityController;
class AJTSPlanetAnchor;
class AJTSPlanetSurfaceCreature;

USTRUCT(BlueprintType)
struct FJTSBreachDroneRoute
{
    GENERATED_BODY()

    /** Director-local floor points, from the tunnel entrance to the hold station. */
    UPROPERTY(EditAnywhere, Category="Breach") TArray<FVector> Waypoints;
    UPROPERTY(EditAnywhere, Category="Breach") FVector StationFacing = FVector::ForwardVector;
};

/** Deploys one server-owned wave when its facility opens. Reloaded survivors hold their stations. */
UCLASS()
class SPACE_API AJTSBreachSwarmDirector : public AActor
{
    GENERATED_BODY()
public:
    AJTSBreachSwarmDirector();

    UPROPERTY(EditInstanceOnly, Category="Breach") TObjectPtr<AJTSFacilityController> BreachWall;
    UPROPERTY(EditInstanceOnly, Category="Breach") TObjectPtr<AJTSPlanetAnchor> Planet;
    UPROPERTY(EditInstanceOnly, Category="Breach") FName WaveId;
    UPROPERTY(EditAnywhere, Category="Breach") TSubclassOf<AJTSPlanetSurfaceCreature> DroneClass;
    /** One escort at the tail of the wave. Its slot also persists across reloads. */
    UPROPERTY(EditAnywhere, Category="Breach") TSubclassOf<AJTSPlanetSurfaceCreature> MediumDroneClass;
    UPROPERTY(EditInstanceOnly, Category="Breach") TArray<FJTSBreachDroneRoute> Routes;
    UPROPERTY(EditAnywhere, Category="Breach", meta=(ClampMin="0.05")) float SpawnInterval = .33f;

    UFUNCTION(BlueprintPure, Category="Breach") TArray<AJTSPlanetSurfaceCreature*> GetWaveDrones() const;

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
    UFUNCTION() void OnWallChanged(bool bOpen);
    UFUNCTION() void OnDroneDeath(AController* InstigatorController, AActor* Causer);
    void DeployNext();
    bool SpawnDrone(int32 Slot);

    UPROPERTY(Transient) TArray<TObjectPtr<AJTSPlanetSurfaceCreature>> Drones;
    FTimerHandle SpawnTimer;
    int32 NextSlot = 0;
    bool bRestoring = false;
    bool bDeploying = false;
};
