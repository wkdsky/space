#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "JTSCharacterVitalsVisualComponent.generated.h"

class UMaterialInterface;
class USkeletalMesh;
class UStaticMesh;
class UStaticMeshComponent;

UCLASS(ClassGroup = (Player))
class SPACE_API UJTSCharacterVitalsVisualComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	static constexpr int32 SegmentsPerStrip = 20;

	UJTSCharacterVitalsVisualComponent();
	void RefreshAttachment();
	void RefreshVisibility();
	const UStaticMeshComponent* GetSegment(bool bSatiety, int32 IndexFromWaist) const;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	void BuildStrip(TArray<TObjectPtr<UStaticMeshComponent>>& Segments, const FLinearColor& Color);
	void LayoutStrip(const TArray<TObjectPtr<UStaticMeshComponent>>& Segments, bool bSatiety);
	void ApplyFill(float Satiety, float Hydration);

	UPROPERTY(EditDefaultsOnly, Category = "Vitals|Back Strips") TObjectPtr<UMaterialInterface> StripMaterial;
	UPROPERTY(EditDefaultsOnly, Category = "Vitals|Back Strips") TObjectPtr<USkeletalMesh> BackLayoutMesh;
	// Endpoints of the left strip in skeletal-mesh reference space, mirrored for the right.
	UPROPERTY(EditDefaultsOnly, Category = "Vitals|Back Strips") FVector LeftWaist = FVector::ZeroVector;
	UPROPERTY(EditDefaultsOnly, Category = "Vitals|Back Strips") FVector LeftShoulder = FVector::ZeroVector;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> SegmentMesh;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> SatietySegments;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> HydrationSegments;
};
