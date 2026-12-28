#pragma once
#include "CoreMinimal.h"
#include "Camera/CameraShakeBase.h"
#include "Components/ActorComponent.h"
#include "JTSBossEmergenceFeedbackComponent.generated.h"
class APlayerCameraManager;

/** Small, rapid camera-local tremor. Uses Engine's shake blending and cancellation. */
UCLASS()
class SPACE_API UJTSGroundTremorPattern : public UCameraShakePattern
{
	GENERATED_BODY()
private:
	virtual void GetShakePatternInfoImpl(FCameraShakeInfo& Info) const override;
	virtual void StartShakePatternImpl(const FCameraShakePatternStartParams& Params) override;
	virtual void UpdateShakePatternImpl(const FCameraShakePatternUpdateParams& Params, FCameraShakePatternUpdateResult& Result) override;
	virtual bool IsFinishedImpl() const override { return !State.IsPlaying(); }
	virtual void StopShakePatternImpl(const FCameraShakePatternStopParams& Params) override { State.Stop(Params.bImmediately); }
	FCameraShakeState State;
};
UCLASS()
class SPACE_API UJTSGroundTremorShake : public UCameraShakeBase
{
	GENERATED_BODY()
public:
	UJTSGroundTremorShake(const FObjectInitializer& Initializer);
};

/** Local feedback only; the replicated combat action supplies the authoritative emergence clock. */
UCLASS(ClassGroup=(Presentation), meta=(BlueprintSpawnableComponent))
class SPACE_API UJTSBossEmergenceFeedbackComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UJTSBossEmergenceFeedbackComponent();
	/** Called again after initialization/replication; BeginPlay may precede the emergence clock. */
	void RefreshAction();
	void EmitContact(const FVector& Center, const FVector& Normal, float Reach, bool bFirst, bool bPreparation = false);
	UPROPERTY(EditDefaultsOnly, Category="Emergence") float Radius = 5000;
	UPROPERTY(EditDefaultsOnly, Category="Emergence") float MaximumHeight = 500;
	UPROPERTY(EditDefaultsOnly, Category="Emergence") TSubclassOf<UCameraShakeBase> ShakeClass;
	/** Opt-in surface effects, evaluated locally from the replicated action clock. */
	UPROPERTY(EditDefaultsOnly, Category="Surface Feedback") TObjectPtr<class UNiagaraSystem> ImpactDust;
	UPROPERTY(EditDefaultsOnly, Category="Surface Feedback") TObjectPtr<class UStaticMesh> ImpactStone;
	UPROPERTY(EditDefaultsOnly, Category="Surface Feedback") TArray<int32> MirrorSlots;
	UPROPERTY(EditDefaultsOnly, Category="Surface Feedback") TObjectPtr<class UStaticMesh> DustPlane;
	UPROPERTY(EditDefaultsOnly, Category="Surface Feedback") TObjectPtr<class UMaterialInterface> DustRing;
	UPROPERTY(EditDefaultsOnly, Category="Surface Feedback") TObjectPtr<class UMaterialInterface> LitChip;
protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
	friend class FJTSPhysicalMovesTest;
	struct FGroundBurst
	{
		FTransform Frame;
		float Start;
		float Radius;
		int32 Count;
		bool bRear;
	};
	TArray<FGroundBurst> Bursts;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> DustPatches;
	void UpdateContacts(float Age);
	void RefreshSurfaceFX();
	void UpdateSurfaceFX();
	void SampleEnvironment();
	void UpdateFeedback();
	UPROPERTY(Transient) TArray<TObjectPtr<class UMaterialInstanceDynamic>> Mirrors;
	UPROPERTY(Transient) TObjectPtr<class USceneCaptureComponentCube> Probe;
	UPROPERTY(Transient) TObjectPtr<class UInstancedStaticMeshComponent> Chips;
	UPROPERTY(Transient) TObjectPtr<class UStaticMeshComponent> Ring;
	UPROPERTY(Transient) TObjectPtr<class UMaterialInstanceDynamic> Plume;
	FTimerHandle SurfaceTimer;
	double LastStart = -1;
	int32 LastBurst = INDEX_NONE;
	void StopFeedback();
	TMap<TWeakObjectPtr<APlayerCameraManager>, TWeakObjectPtr<UCameraShakeBase>> Shakes;
	FTimerHandle FeedbackTimer;
};
