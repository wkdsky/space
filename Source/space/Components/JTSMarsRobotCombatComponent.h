#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraShakeBase.h"
#include "Components/ActorComponent.h"
#include "space/Components/JTSMarsRobotTypes.h"
#include "JTSMarsRobotCombatComponent.generated.h"

class UJTSMarsRobotMotionComponent;
class AJTSCharacter;

UCLASS()
class UJTSRobotImpactPattern : public UCameraShakePattern
{
    GENERATED_BODY()
public:
    explicit UJTSRobotImpactPattern(const FObjectInitializer& Init):Super(Init){}
private:
    float Time=0;
    virtual void GetShakePatternInfoImpl(FCameraShakeInfo& Out) const override;
    virtual void StartShakePatternImpl(const FCameraShakePatternStartParams&) override {Time=0;}
    virtual void UpdateShakePatternImpl(const FCameraShakePatternUpdateParams& Params,FCameraShakePatternUpdateResult& Out) override;
    virtual bool IsFinishedImpl() const override {return Time>=.36f;}
    virtual void StopShakePatternImpl(const FCameraShakePatternStopParams&) override {Time=.36f;}
};

UCLASS()
class UJTSRobotImpactShake : public UCameraShakeBase
{
    GENERATED_BODY()
public:
    explicit UJTSRobotImpactShake(const FObjectInitializer& Init);
};

/** Server only. Mine units receive orders. Settlement units follow their route and defend the last point. */
UCLASS(ClassGroup=(Creature))
class SPACE_API UJTSMarsRobotCombatComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UJTSMarsRobotCombatComponent();
    void Orders(const FVector& Anchor,const TArray<AJTSCharacter*>& Players);
    void SetDefence(class AJTSMineSettlement& OwnerMine,int32 SectorIndex,TConstArrayView<AActor*> Robots);
    void RelaxFleet(UJTSMarsRobotMotionComponent& Motion);
    // Returns damage to the primary target. Only rail rounds carry damage beyond it.
    float FireFleet(UJTSMarsRobotMotionComponent& Motion,float Dt,float Power,const FVector& Aim,
        float& ThroughDamage,bool bDuel=false);
    void SetRoute(TArray<FVector> Points, const FVector& Facing, bool bRestored);
    bool HasRoute() const {return !Route.IsEmpty();}
    void Simulate(UJTSMarsRobotMotionComponent& Motion,float Now,float Dt);
    bool IsEngaged() const {return Target.IsValid() || bCommitted;}
    AActor* GetCombatTarget() const {return Target.Get();}
private:
    TWeakObjectPtr<class AJTSMineSettlement> Mine;
    int32 Sector=INDEX_NONE;
    TArray<TWeakObjectPtr<AActor>> Opponents;
    bool InSightZone(const AActor* Actor) const;
    float NextMineSearch=0;
    float Reload[2]={};
    bool Clear(const FVector& Start,AActor* Player) const;
    void Steer(const FJTSRobotSetup& Setup,const FVector& Direction,const FVector& Facing,float Dt);
    void Hit(UJTSMarsRobotMotionComponent& Motion,float PreviousAge,float Age);
    TArray<TWeakObjectPtr<AJTSCharacter>> Candidates;
    TWeakObjectPtr<AActor> Target;
    TSet<TWeakObjectPtr<AActor>> Struck;
    TArray<FVector> Route;
    FVector StationFacing=FVector::ZeroVector;
    int32 Waypoint=0;
    float NextPlayerRefresh=0;
    FVector Home=FVector::ZeroVector, Locked=FVector::ZeroVector, Impact=FVector::ZeroVector;
    float NextShot=0, LastAge=0, EscapeUntil=0, Side=1, LaserClock=0;
    bool bCommitted=false, bHasOrders=false;
};

