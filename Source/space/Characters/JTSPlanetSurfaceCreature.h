#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "space/Interaction/JTSMeleeTarget.h"
#include "space/World/JTSPlanetSettlementEnemy.h"
#include "space/Systems/JTSReplicatedMotionBuffer.h"
#include "space/Interaction/IInteractable.h"
#include "space/Items/JTSItemTypes.h"
#include "JTSPlanetSurfaceCreature.generated.h"

class AJTSPlanetAnchor;
class AJTSPlanetEcologyHabitat;
class UJTSHealthComponent;
class UJTSExperienceRewardComponent;
class UJTSCreatureTacticsComponent;
class UJTSPlanetSurfaceSteeringComponent;
class USphereComponent;
class UBoxComponent;
class UPrimitiveComponent;
class USkeletalMeshComponent;
class UAnimSequence;
class UJTSMirrorDefenseComponent;
class AJTSWorldPickupActor;
class UJTSMarsRobotMotionComponent;
struct FJTSRobotSetup;

UENUM(BlueprintType)
enum class EJTSForagerState : uint8
{
	Idle, Walk, Feed, Startle, Flee, Burrow, Hidden, Emerge, Attack, Hit, Dead, Reflect, MirrorRetract, MirrorPause,
	Bask, Forage, FlipRecover, TurnLeft, TurnRight, SurfaceProbe, CrackDash, ClingBite, Gather, Carry,
	FeedColony, Repair, Guard, ChargeWindup, Charge, ClampHold, Recover, Stagger, FeedFromWorker, Warn, Brace
};

UENUM(BlueprintType)
enum class EJTSMoonRole : uint8
{
	None, Skimmer, Riftlip, Worker, Soldier
};

UENUM()
enum class EJTSMoonContact : uint8 { Dust, Glare, Pulse, Impact };

/** Small server-owned surface animal. Species, assets and tuning are Blueprint configuration. */
UCLASS(Blueprintable)
class SPACE_API AJTSPlanetSurfaceCreature : public AActor, public IJTSPlanetSettlementEnemy, public IJTSMeleeTarget, public IInteractable
{
	GENERATED_BODY()
	friend struct FJTSMoonTactics;
	friend struct FJTSMoonCrowd;
    friend class UJTSNoctisAdds;
    friend class UJTSCreatureTacticsComponent;
    friend class UJTSMarsRobotMotionComponent;
public:
	AJTSPlanetSurfaceCreature();
	UJTSMarsRobotMotionComponent* InstallMarsRobot(const FJTSRobotSetup& Setup);
	UJTSMarsRobotMotionComponent* GetMarsRobot() const { return MarsRobot; }
    virtual float TakeDamage(float Damage,const FDamageEvent& Event,AController* Controller,AActor* Causer) override;
	virtual bool InitializeForSettlement_Implementation(AJTSPlanetAnchor* Planet, FVector HomeLocation, FVector GroundLocation) override;
	virtual void OnSettlementAttackStarted_Implementation() override;
	virtual void OnSettlementForceImpact_Implementation(FVector Direction, float Speed) override;
	void SetHabitat(AJTSPlanetEcologyHabitat* InHabitat, const FVector& RefugeLocation);
	void SetFeedingTarget(AActor* Target);
	bool BelongsToRefuge(const AJTSPlanetEcologyHabitat* RefugeOwner) const;
    bool CanBeCarriedByWind(const AJTSPlanetAnchor* Planet) const;
    void SetWindCarried(bool bCarried,float ImmunitySeconds=0);
	bool IsAlive() const;
	float GetAttackDamage() const { return AttackDamage; }
	FName GetSpecimenId() const { return SpecimenId; }
	struct FJTSMoonTactics* MoonTactics() const { return Lunar.Get(); }
	bool UsesLunarMirror() const { return MoonRole == EJTSMoonRole::Skimmer; }
	EJTSForagerState Activity() const { return State; }
	/** Active mirror defence uses the creature leash or the larger mouth-centred alarm. */
	void GetMirrorThreatArea(FVector& Origin, float& Radius) const;
	UFUNCTION(BlueprintCallable, Category="Creature|Defense") void BeginEntranceEmergence(const FTransform& MouthPose, const FVector& ExitPoint);
	UFUNCTION(BlueprintCallable, Category="Creature|Defense") void DefendEntrance(APawn* Target, const FVector& Origin, float Leash, int32 Slot = 0, int32 CohortSize = 1);
	UFUNCTION(BlueprintCallable, Category="Creature|Defense") void ReturnFromEntranceDefense(bool bEntranceDestroyed);
	void ShelterInColony();
	void LeaveColony(const FTransform& MouthPose, const FVector& ExitPoint);
	void RecallToColony(const FVector& Entrance);
	bool IsShelteringInColony() const { return bColonySheltered; }
	bool IsInsideColony() const { return bColonySheltered && State == EJTSForagerState::Hidden; }

	virtual bool CanReceiveMeleeHit_Implementation(APawn* AttackingPawn) const override;
	virtual void ReceiveMeleeHit_Implementation(APawn* AttackingPawn, EJTSMeleeAttackType AttackType) override;
	virtual FText GetMeleeTargetDisplayName_Implementation() const override;
	virtual FText GetMeleeTargetPrompt_Implementation(APawn* AttackingPawn) const override;
	virtual FVector GetMeleeTargetAnchorWorldLocation_Implementation() const override;
	virtual bool CanInteract_Implementation(APawn* Pawn) const override;
	virtual FText GetInteractionLabel_Implementation() const override;
	virtual FText GetInteractionPrompt_Implementation(APawn* Pawn) const override;
	virtual void Interact_Implementation(APawn* Pawn) override;
	FVector GetCorpseInteractionLocation() const;
	bool GetHandScanSample(FJTSItemInstance& OutSample, const UPrimitiveComponent*& OutVisual) const;
	/** A dead animal already resting in the scan zone uses the same original-mesh pickup as a carried drop. */
	AJTSWorldPickupActor* ReleaseCorpseForAnalysis(const FTransform& GroundFrame);
	virtual void Tick(float DeltaSeconds) override;
protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void OnRep_ReplicatedMovement() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Creature") TObjectPtr<USphereComponent> Body;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Creature") TObjectPtr<USkeletalMeshComponent> Mesh;
	/** Optional bone-following damage body. Species dimensions remain Blueprint configuration. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Creature|Combat") TObjectPtr<UBoxComponent> CombatBody;
	UPROPERTY(EditDefaultsOnly, Category="Creature|Combat") FName CombatBodyBone;
	/** Centre and half extents in the mesh reference pose, before the selected bone moves. */
	UPROPERTY(EditDefaultsOnly, Category="Creature|Combat") FVector CombatBodyCenter = FVector(0,0,10);
	UPROPERTY(EditDefaultsOnly, Category="Creature|Combat", meta=(ClampMin="1")) FVector CombatBodyHalfExtent = FVector(25,20,9);
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Creature") TObjectPtr<UJTSHealthComponent> Health;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Creature") TObjectPtr<UJTSExperienceRewardComponent> ExperienceReward;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Creature") TObjectPtr<UJTSCreatureTacticsComponent> CreatureTactics;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Creature") TObjectPtr<UJTSPlanetSurfaceSteeringComponent> Steering;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Creature") TObjectPtr<UJTSMirrorDefenseComponent> MirrorDefense;
	UPROPERTY(EditDefaultsOnly, Category="Creature") FText DisplayName;
	/** Stable species identity is authored per Blueprint, independent of body scale. */
	UPROPERTY(EditDefaultsOnly, Category="Creature|Analysis") FName SpecimenId;
	UPROPERTY(EditDefaultsOnly, Category="Creature|Analysis", meta=(ClampMin="60")) float CorpseRetentionSeconds=1800;
	UPROPERTY(Replicated) FJTSItemInstance CorpseSample;
	UPROPERTY(EditDefaultsOnly, Replicated, Category="Creature|Analysis") EJTSCreatureLifeStage LifeStage = EJTSCreatureLifeStage::Adult;
	bool bCorpseCollected=false;
	UPROPERTY(EditDefaultsOnly, Category="Creature|Appearance", meta=(ClampMin="0.1")) float BodyScale = 1;
	UPROPERTY(EditDefaultsOnly, Category="Creature|Motion", meta=(ClampMin="1")) float WalkSpeed = 65;
	UPROPERTY(EditDefaultsOnly, Category="Creature|Motion", meta=(ClampMin="1")) float FleeSpeed = 210;
	UPROPERTY(EditDefaultsOnly, Category="Creature|Behavior", meta=(ClampMin="0")) float RoamRadius = 1400;
	UPROPERTY(EditDefaultsOnly, Category="Creature|Behavior", meta=(ClampMin="0")) float StartleDistance = 450;
	/** Start the dive at the entrance lip, before the body reaches the mouth's origin. */
	UPROPERTY(EditDefaultsOnly, Category="Creature|Behavior", meta=(ClampMin="1")) float RefugeEntryDistance = 110;
	UPROPERTY(EditDefaultsOnly, Category="Creature|Behavior", meta=(ClampMin="1")) float HomeArrivalDistance = 120;
	UPROPERTY(EditDefaultsOnly, Category="Creature|Behavior") bool bDefendsNest = false;
	UPROPERTY(EditDefaultsOnly, Category="Creature|Behavior") bool bRetaliates = false;
	UPROPERTY(EditDefaultsOnly, Category="Creature|Behavior") bool bRepairsRefuge = false;
	UPROPERTY(EditDefaultsOnly, Category="Creature|Behavior", meta=(ClampMin="0")) float AttackDamage = 6;
	UPROPERTY(EditDefaultsOnly, Category="Creature|Behavior", meta=(ClampMin="1")) float AttackReach = 100;
	UPROPERTY(EditDefaultsOnly, Category="Creature|Behavior", meta=(ClampMin="0.1")) float AttackInterval = 1.8f;
	UPROPERTY(EditDefaultsOnly, Category="Creature|Behavior", meta=(ClampMin="0")) float LeashRadius = 1800;
	UPROPERTY(EditDefaultsOnly, Category="Creature|Animation") TMap<EJTSForagerState, TObjectPtr<UAnimSequence>> Animations;
	UPROPERTY(EditDefaultsOnly, Category="Creature|Animation") TMap<EJTSForagerState, float> AnimationPlayRates;
	UPROPERTY(ReplicatedUsing=OnRep_State, VisibleInstanceOnly, BlueprintReadOnly, Category="Creature") EJTSForagerState State = EJTSForagerState::Idle;
	UPROPERTY(EditDefaultsOnly, Category="Creature|Moon") EJTSMoonRole MoonRole = EJTSMoonRole::None;
	UPROPERTY(EditDefaultsOnly, Category="Creature|Moon") TObjectPtr<class UStaticMesh> CargoMesh;
	UPROPERTY(EditDefaultsOnly, Category="Creature|Moon") TObjectPtr<class UNiagaraSystem> ContactDust;
	UPROPERTY(Replicated, VisibleInstanceOnly, Category="Creature|Moon") TObjectPtr<AActor> MoonTarget;
	UPROPERTY(Replicated, VisibleInstanceOnly, Category="Creature|Moon") float MoonActionStart = 0;
	UPROPERTY(EditDefaultsOnly, Category="Creature|Moon") FName CargoSocket;
	UPROPERTY(EditDefaultsOnly, Category="Creature|Moon") FVector CargoOffset = FVector::ZeroVector;
	UPROPERTY(EditDefaultsOnly, Category="Creature|Moon") TObjectPtr<class UMaterialInterface> CargoMaterial;
private:
	TSharedPtr<struct FJTSMoonTactics> Lunar;
	UPROPERTY(Transient) TObjectPtr<class UStaticMeshComponent> Cargo;
	UFUNCTION(NetMulticast, Unreliable) void MulticastContact(EJTSMoonContact Effect);
	UPROPERTY(EditDefaultsOnly, Category="Creature|Moon") TObjectPtr<class UStaticMesh> WavePlane;
	UPROPERTY(EditDefaultsOnly, Category="Creature|Moon") TObjectPtr<class UMaterialInterface> WaveMaterial;
	double LastMoonImpact = -1;
	friend class UJTSReflectorSkeletalMeshComponent;
	void ApplyMoonStrikePose(TArray<FTransform>& Pose) const;
	FRotator PreStagger = FRotator::ZeroRotator;
	bool bTilted = false;
	void PresentMoonActivity();
	UPROPERTY(Transient) TObjectPtr<UJTSMarsRobotMotionComponent> MarsRobot;
	bool UpdateEntranceDefense(double Now, float Dt);
	void UpdateMeleePursuit(APawn* Target, double Now, float Dt, int32 Slot = 0, int32 CohortSize = 1);
	bool UpdateMirrorPosture(double Now, APawn* Target);
	APawn* FindMirrorAggressor();
	void UpdateBehavior();
	void SetState(EJTSForagerState NewState, float Duration);
	bool MoveTowards(const FVector& Destination, float Speed, float DeltaSeconds);
	bool AdvanceMovement(const FVector& Destination, float Speed, float DeltaSeconds);
	APawn* FindThreat() const;
	void ChooseNextActivity();
	UFUNCTION() void OnRep_State();
	UFUNCTION() void OnDamaged(float Current, float Maximum, float Damage, AActor* Causer);
	UFUNCTION() void OnDied(AController* InstigatorController, AActor* Causer);
	UFUNCTION() void OnFeedingTargetDestroyed(AActor* Target);
	TWeakObjectPtr<AJTSPlanetAnchor> ActivePlanet;
	UPROPERTY(VisibleInstanceOnly, Category="Creature|Behavior") TWeakObjectPtr<AJTSPlanetEcologyHabitat> Habitat;
	TWeakObjectPtr<APawn> Aggressor;
	TArray<TWeakObjectPtr<APawn>> MirrorAggressors;
	UPROPERTY(VisibleInstanceOnly, Category="Creature|Behavior") TWeakObjectPtr<AActor> FeedingTarget;
	bool bReturningFromFeeding = false;
	UPROPERTY(VisibleInstanceOnly, Category="Creature|Behavior") TWeakObjectPtr<AActor> RefugeActor;
	TWeakObjectPtr<APawn> EntranceDefenseTarget;
	FVector EntranceDefenseOrigin = FVector::ZeroVector;
	FVector EntranceDefenseForward = FVector::ForwardVector;
	float MirrorGuardBlockedTime = 0;
	float EntranceDefenseLeash = 1800;
	bool bEntranceDefense = false;
	bool bColonyResident = false;
	bool bColonySheltered = false;
	bool bReturningFromDefense = false;
	bool bMirrorRetaliation = false;
	double DefenseReturnAfter = 0;
	FVector MovementGoal = FVector::ZeroVector;
	float MovementSpeed = 0;
    bool bWindCarried=false;
    double WindImmuneUntil=0;
	bool bMovementBlocked = false;
	bool bTemporaryEntranceDefender = false;
	bool bDestroyAfterDefense = false;
	bool bExitingEntrance = false;
	FVector EntranceExitPoint = FVector::ZeroVector;
	int32 DefenseSlot = 0;
	int32 DefenseCohortSize = 1;
	FVector AggressionOrigin = FVector::ZeroVector;
	FVector Home = FVector::ZeroVector;
	UPROPERTY(VisibleInstanceOnly, Category="Creature|Behavior") FVector Refuge = FVector::ZeroVector;
	FVector Goal = FVector::ZeroVector;
	double StateEnd = 0;
	double NextAttack = 0;
	double LastUpdate = 0;
	FTimerHandle BehaviorTimer;
	FJTSReplicatedMotionBuffer MotionBuffer;
};
