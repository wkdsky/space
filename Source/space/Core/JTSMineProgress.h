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
    // Occupation follows the relays. The shared licenses survive a plant being retaken.
    // FacilityFlagIds is the serialized and replicated source of truth.
    UPROPERTY(Transient) uint8 AuthorityMask=0;
    static FName LogisticsChip() { static const FName Id(TEXT("Mars_LogisticsChip")); return Id; }
    static FName AuthFlag(int32 Index)
    {
        static const FName Ids[]={TEXT("AUTH-N1"),TEXT("AUTH-N2"),TEXT("AUTH-N3"),TEXT("AUTH-N4")};
        return Index>=0 && Index<4 ? Ids[Index] : NAME_None;
    }
    // These are the R6 level's stable binding and garrison suppression IDs.
    static FName ZoneTag(int32 Index)
    {
        static const FName Ids[]={TEXT("Mars_Noctis_Auth_B"),TEXT("Mars_Noctis_Auth_C"),TEXT("Mars_Noctis_Auth_D")};
        return Index>=1 && Index<=3 ? Ids[Index-1] : NAME_None;
    }
    static FName GuardTag(int32 Index)
    {
        return Index>=1 && Index<=3 ? FName(*(ZoneTag(Index).ToString()+TEXT("_Guard"))) : NAME_None;
    }
    bool HasAuthorization(int32 Index) const { return Index>=0 && Index<4 && (AuthorityMask & (1u<<Index))!=0; }
    bool HasProcessingAuthority() const { return (AuthorityMask & 0x0e)==0x0e; }
    bool HasFullAuthority() const { return (AuthorityMask & 0x0f)==0x0f; }
    bool PlayerProduction() const
    {
        return HasFullAuthority() && Plants.Num()==4 &&
            !Plants.ContainsByPredicate([](const FJTSMinePlant& Plant){ return !Plant.Held(); });
    }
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

