#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "space/Interaction/IInteractable.h"
#include "space/World/JTSBreakableObstacle.h"
#include "JTSMarsBioDevices.generated.h"

class AJTSCharacter;
class AJTSPlanetSurfaceCreature;
class UBoxComponent;
class ULocalFogVolumeComponent;
class UPointLightComponent;
class USphereComponent;
class USplineComponent;
class UStaticMeshComponent;

UCLASS(Abstract)
class SPACE_API AJTSMarsTimedDevice : public AActor
{
    GENERATED_BODY()

public:
    AJTSMarsTimedDevice();

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(EEndPlayReason::Type Reason) override;
    virtual void UpdateDevice() {}
    double GetServerTime() const;
    FTimerHandle DeviceTimer;
};

UCLASS(Abstract)
class SPACE_API AJTSMarsInteractableDevice : public AJTSMarsTimedDevice, public IInteractable
{
    GENERATED_BODY()

public:
    AJTSMarsInteractableDevice();
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Device") TObjectPtr<UStaticMeshComponent> Mesh;
    virtual bool CanInteract_Implementation(APawn* Pawn) const override;

protected:
    virtual FVector GetDeviceInteractionPoint() const;
};

UCLASS()
class SPACE_API AJTSSporeFogCloud : public AActor
{
    GENERATED_BODY()

public:
    AJTSSporeFogCloud();
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Fog") TObjectPtr<USphereComponent> Bounds;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Fog") TObjectPtr<UStaticMeshComponent> Visual;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Fog") TObjectPtr<ULocalFogVolumeComponent> FogVolume;
    static constexpr float Radius = 400.f;
    static constexpr float Lifetime = 20.f;

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(EEndPlayReason::Type Reason) override;
};

UCLASS()
class SPACE_API AJTSMyceliumBarrier : public AJTSBreakableObstacle
{
    GENERATED_BODY()

public:
    UPROPERTY(EditDefaultsOnly, Category="Fog") TSubclassOf<AJTSSporeFogCloud> FogClass;
    virtual bool BlocksAttackInitiation_Implementation(APawn* Pawn) const override;
    virtual void ReceiveMeleeHit_Implementation(APawn* Pawn, EJTSMeleeAttackType Type) override;
    virtual float TakeDamage(float Damage, const FDamageEvent& Event, AController* Controller, AActor* Causer) override;

protected:
    virtual void BeginPlay() override;

private:
    float ApplyPickaxeContact(APawn* Pawn);
    UFUNCTION() void SpawnFog(AController* Controller, AActor* Causer);
};

UCLASS()
class SPACE_API AJTSSporeSac : public AJTSMarsTimedDevice
{
    GENERATED_BODY()

public:
    AJTSSporeSac();
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Spore Sac") TObjectPtr<USphereComponent> Bounds;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Spore Sac") TObjectPtr<UStaticMeshComponent> Mesh;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Spore Sac") TObjectPtr<UJTSHealthComponent> Health;
    UPROPERTY(EditDefaultsOnly, Category="Fog") TSubclassOf<AJTSSporeFogCloud> FogClass;
    UPROPERTY(ReplicatedUsing=OnRep_Burst, BlueprintReadOnly, Category="Spore Sac") bool bBurst = false;

    UPROPERTY(EditAnywhere, Category="Spore Sac", meta=(ClampMin="0")) float ProximityRadius = 0.f;
    UPROPERTY(EditAnywhere, Category="Spore Sac", meta=(ClampMin="0")) float BlastRadius = 230.f;
    UPROPERTY(EditAnywhere, Category="Spore Sac", meta=(ClampMin="0")) float BlastDamage = 16.f;

    static void BurstAlongRoll(const AJTSPlanetSurfaceCreature* Roller, const FVector& Start, const FVector& End,
        float RollRadius, const AActor* HitRack = nullptr);

protected:
    virtual void BeginPlay() override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    virtual void UpdateDevice() override;

private:
    UFUNCTION() void Burst(AController* Controller, AActor* Causer);
    UFUNCTION() void OnRep_Burst();
    double RegrowAt = 0;
};

UCLASS()
class SPACE_API AJTSFluorescentGuide : public AJTSMarsTimedDevice
{
    GENERATED_BODY()

public:
    AJTSFluorescentGuide();
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Guide") TObjectPtr<UPointLightComponent> Light;
    UPROPERTY(ReplicatedUsing=OnRep_Charged, BlueprintReadOnly, Category="Guide") bool bCharged = false;
    UPROPERTY(EditAnywhere, Category="Guide", meta=(ClampMin="0")) float UnchargedIntensity = 25.f;

protected:
    virtual void BeginPlay() override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    virtual void UpdateDevice() override;

private:
    UFUNCTION() void OnRep_Charged();
    double ChargedUntil = 0;
};

UCLASS()
class SPACE_API AJTSWorkLight : public AJTSMarsInteractableDevice
{
    GENERATED_BODY()

public:
    AJTSWorkLight();
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Work Light") TObjectPtr<UPointLightComponent> Light;
    UPROPERTY(ReplicatedUsing=OnRep_Active, BlueprintReadOnly, Category="Work Light") bool bActive = false;
    virtual bool CanExecuteInteraction_Implementation(APawn* Pawn) const override;
    virtual FText GetInteractionPrompt_Implementation(APawn* Pawn) const override;
    virtual void Interact_Implementation(APawn* Pawn) override;

protected:
    virtual void EndPlay(EEndPlayReason::Type Reason) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    virtual void UpdateDevice() override;

private:
    UFUNCTION() void OnRep_Active();
    void Flash();
    FTimerHandle FlashTimer;
    double ActiveUntil = 0;
    UPROPERTY(Replicated) double ReadyAt = 0;
};

UCLASS()
class SPACE_API AJTSFlowingFogBand : public AJTSMarsTimedDevice
{
    GENERATED_BODY()

public:
    AJTSFlowingFogBand();
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Fog") TObjectPtr<USplineComponent> Path;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Fog") TObjectPtr<UBoxComponent> BandBounds;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Fog") TObjectPtr<UStaticMeshComponent> Visual;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Fog") TObjectPtr<ULocalFogVolumeComponent> FogVolume;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Fog") bool bLoopPath = false;
    UPROPERTY(ReplicatedUsing=OnRep_Band, BlueprintReadOnly, Category="Fog") bool bFlowing = false;
    UPROPERTY(ReplicatedUsing=OnRep_Band, BlueprintReadOnly, Category="Fog") FTransform BandWorldTransform = FTransform::Identity;

protected:
    virtual void EndPlay(EEndPlayReason::Type Reason) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    virtual void UpdateDevice() override;

private:
    UFUNCTION() void OnRep_Band();
    double StartedAt = 0;
};

UCLASS()
class SPACE_API AJTSGreenhouseLightZone : public AJTSMarsTimedDevice
{
    GENERATED_BODY()

public:
    AJTSGreenhouseLightZone();
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Greenhouse") TObjectPtr<UBoxComponent> Bounds;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Greenhouse") TObjectPtr<UPointLightComponent> Light;
    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category="Greenhouse", meta=(ClampMin="0", ClampMax="7")) int32 ZoneIndex = 0;
    UPROPERTY(EditAnywhere, Category="Greenhouse") bool bCycleInIdle = true;
    UPROPERTY(ReplicatedUsing=OnRep_Lit, BlueprintReadOnly, Category="Greenhouse") bool bLit = false;

    UPROPERTY(EditInstanceOnly) bool bUVPanel = false;
    UPROPERTY(Replicated) double UVReadyAt = 0;
    bool ActivateUV(AJTSCharacter& Player);
    bool UVActive() const;
    void ForceLight(bool bOn);
    bool Contains(const FVector& Location) const;
    static bool IsInsideGreenhouse(const UWorld* World, const FVector& Location);
    static bool IsLitAt(const UWorld* World, const FVector& Location);
    static bool FindDarkZone(const UWorld* World, const FVector& Location, FVector& Out);
    static int32 GetCyclingZone(double ElapsedSeconds, bool bRestarting);

protected:
    virtual void EndPlay(EEndPlayReason::Type Reason) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    virtual void UpdateDevice() override;

private:
    UFUNCTION() void OnRep_Lit();
    double OverrideUntil = 0;
    bool bForcedOn = false;
};

UCLASS()
class SPACE_API AJTSLightSwitchBox : public AJTSMarsInteractableDevice
{
    GENERATED_BODY()

public:
    AJTSLightSwitchBox();
    UPROPERTY(EditInstanceOnly, Replicated, BlueprintReadOnly, Category="Greenhouse") TObjectPtr<AJTSGreenhouseLightZone> Zone;
    virtual bool CanExecuteInteraction_Implementation(APawn* Pawn) const override;
    virtual FText GetInteractionPrompt_Implementation(APawn* Pawn) const override;
    virtual void Interact_Implementation(APawn* Pawn) override;

protected:
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;

private:
    UPROPERTY(Replicated) double ReadyAt = 0;
};

UCLASS()
class SPACE_API AJTSInsectTrap : public AJTSMarsInteractableDevice
{
    GENERATED_BODY()

public:
    AJTSInsectTrap();
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Insect Trap") TObjectPtr<UPointLightComponent> Light;
    UPROPERTY(ReplicatedUsing=OnRep_Active, BlueprintReadOnly, Category="Insect Trap") bool bActive = false;
    virtual bool CanExecuteInteraction_Implementation(APawn* Pawn) const override;
    virtual FText GetInteractionPrompt_Implementation(APawn* Pawn) const override;
    virtual void Interact_Implementation(APawn* Pawn) override;

protected:
    virtual void EndPlay(EEndPlayReason::Type Reason) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    virtual void UpdateDevice() override;

private:
    void SetActive(bool bEnabled);
    UFUNCTION() void OnRep_Active();
    UPROPERTY(Replicated) double ReadyAt = 0;
    UPROPERTY(Replicated) bool bContinuous = false;
    double ActiveUntil = 0;
    double LastBurnAt = 0;
};
