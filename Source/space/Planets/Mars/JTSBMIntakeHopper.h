#pragma once

#include "CoreMinimal.h"
#include "space/Core/JTSBMBatteryState.h"
#include "space/Planets/Mars/JTSMarsBioDevices.h"
#include "JTSBMIntakeHopper.generated.h"

class USoundBase;

UCLASS(Blueprintable)
class SPACE_API AJTSBMIntakeHopper : public AJTSMarsInteractableDevice
{
    GENERATED_BODY()

public:
    AJTSBMIntakeHopper();

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="BM|Intake", meta=(ClampMin="1")) float IntakeRadius = 200.f;
    UPROPERTY(EditAnywhere, Category="BM|Intake") FVector IntakeOffset = FVector(0, 0, 88);
    UPROPERTY(EditAnywhere, Category="BM|Intake") FVector PopupOffset = FVector(30, 0, 154);
    UPROPERTY(EditAnywhere, Category="BM|Intake") TObjectPtr<USoundBase> IntakeSound;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="BM|Intake") TObjectPtr<UPointLightComponent> IntakeLED;

    virtual bool CanExecuteInteraction_Implementation(APawn* Pawn) const override { return false; }
    virtual FText GetInteractionLabel_Implementation() const override;
    virtual FText GetInteractionPrompt_Implementation(APawn* Pawn) const override;

protected:
    virtual FVector GetDeviceInteractionPoint() const override;
    virtual void UpdateDevice() override;
    UFUNCTION(BlueprintImplementableEvent, Category="BM|Intake") void IntakeReceived(const FJTSBMIntakeCue& Cue);

private:
    UFUNCTION(NetMulticast, Unreliable) void MulticastIntake(FJTSBMIntakeCue Cue);
    FTimerHandle PulseTimer;
};
