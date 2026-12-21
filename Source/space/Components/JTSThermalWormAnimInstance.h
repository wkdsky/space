#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "JTSThermalWormAnimInstance.generated.h"

UCLASS(Transient, Blueprintable)
class SPACE_API UJTSThermalWormAnimInstance : public UAnimInstance
{
    GENERATED_BODY()
public:
    UPROPERTY(EditDefaultsOnly, Category="Worm") TObjectPtr<class UAnimSequence> Closing;
    UPROPERTY(EditDefaultsOnly, Category="Worm") TObjectPtr<class UAnimSequence> Opening;
    UPROPERTY(Transient, BlueprintReadOnly, Category="Worm") float ClosedFraction = 0.f;
    UPROPERTY(Transient, BlueprintReadOnly, Category="Worm") bool bIsClosing = false;

    // The freight mesh samples the same final pose as the burrow creature.
    bool bFreight=false;
    float CrawlWeight=0, CrawlPhase=0;
    virtual void NativeUpdateAnimation(float Dt) override;
protected:
    virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
    virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override;
};
