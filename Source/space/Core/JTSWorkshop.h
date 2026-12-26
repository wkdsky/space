#pragma once
#include "CoreMinimal.h"
#include "JTSWorkshop.generated.h"

UENUM()
enum class EShopOp : uint8
{
    Place, Connect, Power, Upgrade, ExitRoute, Weapon, Remove, Cut, Rotate, Move,
    Overclock, Dispatch, Close, PowerAll
};

USTRUCT()
struct FShopOrder
{
    GENERATED_BODY()
    UPROPERTY() EShopOp Op=EShopOp::Place;
    UPROPERTY() int32 Revision=0;
    UPROPERTY() int32 A=0;
    UPROPERTY() int32 B=0;
    UPROPERTY() int32 Out=0;
    UPROPERTY() int32 In=0;
    UPROPERTY() FIntPoint Point=FIntPoint::ZeroValue;
    UPROPERTY() TArray<FIntPoint> Path;
    UPROPERTY() TArray<int32> Consent;
};

struct FShopMachine;
struct FJTSMineProgress;
struct FJTSReclaimSkillState;
struct FJTSBMBatteryState;

namespace JTSShop
{
    // Conveyor items use their producer's index. Only Core..Heavy travel on belts.
    enum EKind : int32 { Core, Body, Feet, Blank, Light, Medium, Heavy,
        Pistol, Gun, Laser, Cannon, Arming, Parts, Beacon, Enhancer, Doubler, DeviceCount };
    enum ECargo : uint8 { Loaded=1, Enhanced=2, Processed=4, Extra=8 };
    struct FDevice { const TCHAR* Name; int Skill,W,H,Watts; };
    struct FRecipe { const TCHAR* Name; int Seconds; FIntPoint Fee; TArray<int> Needs; };
    extern const FDevice Devices[DeviceCount];
    extern const FRecipe Recipes[DeviceCount];
    extern const int Upgrades[3];
    extern const TCHAR* const Destinations[6];
    bool Unlocked(const FJTSReclaimSkillState& Tree,int Kind);
    bool Compatible(const FJTSReclaimSkillState& Tree,int Chassis,int Weapon);
    float MaterialKg(const FShopMachine& M,const FJTSReclaimSkillState& Tree);
    float MaterialFactor(const FJTSReclaimSkillState& Tree,bool MakeParts);
}

USTRUCT()
struct FJTSWorkshopProducedRobot
{
    GENERATED_BODY()
    UPROPERTY() int32 Model=0; // Fleet index 0/1/2 = Light/Medium/Heavy
    UPROPERTY() TArray<int32> Weapons; // JTSShop::Pistol..Cannon
    UPROPERTY() bool bEnhanced=false;
    UPROPERTY() int32 Target=-1;
};

USTRUCT()
struct FShopMachine
{
    GENERATED_BODY()
    UPROPERTY() int32 Id=0;
    UPROPERTY() int32 Kind=0;
    UPROPERTY() FIntPoint Origin=FIntPoint::ZeroValue;
    UPROPERTY() int32 Rotation=0;
    UPROPERTY() int32 Level=0;
    UPROPERTY() int32 Source=-1;
    UPROPERTY() TArray<int32> Weapons;
    UPROPERTY() bool Overclock=false;
    UPROPERTY() bool Enhanced=false;
    UPROPERTY() bool MissingWeapon=false;
    UPROPERTY() int32 BeltId=0;
    UPROPERTY() float Flash=0; // positive = doubled, negative = destroyed
    UPROPERTY() float Watts=0;
    UPROPERTY() float Speed=1;
    UPROPERTY() bool On=false;
    UPROPERTY() float Work=0; // paid processing time in seconds
    UPROPERTY() bool Ready=false;
    UPROPERTY() int32 Cursor=0;
    UPROPERTY() TArray<int32> Dest;
    int Product() const {return Kind;}
    int Outputs() const;
    bool Rider() const {return Kind==JTSShop::Enhancer || Kind==JTSShop::Doubler;}
    FVector2D Center() const {return FVector2D(Origin)+FVector2D(Size())*.5;}
    int Inputs() const;
    FIntPoint Size() const;
    FIntPoint Port(bool Output,int Index,bool Outside=false) const;
};

USTRUCT()
struct FShopBelt
{
    GENERATED_BODY()
    UPROPERTY() int32 Id=0;
    UPROPERTY() int32 From=0;
    UPROPERTY() int32 To=0;
    UPROPERTY() int32 Out=0;
    UPROPERTY() int32 In=0;
    UPROPERTY() int32 Item=0;
    UPROPERTY() TArray<FIntPoint> Cells;
    UPROPERTY() TArray<uint8> Cargo;
};

USTRUCT()
struct FJTSWorkshop
{
    GENERATED_BODY()
    UPROPERTY() TArray<FShopMachine> Machines;
    UPROPERTY() TArray<FShopBelt> Belts;
    // Zero is reserved for unversioned V7 saves. Never interpret old kind IDs as new machines.
    UPROPERTY() int32 LayoutVersion=0;
    UPROPERTY() TArray<int32> Arsenal;
    UPROPERTY() TArray<int32> EnhancedStock;
    UPROPERTY() float Demand=0;
    UPROPERTY() float Capacity=0;
    UPROPERTY() float Threshold=.8f;
    UPROPERTY() float Rate=1;
    UPROPERTY() float Radius=5;
    UPROPERTY() int32 LedLevel=0;
    UPROPERTY() int32 Serial=0;
    UPROPERTY() int32 Revision=0;
    UPROPERTY() int32 Phase=0;
    UPROPERTY() float Remainder=0;
    UPROPERTY() FIntVector Produced=FIntVector::ZeroValue;

    static constexpr int Width=56, Height=34;
    static bool Inside(FIntPoint P){return P.X>=0 && P.X<Width && P.Y>=0 && P.Y<Height;}
    const FShopMachine* Find(int Id) const;
    bool Free(FIntPoint P,int Ignore=0) const;
    bool Fits(const FShopMachine& M) const;
    FString CheckPath(const TArray<FIntPoint>& Path) const;
    TArray<int32> Loss(const FShopOrder& Order) const;
    void Restore();
    int RidingBelt(const FShopMachine& M) const;
    FString Edit(const FShopOrder& Order,const FJTSReclaimSkillState& Tree,FJTSMineProgress* Mine=nullptr);
    void Power(const FJTSReclaimSkillState& Tree,const FJTSBMBatteryState& Battery,bool Full);
    void Advance(float Seconds,FJTSMineProgress& Mine,FJTSBMBatteryState& Battery,int Limit,
        TFunctionRef<bool(const FJTSWorkshopProducedRobot&)> Emit);
};
