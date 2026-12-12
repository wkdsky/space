#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "JTSLouseBehavior.generated.h"

class AJTSInteriorZone;
class AJTSCharacter;
class AJTSFacilityHazard;
class AJTSPlanetSurfaceCreature;

/** Server behavior for a settlement resident with an authored patrol or brood anchor. */
UCLASS()
class SPACE_API UJTSLouseBehavior : public UActorComponent
{
    GENERATED_BODY()
public:
    void Configure(AActor& Anchor, bool bReplacement, int32 SpawnIndex);
    void Advance(float Dt);
private:
    void Hear(const FVector& Position, AActor* Source, float Radius);
    UFUNCTION() void OnInjured(float Health, float MaxHealth, float Damage, AActor* Causer);
    void AlertNearbyYoung(AJTSCharacter& Target);
    void JoinStack(AActor& Platform);
    void ChooseStackSlot(FVector& Goal, double& Height);
    FVector Ground(const FVector& Point) const;
    FVector NextStep(const FVector& Goal, double Now);
    bool WindExit(const FVector& Position, FVector& Exit) const;
    FVector Separate(const FVector& Here, const FVector& Move, float Dt) const;
    TWeakObjectPtr<AJTSInteriorZone> Room;
    TWeakObjectPtr<AJTSCharacter> ListenerTarget;
    TWeakObjectPtr<AActor> StackPlatform;
    TArray<FVector> Route;
    TArray<TWeakObjectPtr<AActor>> Barriers;
    TArray<TWeakObjectPtr<AJTSFacilityHazard>> Wind;
    TArray<TWeakObjectPtr<UJTSLouseBehavior>> Neighbours;
    FVector Home=FVector::ZeroVector, Up=FVector::UpVector, LastNoise=FVector::ZeroVector;
    FVector LastGoal=FVector::ZeroVector, Detour=FVector::ZeroVector;
    FVector StackFoot=FVector::ZeroVector, Across=FVector::ZeroVector, Outward=FVector::ZeroVector;
    FVector BodyDimensions=FVector::ZeroVector;
    double Pitch=0., AdultHeight=0., YoungHeight=0.;
    int32 ClimbStep=0, EntrySide=1;
    int32 Waypoint=0, Direction=1, Row=-1, Slot=-1, QueueIndex=0;
    bool bYoung=false, bShuttle=false, bSettled=false;
    double InvestigateUntil=0, PauseUntil=0, NextBite=0, NextPlan=0, SettleAfter=0;
};

