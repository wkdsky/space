#pragma once
#include "CoreMinimal.h"
#include "JTSWorkshop.h"
#include "JTSMineProgress.generated.h"

USTRUCT()
struct FJTSMineUnit
{
    GENERATED_BODY()
    UPROPERTY() int32 Model=0;
    UPROPERTY() int32 Route=-1;
    UPROPERTY() int32 Target=-1;
    UPROPERTY() float Distance=0;
    UPROPERTY() float HP=0;
    UPROPERTY() float Wait=0;
    UPROPERTY() FIntVector Tech=FIntVector::ZeroValue;
    UPROPERTY() FIntVector Installing=FIntVector::ZeroValue;
    UPROPERTY() bool Returning=false;
    UPROPERTY() bool Repair=false;
    UPROPERTY() int32 Post=-1;
    UPROPERTY() float Inside=0;
};

USTRUCT()
struct FJTSMineWave
{
    GENERATED_BODY()
    UPROPERTY() int32 Model=INDEX_NONE;
    UPROPERTY() int32 Path=0;
    UPROPERTY() int32 Target=-1;
    UPROPERTY() float Distance=0;
    UPROPERTY() float HP=0;
    UPROPERTY() float Speed=0;
    UPROPERTY() float Hold=0;
};

USTRUCT()
struct FJTSMinePlant
{
    GENERATED_BODY()
    UPROPERTY() float Locks=36;
    UPROPERTY() float Relay=4;
    UPROPERTY() float Reinforce=24;
    UPROPERTY() float Restart=0;
    UPROPERTY() float Retake=0;
    UPROPERTY() int32 Missing=0;
    UPROPERTY() int32 Buffer=0;
    bool Held() const { return Relay<=0; }
};

USTRUCT()
struct FJTSMineLine
{
    GENERATED_BODY()
    // Positive batches belong to the expedition, negative ones to the underground depot.
    UPROPERTY() TArray<int32> Loads;
};

USTRUCT()
struct FJTSMineProgress
{
    GENERATED_BODY()
    UPROPERTY() FJTSWorkshop Workshop;
    UPROPERTY() FIntVector Wallet=FIntVector(32,5,3);
    UPROPERTY() FIntPoint Product=FIntPoint::ZeroValue;
    UPROPERTY() FIntPoint Depot=FIntPoint::ZeroValue;
    UPROPERTY() TArray<FIntVector> Tech;
    UPROPERTY() TArray<FJTSMineUnit> Fleet;
    UPROPERTY() TArray<FJTSMinePlant> Plants;
    UPROPERTY() TArray<FJTSMineLine> Lines;
    UPROPERTY() TArray<FJTSMineWave> Waves;
    UPROPERTY() TArray<float> Guards;
    UPROPERTY() TArray<float> Patrol;
    UPROPERTY() int32 Split=2;
    UPROPERTY() float Batch=0;
    UPROPERTY() int32 Worms=0;
    UPROPERTY() int32 Harvest=0;
    UPROPERTY() int32 Plow=1;
    UPROPERTY() TArray<float> SoilActivity;
    UPROPERTY() TArray<float> SoilStock;
    UPROPERTY() bool bFertilizerMode=false;
    UPROPERTY() FIntVector BioOutput=FIntVector::ZeroValue; // Food, water, fertilizer
    UPROPERTY() int32 FeederStock=0;
};

