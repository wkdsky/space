#pragma once
#include "CoreMinimal.h"
#include "JTSWorkshop.h"
#include "JTSReclaimSkillTree.h"
#include "JTSMineProgress.generated.h"

UENUM()
enum class EJTSMineBay : uint8
{
    Legacy, Queued, Parking, Parked, Direct, Departing, Field, Returning, Storing, Reserve
};

USTRUCT()
struct FJTSMineUnit
{
    GENERATED_BODY()
    UPROPERTY() int32 Model=0;
    UPROPERTY() TArray<int32> Weapons;
    UPROPERTY() bool bEnhanced=false;
    // Fleet index is the command ID. Physical parking can change after dispatch.
    UPROPERTY() EJTSMineBay Bay=EJTSMineBay::Legacy;
    UPROPERTY() int32 Berth=INDEX_NONE;
    UPROPERTY() int32 HomeBerth=INDEX_NONE;
    UPROPERTY() float BayDistance=0;
    UPROPERTY() int32 Route=-1;
    float StatScale() const { return bEnhanced ? 1.25f : 1.f; }
    UPROPERTY() int32 Target=-1;
    UPROPERTY() int32 TargetStage=INDEX_NONE;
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

inline FString JTSFleetSummary(const TArray<FJTSMineUnit>& Fleet,int32 Limit)
{
    int32 Reserve=0;
    for(const auto& Unit:Fleet) Reserve+=Unit.Bay==EJTSMineBay::Reserve;
    return FString::Printf(TEXT("在役 %d  储备 %d  总计 %d/%d"),Fleet.Num()-Reserve,Reserve,Fleet.Num(),Limit);
}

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
struct FJTSReclaimTimers
{
    GENERATED_BODY()
    UPROPERTY() float Birth=0;
    UPROPERTY() float Maturation=0;
    UPROPERTY() float Aging=0; // Accumulated adult-seconds.
    UPROPERTY() float Tilling=0; // Activity-weighted work.
    UPROPERTY() float Compost=0;
    UPROPERTY() float Doser=5; // First loaded dose can fire immediately.
};

USTRUCT()
struct FJTSMineProgress
{
    GENERATED_BODY()
    UPROPERTY() FJTSWorkshop Workshop;
    UPROPERTY() FJTSReclaimSkillState Skills;
    int32 FleetLimit() const
     {
         return int32(FMath::Min<int64>(36,12+4LL*Skills.Level(26)));
     }
     void CreditParts(int32 Count)
    {
        Product.Y+=FMath::Clamp(Count,0,MAX_int32-AvailableParts());
    }
    void AwardRobotParts(int32 Model)
     {
         const int64 Count=(1LL+FMath::Clamp(Model,0,2))*(1LL+Skills.Level(37));
         Wallet.X=int32(FMath::Min<int64>(MAX_int32,Wallet.X+Count));
     }
     int32 AvailableParts() const
    {
        return int32(FMath::Min<int64>(MAX_int32, int64(FMath::Max(Product.Y,0)) + FMath::Max(Wallet.X,0)));
    }
    bool SpendParts(int32 Count)
    {
        if (Count < 0 || Count > AvailableParts()) return false;
        const int32 FromProduct = FMath::Min(FMath::Max(Product.Y,0), Count);
        Product.Y -= FromProduct;
        Wallet.X -= Count - FromProduct;
        return true;
    }
    UPROPERTY() FIntVector Wallet=FIntVector(32,5,3);
    UPROPERTY() FIntPoint Product=FIntPoint::ZeroValue;
    UPROPERTY() FIntPoint Depot=FIntPoint::ZeroValue;
    UPROPERTY() TArray<FIntVector> Tech; // Legacy 3x3 save payload only.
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
    // Worms remains the total used by delivered worms, old saves and debug controls.
    UPROPERTY() int32 Worms=0;
    UPROPERTY() int32 LarvaeCount=0;
    UPROPERTY() int32 AdultCount=0;
    UPROPERTY() int32 SwarmRatioIndex=0;
    UPROPERTY() FJTSReclaimTimers ReclaimTimers;
    UPROPERTY() TArray<float> FertilizerSeconds;
    UPROPERTY() TArray<float> CompostSeconds;
    UPROPERTY() int32 NextTillingCell=0;
    int32 SwarmCapacity() const { return int32(FMath::Min<int64>(MAX_int32,24+6LL*Skills.Level(13))); }
    int32 LarvaeTenths() const { return Skills.Unlocked(15) ? 3+2*FMath::Clamp(SwarmRatioIndex,0,2) : 3; }
    int32 AdultTarget() const { return int32((int64(SwarmCapacity())*(10-LarvaeTenths())+5)/10); }
    UPROPERTY() int32 Harvest=0;
    UPROPERTY() int32 Plow=1;
    UPROPERTY() TArray<float> SoilActivity;
    UPROPERTY() TArray<float> SoilStock;
    UPROPERTY() bool bFertilizerMode=false;
    UPROPERTY() FIntVector BioOutput=FIntVector::ZeroValue; // Food, water, fertilizer
    UPROPERTY() int32 FeederStock=0;
};

