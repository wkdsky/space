#pragma once

#include "Components/SceneComponent.h"
#include "TimerManager.h"
#include "JTSSecurityCameraTrackerComponent.generated.h"

class AJTSCharacter;

/**
 * Gimbal pivot for a security camera. The server keeps players in visibility-entry order and
 * replicates the requested aim. Each instance moves its pivot at the configured angular speed.
 * Attach under a fixed mount whose +Z is local up and place the optics under this pivot facing +X.
 * A breakable owner supplies optional shutdown and room-entry restoration through its prop state.
 */
UCLASS(ClassGroup=(JTS), meta=(BlueprintSpawnableComponent))
class SPACE_API UJTSSecurityCameraTrackerComponent : public USceneComponent
{
    GENERATED_BODY()

public:
    UJTSSecurityCameraTrackerComponent();

    /** The authoritative player lock. Clients render the replicated aim. */
    const AJTSCharacter* GetTrackedTarget() const { return TrackedTarget.Get(); }

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
    UPROPERTY(EditAnywhere, Category="Camera|Vision", meta=(ClampMin="1", ClampMax="89"))
    float ViewHalfAngle = 45.f;

    UPROPERTY(EditAnywhere, Category="Camera|Vision", meta=(ClampMin="1", Units="cm"))
    float ViewDistance = 2200.f;

    UPROPERTY(EditAnywhere, Category="Camera|Vision")
    FVector SightOriginOffset = FVector::ZeroVector;

    UPROPERTY(EditAnywhere, Category="Camera|Vision")
    TEnumAsByte<ECollisionChannel> OcclusionChannel = ECC_Visibility;

    UPROPERTY(EditAnywhere, Category="Camera|Gimbal", meta=(ClampMin="0", ClampMax="89"))
    float YawLimit = 50.f;

    UPROPERTY(EditAnywhere, Category="Camera|Gimbal", meta=(ClampMin="0", ClampMax="80"))
    float PitchLimit = 25.f;

    UPROPERTY(EditAnywhere, Category="Camera|Gimbal", meta=(ClampMin="1"))
    float TurnSpeedDegreesPerSecond = 55.f;

    UPROPERTY(EditAnywhere, Category="Camera|Gimbal", meta=(ClampMin="0", ClampMax="89"))
    float BrokenDownPitch = 72.f;

    /** X is yaw and Y is pitch, expressed as offsets from the authored standby rotation. */
    UPROPERTY(ReplicatedUsing=OnRep_DesiredAim)
    FVector2D DesiredAim = FVector2D::ZeroVector;

    UFUNCTION() void OnRep_DesiredAim();
    UFUNCTION() void SetPropBroken(bool bBroken);

    void ScanForPlayers();
    bool FindVisiblePoint(const AJTSCharacter& Character, const FVector& Origin, const FVector& Forward,
        double MinimumDot, FVector& OutPoint) const;
    FVector2D GetAimOffset(const FVector& WorldPoint) const;

    FRotator StandbyRotation = FRotator::ZeroRotator;
    FVector2D CurrentAim = FVector2D::ZeroVector;
    TArray<TWeakObjectPtr<AJTSCharacter>, TInlineAllocator<4>> VisiblePlayers;
    TWeakObjectPtr<AJTSCharacter> TrackedTarget;
    FTimerHandle ScanTimer;
    bool bPropOffline = false;
};
