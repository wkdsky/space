#include "space/Planets/Mars/JTSB3VoronoiIce.h"

#include "Math/RandomStream.h"

namespace
{
float SharedLength(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FVector2D& D)
{
    const FVector2D Edge = B - A;
    const double Length = Edge.Size();
    if (Length < .001) return 0.f;
    const FVector2D Tangent = Edge / Length;
    if (FMath::Abs(FVector2D::CrossProduct(Tangent, C - A)) > .015
        || FMath::Abs(FVector2D::CrossProduct(Tangent, D - A)) > .015) return 0.f;
    const double Start = FVector2D::DotProduct(Tangent, C - A);
    const double End = FVector2D::DotProduct(Tangent, D - A);
    return FMath::Max(0., FMath::Min(Length, FMath::Max(Start, End)) - FMath::Max(0., FMath::Min(Start, End)));
}

void Clip(TArray<FVector2D>& Polygon, const FVector2D& Origin, const FVector2D& Normal)
{
    TArray<FVector2D> Result;
    Result.Reserve(Polygon.Num() + 1);
    FVector2D Previous = Polygon.Last();
    double LastSide = FVector2D::DotProduct(Previous - Origin, Normal);
    for (const FVector2D& Point : Polygon)
    {
        const double Side = FVector2D::DotProduct(Point - Origin, Normal);
        if ((Side > 0.) != (LastSide > 0.))
            Result.Add(FMath::Lerp(Previous, Point, LastSide / (LastSide - Side)));
        if (Side <= 0.) Result.Add(Point);
        Previous = Point;
        LastSide = Side;
    }
    Polygon = MoveTemp(Result);
}
}

FVector2D FJTSB3VoronoiIce::ZoneCenter(int32 Zone)
{
    return FVector2D((Zone % 3 - 1) * ZoneSize, (Zone / 3 - 1) * ZoneSize);
}

int32 FJTSB3VoronoiIce::FindZone(const FVector2D& Local)
{
    if (Local.ContainsNaN() || Local.X < -HalfWidth || Local.X >= HalfWidth
        || Local.Y < -HalfWidth || Local.Y >= HalfWidth) return INDEX_NONE;
    return FMath::FloorToInt((Local.X + HalfWidth) / ZoneSize)
        + 3 * FMath::FloorToInt((Local.Y + HalfWidth) / ZoneSize);
}

void FJTSB3VoronoiIce::Build(int32 Seed)
{
    Floes.Reset(CellsPerZone * 8);
    FreezeOffsets.Reset(CellsPerZone * 8);
    constexpr int32 PerSide = 7;
    constexpr double HalfZone = ZoneSize * .5;
    constexpr double Step = ZoneSize / PerSide;
    for (int32 Zone = 0; Zone < ZoneCount; ++Zone)
    {
        if (Zone == OpenWaterZone) continue;
        FRandomStream Random(static_cast<int32>(HashCombineFast(GetTypeHash(Seed), GetTypeHash(Zone))));
        const FVector2D Center = ZoneCenter(Zone);
        TArray<FVector2D, TInlineAllocator<CellsPerZone>> Sites;
        for (int32 N = 0; N < CellsPerZone; ++N)
        {
            // Keep the tiles near the perimeter slightly narrower for footing around the valves.
            const double X = (N % PerSide + .5) * Step - HalfZone;
            const double Y = (N / PerSide + .5) * Step - HalfZone;
            const double JitterX = Random.FRandRange(-.41, .41) * Step;
            const double JitterY = Random.FRandRange(-.41, .41) * Step;
            Sites.Add(Center + FVector2D(X + JitterX, Y + JitterY));
        }
        float Farthest = 0.f;
        for (const FVector2D& Site : Sites)
        {
            FFloe& Floe = Floes.AddDefaulted_GetRef();
            Floe.Zone = Zone;
            Floe.Seed = Site;
            Floe.Polygon = {
                Center + FVector2D(-HalfZone, -HalfZone), Center + FVector2D(HalfZone, -HalfZone),
                Center + FVector2D(HalfZone, HalfZone), Center + FVector2D(-HalfZone, HalfZone)
            };
            for (const FVector2D& Other : Sites)
                if (Site != Other) Clip(Floe.Polygon, (Site + Other) * .5, Other - Site);
            Floe.Center = FVector2D::ZeroVector;
            for (const FVector2D& Vertex : Floe.Polygon)
            {
                Floe.Center += Vertex;
                Floe.bAnchored |= FMath::Abs(Vertex.X) >= HalfWidth - .01
                    || FMath::Abs(Vertex.Y) >= HalfWidth - .01
                    || FVector2D::DistSquared(Vertex, Center) < FMath::Square(94.);
            }
            Floe.Center /= Floe.Polygon.Num();
            const float Radius = FVector2D::Distance(Floe.Center, Center);
            Farthest = FMath::Max(Farthest, Radius);
            FreezeOffsets.Add(Radius);
        }
        for (int32 N = FreezeOffsets.Num() - CellsPerZone; N < FreezeOffsets.Num(); ++N)
            FreezeOffsets[N] *= FreezeSeconds / Farthest;
    }

    for (int32 A = 0; A < Floes.Num(); ++A)
    {
        FFloe& First = Floes[A];
        for (int32 B = A + 1; B < Floes.Num(); ++B)
        {
            FFloe& Second = Floes[B];
            if (FVector2D::DistSquared(First.Center, Second.Center) > FMath::Square(420.)) continue;
            float Shared = 0.f;
            for (int32 I = 0; I < First.Polygon.Num(); ++I)
                for (int32 J = 0; J < Second.Polygon.Num(); ++J)
                    Shared += SharedLength(First.Polygon[I], First.Polygon[(I+1) % First.Polygon.Num()],
                        Second.Polygon[J], Second.Polygon[(J+1) % Second.Polygon.Num()]);
            if (Shared >= .5f)
            {
                First.Edges.Add({ B, Shared });
                Second.Edges.Add({ A, Shared });
            }
        }
    }
    Reset();
}

void FJTSB3VoronoiIce::Reset()
{
    Integrity.Init(100.f, Floes.Num());
    UnstableSeconds.Init(0.f, Floes.Num());
    FractureAge.Init(-1.f, Floes.Num());
    ActivatedAt.Init(-CooldownSeconds, ZoneCount);
    PassedWavefront.Init(true, Floes.Num());
}

int32 FJTSB3VoronoiIce::FindCell(const FVector2D& Local) const
{
    const int32 Zone = FindZone(Local);
    if (Zone == INDEX_NONE || Zone == OpenWaterZone || Floes.IsEmpty()) return INDEX_NONE;
    const int32 Start = (Zone > OpenWaterZone ? Zone - 1 : Zone) * CellsPerZone;
    int32 Best = Start;
    double Distance = TNumericLimits<double>::Max();
    for (int32 I = Start; I < Start + CellsPerZone; ++I)
    {
        const double Candidate = FVector2D::DistSquared(Local, Floes[I].Seed);
        if (Candidate < Distance)
        {
            Best = I;
            Distance = Candidate;
        }
    }
    return Best;
}

FJTSB3VoronoiIce::ECondition FJTSB3VoronoiIce::Condition(int32 Cell) const
{
    if (!Integrity.IsValidIndex(Cell) || Integrity[Cell] <= 0.f) return ECondition::Broken;
    if (Integrity[Cell] <= 35.f) return ECondition::DeepCrack;
    return Integrity[Cell] <= 92.f ? ECondition::LightCrack : ECondition::Intact;
}

FJTSB3VoronoiIce::ECondition FJTSB3VoronoiIce::ReadCondition(const TArray<uint8>& Packed, int32 Cell)
{
    if (Cell < 0 || !Packed.IsValidIndex(Cell / 4)) return ECondition::Intact;
    return static_cast<ECondition>((Packed[Cell / 4] >> ((Cell % 4) * 2)) & 3);
}

void FJTSB3VoronoiIce::WriteCondition(TArray<uint8>& Packed, int32 Cell, ECondition Value)
{
    const int32 Shift = (Cell % 4) * 2;
    uint8& Byte = Packed[Cell / 4];
    Byte = (Byte & ~(3 << Shift)) | (static_cast<uint8>(Value) << Shift);
}

bool FJTSB3VoronoiIce::IsIsolated(int32 Cell) const
{
    if (Floes[Cell].bAnchored) return false;
    int32 Supports = 0;
    for (const FEdge& Edge : Floes[Cell].Edges)
        if (Integrity[Edge.Neighbor] > 0.f && ++Supports > 1) return false;
    return true;
}

void FJTSB3VoronoiIce::ApplyShock(int32 Cell, float Amount, TArray<int32>& Changed, TArray<int32>& Cascade)
{
    if (Integrity[Cell] <= 0.f) return;
    const ECondition Before = Condition(Cell);
    Integrity[Cell] = FMath::Max(0.f, Integrity[Cell] - Amount);
    const ECondition After = Condition(Cell);
    if (Before != After) Changed.AddUnique(Cell);
    if (After == ECondition::Broken)
    {
        FractureAge[Cell] = -1.f;
        Cascade.Add(Cell);
    }
}

void FJTSB3VoronoiIce::Load(int32 Cell, float Amount, TArray<int32>& Changed)
{
    if (!Integrity.IsValidIndex(Cell) || Integrity[Cell] <= 0.f || !FMath::IsFinite(Amount) || Amount <= 0.f) return;
    TArray<int32> Cascade;
    ApplyShock(Cell, Amount, Changed, Cascade);
    // A direct load commits a deep crack. Transmitted stress alone cannot start a timed chain reaction.
    if (Condition(Cell) == ECondition::DeepCrack && FractureAge[Cell] < 0.f) FractureAge[Cell] = 0.f;
    float Shared = 0.f;
    for (const FEdge& Edge : Floes[Cell].Edges)
        if (Integrity[Edge.Neighbor] > 0.f) Shared += Edge.Length;
    if (Shared > 0.f)
        for (const FEdge& Edge : Floes[Cell].Edges)
            ApplyShock(Edge.Neighbor, Amount * .35f * Edge.Length / Shared, Changed, Cascade);
    for (int32 N = 0; N < Cascade.Num(); ++N)
        for (const FEdge& Edge : Floes[Cascade[N]].Edges)
            ApplyShock(Edge.Neighbor, 25.f, Changed, Cascade);
}

void FJTSB3VoronoiIce::AdvanceFractures(float Seconds, TArray<int32>& Changed)
{
    for (int32 Cell = 0; Cell < FractureAge.Num(); ++Cell)
    {
        if (FractureAge[Cell] < 0.f) continue;
        FractureAge[Cell] += Seconds;
        if (FractureAge[Cell] + UE_KINDA_SMALL_NUMBER >= .6f)
            Load(Cell, Integrity[Cell], Changed);
    }
}

void FJTSB3VoronoiIce::Stand(int32 Cell, float Seconds, TArray<int32>& Changed)
{
    if (!Floes.IsValidIndex(Cell) || Integrity[Cell] <= 0.f) return;
    if (!IsIsolated(Cell))
    {
        UnstableSeconds[Cell] = 0.f;
        return;
    }
    UnstableSeconds[Cell] += Seconds;
    if (UnstableSeconds[Cell] + UE_KINDA_SMALL_NUMBER >= .4f) Load(Cell, 100.f, Changed);
}

void FJTSB3VoronoiIce::ResetUnoccupiedFloes(const TSet<int32>& Occupied)
{
    for (int32 Cell = 0; Cell < UnstableSeconds.Num(); ++Cell)
        if (UnstableSeconds[Cell] > 0.f && !Occupied.Contains(Cell)) UnstableSeconds[Cell] = 0.f;
}

bool FJTSB3VoronoiIce::StartFreeze(int32 Zone, double Now)
{
    if (!ActivatedAt.IsValidIndex(Zone) || Zone == OpenWaterZone || Now - ActivatedAt[Zone] < CooldownSeconds)
        return false;
    ActivatedAt[Zone] = Now;
    const int32 First = (Zone > OpenWaterZone ? Zone - 1 : Zone) * CellsPerZone;
    for (int32 Cell = First; Cell < First + CellsPerZone; ++Cell) PassedWavefront[Cell] = false;
    return true;
}

void FJTSB3VoronoiIce::AdvanceFreeze(double Now, TArray<int32>& Changed)
{
    for (int32 Cell = 0; Cell < Floes.Num(); ++Cell)
    {
        const float Age = Now - ActivatedAt[Floes[Cell].Zone];
        if (PassedWavefront[Cell] || Age + UE_KINDA_SMALL_NUMBER < FreezeOffsets[Cell]) continue;
        // Consume each wavefront exactly once. Damage inflicted behind it stays in place.
        PassedWavefront[Cell] = true;
        if (Integrity[Cell] >= 100.f) continue;
        Integrity[Cell] = 100.f;
        FractureAge[Cell] = -1.f;
        UnstableSeconds[Cell] = 0.f;
        Changed.AddUnique(Cell);
    }
}
