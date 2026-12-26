#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"

#include "JTSHealthComponent.generated.h"

class AActor;
class AController;
class UDamageType;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FJTSOnHealthChanged, float, CurrentHealth, float, MaxHealth);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FJTSOnDamaged, float, CurrentHealth, float, MaxHealth, float, Damage, AActor*, DamageCauser);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FJTSOnDeath, AController*, InstigatorController, AActor*, DamageCauser);

/**
 * Reusable authoritative health state for gameplay actors. It also listens to UE's standard
 * TakeAnyDamage path, so weapons and environmental damage can share the same entry point.
 */
UCLASS(ClassGroup = (Combat), meta = (BlueprintSpawnableComponent))
class SPACE_API UJTSHealthComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UJTSHealthComponent();

	// Optional server rule after attack bonuses and defense, including direct ability damage.
	TDelegate<float(float)> FinalDamageFilter;
	float ApplyUnblockableDamage(float Damage, AActor* DamageCauser);

	UFUNCTION(BlueprintPure, Category = "Health")
	float GetHealth() const;

	UFUNCTION(BlueprintPure, Category = "Health")
	float GetMaxHealth() const;

	UFUNCTION(BlueprintPure, Category = "Health")
	float GetHealthNormalized() const;

	UFUNCTION(BlueprintPure, Category = "Health")
	bool IsDead() const;

	UFUNCTION(BlueprintPure, Category = "Health")
	bool IsInvulnerable() const { return bInvulnerable; }

	/** Server-owned damage immunity, shared by direct and standard UE damage paths. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Health")
	void SetInvulnerable(bool bEnabled);

	/** Applies authoritative damage and returns the health amount actually removed. */
	UFUNCTION(BlueprintCallable, Category = "Health")
	float ApplyDamage(float Damage, AController* InstigatorController, AActor* DamageCauser, bool bBypassArmor = false);

	/** Heals a living owner and returns the health amount actually restored. */
	UFUNCTION(BlueprintCallable, Category = "Health")
	float Heal(float Amount);

	/** Configures a spawn/default health pool. Dead actors are intentionally not revived by this function. */
	UFUNCTION(BlueprintCallable, Category = "Health")
	void SetMaxHealth(float NewMaxHealth, bool bFillHealth = true);

	/** Server-only combat damage reduction fraction, applied after authored armor. */
	void SetAbilityDefense(float Defense);

	/** Server-only restore path for an expedition snapshot. Normal gameplay must still use damage/heal. */
	void RestoreAuthoritativeHealth(float NewHealth);

	UPROPERTY(BlueprintAssignable, Category = "Health")
	FJTSOnHealthChanged OnHealthChanged;

	UPROPERTY(BlueprintAssignable, Category = "Health")
	FJTSOnDamaged OnDamaged;

	UPROPERTY(BlueprintAssignable, Category = "Health")
	FJTSOnDeath OnDeath;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	UFUNCTION()
	void HandleOwnerTakeAnyDamage(AActor* DamagedActor, float Damage, const UDamageType* DamageType, AController* InstigatedBy, AActor* DamageCauser);

	UFUNCTION()
	void OnRep_MaxHealth();

	UFUNCTION()
	void OnRep_CurrentHealth();

	UFUNCTION()
	void OnRep_IsDead();

	bool CanModifyHealth() const;
	float ApplyDamageInternal(float Damage, AController* InstigatorController, AActor* DamageCauser,
		bool bBypassArmor, bool bUnblockable);
	void BroadcastHealthChanged();
	void BroadcastDeathOnce(AController* InstigatorController, AActor* DamageCauser);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, ReplicatedUsing = OnRep_MaxHealth, Category = "Health", meta = (AllowPrivateAccess = "true", ClampMin = "0.0", UIMin = "0.0"))
	float MaxHealth = 100.0f;
	/** Armor is enemy configuration; corrosion removes at most 40 percentage points. */
	UPROPERTY(EditDefaultsOnly, Category="Health", meta=(ClampMin="0", ClampMax="0.8")) float ArmorDamageReduction = 0.0f;
	float AbilityDefense = 0.0f;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, ReplicatedUsing = OnRep_CurrentHealth, Category = "Health", meta = (AllowPrivateAccess = "true"))
	float CurrentHealth = 100.0f;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, ReplicatedUsing = OnRep_IsDead, Category = "Health", meta = (AllowPrivateAccess = "true"))
	bool bIsDead = false;

	UPROPERTY(Transient, Replicated)
	bool bInvulnerable = false;

	bool bDeathBroadcasted = false;
};
