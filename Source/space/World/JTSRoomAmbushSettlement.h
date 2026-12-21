#pragma once

#include "space/World/JTSPlanetEnemySettlement.h"
#include "JTSRoomAmbushSettlement.generated.h"

class AJTSCharacter;
class AJTSInteriorZone;
class AJTSPlanetSurfaceCreature;
class UStaticMeshComponent;

/** Coordinates replenishing room worms and their server-side soil ambushes. */
UCLASS()
class SPACE_API AJTSRoomAmbushSettlement : public AJTSPlanetEnemySettlement
{
    GENERATED_BODY()

public:
    UPROPERTY(EditInstanceOnly, Category="Ambush") TObjectPtr<AJTSInteriorZone> Room;
    UPROPERTY(EditInstanceOnly, Category="Ambush") TArray<TObjectPtr<AActor>> BurrowSurfaces;
    UPROPERTY(EditAnywhere, Category="Ambush", meta=(ClampMin="1")) float TriggerRadius = 210.f;
    UPROPERTY(EditAnywhere, Category="Ambush", meta=(ClampMin="0")) float RearmDelay = 1.1f;

    bool CanTriggerAmbush(const AJTSCharacter* Player) const;
    bool IsNearBurrowSoil(const FVector& Point, double Distance) const;
    bool FindRetreatPoint(const FVector& Position, FVector& Ground) const;
    virtual void Deactivate() override;

protected:
    virtual bool AcceptSpawnPoint_Implementation(FVector GroundPoint, AJTSPlanetAnchor* Planet) const override;
    virtual void ConfigureSpawnedEnemy_Implementation(AActor* Enemy) override;

private:
    UStaticMeshComponent* FindBurrowSurface(const FVector& Point) const;
    bool IsBurrowPointClear(const FVector& Point, const AActor* IgnoreActor) const;
    void CheckAmbushes();
    bool Relocate(AJTSPlanetSurfaceCreature& Worm, const TArray<AJTSCharacter*>& Players);
    TMap<TWeakObjectPtr<AActor>, double> NextRelocationAt;
    FTimerHandle AmbushTimer;
    double NextAmbushAt = 0.;
};
