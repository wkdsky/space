#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/NetSerialization.h"
#include "JTSHandScannerComponent.generated.h"

class AJTSWorldPickupActor;
class AJTSPlanetSurfaceCreature;
class UProceduralMeshComponent;

USTRUCT(BlueprintType)
struct FJTSHandScanResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly) TObjectPtr<AJTSWorldPickupActor> Pickup;
	UPROPERTY(BlueprintReadOnly) TObjectPtr<AJTSPlanetSurfaceCreature> Creature;
	UPROPERTY(BlueprintReadOnly) float Coverage = 0.f;
	UPROPERTY(BlueprintReadOnly) bool bIdentified = false;
};

USTRUCT()
struct FJTSHandScanState
{
	GENERATED_BODY()

	UPROPERTY() double StartedAt = 0.;
	UPROPERTY() double FinishesAt = 0.;
	UPROPERTY() double FeedbackUntil = 0.;
	UPROPERTY() int32 IdentifiedCount = 0;
	UPROPERTY() int32 IncompleteCount = 0;
	UPROPERTY() bool bInterrupted = false;
	UPROPERTY() FVector_NetQuantizeNormal Aim = FVector::ForwardVector;
};

/** Runs a single authoritative handheld sweep and renders its replicated progress. */
UCLASS(ClassGroup=(Expedition), meta=(BlueprintSpawnableComponent))
class SPACE_API UJTSHandScannerComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UJTSHandScannerComponent();

	UFUNCTION(BlueprintCallable, Category="Hand Scanner")
	void RequestScan();

	UFUNCTION(BlueprintPure, Category="Hand Scanner")
	bool IsScanning() const { return Scan.FinishesAt > Scan.StartedAt; }

	UFUNCTION(BlueprintPure, Category="Hand Scanner")
	float GetProgress() const;

	UFUNCTION(BlueprintPure, Category="Hand Scanner")
	TArray<FJTSHandScanResult> GetLastScanResults() const { return LastScanResults; }

	bool CanUseScanner() const;
	bool CanScan() const;
	FVector GetAimPoint(FVector& Camera, const FVector& Direction) const;
	FVector GetReplicatedBeamDirection() const { return Scan.Aim; }
	FText GetFeedback() const;
	const TArray<TWeakObjectPtr<AActor>>& GetVisibleScanTargets() const { return VisibleScanTargets; }
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	struct FSweepFrame
	{
		FVector Camera;
		FVector CameraDirection;
		FTransform Beam;
		float EmitterHalfWidth = 0.f;
	};

	static constexpr int32 SamplesPerAxis = 5;
	static constexpr int32 SampleCount = SamplesPerAxis * SamplesPerAxis;
	static constexpr int32 MinimumCoveredSamples = SampleCount * 4 / 5;

	struct FCandidate
	{
		TWeakObjectPtr<AActor> Target;
		FGuid InstanceId;
		FVector LocalCenter = FVector::ZeroVector;
		TArray<FVector, TInlineAllocator<SampleCount>> LocalSamples;
		uint32 Covered = 0;
	};

	UFUNCTION(Server, Reliable)
	void ServerRequestScan(FVector_NetQuantize10 EyeOffset, FVector_NetQuantizeNormal Direction);

	UFUNCTION(Server, Reliable)
	void ServerCancelScan();

	UFUNCTION()
	void OnRep_Scan();

	double ServerTime() const;
	float SweepPitch(float Progress) const;
	bool BuildSweepFrame(FSweepFrame& Frame) const;
	void GatherCandidates(const FSweepFrame& Frame);
	void SampleSweep(const FSweepFrame& Frame, float FromPitch, float ToPitch);
	void FinishScan(bool bCompleted);
	void UpdateProjection(const FSweepFrame& Frame);

	UPROPERTY(EditDefaultsOnly, Category="Hand Scanner", meta=(ClampMin="1.0"))
	float RangeCm = 350.f;

	UPROPERTY(EditDefaultsOnly, Category="Hand Scanner", meta=(ClampMin="0.2"))
	float ScanSeconds = 1.4f;

	UPROPERTY(EditDefaultsOnly, Category="Hand Scanner", meta=(ClampMin="1.0", ClampMax="60.0"))
	float HalfYawDegrees = 22.f;

	UPROPERTY(EditDefaultsOnly, Category="Hand Scanner")
	float TopPitchDegrees = 20.f;

	UPROPERTY(EditDefaultsOnly, Category="Hand Scanner")
	float BottomPitchDegrees = -32.f;

	UPROPERTY(ReplicatedUsing=OnRep_Scan)
	FJTSHandScanState Scan;

	UPROPERTY(Replicated)
	TArray<FJTSHandScanResult> LastScanResults;

	UPROPERTY(Transient)
	TObjectPtr<UProceduralMeshComponent> Projection;

	TArray<FCandidate> Candidates;
	TArray<TWeakObjectPtr<AActor>> VisibleScanTargets;
	FGuid CommunicatorInstance;
	double NextRequestAt = 0.;
	double NextGatherAt = 0.;
	double LastSampleAt = 0.;
	FVector LastSampleDirection = FVector::ZeroVector;
	FVector LastSampleOrigin = FVector::ZeroVector;
	bool bSentLocalCancel = false;
};
