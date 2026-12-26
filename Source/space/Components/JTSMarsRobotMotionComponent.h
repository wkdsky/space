#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "space/Components/JTSMarsRobotTypes.h"
#include "JTSMarsRobotMotionComponent.generated.h"

class AJTSPlanetSurfaceCreature;
class UJTSMarsRobotCombatComponent;
class UInstancedStaticMeshComponent;
class USkeletalMeshComponent;

struct FJTSRobotFoot
{
    int32 Hip=INDEX_NONE, Upper=INDEX_NONE, Knee=INDEX_NONE, Lower=INDEX_NONE;
    int32 Tip=INDEX_NONE, Ankle=INDEX_NONE, Pad=INDEX_NONE;
    FVector Planted=FVector::ZeroVector, Normal=FVector::ZeroVector;
    FVector Offset=FVector::ZeroVector, StopOffset=FVector::ZeroVector, Departure=FVector::ZeroVector;
    FVector Arc=FVector::ZeroVector;
    float StopLift=0, Lift=0, ContactLift=0, Swing=-1;
    bool bInitialized=false;
};

struct FJTSRobotWeaponPose
{
    float Flip=0, Sweep=0, Slide=0, Extension=0, Crouch=0, LegRaise=0, LegReach=0;
    static FJTSRobotWeaponPose Sample(const UJTSMarsRobotProfile& Profile,const FJTSRobotState& State,float Now);
};

/** Created only for robots. Driven by the creature's existing movement tick. */
UCLASS(ClassGroup=(Creature))
class SPACE_API UJTSMarsRobotMotionComponent : public UActorComponent
{
    GENERATED_BODY()
    friend class UJTSNoctisAdds;
public:
    UJTSMarsRobotMotionComponent();
    void Initialize(const FJTSRobotSetup& InSetup);
    void Advance(float Dt);
    void SetFleetTarget(const FVector& Point,const FVector& Facing=FVector::ZeroVector);
    bool MatchesFleet(const struct FJTSMineUnit& Allied) const;
    UFUNCTION(NetMulticast,Unreliable) void FleetShot(uint8 Slot,FVector_NetQuantize10 LocalEnd);
    void BeginTransfer() { State.bInTransfer=true; }
    void StopForSalvage();
    bool IsFleetUnit() const {return Setup.bFleet;}
    void ApplyPose(USkeletalMeshComponent& Mesh);
    float DamageScale() const;
    UFUNCTION(BlueprintPure,Category="Robot") EJTSRobotPhase GetPhase() const;
    UFUNCTION(BlueprintPure,Category="Robot") EJTSRobotTier GetTier() const {return Setup.Tier;}
    UFUNCTION(BlueprintPure,Category="Robot") EJTSRobotAction GetAction() const {return State.Action;}
    UFUNCTION(NetMulticast,Unreliable) void Shot(FVector_NetQuantize10 LocalEnd);
    UPROPERTY(Transient) TObjectPtr<UJTSMarsRobotCombatComponent> Combat;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
protected:
    virtual void BeginPlay() override;
private:
    friend class UJTSMarsRobotCombatComponent;
    friend class FJTSMarsRobotDeckTest;
    void EvaluatePose(TArray<FTransform>& Pose,const FTransform& Frame);
    UPROPERTY(ReplicatedUsing=Bind) FJTSRobotSetup Setup;
    UPROPERTY(Replicated) FJTSRobotState State;
    UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Effects;
    UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Warning;
    UFUNCTION() void Bind();
    bool bBound=false;
    float Clock() const;
    void UpdateStride(float Dt,float Now);
    FVector Stance(int32 Index) const;
    void UpdateFoot(int32 Index,bool bWalking,const FVector& Up);
    void PlantFeet(const FTransform& Frame,const FVector& Up,float Floor,bool bWalking);
    void UpdateEffects(float Now);
    void CacheBones(USkeletalMeshComponent& Mesh);
    void PoseLeg(int32 Index, TArray<FTransform>& Pose, const FTransform& Frame, const FTransform& Chassis);
    FVector Previous=FVector::ZeroVector, LocalAim=FVector::ZeroVector, ShotEnd=FVector::ZeroVector;
    FVector Travel=FVector::ZeroVector, PreviousForward=FVector::ZeroVector;
    FVector FleetTarget=FVector::ZeroVector, FleetFacing=FVector::ZeroVector;
    void AssembleVisuals(USkeletalMeshComponent& Mesh);
    UPROPERTY(Transient) TObjectPtr<class UMaterialBillboardComponent> TierMarker;
    void DrawFleetShots(float Now);
    UPROPERTY(Transient) TArray<TObjectPtr<class UStaticMeshComponent>> Mounts;
    FVector FleetEnds[2]={};
    float FleetFlash[2]={};
    float FleetRemaining=0, TurnRate=0, Bank=0;
    bool bStepping=false;
    FVector Spread=FVector::ZeroVector;
    float Grade=0, Uphill=0, Cadence=0, Settle=1;
    int32 StopGroup=0;
    float ShotUntil=0, Cycle=0, Speed=0, Slope=0, Lift=0, Lean=0;
    FQuat Tilt=FQuat::Identity;
    FJTSRobotWeaponPose Weapon;
    FJTSRobotFoot Feet[4];
    TArray<FTransform> Rest;
    TMap<FName,int32> Indices;
    int32 BodyIndex=INDEX_NONE;
};

