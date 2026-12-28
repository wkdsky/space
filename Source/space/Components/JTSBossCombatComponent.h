#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "JTSBossCombatComponent.generated.h"

class AJTSPlanetBoss;
class AJTSPlanetAnchor;
class AJTSInteriorZone;
class APawn;
class UAnimSequence;

UENUM(BlueprintType)
enum class EJTSBossAction : uint8
{
	Emerge, Idle, Walk, Slam, Sweep, Charge, Leap, Stagger, Death, TurnLeft, TurnRight, IdleDormant,
	ScissorSweep, LightningWhip, CryoBlast, BroodSpawn, Phase2Transform, ChainVortex, CrossCombo, CrystalRain, AnchorSlingshot,
	Bite, ClawSwipe
};

USTRUCT(BlueprintType)
struct FJTSBossAttack
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere) float Windup = 1.1f;
	UPROPERTY(EditAnywhere) float Active = .3f;
	UPROPERTY(EditAnywhere) float Recovery = 1.3f;
	UPROPERTY(EditAnywhere) float Damage = 2;
	UPROPERTY(EditAnywhere) float Reach = 520;
	UPROPERTY(EditAnywhere) float Radius = 250;
	UPROPERTY(EditAnywhere) float ArcDegrees = 130;
	UPROPERTY(EditAnywhere) float Cooldown = 5;
	float Duration() const { return FMath::Max(.1f, Windup + Active + Recovery); }
};

/** Server owns decisions, locked attack intent, active damage windows and traversal. */
UCLASS(ClassGroup=(Combat), meta=(BlueprintSpawnableComponent))
class SPACE_API UJTSBossCombatComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UJTSBossCombatComponent();
	void Initialize(AJTSPlanetAnchor* InPlanet, AJTSInteriorZone* InArenaZone, bool bStartDormant = false);
	void Wake();
	void PlayScriptedAction(EJTSBossAction Clip, double Start, float Seconds);
	bool IsScripted() const { return ScriptedDuration > 0; }
	void ResetCombat();
	void OnPhaseChanged();
	bool IsEncounterActive() const { return bEncounterActive; }
	bool IsDormant() const { return Action == EJTSBossAction::IdleDormant; }
	bool UsesDormantIdle() const { return bDormantIdle; }
	bool IsInEncounterArea(const FVector& Point, float FallbackRadius) const;
	bool IsInsideMovementBounds(const FVector& Point) const;
	static bool IsLivingParticipant(const APawn* Pawn);
	AJTSInteriorZone* GetArenaZone() const { return ArenaZone; }
	float GetArenaInset() const;
	void Die();
	void ReactToDamage(float Damage);
    /** Enables vibration lures and impact staggers on level-authored hard surfaces. */
    UPROPERTY(EditDefaultsOnly, Category="Boss|Combat") FName HardSurfaceTag;
    void ApproachLure(AActor* Source);
    void HoldStagger(float Seconds);
    UPROPERTY(EditDefaultsOnly,Category="Boss|Combat") bool bStaggerOnChargeObstacle=false;
    UPROPERTY(EditDefaultsOnly,Category="Boss|Combat") float StaggerSeconds=.9f;
	/** Horizontal clearance from room edges for meshes that extend beyond the traversal probe. */
	UPROPERTY(EditDefaultsOnly, Category="Boss|Combat", meta=(ClampMin="0")) float ArenaBodyInset = 0;
	UPROPERTY(EditDefaultsOnly, Category="Boss|Combat", meta=(ClampMin="0.1")) float ChargeObstacleStaggerSeconds = 6;
	UFUNCTION(BlueprintPure) EJTSBossAction GetAction() const { return Action; }
	UFUNCTION(BlueprintPure) float GetActionElapsed() const;
	float GetActionDuration() const;
	double GetActionStart() const { return ActionStart; }
	const FVector& GetAttackAim() const { return AttackAim; }
	const FVector& GetSecondAim() const { return SecondAim; }
	/** Opt-in for rigs with ground-contact attacks. Other encounters retain their existing selector. */
	UPROPERTY(EditDefaultsOnly, Category="Boss|Contact") bool bPhysicalMoveset = false;
	UPROPERTY(EditDefaultsOnly, Category="Boss|Contact") TObjectPtr<UAnimSequence> LeftSwipe;
	UPROPERTY(EditDefaultsOnly, Category="Boss|Contact") FVector2D SlamLeft;
	UPROPERTY(EditDefaultsOnly, Category="Boss|Contact") FVector2D SlamRight;
	UPROPERTY(EditDefaultsOnly, Category="Boss|Contact") float ChargeContact = 150;
	UPROPERTY(EditDefaultsOnly, Category="Boss|Contact") float SwipeStartDegrees = 0;
	bool IsLeftSwipe() const;
	void InterruptBrood();
	bool IsVulnerable() const;
	bool IsDamageable() const;
	AJTSPlanetAnchor* GetPlanet() const { return Planet; }
	UPROPERTY(EditDefaultsOnly, Category="Boss|Combat") TMap<EJTSBossAction, FJTSBossAttack> Attacks;
	UPROPERTY(EditDefaultsOnly, Category="Boss|Combat") TMap<EJTSBossAction, TObjectPtr<class USoundBase>> ScriptedCues;
	UPROPERTY(EditDefaultsOnly, Category="Boss|Combat") float AggroRadius = 7500;
	UPROPERTY(EditDefaultsOnly, Category="Boss|Combat") float LeashRadius = 6500;
	UPROPERTY(EditDefaultsOnly, Category="Boss|Combat") float WalkSpeed = 190;
	UPROPERTY(EditDefaultsOnly, Category="Boss|Combat") float TurnSpeedDegrees = 72;
	UPROPERTY(EditDefaultsOnly, Category="Boss|Combat") float TurnAccelerationDegrees = 180;
	UPROPERTY(EditDefaultsOnly, Category="Boss|Combat") float ChargeSpeed = 1150;
	UPROPERTY(EditDefaultsOnly, Category="Boss|Combat") float LeapHeight = 420;
	UPROPERTY(EditDefaultsOnly, Category="Boss|Combat") float AttackPause = 1.5f;
	UPROPERTY(EditDefaultsOnly, Category="Boss|Combat") float EmergenceDuration = 3;
	/** Zero disables damage-induced staggers. */
	UPROPERTY(EditDefaultsOnly, Category="Boss|Combat", meta=(ClampMin="0")) float StaggerThreshold = 90;
protected:
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
	UFUNCTION() void OnRep_Action();
	void Update();
	void BeginAction(EJTSBossAction NewAction);
	friend class FJTSPhysicalMovesTest;
	void ChooseAttack(APawn* Pawn);
	EJTSBossAction SelectPhysical(float Distance, float Front, float BodyRadius, double Time) const;
	void ApplyPhysical(float Phase, const FVector& PreviousLocation, const FJTSBossAttack& Attack);
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastContact(EJTSBossAction Move, FVector_NetQuantize10 Center, FVector_NetQuantizeNormal Normal, float Radius, bool bFirst);
	int32 RepeatCount = 0;
	float PreviousPhase = -1;
	FVector LastContact = FVector::ZeroVector;
	EJTSBossAction LastRanged = EJTSBossAction::Idle;
	APawn* FindTarget() const;
	float Face(const FVector& Point, float Dt);
	void Move(const FVector& Direction, float Speed, float Dt);
	void MoveLeap(float Progress);
	bool CanTarget(const APawn* Pawn) const;
	void ApplyAttack(float Phase, const FVector& PreviousLocation);
	double Now() const;
	UPROPERTY(ReplicatedUsing=OnRep_Action) EJTSBossAction Action = EJTSBossAction::Emerge;
	UPROPERTY(ReplicatedUsing=OnRep_Action) double ActionStart = 0;
	UPROPERTY(Replicated) FVector AttackAim = FVector::ZeroVector;
	UPROPERTY(ReplicatedUsing=OnRep_Action) FVector SecondAim = FVector::ZeroVector;
	UPROPERTY(Transient) TObjectPtr<class UJTSBossStasisCombatComponent> Stasis;
	UPROPERTY(Replicated) TObjectPtr<AJTSPlanetAnchor> Planet;
	UPROPERTY(Replicated) TObjectPtr<AJTSInteriorZone> ArenaZone;
	UPROPERTY(ReplicatedUsing=OnRep_Action) bool bEncounterActive = false;
	UPROPERTY(Replicated) bool bArenaBound = false;
	UPROPERTY(Replicated) bool bDormantIdle = false;
	UPROPERTY(ReplicatedUsing=OnRep_Action) float ActiveStaggerSeconds = 0;
	UPROPERTY(ReplicatedUsing=OnRep_Action) float ScriptedDuration = 0;
	TWeakObjectPtr<AJTSPlanetBoss> Boss;
	TWeakObjectPtr<AActor> Lure;
	double LureUntil = 0;
	TWeakObjectPtr<APawn> Target;
	FTransform Home = FTransform::Identity;
	FVector AttackOrigin = FVector::ZeroVector;
	FVector AttackForward = FVector::ForwardVector;
	FVector LastLeapGround = FVector::ZeroVector;
	TMap<EJTSBossAction, double> ReadyAt;
	TSet<TWeakObjectPtr<APawn>> HitPlayers;
	EJTSBossAction LastAttack = EJTSBossAction::Slam;
	double LastUpdate = 0;
	double NextDecision = 0;
	bool bObservingBrood = false;
	double NextStagger = 0;
	float StaggerDamage = 0;
	float TurnVelocity = 0;
	int32 ComboCount = 0;
	bool bImpactApplied = false;
	bool bTravelStopped = false;
	FTimerHandle UpdateTimer;
};
