#include "space/World/Facility/JTSInteriorZone.h"
#include "Components/BoxComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "Engine/Level.h"
#include "EngineUtils.h"
#include "Math/RotationMatrix.h"
#include "space/World/JTSPlanetAnchor.h"
AJTSInteriorZone::AJTSInteriorZone()
{
    bReplicates=true; bAlwaysRelevant=true; PrimaryActorTick.bCanEverTick=false;
    Bounds=CreateDefaultSubobject<UBoxComponent>(TEXT("Bounds")); SetRootComponent(Bounds);
    Bounds->SetBoxExtent(FVector(1000,1000,300)); Bounds->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}
FVector AJTSInteriorZone::GetInsetExtent(float HorizontalInset) const
{
    const FVector Scale = GetActorScale3D().GetAbs().ComponentMax(FVector(UE_SMALL_NUMBER));
    return Bounds->GetUnscaledBoxExtent() - FVector(HorizontalInset / Scale.X, HorizontalInset / Scale.Y, 0);
}
double AJTSInteriorZone::GetInsetRadius(float HorizontalInset) const
{
    const FVector Scale = GetActorScale3D().GetAbs();
    return FMath::Max(0., CircularRadius - HorizontalInset / FMath::Max(UE_SMALL_NUMBER, FMath::Min(Scale.X, Scale.Y)));
}
bool AJTSInteriorZone::Contains(const FVector& Point, float HorizontalInset) const
{
    if (GetActorScale3D().GetAbsMin() <= UE_SMALL_NUMBER) return false;
    const FVector Local = GetActorTransform().InverseTransformPosition(Point).GetAbs();
    const FVector Extent = GetInsetExtent(HorizontalInset);
    const bool bInsideFloor = CircularRadius > 0.f ? Local.SizeSquared2D() <= FMath::Square(GetInsetRadius(HorizontalInset))
        : Local.X <= Extent.X && Local.Y <= Extent.Y;
    return bInsideFloor && Local.Z <= Extent.Z;
}
FVector AJTSInteriorZone::ClampToBounds(const FVector& Point, float HorizontalInset) const
{
    const FVector Extent = GetInsetExtent(HorizontalInset).ComponentMax(FVector::ZeroVector);
    const FTransform& Transform = GetActorTransform();
    const FVector Local = Transform.InverseTransformPosition(Point);
    if (CircularRadius <= 0.f) return Transform.TransformPosition(Local.ComponentMax(-Extent).ComponentMin(Extent));
    FVector Clamped = Local.GetClampedToMaxSize2D(GetInsetRadius(HorizontalInset));
    Clamped.Z = FMath::Clamp(Local.Z, -Extent.Z, Extent.Z);
    return Transform.TransformPosition(Clamped);
}
double AJTSInteriorZone::GetContainmentScore(const FVector& Point) const
{
    if (!Contains(Point)) return -1.0;
    const FVector Scale = GetActorScale3D().GetAbs();
    if (Scale.GetMin() <= UE_SMALL_NUMBER) return -1.0;
    const FVector Local = GetActorTransform().InverseTransformPosition(Point).GetAbs();
    const FVector Extent = Bounds->GetUnscaledBoxExtent().ComponentMax(FVector(UE_SMALL_NUMBER));
    const double ZSlack = 1.0 - Local.Z / Extent.Z;
    const double HorizontalSlack = CircularRadius > 0.f
        ? 1.0 - Local.Size2D() / FMath::Max(double(UE_SMALL_NUMBER), double(CircularRadius))
        : FMath::Min(1.0 - Local.X / Extent.X, 1.0 - Local.Y / Extent.Y);
    return FMath::Max(0.0, FMath::Min(HorizontalSlack, ZSlack));
}

static bool HasBetterZonePrecedence(const AJTSInteriorZone& Candidate, double CandidateScore,
    const AJTSInteriorZone* Best, double BestScore)
{
    if (!Best) return true;
    if (Candidate.Priority != Best->Priority) return Candidate.Priority > Best->Priority;
    if (Candidate.bUseDeckGravity != Best->bUseDeckGravity) return Candidate.bUseDeckGravity;
    return CandidateScore > BestScore + 1e-4;
}

namespace
{
    // Steering samples many nearby points per move. Keep the broad phase local to
    // one game world and frame. The exact rotated volume and priority still decide.
    struct FInteriorCandidates
    {
        TWeakObjectPtr<const UWorld> World;
        uint64 Frame = MAX_uint64;
        int32 ActorCount = 0;
        FBox Envelope{ForceInit};
        struct FEntry
        {
            FBox Box;
            TWeakObjectPtr<AJTSInteriorZone> Zone;
        };
        TArray<FEntry> Entries;
        FBox Cell{ForceInit};
        TArray<FEntry> Nearby;

        const TArray<FEntry>& Query(const UWorld* W, const FVector& Point)
        {
            const int32 Num = W->PersistentLevel ? W->PersistentLevel->Actors.Num() : 0;
            if (World.Get() != W || Frame != GFrameCounter || Num != ActorCount)
            {
                World = W;
                Frame = GFrameCounter;
                ActorCount = Num;
                Entries.Reset();
                Envelope.Init();
                Cell.Init();
                for (TActorIterator<AJTSInteriorZone> It(W); It; ++It)
                {
                    FVector Extent = It->Bounds->GetUnscaledBoxExtent();
                    if (It->CircularRadius > 0.f) Extent.X = Extent.Y = It->CircularRadius;
                    const FBox Box = FBox(-Extent, Extent).TransformBy(It->GetActorTransform()).ExpandBy(0.01);
                    Envelope += Box;
                    Entries.Add({Box, *It});
                }
            }
            if (!Envelope.IsValid || !Envelope.IsInsideOrOn(Point))
            {
                static const TArray<FEntry> Empty;
                return Empty;
            }
            if (!Cell.IsValid || !Cell.IsInsideOrOn(Point))
            {
                Cell = FBox::BuildAABB(Point, FVector(800.0));
                Nearby.Reset();
                for (const FEntry& Entry : Entries)
                    if (Cell.Intersect(Entry.Box)) Nearby.Add(Entry);
            }
            return Nearby;
        }
    };
}

AJTSInteriorZone* AJTSInteriorZone::FindAt(const UWorld* W,const FVector& P)
{
    if (!W) return nullptr;
    AJTSInteriorZone* Best = nullptr;
    double BestScore = -1.0;
    auto Consider = [&](AJTSInteriorZone* Zone)
    {
        const double Score = Zone->GetContainmentScore(P);
        if (Score >= 0.0 && HasBetterZonePrecedence(*Zone, Score, Best, BestScore))
        {
            Best = Zone;
            BestScore = Score;
        }
    };
    if (W->IsGameWorld() && W->AreActorsInitialized() && IsInGameThread())
    {
        static FInteriorCandidates Candidates;
        for (const auto& Entry : Candidates.Query(W, P))
            if (Entry.Box.IsInsideOrOn(P))
                if (auto* Zone = Entry.Zone.Get()) Consider(Zone);
    }
    else
        for (TActorIterator<AJTSInteriorZone> It(W); It; ++It) Consider(*It);
    return Best;
}
FVector AJTSInteriorZone::GetGravityUp(const FVector& Point) const
{
    return bUseDeckGravity || !IsValid(Planet) ? GetActorUpVector() : Planet->GetRadialUpVector(Point);
}
FVector AJTSInteriorZone::GetGameplayUp(const AJTSPlanetAnchor& Planet, const FVector& Point)
{
    const AJTSInteriorZone* Zone = FindAt(Planet.GetWorld(), Point);
    return Zone && Zone->Planet == &Planet ? Zone->GetGravityUp(Point) : Planet.GetRadialUpVector(Point);
}
static bool ProjectZoneFloor(const AJTSInteriorZone& Zone,const FVector& Point,FJTSPlanetSurfaceHit& Out)
{
    const FVector Up=Zone.GetGravityUp(Point);
    FHitResult Best; double BestDist=TNumericLimits<double>::Max();
    bool bFound=false;
    for (AActor* A:Zone.FloorActors)
    {
        if (!IsValid(A)) continue;
        TInlineComponentArray<UPrimitiveComponent*> Parts(A);
        for (auto* C:Parts)
        {
            if (!C->IsCollisionEnabled()) continue;
            // Reject floor tiles wholly outside the actual gravity segment.
            if (!FMath::LineBoxIntersection(C->Bounds.GetBox(), Point+Up*120, Point-Up*900, -Up*1020)) continue;
            FHitResult H;
            if (!C->LineTraceComponent(H,Point+Up*120,Point-Up*900,FCollisionQueryParams(SCENE_QUERY_STAT(InteriorFloor),false))
                && !C->LineTraceComponent(H,Point+Up*120,Point-Up*900,FCollisionQueryParams(SCENE_QUERY_STAT(InteriorFloorComplex),true))) continue;
            const double FloorOffset = FMath::Abs(FVector::DotProduct(H.ImpactPoint - Point, Up));
            if (FloorOffset < BestDist && FVector::DotProduct(H.ImpactNormal,Up)>.5f)
            { Best=H; BestDist=FloorOffset; bFound=true; }
        }
    }
    // Component geometry traces report a contact with an overlap-style query filter in Chaos.
    // Their return value is authoritative; bBlockingHit is only meaningful for a world channel trace.
    if (!bFound) return false;
    Out.bBlockingHit=true; Out.ImpactPoint=Best.ImpactPoint; Out.ImpactNormal=Best.ImpactNormal;
    Out.HitActor=Best.GetActor(); Out.HitComponent=Best.GetComponent(); Out.Distance=Best.Distance;
    return true;
}
bool AJTSInteriorZone::ProjectFloor(AJTSPlanetAnchor* P,const FVector& Point,FJTSPlanetSurfaceHit& Out)
{
    if (!P) return false;
    AJTSInteriorZone* Primary = FindAt(P->GetWorld(), Point);
    if (!Primary) return false;
    if (Primary->Planet == P && ProjectZoneFloor(*Primary, Point, Out)) return true;
    for (TActorIterator<AJTSInteriorZone> It(P->GetWorld()); It; ++It)
        if (*It != Primary && It->Planet==P && It->Contains(Point) && ProjectZoneFloor(**It,Point,Out)) return true;
    return false;
}
bool AJTSInteriorZone::ProjectGameplayGround(AJTSPlanetAnchor* P,const FVector& Point,FJTSPlanetSurfaceHit& Out)
{
    if (!P) return false;
    if (FindAt(P->GetWorld(),Point)) return ProjectFloor(P,Point,Out);
    return P->ProjectPointToSurface(Point,Out);
}
bool AJTSInteriorZone::GroundFrame(AJTSPlanetAnchor* P,const FVector& Point,const FVector& Forward,FJTSPlanetSurfaceFrame& Out)
{
    if (!P) return false;
    if (!FindAt(P->GetWorld(),Point)) return P->GetSurfaceFrameAt(Point,Forward,Out);
    FJTSPlanetSurfaceHit H; if (!ProjectFloor(P,Point,H)) return false;
    Out.Location=H.ImpactPoint; Out.Up=GetGameplayUp(*P,H.ImpactPoint);
    Out.Forward=FVector::VectorPlaneProject(Forward,Out.Up).GetSafeNormal();
    if (Out.Forward.IsNearlyZero()) Out.Up.FindBestAxisVectors(Out.Forward,Out.Right);
    Out.Right=FVector::CrossProduct(Out.Up,Out.Forward).GetSafeNormal();
    Out.Transform=FTransform(FRotationMatrix::MakeFromXZ(Out.Forward,Out.Up).ToQuat(),Out.Location);
    return true;
}
