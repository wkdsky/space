// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "space/Items/JTSItemTypes.h"

#include "JTSRangedWeaponComponent.generated.h"

class UJTSItemDefinition;
struct FJTSRangedWeaponStats;
struct FJTSResolvedWeaponStats;

/** Server-side memory of a weapon that is not currently held. */
struct FJTSStoredWeaponState
{
	int32 Ammo = 0;
	float Energy = 0.0f;
	float Stamp = 0.0f;
	bool bLocked = false;
};

/** Replicated state of the held weapon's magazine or energy bar. One instance per component, swapped when the held weapon changes. */
USTRUCT()
struct FJTSRangedRuntimeState
{
	GENERATED_BODY()

	UPROPERTY()
	int32 Ammo = 0;
	/** Server world time the reload began, or a negative value when not reloading. */
	UPROPERTY()
	float ReloadStartTime = -1.0f;
	UPROPERTY()
	float ReloadDuration = 0.0f;
	/** Energy at EnergyStamp; the live value is derived from it so the bar costs no per-frame replication. */
	UPROPERTY()
	float Energy = 0.0f;
	UPROPERTY()
	float EnergyStamp = 0.0f;
	/** Set when the bar ran dry; clears once it recharges past the resume threshold. */
	UPROPERTY()
	bool bEnergyLocked = false;
};

/**
 * Minimal server-authoritative hitscan path for item definitions with RangedWeapon capability.
 * Ammunition is intentionally infinite for the prototype; damage and mining work remain separate.
 */
UCLASS(ClassGroup = (Combat), meta = (BlueprintSpawnableComponent))
class SPACE_API UJTSRangedWeaponComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UJTSRangedWeaponComponent();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	/** Camera selects a target; the posed hand and physical muzzle still determine the shot. */
	UFUNCTION(BlueprintPure, Category = "Ranged|Aim")
	bool GetCameraAimPoint(FVector& OutPoint) const;
	/** Validated owner view intent, also shared by directed hand tools. */
	bool GetCameraRay(FVector& Origin, FVector& Direction) const;
	/** Current view travels with a reliable attack intent; the server validates the camera offset. */
	bool AcceptViewIntent(const FVector& EyeOffset, const FVector& Direction);
	void GetViewIntent(FVector& EyeOffset, FVector& Direction) const;

	UFUNCTION(BlueprintPure, Category = "Ranged")
	bool HasActiveRangedWeapon() const;

	UFUNCTION(BlueprintPure, Category = "Ranged|Aim")
	bool IsAiming() const { return bIsAiming && (HasActiveRangedWeapon() || IsEmptyHanded()) && CanUseWeapon(); }

	/** True while the owner is holding the fire button, including the local predicted hold. */
	UFUNCTION(BlueprintPure, Category = "Ranged")
	bool IsFireHeld() const { return bFireHeld; }
	bool IsFiring() const { return bFireHeld && bFiredDuringHold; }

	UFUNCTION(BlueprintPure, Category = "Ranged|Aim")
	float GetActiveAimFOV() const;

	UFUNCTION(BlueprintCallable, Category = "Ranged|Aim")
	void StartAim();

	UFUNCTION(BlueprintCallable, Category = "Ranged|Aim")
	void StopAim();
	/** Clears held fire and ADS on each local copy when the character grips a wall. */
	void CancelForClimb();

	UFUNCTION(BlueprintCallable, Category = "Ranged")
	void StartFire();

	UFUNCTION(BlueprintCallable, Category = "Ranged")
	void StopFire();

	UFUNCTION(Server, Reliable)
	void ServerStartFire(FVector_NetQuantize10 EyeOffset, FVector_NetQuantizeNormal Direction);

	UFUNCTION(Server, Reliable)
	void ServerStopFire();

	UFUNCTION(Server, Reliable)
	void ServerStartAim(FVector_NetQuantize10 EyeOffset, FVector_NetQuantizeNormal Direction);

	UFUNCTION(Server, Reliable)
	void ServerStopAim();

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastShotTrace(FVector_NetQuantize MuzzleStart, FVector_NetQuantize TraceEnd,
		FVector_NetQuantizeNormal ImpactNormal, EJTSItemId ShotItem, bool bHitSomething, bool bDamageableHit,
		bool bCritical);

	UFUNCTION(Client, Unreliable)
	void ClientConfirmRangedHit(bool bCritical);

	/** Manual reload (Z; T also supported). Safe to call on any machine; the server decides. */
	UFUNCTION(BlueprintCallable, Category = "Ranged|Magazine")
	void RequestReload();

	UFUNCTION(Server, Reliable)
	void ServerReload();

	/** HUD queries. All are derived from replicated state and the held item, so they work on every machine. */
	UFUNCTION(BlueprintPure, Category = "Ranged|Magazine")
	bool UsesMagazine() const;
	UFUNCTION(BlueprintPure, Category = "Ranged|Magazine")
	int32 GetAmmo() const;
	UFUNCTION(BlueprintPure, Category = "Ranged|Magazine")
	int32 GetMagazineSize() const;
	UFUNCTION(BlueprintPure, Category = "Ranged|Magazine")
	bool IsReloading() const;
	/** 0 to 1 progress through the current reload. */
	UFUNCTION(BlueprintPure, Category = "Ranged|Magazine")
	float GetReloadProgress() const;

	UFUNCTION(BlueprintPure, Category = "Ranged|Energy")
	bool UsesEnergy() const;
	/** 0 to 1 fill of the energy bar. */
	UFUNCTION(BlueprintPure, Category = "Ranged|Energy")
	float GetEnergyFraction() const;
	/** True while the bar is still in the red zone after running dry; the weapon cannot fire. */
	UFUNCTION(BlueprintPure, Category = "Ranged|Energy")
	bool IsEnergyLocked() const;
	/** The fraction of the bar the lock lifts at, for drawing the red zone. */
	UFUNCTION(BlueprintPure, Category = "Ranged|Energy")
	float GetEnergyResumeFraction() const;

	UFUNCTION(BlueprintPure, Category = "Ranged|Feedback")
	float GetReticleKickAlpha() const;

	UFUNCTION(BlueprintPure, Category = "Ranged|Feedback")
	bool HasRecentConfirmedHit() const;

	UFUNCTION(BlueprintPure, Category = "Ranged|Feedback")
	bool HasRecentConfirmedCriticalHit() const;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	UFUNCTION(Server, Unreliable)
	void ServerUpdateViewRay(FVector_NetQuantize10 EyeOffset, FVector_NetQuantizeNormal Direction);
	UPROPERTY(Replicated) FVector_NetQuantize10 AimCameraEyeOffset;
	UPROPERTY(Replicated) FVector_NetQuantizeNormal AimViewDirection;
	UPROPERTY(Replicated) bool bHasViewRay = false;
	double LastViewRaySendTime = -1.0;
	const UJTSItemDefinition* GetActiveRangedDefinition() const;
	bool IsEmptyHanded() const;
	bool CanUseWeapon() const;
	bool FireOnce();
	/** Plays the local trigger feedback unless one already played this interval. Returns whether it played. */
	bool PlayLocalShotFeedback(const UJTSItemDefinition* Definition);
	/** Owning-client prediction: plays feedback and spends the predicted round when the weapon is able to fire. */
	bool TryLocalShot(const UJTSItemDefinition* Definition);
	bool bFiredDuringHold = false;
	/** Repeats a held trigger at the active item's configured fire interval. */
	void ScheduleHeldFire(const UJTSItemDefinition* Definition);
	void ClearFireTimer();

	/** Loads the held weapon's remembered ammo/energy, parking the previous weapon's. Server only. */
	void SyncActiveWeapon();
	void BeginReload(const FJTSRangedWeaponStats& Stats);
	void FinishReload();
	float ServerNow() const;
	float CurrentEnergy(const FJTSRangedWeaponStats& Stats) const;
	bool CanShootNow(const FJTSRangedWeaponStats& Stats) const;
	UFUNCTION()
	void HandleInventoryChanged(int32 UsedSlots, int32 Capacity);
	UFUNCTION()
	void OnRep_Runtime();
	FJTSRangedWeaponStats ResolveActiveStats() const;

	/** One ray of a shot: damage, mining, pierce and chain. Returns the furthest point reached. */
	void FireRay(const FVector& Start, const FVector& Direction, const FJTSRangedWeaponStats& Stats,
		const UJTSItemDefinition* Definition, const FJTSResolvedWeaponStats& Upgrades, bool& bAnyDamageable, bool& bAnyCritical);
	void ApplyChain(const FVector& Origin, AActor* FirstTarget, float Damage, const FJTSRangedWeaponStats& Stats,
		EJTSItemId ShotItem);

	FTimerHandle AutomaticFireTimerHandle;
	FTimerHandle ReloadTimerHandle;
	FGuid TrackedInstanceId;
	TMap<FGuid, FJTSStoredWeaponState> ParkedStates;
	int32 PredictedAmmo = 0;
	UPROPERTY(Replicated)
	bool bFireHeld = false;
	bool bNextLeftServerShot = false;
	bool bNextLeftFeedbackShot = false;
	bool bDebugShotTraces = false;
	double NextFireTimeSeconds = 0.0;
	double NextLocalFeedbackTimeSeconds = 0.0;
	double LastLocalShotSeconds = -100.0;
	double LastConfirmedHitSeconds = -100.0;
	double LastConfirmedCriticalHitSeconds = -100.0;

	UPROPERTY(Replicated, VisibleInstanceOnly, BlueprintReadOnly, Category = "Ranged|Aim", meta = (AllowPrivateAccess = "true"))
	bool bIsAiming = false;

	UPROPERTY(ReplicatedUsing = OnRep_Runtime)
	FJTSRangedRuntimeState Runtime;
};
