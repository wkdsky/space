#pragma once

#include "CoreMinimal.h"
#include "JTSWormDeathPose.generated.h"

class UAnimSequence;
class USkeletalMesh;
class USkeletalMeshComponent;
class UStaticMeshComponent;

/** One-shot worm death presentation, shared by roaming and attached worms. */
USTRUCT()
struct FJTSWormDeathPose
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, Category="Death") TObjectPtr<USkeletalMesh> Mesh;
    UPROPERTY(EditAnywhere, Category="Death") TObjectPtr<UAnimSequence> Curl;

    bool Play(UStaticMeshComponent& Source, const FVector& Ground, const FQuat& GroundRotation,
        USkeletalMeshComponent** ScannableBody = nullptr) const;
};
