#pragma once
#include "CoreMinimal.h"
#include "JTSWorkshop.generated.h"

UENUM()
enum class EShopOp : uint8
{
    Place, Connect, Power, Upgrade, ExitRoute, Weapon, Remove, Cut, Rotate, Move,
    Deposit, Dispatch, Close, Starter, PowerAll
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
    UPROPERTY() int32 Weapon=7;
    UPROPERTY() bool On=false;
    UPROPERTY() int32 Work=0; // quarter ticks, including the first paid step
    UPROPERTY() bool Ready=false;
    UPROPERTY() int32 Cursor=0;
    UPROPERTY() TArray<int32> Dest;
    int Product() const;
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
    UPROPERTY() FIntPoint Stock=FIntPoint(220,18);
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
    FString Edit(const FShopOrder& Order);
    void Advance(float Seconds,TFunctionRef<bool(int,int)> Emit);
};

namespace JTSShop
{
    enum {Body,Head,Feet,Gun,Enhancer,Light,Medium,Heavy};
    struct FDevice {const TCHAR* Name; int W,H; FIntPoint Price;};
    struct FRecipe {const TCHAR* Name; int Seconds; FIntPoint Fee; TArray<int> Needs;};
    extern const FDevice Devices[8];
    extern const FRecipe Recipes[13];
    extern const FIntPoint Upgrades[2];
    extern const TCHAR* const Destinations[6];
}
