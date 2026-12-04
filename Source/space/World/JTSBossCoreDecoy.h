#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "space/Interaction/JTSMeleeTarget.h"
#include "JTSBossCoreDecoy.generated.h"
class UStaticMeshComponent;
class AJTSPlanetBoss;
class UMaterialInterface;
class USoundBase;
UCLASS(Blueprintable)
class SPACE_API AJTSBossCoreDecoy : public AActor, public IJTSMeleeTarget
{
    GENERATED_BODY()
public:
    AJTSBossCoreDecoy();
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly) TObjectPtr<UStaticMeshComponent> Mesh;
    UPROPERTY(Replicated) TObjectPtr<AJTSPlanetBoss> Boss;
    UPROPERTY(EditInstanceOnly, ReplicatedUsing=RefreshIdentity, Category="Core") bool bOriginal=false;
    UPROPERTY(EditDefaultsOnly, Category="Core") FName PlateSlot;
    UPROPERTY(EditDefaultsOnly, Category="Core") FName IndicatorSlot;
    UPROPERTY(EditDefaultsOnly, Category="Core") TObjectPtr<UMaterialInterface> FactoryPlate;
    UPROPERTY(EditDefaultsOnly, Category="Core") TObjectPtr<UMaterialInterface> ActiveIndicator;
    UPROPERTY(EditDefaultsOnly, Category="Core") TObjectPtr<USoundBase> FactoryTone;
    UPROPERTY(EditAnywhere) float ExplosionDamage=16;
    UPROPERTY(EditDefaultsOnly, Category="Core") TObjectPtr<UMaterialInterface> IlluminatedPlate;
    UFUNCTION(BlueprintPure, Category="Core") bool IsNameplateLit(const APawn* Viewer) const;
    virtual float TakeDamage(float Damage,const FDamageEvent& Event,AController* Controller,AActor* Causer) override;
    virtual bool CanReceiveMeleeHit_Implementation(APawn* P) const override;
    virtual void ReceiveMeleeHit_Implementation(APawn* P,EJTSMeleeAttackType Type) override;
    virtual FText GetMeleeTargetDisplayName_Implementation() const override;
    virtual FText GetMeleeTargetPrompt_Implementation(APawn*) const override;
    virtual FVector GetMeleeTargetAnchorWorldLocation_Implementation() const override { return GetActorLocation(); }
protected:
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
private:
    UFUNCTION() void RefreshIdentity();
    void SelfTest();
    void Flash();
    void Extinguish();
    void UpdateLocalPlate();
    FTimerHandle TestTimer, EchoTimer, FlashTimer, PlateTimer;
};
