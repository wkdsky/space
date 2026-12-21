#pragma once

#include "CoreMinimal.h"

class AJTSCharacter;
class AJTSControlTerminal;
class AJTSGameState;
class AJTSInteriorZone;
class AJTSIcePoolGrid;
class SWidget;
class SJTSHallRadar;

namespace JTSBDeckMap
{
    enum class EView : uint8 { Outside, Blank, Overview };

    void BuildPlan(AJTSControlTerminal& Terminal);
    AJTSInteriorZone* FindRoom(UWorld* World, const FVector& Position);
    FVector2D Project(const AJTSInteriorZone& Room, const FVector& Point);
    EView Resolve(FName ZoneId, const AJTSGameState* State);
    AJTSInteriorZone* Zone(UWorld* World, FName Id);
    AJTSInteriorZone* MapRoot(UWorld* World, const FVector& Position);
    bool ToggleFollow(AJTSCharacter& Viewer);
    bool IsFollowing(const AJTSCharacter& Viewer);
    double FollowAmount(const AJTSCharacter& Viewer);
    TSharedRef<SWidget> Portable(AJTSInteriorZone& Root, AJTSCharacter& Viewer, bool bBlank,
        TSharedPtr<SJTSHallRadar>& HallRadar, AJTSIcePoolGrid* Pool);
    AJTSIcePoolGrid* FindPool(const AJTSInteriorZone* Room);

    struct FViewport
    {
        FViewport(const AJTSCharacter& Viewer, FVector2D Size);
        FVector2D Point(FVector2D P) const { return Origin + P * Scale; }
        FVector2D Origin = FVector2D::ZeroVector;
        FVector2D Player = FVector2D::ZeroVector;
        FVector2D Heading{0,-1};
        double Scale = 1.;
        double Zoom = 0.;
    };

    // Overlay coordinates use the exact same scale and origin as the floor plan.
    struct FRoomView
    {
        FRoomView(const AJTSInteriorZone& Room, const AJTSCharacter& Viewer, FVector2D Size);
        FVector2D Point(const FVector& World) const;
        FVector2D Local(FVector2D XY) const { return Origin + (X * XY.X + Y * XY.Y) * Scale; }
        double Scale = 1.;
    private:
        FTransform Frame;
        FVector2D Origin, X, Y;
    };
}
