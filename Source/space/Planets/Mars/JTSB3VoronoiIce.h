#pragma once

#include "CoreMinimal.h"

/** Deterministic geometry and server-side structural state for the eight frozen sectors. */
class FJTSB3VoronoiIce
{
public:
    static constexpr int32 CellsPerZone = 49;
    static constexpr int32 ZoneCount = 9;
    static constexpr int32 OpenWaterZone = 4;
    static constexpr float ZoneSize = 1200.f;
    static constexpr float HalfWidth = 1800.f;
    static constexpr float Thickness = 18.f;
    static constexpr float FreezeSeconds = 3.f;
    static constexpr float CooldownSeconds = 25.f;

    enum class ECondition : uint8 { Intact, LightCrack, DeepCrack, Broken };

    struct FEdge
    {
        int32 Neighbor;
        float Length;
    };

    struct FFloe
    {
        TArray<FVector2D> Polygon;
        TArray<FEdge> Edges;
        FVector2D Center;
        FVector2D Seed;
        int32 Zone = INDEX_NONE;
        bool bAnchored = false;
    };

    void Build(int32 Seed);
    void Reset();
    int32 FindCell(const FVector2D& Local) const;
    static int32 FindZone(const FVector2D& Local);
    static FVector2D ZoneCenter(int32 Zone);
    bool IsIsolated(int32 Cell) const;
    bool StartFreeze(int32 Zone, double Now);
    void AdvanceFreeze(double Now, TArray<int32>& Changed);
    void Load(int32 Cell, float Amount, TArray<int32>& Changed);
    void AdvanceFractures(float Seconds, TArray<int32>& Changed);
    void Stand(int32 Cell, float Seconds, TArray<int32>& Changed);
    void ResetUnoccupiedFloes(const TSet<int32>& Occupied);
    ECondition Condition(int32 Cell) const;
    static ECondition ReadCondition(const TArray<uint8>& Packed, int32 Cell);
    static void WriteCondition(TArray<uint8>& Packed, int32 Cell, ECondition Condition);

    TArray<FFloe> Floes;
    TArray<float> Integrity;
    TArray<double> ActivatedAt;

private:
    void ApplyShock(int32 Cell, float Amount, TArray<int32>& Changed, TArray<int32>& Cascade);
    TArray<float> UnstableSeconds;
    TArray<float> FractureAge;
    TArray<float> FreezeOffsets;
    TBitArray<> PassedWavefront;
};
