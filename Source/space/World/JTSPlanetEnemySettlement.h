#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "space/World/JTSPopulationRecovery.h"
#include "JTSPlanetEnemySettlement.generated.h"

class AJTSPlanetAnchor;
class USphereComponent;

/** Level-authored settlement recipe. The active surface controller supplies its Planet at runtime. */
UCLASS(Blueprintable, Config=Game)
class SPACE_API AJTSPlanetEnemySettlement : public AActor
{
	GENERATED_BODY()

public:
	AJTSPlanetEnemySettlement();

	UFUNCTION(BlueprintCallable, Category = "Planet|Enemy Settlement")
	void Activate(AJTSPlanetAnchor* Planet, AActor* SurfaceController);
	UFUNCTION(BlueprintCallable, Category = "Planet|Enemy Settlement")
	virtual void Deactivate();
	UFUNCTION(BlueprintPure, Category = "Planet|Enemy Settlement")
	int32 GetSpawnedEnemyCount() const;
	void RallyLivingEnemies(AActor* Target, float Seconds);
	/** Used by a scatter recipe before activation; normal settlement spawning still validates every point. */
	void BindPatrolSuppression(UClass* PatrolClass, FName Flag)
    {
        if (EnemyClass.Get() != PatrolClass || bMaintainPopulation || SpawnAnchors.IsEmpty()
            || (!SuppressionFlag.IsNone() && SuppressionFlag != Flag)) return;
        SuppressionFlag = Flag;
        if (bActive && SpawnSlots.Num() == SpawnAnchors.Num()) UpdateAnchoredPopulation();
    }
    void SetInitialPopulation(int32 Count) { EnemyCount = FMath::Clamp(Count, 0, 512); }

protected:
	UPROPERTY(Config) TArray<FName> DisabledPopulationFlags;
	virtual AActor* SpawnSettlementEnemy(const FTransform& Pose, const FVector& Ground);
	virtual FVector GetSettlementLocation() const { return GetActorLocation(); }
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Override in a planet-specific Blueprint for daylight, biome or POI filters. */
	UFUNCTION(BlueprintNativeEvent, Category = "Planet|Enemy Settlement")
	bool AcceptSpawnPoint(FVector GroundPoint, AJTSPlanetAnchor* Planet) const;
	virtual bool AcceptSpawnPoint_Implementation(FVector GroundPoint, AJTSPlanetAnchor* Planet) const;

	/** Optional per-species presentation setup, after the Actor has been spawned. */
	UFUNCTION(BlueprintNativeEvent, Category = "Planet|Enemy Settlement")
	void ConfigureSpawnedEnemy(AActor* Enemy);
	virtual void ConfigureSpawnedEnemy_Implementation(AActor* Enemy);

	UPROPERTY(VisibleAnywhere, Category = "Planet|Enemy Settlement")
	TObjectPtr<USphereComponent> EditorRadius;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Planet|Enemy Settlement")
	TSubclassOf<AActor> EnemyClass;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Planet|Enemy Settlement", meta = (ClampMin = "0", ClampMax = "512"))
	int32 EnemyCount = 20;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Planet|Enemy Settlement", meta = (ClampMin = "0"))
	float SpawnRadius = 670.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Planet|Enemy Settlement", meta = (ClampMin = "0"))
	float MinimumSpacing = 95.0f;
	/** Optional server refill policy, authored per settlement in Blueprint or the level. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Planet|Enemy Settlement|Population")
	bool bMaintainPopulation = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Planet|Enemy Settlement|Population")
	FJTSPopulationRecoverySettings Recovery;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Planet|Enemy Settlement|Population", meta = (ClampMin = "0.25"))
	float RefillInterval = 1.0f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Planet|Enemy Settlement|Population", meta = (ClampMin = "1", ClampMax = "512"))
	int32 RefillBatchSize = 20;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Planet|Enemy Settlement|Population", meta = (ClampMin = "0"))
	float MinimumPlayerDistance = 0.0f;
	/** Optional persistent spawn sites. The first half remain active when ReductionFlag is set. */
	UPROPERTY(EditInstanceOnly, Category = "Planet|Enemy Settlement|Population")
	TArray<TObjectPtr<AActor>> SpawnAnchors;
	/** Water and air habitats can spawn directly at freely placed anchors. */
	UPROPERTY(EditInstanceOnly, Category="Planet|Enemy Settlement|Population")
	bool bUseAuthoredAnchorPose = false;
	UPROPERTY(EditAnywhere, Category = "Planet|Enemy Settlement|Population")
	FName ReductionFlag;
	/** Retires an anchored population after the expedition clears its source. */
	UPROPERTY(EditAnywhere, Category="Planet|Enemy Settlement|Population")
	FName SuppressionFlag;
	UPROPERTY(EditAnywhere, Category = "Planet|Enemy Settlement|Population", meta = (ClampMin = "0"))
	float IndividualRespawnDelay = 90.f;

	TArray<TWeakObjectPtr<AActor>> SpawnedEnemies;

private:
	void RefillPopulation();
	void SpawnMissingEnemies(int32 SpawnBudget, bool bReplenishing = false);
	void UpdateAnchoredPopulation();
	UFUNCTION() void RecordAnchorDeaths(AController* InstigatorController, AActor* Causer);
	struct FSpawnSlot
	{
		TWeakObjectPtr<AActor> Enemy;
		double ReadyAt = 0;
		bool bOccupied = false;
	};
	TArray<FSpawnSlot> SpawnSlots;
	int32 EnabledAnchorCount = INDEX_NONE;
	TWeakObjectPtr<AJTSPlanetAnchor> ActivePlanet;
	TWeakObjectPtr<AActor> ActiveSurfaceController;
	FVector SettlementCenter = FVector::ZeroVector;
	FTimerHandle RefillTimer;
	FJTSPopulationRecovery RecoveryState;
	bool bActive = false;
};
