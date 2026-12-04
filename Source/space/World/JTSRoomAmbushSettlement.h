#pragma once

#include "space/World/JTSPlanetEnemySettlement.h"
#include "JTSRoomAmbushSettlement.generated.h"

class AJTSCharacter;
class AJTSInteriorZone;
class AJTSPlanetSurfaceCreature;
class UStaticMeshComponent;

/** Coordinates a finite anchored settlement with one active ambush at a time. */
UCLASS()
class SPACE_API AJTSRoomAmbushSettlement : public AJTSPlanetEnemySettlement
{
    GENERATED_BODY()

public:
    UPROPERTY(EditInstanceOnly, Category="Ambush") TObjectPtr<AJTSInteriorZone> Room;
    UPROPERTY(EditInstanceOnly, Category="Ambush") TArray<TObjectPtr<AActor>> BurrowSurfaces;
    UPROPERTY(EditAnywhere, Category="Ambush", meta=(ClampMin="1")) float TriggerRadius = 210.f;
    UPROPERTY(EditAnywhere, Category="Ambush", meta=(ClampMin="0")) float RearmDelay = 1.1f;

    virtual void Deactivate() override;

protected:
    virtual bool AcceptSpawnPoint_Implementation(FVector GroundPoint, AJTSPlanetAnchor* Planet) const override;
    virtual void ConfigureSpawnedEnemy_Implementation(AActor* Enemy) override;

private:
    UStaticMeshComponent* FindBurrowSurface(const FVector& Point) const;
    void CheckAmbushes();
    bool Relocate(AJTSPlanetSurfaceCreature& Worm, const TArray<AJTSCharacter*>& Players);
    TWeakObjectPtr<AJTSPlanetSurfaceCreature> ActiveWorm;
    TArray<TWeakObjectPtr<AJTSPlanetSurfaceCreature>> PendingRelocations;
    FTimerHandle AmbushTimer;
    double NextAmbushAt = 0.;
};
