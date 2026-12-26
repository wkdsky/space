#pragma once

#include "CoreMinimal.h"
#include "JTSReclaimSkillTree.generated.h"

struct FJTSBMBatteryState;

// Coordinates and text are authored in jinengtree.html. Prices are separate from the source data.
struct SPACE_API FJTSReclaimSkill
{
    int32 Id;
    const TCHAR* Name;
    const TCHAR* Brief;
    int32 Tier;
    const TCHAR* Track;
    bool bBM;
    const TCHAR* Currency;
    const TCHAR* Cap;
    const TCHAR* Requirement;
    FVector2D Position;
    FVector2D Size;
    TArray<int32> Parents;
    const TCHAR* Effect;
    const TCHAR* Scene;
    const TCHAR* BMDifference;
    int32 MaxLevel; // 0 = no numeric cap supplied for a repeatable node
    bool AtCap(int32 Rank) const { return Rank >= (MaxLevel ? MaxLevel : MAX_int32); }
    int32 RequiredLevel(int32 Parent) const;
    FIntPoint Price(int32 Rank) const; // X kg, Y robot parts
    static TConstArrayView<FJTSReclaimSkill> All();
    static const FJTSReclaimSkill* Find(int32 Id);
};

USTRUCT()
struct SPACE_API FJTSReclaimSkillState
{
    GENERATED_BODY()
    FJTSReclaimSkillState();
    UPROPERTY() TArray<int32> Levels;
    int32 Level(int32 Id) const;
    bool Unlocked(int32 Id) const { return Id == 51 || Level(Id) > 0; }
    bool MeetsRequirements(const FJTSReclaimSkill& Node) const;
    // Restore / purchase exports tree levels. Live BM publication also supports explicit debug reductions.
    void MergeBattery(FJTSBMBatteryState& Battery, bool bRestoreTree=true);
};
