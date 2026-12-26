#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "space/Components/JTSWormDeathPose.h"
#include "space/Components/JTSMarsRobotTypes.h"
#include "JTSCreatureTacticsComponent.generated.h"
class AJTSPlanetAnchor;
class AJTSPlanetSurfaceCreature;
class AJTSCharacter;
class AJTSIcePoolGrid;
class AJTSWindrowTurner;
class AJTSInteriorZone;
class AJTSRoomAmbushSettlement;
class UJTSMarsPerceptionSubsystem;
class UStaticMeshComponent;
class UInstancedStaticMeshComponent;
class UBoxComponent;
class UPrimitiveComponent;
UENUM(BlueprintType)
enum class EJTSCreatureTactic : uint8 { None, Roll, LightFlock, IceAmbush, BurrowBite, HeavyMiner, CeilingRunner, FeignWreck, IcePatrol, GridBUG, GlowMite, ShadowMantis };
UENUM(BlueprintType)
enum class EJTSCreaturePosture : uint8 { Rest, Warning, Attack, Retreat, Stunned, Dispersed = 6, Hatching, Landed };
UENUM()
enum class EJTSRoomWormMode : uint8 { None, Ambush, Hatchling };
/** Optional species mechanics layered over the existing settlement/creature lifecycle. */
UCLASS(ClassGroup=(Creature),meta=(BlueprintSpawnableComponent))
class SPACE_API UJTSCreatureTacticsComponent : public UActorComponent
{
    GENERATED_BODY()
    friend class UJTSNoctisAdds;
public:
    UJTSCreatureTacticsComponent();
    UPROPERTY(EditAnywhere) EJTSCreatureTactic Tactic=EJTSCreatureTactic::None;
    UPROPERTY(EditDefaultsOnly, Category="Robot") TObjectPtr<UJTSMarsRobotProfile> RobotProfile;
    UPROPERTY(EditDefaultsOnly, Category="Robot") EJTSRobotTier RobotTier=EJTSRobotTier::Light;
    UPROPERTY(EditAnywhere) bool bPassive=false;
    UPROPERTY(EditAnywhere) float DetectRadius=1000;
    UPROPERTY(EditAnywhere) float AttackSpeed=450;
    UPROPERTY(EditAnywhere) float Damage=12;
    UPROPERTY(EditAnywhere) TObjectPtr<class UStaticMesh> BodyMesh;
    UPROPERTY(EditAnywhere) TObjectPtr<class UMaterialInterface> BodyMaterial;
    UPROPERTY(EditAnywhere) FVector BodySize=FVector(1);
    UPROPERTY(EditAnywhere) FVector BodyOffset=FVector(0,0,45);
    UPROPERTY(EditAnywhere) FVector StunnedBodyOffset=FVector::ZeroVector;
    UPROPERTY(EditAnywhere, Category="Aquatic Patrol") bool bAquaticPatrol = false;
    UPROPERTY(EditAnywhere, Category="Aquatic Patrol") TSubclassOf<class UCameraShakeBase> UnderwaterImpactShake;
    UPROPERTY(EditAnywhere, Category="Roll") TObjectPtr<class UStaticMesh> StunStarMesh;
    UPROPERTY(EditAnywhere, Category="Roll", meta=(ClampMin="0")) float RollChargeMinDistance = 380.f;
    UPROPERTY(EditAnywhere, Category="Roll", meta=(ClampMin="0")) float RollChargeMaxDistance = 750.f;
    UPROPERTY(EditAnywhere, Category="Roll", meta=(ClampMin="0")) float RollChargeCooldown = 4.5f;
    UPROPERTY(EditAnywhere, Category="Roll", meta=(ClampMin="0")) float RollMeleeRange = 155.f;
    UPROPERTY(EditAnywhere, Category="Roll", meta=(ClampMin="0")) float RollMeleeCooldown = 1.5f;
    UPROPERTY(EditAnywhere, Category="Roll", meta=(ClampMin="0")) float RollMeleeDamageScale = .5f;
    UPROPERTY(EditAnywhere, Category="Roll", meta=(ClampMin="0")) float RollSoloStunSeconds = 3.f;
    UPROPERTY(EditAnywhere, Category="Roll", meta=(ClampMin="0")) float RollGroupStunSeconds = 2.5f;
    UPROPERTY(EditAnywhere, Category="Roll", meta=(ClampMin="0")) float RollPlatformProbeSeconds = 1.85f;
    UPROPERTY(EditAnywhere, Category="Roll", meta=(ClampMin="0")) float RollTargetIgnoreSeconds = 5.5f;
    UPROPERTY(EditAnywhere, Category="Burrow") TObjectPtr<class UStaticMesh> BurrowDustMesh;
    UPROPERTY(EditAnywhere, Category="Burrow") TObjectPtr<class UMaterialInterface> BurrowDustMaterial;
    UPROPERTY(EditAnywhere, Category="Burrow") TObjectPtr<class UMaterialInterface> RoomBurrowDustMaterial;
    UPROPERTY(EditDefaultsOnly, Category="Burrow") bool bSpawnAsRoomHatchling = false;
    UPROPERTY(EditAnywhere, Category="Burrow") FVector BurrowHitHalfExtent = FVector(45, 45, 110);
    UPROPERTY(EditDefaultsOnly, Category="Burrow") TObjectPtr<class USkeletalMesh> AdultWormMesh;
    UPROPERTY(EditDefaultsOnly, Category="Burrow") TObjectPtr<class USkeletalMesh> YoungWormMesh;
    UPROPERTY(EditDefaultsOnly, Category="Burrow") TObjectPtr<class UAnimSequence> WormTransition;
    UPROPERTY(EditDefaultsOnly, Category="Burrow") TObjectPtr<class UNiagaraSystem> WormHeatEffect;
    UPROPERTY(ReplicatedUsing=OnRep_Posture, BlueprintReadOnly, Category="Burrow") bool bIsTamed = false;
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Burrow") void SetWormTamed(bool bTamed);
    UPROPERTY(EditAnywhere, Category="Burrow") FJTSWormDeathPose BurrowDeathPose;
    UPROPERTY(EditAnywhere, Category="GridBUG") FVector GridBUGHitCenter = FVector(0, 0, 54);
    UPROPERTY(EditAnywhere, Category="GridBUG") FVector GridBUGHitHalfExtent = FVector(65, 65, 54);
    UPROPERTY(EditAnywhere, Category="GridBUG", meta=(ClampMin="1")) float GridBUGPatrolSpeed = 530.f;
    /** Optional local patrol loop for settlement sentries without a director route. */
    UPROPERTY(EditDefaultsOnly, Category="GridBUG") TArray<FVector> LocalPatrolPoints;
    UPROPERTY(EditAnywhere, Category="GridBUG", meta=(ClampMin="1")) float GridBUGLungeRange = 240.f;
    UPROPERTY(EditAnywhere, Category="GridBUG", meta=(ClampMin="0")) float GridBUGStunSeconds = .38f;
    void SetGridBUGRoute(TArray<FVector> Waypoints, const FVector& Facing, bool bAtStation);
    UFUNCTION(BlueprintPure, Category="GridBUG") bool IsAtGridBUGStation() const { return bAtGridBUGStation; }
    UPROPERTY(ReplicatedUsing=OnRep_Posture,BlueprintReadOnly) EJTSCreaturePosture Posture=EJTSCreaturePosture::Rest;
    UFUNCTION(BlueprintPure, Category="Roll") bool IsRollMeleeAttack() const { return Posture == EJTSCreaturePosture::Attack && bRollMelee; }
    bool Update(AJTSPlanetAnchor* Planet,float Dt);
    void ReleaseMite(const FVector& InitialVelocity);
    void BurstMite(bool bKilled);
    UPROPERTY(EditDefaultsOnly, Category="GlowMite") float LandingDelay = .55f;
    UPROPERTY(EditDefaultsOnly, Category="GlowMite") float MiteMeshYaw = 0;
    UPROPERTY(EditDefaultsOnly, Category="GlowMite") float FuseSeconds = .6f;
    UPROPERTY(EditDefaultsOnly, Category="GlowMite") float BlastRadius = 220;
    UPROPERTY(EditDefaultsOnly, Category="GlowMite") float CleanseRadius = 350;
    void RallyTo(AActor* Target, float Seconds);
    float DamageMultiplier() const;
    void RefreshPresentation();
    const UPrimitiveComponent* GetScannableBody() const;
    bool DisperseFlock();
    bool ConfigureRoomWorm(AJTSInteriorZone* Room, const FVector* EggExit = nullptr, AJTSRoomAmbushSettlement* Settlement = nullptr);
    bool IsExposedRoomWorm() const
    {
        return RoomWormMode != EJTSRoomWormMode::None && Posture == EJTSCreaturePosture::Attack
            && (RoomWormMode != EJTSRoomWormMode::Hatchling || bHatchlingSettled);
    }
    bool IsYoungRoomWorm() const { return RoomWormMode == EJTSRoomWormMode::Hatchling; }
    bool StartRoomAmbush(AJTSCharacter* Target, const UStaticMeshComponent& Surface);
    bool AllowsMovementAt(const FVector& Point) const;
protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
private:
    void SetPosture(EJTSCreaturePosture P,float Duration);
    UFUNCTION() void OnRep_Posture();
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Visual;
    UPROPERTY() TObjectPtr<class UMaterialInstanceDynamic> GridBUGMaterial;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Flock;
    double StateUntil=0,NextHit=0;
    FVector Home=FVector::ZeroVector,LockedHeading=FVector::ForwardVector;
    bool bInitialized=false,bAwake=false,bHit=false;
    TWeakObjectPtr<AActor> RallyTarget;
    double RallyUntil=0;
    double NextRallyStrike=0;
    void UpdateMite(AJTSPlanetSurfaceCreature& Creature, AJTSPlanetAnchor& Planet, float Dt);
    FVector FallVelocity = FVector::ZeroVector;
    FVector MiteContact = FVector::ZeroVector;
    void UpdateMantis(AJTSPlanetSurfaceCreature& Creature, float Dt);
    void UpdateRoll(AJTSPlanetSurfaceCreature& Creature, AJTSPlanetAnchor& Planet, UJTSMarsPerceptionSubsystem& Perception, float DeltaSeconds);
    void AdvanceRoll(AJTSPlanetSurfaceCreature& Creature, AJTSPlanetAnchor& Planet, float DeltaSeconds, float Speed, bool bCharging);
    void AdvanceRollMelee(AJTSPlanetSurfaceCreature& Creature, const FVector& Up, double Now);
    void ConfigureGridBUG(AJTSPlanetSurfaceCreature& Creature);
    void UpdateGridBUG(AJTSPlanetSurfaceCreature& Creature, AJTSPlanetAnchor& Planet, float DeltaSeconds);
    UFUNCTION() void OnGridBUGDamaged(float Current, float Maximum, float Amount, AActor* Causer);
    TArray<FVector> GridBUGRoute;
    FVector GridBUGFacing = FVector::ForwardVector;
    int32 GridBUGWaypoint = 0;
    UPROPERTY(Replicated) bool bAtGridBUGStation = false;
    static double RollPlayerHeight(const AJTSCharacter& Target, const FVector& Position, const FVector& Up);
    void UpdateFlock(AJTSPlanetSurfaceCreature& Creature, AJTSPlanetAnchor& Planet, UJTSMarsPerceptionSubsystem& Perception, float DeltaSeconds);
    void UpdateIceAmbush(AJTSPlanetSurfaceCreature& Creature, UJTSMarsPerceptionSubsystem& Perception, float DeltaSeconds);
    void UpdateBurrowBite(AJTSPlanetSurfaceCreature& Creature, AJTSPlanetAnchor& Planet, UJTSMarsPerceptionSubsystem& Perception);
    void CreateBurrowWarning();
    void UpdateBurrowPose();
    void UpdateRoomWorm(AJTSPlanetSurfaceCreature& Creature, float DeltaSeconds);
    void UpdateRoomWormPose();
    bool PrepareRoomBurrowWarning();
    void UpdateHatchlingIdle(AJTSPlanetSurfaceCreature& Creature, const AJTSInteriorZone& Room, double Now, float DeltaSeconds);
    double GetBurrowTime() const;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> BurrowWarning;
    UPROPERTY() TObjectPtr<UBoxComponent> BurrowHitBox;
    TWeakObjectPtr<AJTSWindrowTurner> LockedTurner;
    TWeakObjectPtr<AJTSWindrowTurner> BittenTurner;
    TWeakObjectPtr<AJTSCharacter> BurrowTarget;
    UPROPERTY(Replicated) double BurrowAttackStarted = 0;
    UPROPERTY(ReplicatedUsing=OnRep_Posture) EJTSRoomWormMode RoomWormMode = EJTSRoomWormMode::None;
    // Each plane stores a world-space unit axis and its cutoff, relative to the warning origin.
    UPROPERTY(ReplicatedUsing=OnRep_Posture) TArray<FVector4> RoomBurrowPlanes;
    UPROPERTY(Transient) TObjectPtr<class UMaterialInstanceDynamic> RoomBurrowDust;
    UPROPERTY(Replicated) double RoomWormBiteAt = -10.;
    UPROPERTY(Replicated) double RoomWormDiveAt = 0.;
    TWeakObjectPtr<AJTSInteriorZone> WormRoom;
    TWeakObjectPtr<AJTSRoomAmbushSettlement> WormSettlement;
    FVector EmergencePoint = FVector::ZeroVector;
    double LostRoomTargetAt = -1.;
    double NextHatchlingSense = 0.;
    double NextHatchlingRoam = 0.;
    FVector HatchlingStart = FVector::ZeroVector;
    FVector HatchlingRoamGoal = FVector::ZeroVector;
    bool bHatchlingSettled = false;
    FTimerHandle BurrowPoseTimer;
    UPROPERTY(ReplicatedUsing=OnRep_Posture) double WormTransitionStart = -10.;
    UPROPERTY(Transient) TObjectPtr<class UNiagaraComponent> WormSteam;
    void UpdateThermalWorm();
    double WormProgress() const;
    TWeakObjectPtr<USkeletalMeshComponent> BurrowDeathVisual;
    bool bBurrowDeathPlaying = false;
    TMap<TWeakObjectPtr<AJTSCharacter>, double> BurrowContactCooldowns;
    double NextBurrowSense = 0;
    FVector RollPatrolGoal = FVector::ZeroVector;
    FVector RollPatrolSample = FVector::ZeroVector;
    double NextRollPatrolCheck = 0;
    bool bHasRollPatrolGoal = false;
    UPROPERTY(Replicated) bool bBurrowSweep = false;
    bool bNextBurrowSweep = false;
    TWeakObjectPtr<AJTSIcePoolGrid> IcePool;
    int32 IceBreachCell = INDEX_NONE;
    double NextIceSense = 0;
    void UpdateIcePatrol(AJTSPlanetSurfaceCreature& Creature, UJTSMarsPerceptionSubsystem& Perception, float DeltaSeconds);
    void UpdateAquaticPatrol(AJTSPlanetSurfaceCreature& Creature, AJTSIcePoolGrid& Pool,
        UJTSMarsPerceptionSubsystem& Perception, float DeltaSeconds);
    TWeakObjectPtr<AJTSCharacter> IcePursuitTarget;
    UPROPERTY(Transient) TObjectPtr<class UMaterialInstanceDynamic> AquaticGillLamp;
    void UpdateStunEffect();
    void UpdateRollVisual();
    void StunRoller();
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> StunStars;
    FTimerHandle StunEffectTimer;
    FTimerHandle RollVisualTimer;
    FVector LastRollVisualPosition = FVector::ZeroVector;
    double RollVisualAngle = 0;
    void SetObscuredPlayer(AJTSCharacter* Character);
    void ReformFlock();
    UFUNCTION() void OnRep_ObscuredPlayer();
    UPROPERTY(ReplicatedUsing=OnRep_ObscuredPlayer) TObjectPtr<AJTSCharacter> ObscuredPlayer;
    TWeakObjectPtr<AJTSCharacter> RollTarget;
    struct FRollIgnoredPlayer { double Until; bool bElevated; };
    TMap<TWeakObjectPtr<AJTSCharacter>, FRollIgnoredPlayer> RollIgnoredPlayers;
    FVector RollAvoidPoint = FVector::ZeroVector;
    FVector RollApproachSample = FVector::ZeroVector;
    double RollAvoidUntil = 0;
    double RollProbeStarted = -1;
    double NextRollApproachCheck = 0;
    bool bRollApproachBlocked = false;
    UPROPERTY(ReplicatedUsing=OnRep_Posture) bool bRollMelee = false;
    UPROPERTY(Replicated) double RollMeleeStartedAt = 0;
    double NextRollMelee = 0;
    double NextRollCharge = 0;
    double RollChargeStarted = 0;
    float RollDistance = 0;
    bool bRollWindingUp = false;
    double GreenhouseLitSince = -1;
    double LastFlockTargetTime = -10;
    FVector LastFlockTarget = FVector::ZeroVector;
    TWeakObjectPtr<AJTSInteriorZone> FlockRoom;
    FTimerHandle ReformTimer;
};
