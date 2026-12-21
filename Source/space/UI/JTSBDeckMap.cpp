#include "space/UI/JTSBDeckMap.h"
#include "Components/BoxComponent.h"
#include "space/Player/JTSCharacter.h"
#include "space/Core/JTSGameState.h"
#include "EngineUtils.h"
#include "space/World/JTSPlanetAnchor.h"
#include "space/World/Facility/JTSAutomaticAccessDoor.h"
#include "space/World/Facility/JTSControlTerminal.h"
#include "space/World/Facility/JTSInteriorZone.h"

namespace JTSBDeckMap
{
namespace
{
struct FFootprint
{
    TWeakObjectPtr<AJTSInteriorZone> Room;
    TWeakObjectPtr<AJTSAutomaticAccessDoor> Door;
    FVector2D Center = FVector2D::ZeroVector;
    FVector2D X{1,0}, Y{0,1};
    TArray<FVector2D> Corners;
    FVector2D Rotate(FVector2D Local) const { return X * Local.X + Y * Local.Y; }
    FVector2D Local(const FVector& P) const { return FVector2D(Room->GetActorTransform().InverseTransformPositionNoScale(P)); }
};

struct FZoom
{
    bool bFollow = false;
    double From = 0.;
    double ChangedAt = 0.;
    double Alpha(double Now) const
    {
        return FMath::Lerp(From, bFollow ? 1. : 0., FMath::SmoothStep(0., .22, Now-ChangedAt));
    }
};

struct FDeck
{
    TMap<TWeakObjectPtr<AController>, FZoom> Cameras;
    FBox2D PlanBounds{ForceInit};
    FBox Bounds{ForceInit};
    TWeakObjectPtr<AJTSInteriorZone> Hub;
    TMap<FName, FFootprint> Rooms;
    TMap<FName, TWeakObjectPtr<AJTSInteriorZone>> Zones;
};

// The level is shared by several PIE worlds. Keep only weak references to its placed geometry.
TMap<TWeakObjectPtr<UWorld>, FDeck> Decks;

TArray<FVector2D> Rectangle(FVector2D E)
{
    return {{-E.X,-E.Y},{E.X,-E.Y},{E.X,E.Y},{-E.X,E.Y}};
}

FVector2D Flat(const AJTSInteriorZone& Hub, FVector V)
{
    return {V | Hub.GetActorRightVector(), -(V | Hub.GetActorForwardVector())};
}

FVector FloorCenter(const AJTSInteriorZone& Zone)
{
    return Zone.GetActorLocation() - Zone.GetActorUpVector() * Zone.Bounds->GetScaledBoxExtent().Z;
}

FVector2D Unfold(const AJTSInteriorZone& Hub, FVector Point)
{
    const FVector Delta = Point - FloorCenter(Hub);
    const FVector2D Horizontal = Flat(Hub, Delta);
    if (!Hub.Planet || Horizontal.IsNearlyZero()) return Horizontal;
    const double Radius = FVector::Distance(FloorCenter(Hub), Hub.Planet->GetPlanetCenter());
    if (Radius <= UE_SMALL_NUMBER) return Horizontal;
    return Horizontal.GetSafeNormal() * (Radius * FMath::Atan2(Horizontal.Size(), Radius + (Delta | Hub.GetActorUpVector())));
}

FName Wing(FName ZoneId)
{
    FString Name = ZoneId.ToString();
    Name.RemoveFromStart(TEXT("V3Hall_"));
    int32 Separator;
    if (Name.FindChar(TEXT('_'), Separator)) Name.LeftInline(Separator);
    return FName(*Name);
}
}

void BuildPlan(AJTSControlTerminal& Terminal)
{
    UWorld* World = Terminal.GetWorld();
    for (auto It = Decks.CreateIterator(); It; ++It)
        if (!It.Key().IsValid()) It.RemoveCurrent();
    FDeck Deck;
    for (TActorIterator<AJTSInteriorZone> It(World); It; ++It)
    {
        if (Resolve(It->ZoneId, nullptr) == EView::Outside) continue;
        Deck.Zones.Add(It->ZoneId, *It);
        Deck.Bounds += It->Bounds->Bounds.GetBox().ExpandBy(25.);
        if (It->ZoneId == TEXT("Hub")) Deck.Hub = *It;
    }
    auto* Hub = Deck.Hub.Get();
    if (!Hub) return;
    TArray<FJTSFacilityPlanOutline> Shapes;
    TArray<FJTSFacilityPlanRoute> Routes;
    for (const FName Id : {TEXT("Hub"), TEXT("BM"), TEXT("B1"), TEXT("B2"), TEXT("B3"), TEXT("BR")})
    {
        auto* Room = Deck.Zones.FindRef(Id).Get();
        if (!Room) continue;
        auto& Foot = Deck.Rooms.Add(Id);
        Foot.Room = Room;
        const FVector2D Extent(Room->Bounds->GetScaledBoxExtent());
        // Parallel transport each deck's own axes. Projecting the corners directly
        // onto the hub would foreshorten the more steeply tilted rooms.
        const auto Level = FQuat::FindBetweenNormals(Room->GetActorUpVector(), Hub->GetActorUpVector());
        Foot.X = Flat(*Hub, Level.RotateVector(Room->GetActorForwardVector())).GetSafeNormal();
        Foot.Y = FVector2D(-Foot.X.Y, Foot.X.X);
        Foot.Center = Unfold(*Hub, FloorCenter(*Room));
        const FVector2D Out = Foot.Center.GetSafeNormal();
        const bool bCircular = Room->CircularRadius > 0;
        if (bCircular)
        {
            for (int32 I = 0; I < 64; ++I)
            {
                const double A = I * UE_TWO_PI / 64.;
                Foot.Corners.Add(FVector2D(FMath::Cos(A), FMath::Sin(A)) * Room->CircularRadius);
            }
        }
        else Foot.Corners = Rectangle(Extent);

        const int32 Index = Id == TEXT("B1") ? 0 : Id == TEXT("B2") ? 1 : Id == TEXT("B3") ? 2 : INDEX_NONE;
        auto* Airlock = Deck.Zones.FindRef(FName(*(Id.ToString() + TEXT("_Airlock")))).Get();
        if (Airlock && Index != INDEX_NONE)
        {
            // Pick the reader at the hub-facing end of the airlock, excluding the inner office doors.
            const double Sign = (Foot.Y | Out) > 0 ? -1. : 1.;
            const FVector Edge = Airlock->GetActorLocation() + Room->GetActorRightVector() * Sign * Airlock->Bounds->GetScaledBoxExtent().Y;
            double Best = Airlock->Bounds->GetScaledBoxExtent().SizeSquared();
            for (TActorIterator<AJTSAutomaticAccessDoor> It(World); It; ++It)
            {
                const double Dist = FVector::DistSquared(It->GetActorLocation(), Edge);
                if (!It->UnlockedFlag.IsNone() && Dist < Best)
                {
                    Best = Dist;
                    Foot.Door = *It;
                }
            }
            if (Foot.Door.IsValid())
            {
                const auto* Gate = Foot.Door.Get();
                const double DoorY = Foot.Local(Gate->GetActorLocation() + Gate->GetActorUpVector() * Gate->DetectionCenter.Z).Y;
                const double W = Airlock->Bounds->GetScaledBoxExtent().X;
                const double End = Sign * Extent.Y;
                Foot.Corners = {{-Extent.X,-End},{Extent.X,-End},{Extent.X,End},{W,End},
                    {W,DoorY},{-W,DoorY},{-W,End},{-Extent.X,End}};
            }
        }
        if (Room != Hub)
        {
            const auto HallId = FName(*(TEXT("V3Hall_") + Id.ToString() + TEXT("_00")));
            if (auto* Hall = Deck.Zones.FindRef(HallId).Get())
            {
                const double Width = Hall->Bounds->GetScaledBoxExtent().X;
                const FVector2D Side(-Out.Y, Out.X);
                const double Start = FMath::Sqrt(FMath::Max(0., FMath::Square(double(Hub->CircularRadius)) - Width*Width));
                double End = Foot.Center.Size() - (bCircular ? Room->CircularRadius : Extent.Y);
                for (const auto Corner : Foot.Corners) End = FMath::Min(End, (Foot.Center + Foot.Rotate(Corner)) | Out);
                auto& HallShape = Shapes.AddDefaulted_GetRef();
                HallShape.Points = {Out*Start - Side*Width,Out*End - Side*Width,Out*End + Side*Width,Out*Start + Side*Width};
            }
        }
        auto& Shape = Shapes.AddDefaulted_GetRef();
        Shape.bElevatorShaft = Room == Hub;
        Shape.Label = Room == Hub ? NSLOCTEXT("JTS","DeckLift","电梯") : FText::FromName(Id);
        Shape.LabelLocation = Foot.Center;
        Shape.SourceIndex = Index;
        Shape.bDestination = Id == TEXT("BR");
        for (const auto P : Foot.Corners) Shape.Points.Add(Foot.Center + Foot.Rotate(P));
    }
    if (auto* Destination = Deck.Rooms.Find(TEXT("BR")))
        for (const auto& Shape : Shapes)
            if (Shape.SourceIndex != INDEX_NONE)
            {
                auto& Route = Routes.AddDefaulted_GetRef();
                Route.SourceIndex = Shape.SourceIndex;
                Route.Points = {Shape.LabelLocation, FVector2D::ZeroVector, Destination->Center};
            }
    for (const auto& Shape : Shapes)
        for (const auto P : Shape.Points) Deck.PlanBounds += P;
    Terminal.AggregationPlanOutlines = MoveTemp(Shapes);
    Terminal.AggregationPlanRoutes = MoveTemp(Routes);
    Decks.Add(World, MoveTemp(Deck));
}

AJTSInteriorZone* FindRoom(UWorld* World, const FVector& Position)
{
    auto* Zone = AJTSInteriorZone::FindAt(World, Position);
    const auto* Deck = Decks.Find(World);
    if (!Deck || !Deck->Hub.IsValid()) return Zone;
    // Narrow seams at threshold trims must not expose the old surface map.
    if (!Zone && Deck->Bounds.IsInsideOrOn(Position))
        for (const auto& Pair : Deck->Zones)
            if (auto* Candidate = Pair.Value.Get(); Candidate && Candidate->Contains(Position, -25.f))
            {
                Zone = Candidate;
                break;
            }
    if (!Zone || !Deck->Zones.Contains(Zone->ZoneId)) return Zone;
    const auto* Foot = Deck->Rooms.Find(Wing(Zone->ZoneId));
    if (!Foot || !Foot->Room.IsValid()) return Zone;
    if (auto* Gate = Foot->Door.Get())
    {
        const auto Normal = Gate->GetActorForwardVector();
        const auto Origin = Gate->GetActorLocation();
        return ((Position - Origin) | Normal) * ((Foot->Room->GetActorLocation() - Origin) | Normal) > 0.
            ? Foot->Room.Get() : Deck->Hub.Get();
    }
    return Zone->ZoneId.ToString().StartsWith(TEXT("V3Hall_")) ? Deck->Hub.Get() : Zone;
}

AJTSInteriorZone* Zone(UWorld* World, FName Id)
{
    const auto* Deck = Decks.Find(World);
    return Deck ? Deck->Zones.FindRef(Id).Get() : nullptr;
}

AJTSInteriorZone* MapRoot(UWorld* World, const FVector& Position)
{
    auto* Current = FindRoom(World,Position);
    const auto* Deck = Decks.Find(World);
    if (Current && Deck && Deck->Hub.IsValid() && Deck->Zones.Contains(Current->ZoneId))
        return Deck->Hub.Get();
    return Current;
}

bool ToggleFollow(AJTSCharacter& Viewer)
{
    auto* World = Viewer.GetWorld();
    auto* Deck = Decks.Find(World);
    auto* Controller = Viewer.GetController();
    if (!Deck || !Deck->Hub.IsValid() || !Controller || !Controller->IsLocalController()
        || !Viewer.HasCommunicatorInHand() || Viewer.IsBoarded()
        || MapRoot(World, Viewer.GetActorLocation()) != Deck->Hub.Get()
        || Resolve(Deck->Hub->ZoneId, World->GetGameState<AJTSGameState>()) != EView::Overview) return false;
    auto& Camera = Deck->Cameras.FindOrAdd(Controller);
    Camera.From = Camera.Alpha(World->GetRealTimeSeconds());
    Camera.ChangedAt = World->GetRealTimeSeconds();
    Camera.bFollow = !Camera.bFollow;
    return true;
}

bool IsFollowing(const AJTSCharacter& Viewer)
{
    const auto* Deck = Decks.Find(Viewer.GetWorld());
    const auto* Camera = Deck ? Deck->Cameras.Find(Viewer.GetController()) : nullptr;
    return Camera && Camera->bFollow;
}

double FollowAmount(const AJTSCharacter& Viewer)
{
    auto* World = Viewer.GetWorld();
    const auto* Deck = Decks.Find(World);
    const auto* Camera = Deck ? Deck->Cameras.Find(Viewer.GetController()) : nullptr;
    return Camera ? Camera->Alpha(World->GetRealTimeSeconds()) : 0.;
}

FVector2D Project(const AJTSInteriorZone& Room, const FVector& Point)
{
    const auto* Deck = Decks.Find(Room.GetWorld());
    if (!Deck || !Deck->Hub.IsValid()) return FVector2D::ZeroVector;
    const auto* Foot = Deck->Rooms.Find(Wing(Room.ZoneId));
    if (!Foot || !Foot->Room.IsValid() || Foot->Room == Deck->Hub) return Unfold(*Deck->Hub, Point);
    return Foot->Center + Foot->Rotate(Foot->Local(Point));
}

FViewport::FViewport(const AJTSCharacter& Viewer, FVector2D Size)
{
    auto* World = Viewer.GetWorld();
    const auto* Deck = Decks.Find(World);
    if (!Deck || !Deck->Hub.IsValid() || !Deck->PlanBounds.bIsValid) return;
    const auto& Hub = *Deck->Hub;
    const FVector P = Viewer.GetActorLocation();
    // Blend into each rigid room frame through the approach. No discontinuity
    // in player coordinates or heading when the zone detector crosses a seam.
    Player = Unfold(Hub,P);
    const auto Facing = FQuat::FindBetweenNormals(Viewer.GetActorUpVector(),Hub.GetActorUpVector());
    Heading = Flat(Hub,Facing.RotateVector(Viewer.GetActorForwardVector())).GetSafeNormal();
    for (const auto& Pair : Deck->Rooms)
    {
        const auto& Foot = Pair.Value;
        if (!Foot.Room.IsValid() || Foot.Room == Deck->Hub) continue;
        const FVector2D Local = Foot.Local(P);
        const FVector2D Half(Foot.Room->Bounds->GetScaledBoxExtent());
        const double Outside = FMath::Max(FMath::Abs(Local.X)-Half.X,FMath::Abs(Local.Y)-Half.Y);
        if (Outside > 900.) continue;
        const double Blend = 1. - FMath::SmoothStep(0.,900.,Outside);
        Player = FMath::Lerp(Player, Foot.Center + Foot.Rotate(Local), Blend);
        break;
    }
    Zoom = FollowAmount(Viewer);
    const auto D = Deck->PlanBounds.GetSize();
    const double Fit = FMath::Min((Size.X-42.)/D.X,(Size.Y-42.)/D.Y);
    const double Close = FMath::Min(Size.X,Size.Y) / 5200.;
    Scale = FMath::Lerp(Fit,Close,Zoom);
    // Interpolate the screen position of the player independently from scale
    // so even a zoom at the far end of BM never flings the marker off screen.
    Origin = Size*.5 + (Player-Deck->PlanBounds.GetCenter())*(Fit*(1.-Zoom)) - Player*Scale;
}

FRoomView::FRoomView(const AJTSInteriorZone& Room, const AJTSCharacter& Viewer, FVector2D Size)
    : Frame(Room.GetActorTransform()), X(1,0), Y(0,1)
{
    const FViewport View(Viewer,Size);
    const auto* Deck = Decks.Find(Room.GetWorld());
    const auto* Foot = Deck ? Deck->Rooms.Find(Room.ZoneId) : nullptr;
    Scale = View.Scale;
    Origin = View.Origin;
    if (Foot)
    {
        X = Foot->X;
        Y = Foot->Y;
        Origin = View.Point(Foot->Center);
    }
}

FVector2D FRoomView::Point(const FVector& World) const
{
    return Local(FVector2D(Frame.InverseTransformPositionNoScale(World)));
}
}
