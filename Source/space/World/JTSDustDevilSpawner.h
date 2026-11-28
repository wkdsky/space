#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "JTSDustDevilSpawner.generated.h"

class AJTSCharacter;
class AJTSPlanetAnchor;
class AJTSDustDevil;
class AJTSPlanetSurfaceCreature;

USTRUCT(BlueprintType)
struct FJTSDustExclusion
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere) TObjectPtr<AActor> Center;
    /** An enclosed site does not count occupants towards outdoor weather population. */
    UPROPERTY(EditAnywhere) bool bShelter=false;
    UPROPERTY(EditAnywhere, meta=(ClampMin="0",Units="cm")) float Radius=1000;
};

/** Level configuration and server-side admission for one planet's roaming weather. */
UCLASS(Blueprintable)
class SPACE_API AJTSDustDevilSpawner : public AActor
{
    GENERATED_BODY()
public:
    AJTSDustDevilSpawner();
    UPROPERTY(EditAnywhere, Category="Weather") TSubclassOf<AJTSDustDevil> StormClass;
    UPROPERTY(EditAnywhere, Category="Weather") TArray<TSubclassOf<AJTSPlanetSurfaceCreature>> SusceptibleSpecies;
    UPROPERTY(EditInstanceOnly, Category="Weather") TArray<FJTSDustExclusion> Exclusions;
    UPROPERTY(EditAnywhere, Category="Weather") FVector2D SpawnDistance=FVector2D(6000,15000);
    UPROPERTY(EditAnywhere, Category="Weather") FVector2D RespawnSeconds=FVector2D(30,60);
    UPROPERTY(EditAnywhere, Category="Weather", meta=(ClampMin="1")) int32 MaxStorms=3;
    UPROPERTY(EditAnywhere, Category="Weather") float MaxSlopeDegrees=40;
    UPROPERTY(EditAnywhere, Category="Weather") float SurfaceTolerance=600;
    void Activate(AJTSPlanetAnchor* InPlanet);
    void Deactivate();
    AJTSPlanetAnchor* GetPlanet() const { return Planet.Get(); }
    bool IsSurfacePlayer(const AJTSCharacter* Player) const;
    bool CanLiftSpecies(const AJTSPlanetSurfaceCreature* Creature) const;
    bool SafeGround(FVector Position,float Clearance,FVector& Ground) const;
    bool CanRoam(const AJTSDustDevil* Storm,const FVector& Candidate) const;
    void StormFinished(AJTSDustDevil* Storm);
protected:
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    void UpdatePopulation();
    TWeakObjectPtr<AJTSPlanetAnchor> Planet;
    TArray<TWeakObjectPtr<AJTSDustDevil>> Storms;
    TMap<TWeakObjectPtr<AJTSDustDevil>,TWeakObjectPtr<AJTSCharacter>> SpawnedFor;
    TMap<TWeakObjectPtr<AJTSCharacter>,double> Cooldowns;
    TArray<TWeakObjectPtr<AJTSCharacter>> Players;
    FTimerHandle PopulationTimer;
};
