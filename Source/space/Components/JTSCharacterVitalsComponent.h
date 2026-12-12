#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "space/Items/JTSItemTypes.h"
#include "JTSCharacterVitalsComponent.generated.h"

DECLARE_MULTICAST_DELEGATE_TwoParams(FJTSVitalsChanged, float, float);

UCLASS(ClassGroup = (Player))
class SPACE_API UJTSCharacterVitalsComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UJTSCharacterVitalsComponent();

	UFUNCTION(BlueprintPure, Category = "Vitals") float GetSatiety() const { return Satiety; }
	UFUNCTION(BlueprintPure, Category = "Vitals") float GetHydration() const { return Hydration; }
	UFUNCTION(BlueprintPure, Category = "Vitals") float GetHealthCapacityMultiplier() const;
	UFUNCTION(BlueprintPure, Category = "Vitals") bool IsHungry() const { return Satiety < 60.f; }
	UFUNCTION(BlueprintPure, Category = "Vitals") bool IsThirsty() const { return Hydration < 25.f; }
	UFUNCTION(BlueprintPure, Category = "Vitals") float GetNauseaPenalty() const;
	UFUNCTION(BlueprintPure, Category = "Vitals") bool CanConsumeSupply(EJTSItemId ItemId) const;
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Vitals") void Refill();

	bool TryConsumeSupply(EJTSItemId ItemId, EJTSCreatureLifeStage Stage = EJTSCreatureLifeStage::Adult);
	bool TryConsumeHeldSupply();
	void RestoreVitals(float SavedSatiety, float SavedHydration);
	uint8 GetNauseaSeverity() const { return NauseaSeverity; }
	void SetNauseaSeverity(uint8 Severity);
	float GetLocalDamagePulse() const;

	FJTSVitalsChanged OnVitalsChanged;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	UFUNCTION() void OnRep_Vitals();
	UFUNCTION() void HandleDamage(float CurrentHealth, float MaxHealth, float Damage, AActor* DamageCauser);
	UFUNCTION(Client, Unreliable) void ClientPlayDamagePulse(float FractionLost);
	void UpdateVitals();

	UPROPERTY(ReplicatedUsing = OnRep_Vitals) float Satiety = 100.0f;
	UPROPERTY(ReplicatedUsing = OnRep_Vitals) float Hydration = 100.0f;
	UPROPERTY(ReplicatedUsing = OnRep_Vitals) uint8 NauseaSeverity = 0;
	UPROPERTY(EditDefaultsOnly, Category = "Vitals", meta = (ClampMin = "0")) float SatietyDrainPerSecond = 0.055f;
	UPROPERTY(EditDefaultsOnly, Category = "Vitals", meta = (ClampMin = "0")) float HydrationDrainPerSecond = 0.083f;
	UPROPERTY(EditDefaultsOnly, Category = "Vitals", meta = (ClampMin = "1")) float SprintSatietyMultiplier = 1.4f;
	UPROPERTY(EditDefaultsOnly, Category = "Vitals", meta = (ClampMin = "1")) float SprintHydrationMultiplier = 1.5f;
	UPROPERTY(EditDefaultsOnly, Category = "Vitals", meta = (ClampMin = "0")) float OutOfCombatRegenDelay = 5.0f;
	UPROPERTY(EditDefaultsOnly, Category = "Vitals", meta = (ClampMin = "0")) float MaxRegenPerSecond = 1.0f;

	FTimerHandle VitalsTimer;
	double LastUpdateTime = 0.0;
	double LastDamageTime = -TNumericLimits<double>::Max();
	double LocalHitStart = 0.0;
	float LocalHitStartStrength = 0.f;
	float LocalHitPeak = 0.f;
};
