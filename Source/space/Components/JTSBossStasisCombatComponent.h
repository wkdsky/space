#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "space/Components/JTSBossCombatComponent.h"
#include "JTSBossStasisCombatComponent.generated.h"

class AJTSCharacter;
class AJTSPlanetSurfaceCreature;

USTRUCT()
struct FJTSStasisHazard
{
	GENERATED_BODY()
	UPROPERTY() FVector Start = FVector::ZeroVector;
	UPROPERTY() FVector End = FVector::ZeroVector;
	UPROPERTY() float HalfWidth = 0;
	UPROPERTY() double Expires = 0;
	bool Covers(const FVector& Ground) const;
};

/** A single replicated trajectory becomes a persistent ground field at ImpactTime. */
USTRUCT()
struct FJTSStasisCrystal
{
	GENERATED_BODY()
	UPROPERTY() FVector Launch = FVector::ZeroVector;
	UPROPERTY() FVector Ground = FVector::ZeroVector;
	UPROPERTY() double ImpactTime = 0;
	UPROPERTY() float Radius = 0;
};

/** Optional encounter rules. The owning combat component supplies the server clock and action loop. */
UCLASS(ClassGroup=(Combat), meta=(BlueprintSpawnableComponent))
class SPACE_API UJTSBossStasisCombatComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UJTSBossStasisCombatComponent();
	APawn* SelectTarget(const TMap<EJTSBossAction, double>& Cooldowns, double Now, const APawn* Current) const;
	bool CanSwipe(const APawn& Pawn, const TMap<EJTSBossAction, double>& Cooldowns, double Now) const;
	EJTSBossAction SelectAttack(const APawn& Pawn, const TMap<EJTSBossAction, double>& Cooldowns, double Now);
	float GetPause() const;
	FVector LockAttack(EJTSBossAction Action, APawn* Primary);
	void AdvanceAttack(EJTSBossAction Action, const FJTSBossAttack& Attack, float Elapsed);
	void UpdateHazards(double Now);
	void ClearEncounter();
	static constexpr float DeathSeconds = 4.f;
	static constexpr float FirstContact = .90f;
	static constexpr float SettleSeconds = 1.22f;
	float CollarReleaseTime() const;
	bool IsCollarDetached() const { return bCollarDetached; }
	void DetachCollar(const FTransform& Landing);
	const FTransform& GetCollarOrigin() const { return CollarOrigin; }
	const FTransform& GetCollarLanding() const { return CollarLanding; }
	bool IsPhaseTwo() const;
	float ResolveDamage(float Damage, float ZoneMultiplier, FName Bone) const;
	void HitPart(FName Bone, float AppliedDamage, const APawn* Attacker, const FHitResult* Hit, FVector Direction);
	float BodyScale() const;
	static constexpr float RuptureSeconds = 1.1f;
	static constexpr float FlinchSeconds = .18f;
	static bool IsMelee(EJTSBossAction Action)
	{
		return Action == EJTSBossAction::Bite || Action == EJTSBossAction::ClawSwipe;
	}
	static bool InMeleeShape(EJTSBossAction Action, const FJTSBossAttack& Attack, double Along, double Across);
	static constexpr float BiteCommitFraction = 460.f / 480.f;
	static constexpr float BiteHalfAngle = 55.f;
	void MiteBurst(AJTSPlanetSurfaceCreature* Source, bool bKilled, float Radius, float Damage);
	const TArray<FJTSStasisHazard>& GetHazards() const { return Hazards; }
	const TArray<FJTSStasisCrystal>& GetCrystals() const { return Crystals; }
	// Offsets from the first pull, in seconds. The arcs follow the baked chain tips.
	static constexpr float SweepDuration = 26.f / 30.f;
	static constexpr float RightSweepDelay = 34.f / 30.f;
	static constexpr float HatchInterval = .38f;
	static constexpr float BroodObservation = 1.3f;
	static constexpr float FollowupDelay = .8f;
	static constexpr float TransformSeconds = 3.5f;
	static constexpr float CrystalFlight = 1.f;
	static constexpr float FogSeconds = 5.f;
	static constexpr float SecondCutDelay = .58f;
	static constexpr float WaveSpeed = 900.f;
	static constexpr float WaveAngle = 29.f;
	static constexpr float WaveHalfWidth = 68.f;
	static constexpr float WaveRange = 1800.f;
	float SlingSweepRadius() const { return 600.f * BodyScale(); }
	float RuptureRadius() const { return 1050.f * BodyScale(); }
	static float AnchorThreshold(int32 Players) { return 85.f + 55.f * FMath::Clamp(Players - 1, 0, 3); }

	UPROPERTY(EditDefaultsOnly, Category="Stasis") TSubclassOf<AJTSPlanetSurfaceCreature> MiteClass;
	UPROPERTY(EditDefaultsOnly, Category="Stasis") TArray<FName> PouchSockets;
	UPROPERTY(EditDefaultsOnly, Category="Stasis") FName WaistSocket;
	UPROPERTY(EditDefaultsOnly, Category="Stasis") FName PillarTag;
	UPROPERTY(EditDefaultsOnly, Category="Stasis") float BroodInterruptDamage = 52.f;
	UPROPERTY(EditDefaultsOnly, Category="Stasis") float OverloadMultiplier = 1.6f;
	UPROPERTY(EditDefaultsOnly, Category="Stasis") float CrackSeconds = 4.f;
	UPROPERTY(EditDefaultsOnly, Category="Stasis") float CrackDPS = 6.f;
	UPROPERTY(EditDefaultsOnly, Category="Stasis") float FrostSeconds = 2.f;
	UPROPERTY(EditDefaultsOnly, Category="Stasis") float RuptureDamage = 2.75f;
	UPROPERTY(EditDefaultsOnly, Category="Stasis") float FrostSlow = .4f;
	UPROPERTY(EditDefaultsOnly, Category="Stasis") float FogDPS = 1.2f;

protected:
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	UFUNCTION() void OnRep_CollarDetached();
	UPROPERTY(Replicated) FTransform CollarOrigin;
	UPROPERTY(Replicated) FTransform CollarLanding;
	UPROPERTY(ReplicatedUsing=OnRep_CollarDetached) bool bCollarDetached = false;
	UFUNCTION() void OnRep_Hazards();
	UFUNCTION() void OnRep_Crystals();
	UFUNCTION(NetMulticast, Unreliable) void MulticastBiteImpact(AJTSCharacter* Victim);
	UFUNCTION(NetMulticast, Unreliable) void MulticastShellHit(FVector_NetQuantize10 Offset, FVector_NetQuantizeNormal Direction, double Start);
	double NextShellHit = 0;
	UFUNCTION(NetMulticast, Unreliable) void MulticastHatch(FName Socket);
	UFUNCTION(NetMulticast, Unreliable) void MulticastDeflect(FVector Contact, FVector Normal);
	UFUNCTION(NetMulticast, Reliable) void MulticastFinishSling(FVector Landing);
	UFUNCTION(NetMulticast, Unreliable) void MulticastPulse(FVector Ground, float Radius, bool bCleanse);
	TArray<AJTSCharacter*, TInlineAllocator<4>> Participants() const;
	FTimerHandle RuptureTimer;
	void RuptureRing();
	void Impact(EJTSBossAction Action, const FJTSBossAttack& Attack, const FVector& Aim);
	void Charge(const FJTSBossAttack& Attack, float ActiveTime, bool bSling = false);
	void Vortex(const FJTSBossAttack& Attack, float Time);
	void Combo(const FJTSBossAttack& Attack, float Time);
	void LaunchCrystals(const FJTSBossAttack& Attack);
	FVector FindAnchor() const;
	void FinishSling(const FJTSBossAttack& Attack);
	void SpawnMite();
	void Cleanse(const FVector& Point, float Radius);
	UPROPERTY(ReplicatedUsing=OnRep_Hazards) TArray<FJTSStasisHazard> Hazards;
	TArray<TWeakObjectPtr<AJTSPlanetSurfaceCreature>> Mites;
	UPROPERTY(ReplicatedUsing=OnRep_Crystals) TArray<FJTSStasisCrystal> Crystals;
	TMap<TWeakObjectPtr<AJTSCharacter>, double> NextPoison;
	TMap<TWeakObjectPtr<AJTSCharacter>, uint8> SweepContacts;
	int32 BroodCount = 0;
	float NextHatch = 0.f;
	FVector PendingPillarHit = FVector::ZeroVector;
	FVector PendingAnchor = FVector::ZeroVector;
	float LastActiveTime = 0;
	float InterruptThreshold = 0;
	float SlingDistance = 0;
	TMap<TWeakObjectPtr<AJTSCharacter>, double> FrostUntil;
	TMap<TWeakObjectPtr<AJTSCharacter>, double> NextShock;
	TSet<TWeakObjectPtr<AJTSCharacter>> Slowed;
	TSet<TWeakObjectPtr<AJTSCharacter>> Charged;
	TWeakObjectPtr<const APawn> LastTarget;
	struct FPressure { double Time = 0; float Damage = 0; };
	TMap<TWeakObjectPtr<const APawn>, FPressure> Pressure;
	int32 SocketIndex = 0;
	int32 ImpactCount = 0;
	float InterruptDamage = 0;
	float Travel = 0;
	bool bStopped = false;
};
