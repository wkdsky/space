#pragma once
#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "JTSAvatarTypes.generated.h"

class USkeletalMesh;

UENUM(BlueprintType)
enum class EJTSAvatarPatch : uint8
{
 None, YellowTape, UEC, Penguin, Cactus, DeadpanSafety, Wrench, Code07
};

/** Small, server-validated identifiers; art remains editor-owned. */
USTRUCT(BlueprintType)
struct SPACE_API FJTSAvatarAppearance
{
 GENERATED_BODY()
 UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame) uint8 Suit = 0;
 UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame) uint8 Eyes = 0;
 UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame) uint8 Mouth = 1;
 UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame) FColor HelmetColor = FColor(235, 234, 229);
 UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame) FColor UpperColor = FColor(164, 173, 182);
 UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame) FColor LowerColor = FColor(126, 138, 149);
 UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame) FColor BeltColor = FColor(54, 58, 64);
 UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame) EJTSAvatarPatch ChestPatch = EJTSAvatarPatch::YellowTape;
 UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame) EJTSAvatarPatch ShoulderPatch = EJTSAvatarPatch::None;
 bool IsValid() const
 {
  return Suit < 5 && Eyes < 8 && Mouth < 5 && ChestPatch <= EJTSAvatarPatch::Code07 && ShoulderPatch <= EJTSAvatarPatch::Code07;
 }
 bool operator==(const FJTSAvatarAppearance& B) const { return Suit==B.Suit && Eyes==B.Eyes && Mouth==B.Mouth && HelmetColor==B.HelmetColor && UpperColor==B.UpperColor && LowerColor==B.LowerColor
  && BeltColor==B.BeltColor && ChestPatch==B.ChestPatch && ShoulderPatch==B.ShoulderPatch; }
};

UCLASS(BlueprintType)
class SPACE_API UJTSAvatarCatalog : public UDataAsset
{
 GENERATED_BODY()
public:
 UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<TObjectPtr<USkeletalMesh>> Suits;
 UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FLinearColor> Colors;
 UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<class UAnimSequence> PreviewIdle;
 UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<TObjectPtr<class UTexture2D>> SuitThumbnails;
};
