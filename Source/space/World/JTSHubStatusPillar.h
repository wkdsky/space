#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "JTSHubStatusPillar.generated.h"

class AJTSGameState;
class UStaticMeshComponent;
class UMaterialInterface;

USTRUCT(BlueprintType)
struct FJTSHubWingFlags
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FName PreheatedFlag;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FName RestartingFlag;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FName RestartedFlag;
};

/** Station overview driven by the shared expedition facts. */
UCLASS(Blueprintable)
class SPACE_API AJTSHubStatusPillar : public AActor
{
    GENERATED_BODY()

public:
    AJTSHubStatusPillar();
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UStaticMeshComponent> Body;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TArray<TObjectPtr<UStaticMeshComponent>> WingLamps;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TArray<TObjectPtr<UStaticMeshComponent>> PermitLamps;
    UPROPERTY(EditAnywhere) TArray<FJTSHubWingFlags> WingFlags;
    UPROPERTY(EditAnywhere) TArray<FName> CredentialIds;
    UPROPERTY(EditAnywhere) TObjectPtr<UMaterialInterface> IdleMaterial;
    UPROPERTY(EditAnywhere) TObjectPtr<UMaterialInterface> PreheatedMaterial;
    UPROPERTY(EditAnywhere) TObjectPtr<UMaterialInterface> RestartingMaterial;
    UPROPERTY(EditAnywhere) TObjectPtr<UMaterialInterface> ReadyMaterial;
    UPROPERTY(EditAnywhere) TObjectPtr<UMaterialInterface> MissingPermitMaterial;

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(EEndPlayReason::Type Reason) override;

private:
    UFUNCTION() void Refresh();
    void BindGameState();
    TWeakObjectPtr<AJTSGameState> BoundState;
    FTimerHandle BindTimer;
};
