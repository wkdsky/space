#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "JTSDustDevil.generated.h"

class AJTSDustDevilSpawner;
class UStaticMeshComponent;
class UAudioComponent;

UENUM()
enum class EJTSDustPhase : uint8 { Warning, Roaming, Dissipating };

/** The server owns surface travel and riders. Clients animate the replicated phase and transform. */
UCLASS(Blueprintable)
class SPACE_API AJTSDustDevil : public AActor
{
    GENERATED_BODY()
public:
    AJTSDustDevil();
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly) TObjectPtr<UStaticMeshComponent> Column;
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly) TObjectPtr<UStaticMeshComponent> GroundDust;
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly) TObjectPtr<UAudioComponent> Wind;
    UPROPERTY(EditDefaultsOnly,Category="Dust|Travel") FVector2D SpeedRange=FVector2D(300,400);
    UPROPERTY(EditDefaultsOnly,Category="Dust|Travel") FVector2D TravelRange=FVector2D(15000,25000);
    UPROPERTY(EditDefaultsOnly,Category="Dust|Travel") FVector2D TurnInterval=FVector2D(4,8);
    UPROPERTY(EditDefaultsOnly,Category="Dust|Travel") FVector2D TurnAngle=FVector2D(10,35);
    UPROPERTY(EditDefaultsOnly,Category="Dust|Travel") float TurnRate=38;
    UPROPERTY(EditDefaultsOnly,Category="Dust|Travel") float WarningSeconds=2;
    UPROPERTY(EditDefaultsOnly,Category="Dust|Travel") float FadeSeconds=2;
    UPROPERTY(EditDefaultsOnly,Category="Dust|Lift") float CaptureRadius=300;
    UPROPERTY(EditDefaultsOnly,Category="Dust|Lift") float OrbitSeconds=2.5f;
    UPROPERTY(EditDefaultsOnly,Category="Dust|Lift") float OrbitTurns=1.5f;
    UPROPERTY(EditDefaultsOnly,Category="Dust|Lift") float LiftHeight=350;
    UPROPERTY(EditDefaultsOnly,Category="Dust|Lift") float ImmunitySeconds=4;
    UPROPERTY(EditDefaultsOnly,Category="Dust|Lift") float ThrowDistance=1000;
    UPROPERTY(EditDefaultsOnly,Category="Dust|Lift") float ThrowSpeed=800;
    UPROPERTY(EditDefaultsOnly,Category="Dust|Lift") float ThrowRiseSpeed=600;
    void Dissipate();
    virtual void Tick(float Dt) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    struct FRider
    {
        TWeakObjectPtr<AActor> Actor;
        FVector InitialLocal, Start, Landing;
        float Elapsed=0, FlightSeconds=0, GroundOffset=0;
    };
    UPROPERTY(ReplicatedUsing=OnRep_Phase) EJTSDustPhase Phase=EJTSDustPhase::Warning;
    UFUNCTION() void OnRep_Phase();
    TWeakObjectPtr<AJTSDustDevilSpawner> Spawner;
    TArray<FRider> Riders;
    FVector Heading, DesiredHeading, ColumnScale, DustScale;
    float Speed=0, Remaining=0, TurnIn=0, PhaseAge=0, ScanIn=0, BlockedTime=0;
    void MoveOnSurface(float Dt);
    void CaptureNearby();
    void UpdateRiders(float Dt);
    void BeginThrow(FRider& Rider);
    void Release(FRider& Rider);
    void Animate(float Dt);
};
