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
    bool IsOverStack(const AJTSCharacter& Target) const;
    bool CanReachAnkle(const AJTSCharacter& Target,double Now) const;
    void JoinStack(AActor& Platform);
    void ChooseStackSlot(FVector& Goal, double& Height);
    void ReleaseStack();
    void TryPounce(AJTSCharacter& Target, double Now);
    bool AdvancePounce(double Now);
    void FinishFalling();
    void Tumble(double Now, const FVector& Landing);
    bool ApproachClear(const FVector& A, const FVector& B, const AActor* Ignore = nullptr) const;
    FVector Ground(const FVector& Point) const;
    FVector RestingPlace(double Now);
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
    FVector RestSite=FVector::ZeroVector;
    FVector LastGoal=FVector::ZeroVector, Detour=FVector::ZeroVector;
    FVector StackFoot=FVector::ZeroVector, Across=FVector::ZeroVector, Outward=FVector::ZeroVector;
    FVector BodyDimensions=FVector::ZeroVector;
    // The root sits at the body centre. Heights are measured from the local deck.
    double Pitch=0., BackHeight=0., ClimbStart=-1., StackSince=0.;
    int32 Layers=0, EntrySide=1;
    enum class ECling : uint8 { Free, Leaping, Gripping, Falling };
    ECling Cling=ECling::Free;
    TWeakObjectPtr<AJTSCharacter> Victim, LastBitten;
    double LastBiteAt=-1.;
    FVector Launch=FVector::ZeroVector, Landing=FVector::ZeroVector;
    double ClingStart=0., RecoveryUntil=0., Tilt=0.;
    int32 Waypoint=0, Direction=1, Row=-1, Slot=-1, QueueIndex=0;
    bool bPathFound=true, bYoung=false, bShuttle=false, bSettled=false;
    double InvestigateUntil=0, PauseUntil=0, NextBite=0, NextPlan=0, SettleAfter=0;
};

