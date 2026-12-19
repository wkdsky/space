#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "space/Core/JTSBMBatteryState.h"
#include "JTSBMTransport.generated.h"

class AJTSWorldPickupActor;
class AJTSBMIntakeHopper;
class AJTSWindrowTurner;

UCLASS()
class SPACE_API AJTSBMTransport : public AActor
{
    GENERATED_BODY()
public:
    AJTSBMTransport();
    UPROPERTY(EditInstanceOnly) TArray<TObjectPtr<AJTSBMIntakeHopper>> Drains;
    UPROPERTY(EditInstanceOnly) TArray<TObjectPtr<AActor>> VentLamps;
    UPROPERTY(EditInstanceOnly) TArray<TObjectPtr<AActor>> Gauge;
    UPROPERTY(EditInstanceOnly) TArray<TObjectPtr<AActor>> Rings;
    UPROPERTY(EditInstanceOnly) TArray<TObjectPtr<AJTSWindrowTurner>> Turners;
    UPROPERTY(EditInstanceOnly) TObjectPtr<UStaticMesh> Tooth;
    UPROPERTY(EditInstanceOnly) TObjectPtr<UMaterialInterface> Steel;
    UPROPERTY(EditInstanceOnly) TObjectPtr<UMaterialInterface> Amber;
    UPROPERTY(EditInstanceOnly) TObjectPtr<UMaterialInterface> Dust;
    UPROPERTY(EditInstanceOnly) TObjectPtr<USoundBase> Wind;
    UPROPERTY(EditInstanceOnly) TObjectPtr<USoundBase> Chime;
    UPROPERTY(EditInstanceOnly) float WindSpeed = 650;
    UPROPERTY(EditInstanceOnly) float ChainSpeed = 550;
    UPROPERTY(EditInstanceOnly) float HalfBed = 2450;
    UPROPERTY(EditInstanceOnly) float Curb = 160;
    UPROPERTY(EditInstanceOnly) float BedStart = 200;
    UPROPERTY(EditInstanceOnly) float BedEnd = 8400;
    UPROPERTY(EditInstanceOnly) float RowLength = 1600;
    UPROPERTY(EditInstanceOnly) float TrenchWidth = 200;

    FVector Route(FVector Origin, float Rate, double Elapsed) const;
    bool Covered(const FVector& P, int32 Tier) const;
    void Flash(bool bSurge);
protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(EEndPlayReason::Type Reason) override;
private:
    void Step();
    void Present(const FJTSBMBatteryState& Battery, float Delta);
    void PresentAirflow(const FJTSBMBatteryState& Battery, double Time);
    void Scan();
    void Collect(const FJTSBMBatteryState& Battery, double Now);
    TMap<TWeakObjectPtr<AJTSWorldPickupActor>, double> Blocks;
    UPROPERTY() TObjectPtr<class UInstancedStaticMeshComponent> Teeth;
    UPROPERTY() TObjectPtr<class UInstancedStaticMeshComponent> Plume;
    UPROPERTY() TObjectPtr<class UAudioComponent> Motor;
    UPROPERTY() TObjectPtr<class UPointLightComponent> Core;
    FTimerHandle StepTimer;
    double Previous = 0;
    double NextScan = 0;
    double SurgeEnd = 0;
    double Phase = 0;
    bool bRevealed = false;
};
