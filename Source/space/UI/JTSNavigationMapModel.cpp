#include "space/UI/JTSNavigationMapModel.h"
#include "EngineUtils.h"
#include "space/Ships/JTSCruiseAssist.h"
#include "space/Components/JTSInteriorStateComponent.h"
#include "space/World/Facility/JTSInteriorZone.h"
#include "space/World/JTSSurfaceWaypoint.h"

#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "space/Components/JTSCompressedSpaceComponent.h"
#include "space/Components/JTSNavigationStageComponent.h"
#include "space/Core/JTSGameState.h"
#include "space/Components/JTSPlanetGravityComponent.h"
#include "space/Player/JTSCharacter.h"
#include "space/Ships/JTSSpacecraftActor.h"
#include "space/UI/JTSCelestialNavigationLibrary.h"
#include "space/UI/JTSCruiseNavigationWidget.h"
#include "space/World/JTSPlanetAnchor.h"
#include "space/World/JTSSpaceWorldManager.h"

namespace
{
	struct FMapBody
	{
		FJTSCelestialNavigationBody Source;
		const AActor* Actor = nullptr;
		FVector Center = FVector::ZeroVector;
		FName Group;
		bool bGrouped = false;
		double Radius = 1.0;
		double Gravity = 0.0;
	};
	struct FMapGroup
	{
		FName Id;
		TArray<int32> Members;
		int32 Primary = INDEX_NONE;
		bool bKnown = false;
		double Extent = 1.0;
		double Range = 0.0;
	};
	void SurfaceAxes(const AJTSPlanetAnchor* Planet, const FVector& Up, FVector& East, FVector& North)
	{
		const FVector Pole = Planet->GetActorQuat().GetUpVector();
		East = FVector::CrossProduct(Pole, Up).GetSafeNormal();
		if (East.IsNearlyZero())
			East = FVector::VectorPlaneProject(Planet->GetActorQuat().GetRightVector(), Up).GetSafeNormal();
		North = FVector::CrossProduct(Up, East).GetSafeNormal();
	}
}

FString FJTSNavigationMapModel::DistanceText(double Km)
{
	if (Km >= 1000000) return FString::Printf(TEXT("%.0f 万 km"), Km / 10000);
	if (Km >= 10000) return FString::Printf(TEXT("%.1f 万 km"), Km / 10000);
	if (Km < 10) return FString::Printf(TEXT("%.1f km"), Km);
	return FString::Printf(TEXT("%.0f km"), Km);
}

FString FJTSNavigationMapModel::EtaText(double Km, double ClosingKmPerSecond)
{
	if (ClosingKmPerSecond <= 0 || !FMath::IsFinite(Km / ClosingKmPerSecond)) return TEXT("--");
	const double Seconds = Km / ClosingKmPerSecond;
	if (Seconds >= 3600) return FString::Printf(TEXT("%.1f h"), Seconds / 3600);
	const int32 Time = FMath::CeilToInt(Seconds);
	return FString::Printf(TEXT("%02d:%02d"), Time / 60, Time % 60);
}

FBox2D FJTSNavigationMapModel::PlaceLabel(FVector2D Size, FVector2D Desired, FVector2D Extent, const TArray<FBox2D>& Occupied)
{
	// Search the nearest free rectangle, including both sides of every obstacle.
	const FVector2D Lo(20, 70), Hi = Size - FVector2D(20, 122) - Extent;
	FBox2D Best(ForceInit);
	if (Hi.X < Lo.X || Hi.Y < Lo.Y) return Best;
	const FVector2D At = Desired - FVector2D(Extent.X * .5, 0);
	TArray<double, TInlineAllocator<48>> X{ FMath::Clamp(At.X, Lo.X, Hi.X), Lo.X, Hi.X };
	TArray<double, TInlineAllocator<48>> Y{ FMath::Clamp(At.Y, Lo.Y, Hi.Y), Lo.Y, Hi.Y };
	for (const auto& Box : Occupied)
	{
		X.Add(Box.Min.X - Extent.X - 4); X.Add(Box.Max.X + 4);
		Y.Add(Box.Min.Y - Extent.Y - 4); Y.Add(Box.Max.Y + 4);
	}
	double Score = TNumericLimits<double>::Max();
	for (double Left : X)
		for (double Top : Y)
		{
			if (Left < Lo.X || Left > Hi.X || Top < Lo.Y || Top > Hi.Y) continue;
			const FVector2D Pos(Left, Top);
			// On a crowded dial, pack towards the edges to leave room for later labels.
			// Cap the bias at half a label so the leader stays near the actual bearing.
			double Cost = FVector2D::DistSquared(Pos, At);
			if (Occupied.Num() >= 8)
			{
				const double GapX = FMath::Min(Left - Lo.X, Hi.X - Left);
				const double GapY = FMath::Min(Top - Lo.Y, Hi.Y - Top);
				Cost += Extent.X * (FMath::Min(GapX, Extent.X * .5) + FMath::Min(GapY, Extent.X * .5));
			}
			if (Cost >= Score) continue;
			const FBox2D Candidate(Pos, Pos + Extent);
			if (Occupied.ContainsByPredicate([&](const FBox2D& Other) { return Other.Intersect(Candidate); })) continue;
			Best = Candidate;
			Score = Cost;
		}
	return Best;
}

FVector2D FJTSNavigationTerrainPatch::Project(const FVector& WorldPosition, const FVector& PlanetCenter) const
{
	const FVector Delta = WorldPosition - Origin;
	const FVector2D Planar(FVector::DotProduct(Delta, Right), -FVector::DotProduct(Delta, Forward));
	// The far hemisphere projects onto the same plane but is occluded by the planet.
	if (FVector::DotProduct(WorldPosition - PlanetCenter, Up) < 0)
		return (Planar.IsNearlyZero() ? FVector2D(1, 0) : Planar.GetSafeNormal()) * 2;
	return Planar / FMath::Max(1.0f, HalfWidth);
}

void FJTSNavigationTerrainPatch::AlignToView(const FVector& ViewForward)
{
	Forward = FVector::VectorPlaneProject(ViewForward, Up).GetSafeNormal();
	if (Forward.IsNearlyZero()) Forward = FVector::VectorPlaneProject(FVector::ForwardVector, Up).GetSafeNormal();
	if (Forward.IsNearlyZero()) Forward = FVector::VectorPlaneProject(FVector::RightVector, Up).GetSafeNormal();
	Right = FVector::CrossProduct(Up, Forward).GetSafeNormal();
}

FVector2D FJTSNavigationMapModel::SurfaceCoordinates(const FVector& Position, const FVector& Center, const FQuat& PlanetRotation)
{
	const FVector Radial = PlanetRotation.UnrotateVector((Position - Center).GetSafeNormal());
	return FVector2D(FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Radial.Z, -1.0, 1.0))),
		Radial.SizeSquared2D() < 1.e-12 ? 0.0 : FMath::RadiansToDegrees(FMath::Atan2(Radial.Y, Radial.X)));
}

double FJTSNavigationMapModel::AdvanceZoom(double Current, double Target, double DeltaSeconds, double TransitionSeconds)
{
	if (!FMath::IsFinite(Current) || !FMath::IsFinite(Target)) return 2.0;
	const double Step = FMath::Max(0.0, DeltaSeconds) / FMath::Max(0.2, TransitionSeconds);
	return FMath::Clamp(Current + FMath::Clamp(Target - Current, -Step, Step), 0.0, 2.0);
}

void FJTSNavigationMapSystem::SetRelativeCourse(const FVector& WorldDirection, const FQuat& Hull, const FVector& FlightVelocity)
{
	Direction = WorldDirection.GetSafeNormal();
	const FVector Local = Hull.UnrotateVector(Direction);
	Bearing = Local.SizeSquared2D() < 1.e-10 ? 0.f : FMath::RadiansToDegrees(FMath::Atan2(Local.Y, Local.X));
	Elevation = FMath::RadiansToDegrees(FMath::Atan2(Local.Z, Local.Size2D()));
	AimError = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Local.X, -1., 1.)));
	bMoving = FlightVelocity.SizeSquared() > 1.; // Ignore sub-centimetre drift.
	TravelAlignment = bMoving ? FVector::DotProduct(Direction, FlightVelocity.GetSafeNormal()) : 0.f;
	Position = FJTSNavigationMapModel::SystemDialPosition(Bearing, RangeCentimeters);
}

FVector2D FJTSNavigationMapModel::SystemDialPosition(float BearingDegrees, float RangeCentimeters)
{
	const double Angle = FMath::DegreesToRadians(BearingDegrees);
	const double Reach = FMath::Lerp(0.42, 0.78,
		static_cast<double>(UJTSCruiseNavigationWidget::CruiseRangeRadialFraction(RangeCentimeters)));
	return FVector2D(FMath::Sin(Angle), -FMath::Cos(Angle)) * Reach;
}

FVector FJTSNavigationMapModel::ProjectSystemContact(const FVector& Delta, const FQuat& ShipRotation, double Range)
{
	const FVector Local = ShipRotation.UnrotateVector(Delta);
	const double Distance = Local.Size();
	const double Radius = 0.94 * (1.0 - FMath::Exp(-1.8 * FMath::Sqrt(Distance / FMath::Max(1.0, Range))));
	return Local.GetSafeNormal() * Radius;
}

void FJTSNavigationMapModel::UpdateTerrain(const AJTSPlanetAnchor* Planet, const FVector& Position, const FVector& ViewForward, float HalfWidth)
{
	Terrain = MakeShared<FJTSNavigationTerrainPatch>();
	Terrain->Origin = Position;
	Terrain->Up = (Position - Planet->GetPlanetCenter()).GetSafeNormal();
	Terrain->Planet = Planet;
	Terrain->AlignToView(ViewForward);
	Terrain->Radius = FVector::Distance(Position, Planet->GetPlanetCenter());
	Terrain->HalfWidth = FMath::Min(FMath::Max(500.0f, HalfWidth), static_cast<float>(Terrain->Radius * 0.5));
}

FJTSNavigationMapFrame FJTSNavigationMapModel::Build(const AJTSSpaceWorldManager* Manager,
	const AJTSSpacecraftActor* Ship, const AJTSCharacter* Character, FVector2D Pan, float Scale)
{
	FJTSNavigationMapFrame Frame;
	if (!IsValid(Manager)) return Frame;
	const auto& Settings = Manager->NavigationMapSettings;
	Frame.TransitionSeconds = Settings.TransitionSeconds;
	Frame.bHasShip = IsValid(Ship);
	Frame.bPlayerOnFoot = IsValid(Character) && !Character->IsBoarded();
	const auto* Gravity = Frame.bPlayerOnFoot ? Character->FindComponentByClass<UJTSPlanetGravityComponent>() : nullptr;
	const AJTSPlanetAnchor* GroundPlanet = Gravity ? Gravity->GetPlanetAnchor() : nullptr;
	if (!IsValid(GroundPlanet) && IsValid(Ship) && Ship->IsLanded()) GroundPlanet = Ship->GetLandedPlanet();
	if (Frame.bPlayerOnFoot && !IsValid(GroundPlanet)) GroundPlanet = Manager->GetCurrentPlanet();
	Frame.bGroundMap = IsValid(GroundPlanet) && (Frame.bPlayerOnFoot || (IsValid(Ship) && Ship->IsLanded()));
	if (Frame.bGroundMap)
	{
		const FVector PlayerLocation = Frame.bPlayerOnFoot ? Character->GetActorLocation() : Ship->GetActorLocation();
		const FVector Forward = Frame.bPlayerOnFoot ? Character->GetActorForwardVector() : Ship->GetActorForwardVector();
		FVector ViewForward = Forward;
		if (const auto* PC = Character ? Cast<APlayerController>(Character->GetController()) : nullptr)
		{
			FVector Eye; FRotator View;
			PC->GetPlayerViewPoint(Eye, View);
			ViewForward = FVector::VectorPlaneProject(View.Vector(), GroundPlanet->GetRadialUpVector(PlayerLocation));
			if (ViewForward.IsNearlyZero()) ViewForward = Forward;
		}
		UpdateTerrain(GroundPlanet, PlayerLocation, ViewForward, Settings.GroundMapHalfWidth*Scale);
        if(!Pan.IsNearlyZero())
        {
            const FVector Center=GroundPlanet->GetPlanetCenter();
            const FVector Tangent=(Terrain->Right*Pan.X-Terrain->Forward*Pan.Y)*Settings.GroundMapHalfWidth;
            Terrain->Up=(PlayerLocation+Tangent-Center).GetSafeNormal();
            Terrain->Origin=Center+Terrain->Up*Terrain->Radius;
            Terrain->AlignToView(ViewForward);
        }
		Frame.Terrain = Terrain;
		Frame.GroundHalfWidth = Terrain->HalfWidth;
		Frame.PlayerPosition = Terrain->Project(PlayerLocation, GroundPlanet->GetPlanetCenter());
		if (IsValid(Ship))
		{
			Frame.ShipPosition = Terrain->Project(Ship->GetActorLocation(), GroundPlanet->GetPlanetCenter());
			Frame.ShipHeading = FVector2D(FVector::DotProduct(Ship->GetActorForwardVector(), Terrain->Right),
				-FVector::DotProduct(Ship->GetActorForwardVector(), Terrain->Forward)).GetSafeNormal();
			Frame.ShipSurfaceDistance = GroundPlanet->ApproximateSurfaceArcDistance(PlayerLocation, Ship->GetActorLocation());
		}
		Frame.PlayerHeading = FVector2D(FVector::DotProduct(Forward, Terrain->Right), -FVector::DotProduct(Forward, Terrain->Forward)).GetSafeNormal();
		FVector East, North; SurfaceAxes(GroundPlanet, Terrain->Up, East, North);
		Frame.NorthHeading = FVector2D(FVector::DotProduct(North, Terrain->Right), -FVector::DotProduct(North, Terrain->Forward)).GetSafeNormal();
		const FVector2D Coordinates = SurfaceCoordinates(PlayerLocation, GroundPlanet->GetPlanetCenter(), GroundPlanet->GetActorQuat());
		Frame.Coordinates = FString::Printf(TEXT("%07.3f%s  %08.3f%s"), FMath::Abs(Coordinates.X),
			Coordinates.X >= 0 ? TEXT("N") : TEXT("S"), FMath::Abs(Coordinates.Y), Coordinates.Y >= 0 ? TEXT("E") : TEXT("W"));
		Frame.PlanetName = GroundPlanet->GetNavigationDisplayName().ToString();
		Frame.Stage = EJTSNavigationMapStage::Surface;
        if (const auto* S=Character?Character->FindComponentByClass<UJTSInteriorStateComponent>():nullptr; S && S->Zone)
        { Frame.bIndoor=true; Frame.InteriorName=S->Zone->DisplayName.ToString(); }
        for (TActorIterator<AJTSSurfaceWaypoint> It(Manager->GetWorld());It;++It)
            if (It->Planet==GroundPlanet && It->IsDiscovered())
            {
                auto& W=Frame.Waypoints.AddDefaulted_GetRef(); W.Name=It->DisplayName.ToString();
                W.Position=Terrain->Project(It->GetActorLocation(),GroundPlanet->GetPlanetCenter());
                W.Meters=GroundPlanet->ApproximateSurfaceArcDistance(PlayerLocation,It->GetActorLocation())/100.f;
            }
	}
	if (!IsValid(Ship)) return Frame;

	const UJTSCompressedSpaceComponent* Space = Manager->CompressedSpace;
	const bool bCompressed = Space && Space->IsConfigured();
	const FVector ShipLocation = Ship->GetActorLocation();
	const FVector Observer = bCompressed ? Space->NavigationPosition(ShipLocation) : ShipLocation / 100000.0;
	const AActor* NearBody = bCompressed ? Space->ContainingNearFlightBody(ShipLocation)
		: Manager->GetNavigationReferencePlanet(Ship);
	const bool bNear = NearBody && !Manager->IsCruisePresentationActive(Ship);
	if (bNear) FocusBody = NearBody;
	if (Frame.bGroundMap) FocusBody = GroundPlanet;
	TArray<FMapBody> Bodies;
	TArray<FMapGroup> Groups;
	for (const auto& Source : UJTSCelestialNavigationLibrary::GatherBodies(Manager, Ship))
	{
		// Discovery controls long-range access. Local sensors use physical membership.
		FMapBody Body;
		Body.Source = Source;
		Body.Actor = Source.Planet ? static_cast<const AActor*>(Source.Planet) : Source.VisualActor.Get();
		Body.Center = Source.Center / 100000.0;
		Body.Radius = FMath::Max(0.001, Source.VisualRadius / 100000.0);
		Body.Gravity = Source.Planet && Source.Planet->IsGravityEnabled() ? Source.Planet->GetGravityStrength() : 0.0;
		Body.Group = Body.Actor ? Body.Actor->GetFName() : NAME_None;
		if (bCompressed)
			for (int32 Index = 0; Index < Space->Bodies.Num(); ++Index)
			{
				const auto& Entry = Space->Bodies[Index];
				if (Entry.Actor == Body.Actor || Entry.Actor == Source.VisualActor)
				{
					Body.bGrouped = !Entry.PresentationGroup.IsNone() || Space->IsStellarCore(Body.Actor);
					Body.Center = Entry.NavigationPositionKilometers;
					Body.Radius = FMath::Max(0.001, Entry.RadiusKilometers);
					Body.Gravity = Source.Planet ? Body.Gravity : Entry.NavigationSurfaceGravity;
					if (!Entry.PresentationGroup.IsNone()) Body.Group = Entry.PresentationGroup;
					break;
				}
			}
		int32 GroupIndex = Groups.IndexOfByPredicate([&](const FMapGroup& G) { return G.Id == Body.Group; });
		if (GroupIndex == INDEX_NONE) { GroupIndex = Groups.AddDefaulted(); Groups[GroupIndex].Id = Body.Group; }
		auto& Group = Groups[GroupIndex];
		Group.Members.Add(Bodies.Num());
		if (Group.Primary == INDEX_NONE || Body.Radius > Bodies[Group.Primary].Radius) Group.Primary = Bodies.Num();
		Bodies.Add(MoveTemp(Body));
	}
	if (Groups.IsEmpty()) return Frame;
	int32 Nearest = INDEX_NONE, Active = INDEX_NONE, NearGroup = INDEX_NONE;
	double BestScore = TNumericLimits<double>::Max();
	for (int32 I = 0; I < Groups.Num(); ++I)
	{
		auto& Group = Groups[I];
		const auto& Primary = Bodies[Group.Primary];
		Group.bKnown = bCompressed && Space->IsStellarCore(Primary.Actor);
		Group.Extent = Primary.Radius * FMath::Max(2.0f, Settings.MinimumSystemRadii);
		for (int32 Member : Group.Members)
		{
			Group.bKnown |= Bodies[Member].Source.bShowOnStarChart;
			Group.Extent = FMath::Max(Group.Extent, (FVector::Distance(Primary.Center, Bodies[Member].Center)
				+ Bodies[Member].Radius) * FMath::Max(1.2f, Settings.SystemExtentMultiplier));
			if ((bNear && Bodies[Member].Actor == NearBody) || (Frame.bGroundMap && Bodies[Member].Actor == GroundPlanet)) NearGroup = I;
		}
		Group.Range = FVector::Distance(Observer, Primary.Center);
		const double Score = Group.Range / Group.Extent;
		if (Score < BestScore) { BestScore = Score; Nearest = I; }
		if (Group.Id == ActiveSystem) Active = I;
	}
	if (NearGroup != INDEX_NONE) Active = NearGroup;
	else if (Active == INDEX_NONE || Groups[Active].Range / Groups[Active].Extent > BestScore * (1.0 + Settings.StageHysteresis)) Active = Nearest;
	// Use the same replicated boundary for the HUD and the transient models built by G / steering.
	// Before the first server sample we can still classify from the ship's local position.
	const auto* State = Manager->GetWorld()->GetGameState<AJTSGameState>();
	const auto* Stage = bCompressed && State && State->GetActiveSpacecraft() == Ship
		? Manager->FindComponentByClass<UJTSNavigationStageComponent>() : nullptr;
	const int32 Shared = Stage && !Stage->SystemId.IsNone() && !Frame.bGroundMap
		? Groups.IndexOfByPredicate([&](const FMapGroup& G) { return G.Id == Stage->SystemId; }) : INDEX_NONE;
	if (Shared != INDEX_NONE) Active = Shared;
	const auto& Group = Groups[Active];
	const auto& Primary = Bodies[Group.Primary];
	ActiveSystem = Group.Id;
	Frame.SystemId = Group.Id;
	Frame.Stage = Shared != INDEX_NONE ? Stage->Stage : FJTSNavigationStageRules::Classify(
		Frame.bGroundMap || (bNear && !(bCompressed && Space->IsStellarCore(NearBody))),
		Group.Range, Group.Extent, PreviousStage, Settings.StageHysteresis);
	const bool bLocal = Frame.Stage != EJTSNavigationMapStage::Interstellar;
	if (bLocal && (Primary.bGrouped || Group.bKnown))
		Frame.SystemName = Primary.Source.DisplayName.ToString();
	PreviousStage = Frame.Stage;
	// The observer is always the origin. Full hull orientation preserves yaw, pitch and roll.
	const double MapExtent = Group.Extent / FMath::Max(1.2f, Settings.SystemExtentMultiplier) * 1.35;
	if (!Frame.bGroundMap) Frame.ShipPosition = FVector2D::ZeroVector;
	const bool bFocusInGroup = Group.Members.ContainsByPredicate([&](int32 I) { return Bodies[I].Actor == FocusBody.Get(); });
	if (!bFocusInGroup) FocusBody = Primary.Actor;
	if (bLocal)
	{
		for (int32 Member : Group.Members)
		{
			const auto& Body = Bodies[Member];
			auto& Contact = Frame.Bodies.AddDefaulted_GetRef();
			Contact.bCharted = Body.bGrouped || Body.Source.bShowOnStarChart;
			if (Contact.bCharted)
			{
				Contact.Id = Body.Actor->GetFName();
				Contact.Name = Body.Source.DisplayName.ToString();
			}
			const FVector Radar = ProjectSystemContact(Body.Center - Observer, Ship->GetActorQuat(), MapExtent);
			Contact.PlanePosition = FVector2D(Radar.Y, -Radar.X * 0.55);
			Contact.Height = Radar.Z;
			Contact.Position = Contact.PlanePosition - FVector2D(0, Radar.Z * 0.65);
			Contact.Radius = FMath::Clamp(static_cast<float>(FMath::Sqrt(Body.Radius / MapExtent) * 0.4),
				Member == Group.Primary ? 0.26f : 0.035f, 0.34f);
			Contact.Gravity = FMath::Max(0.0, Body.Gravity / 980.0);
			Contact.Palette = Body.Source.PaletteIndex;
			Contact.bPrimary = Member == Group.Primary;
			Contact.bOrbit = Contact.bCharted && !Contact.bPrimary && (Primary.bGrouped || Primary.Source.bShowOnStarChart);
			const bool bPhysicalFocus = Body.Actor == FocusBody.Get();
			Contact.bFocus = bPhysicalFocus && Contact.bCharted;
			if (bPhysicalFocus && !Frame.bGroundMap)
			{
				Frame.PlanetName = Contact.Name;
				Frame.Altitude = Body.Source.Planet ? Manager->GetNavigationSurfaceRangeCentimeters(Ship, Body.Source.Planet) : Body.Source.RangeCentimeters;
			}
		}
	}
	const AActor* Lock = JTSCruiseAssist::Target(Ship);
	if (!Frame.bGroundMap && JTSCruiseAssist::Available(Ship)) Frame.DriverShip = Ship;
	const FVector FlightVelocity = Ship->GetFlightVelocity();
	const FVector Velocity = bCompressed ? Space->NavigationVelocity(ShipLocation, FlightVelocity) : FlightVelocity;
	double BestAim = -2.;
	const auto AddContact = [&](const FMapGroup& OtherGroup, int32 Index)
	{
		const auto& Named = Bodies[Index];
		if (!IsValid(Named.Actor)) return;
		// Match steering in authored space, including close passes in a compressed system.
		const FVector Aim = bCompressed && Space->ContainsBody(Named.Actor)
			? Space->AuthoredCenter(Named.Actor) : Named.Source.Center;
		if (Aim.Equals(ShipLocation, UE_SMALL_NUMBER)) return;
		auto& System = Frame.Systems.AddDefaulted_GetRef();
		System.Id = OtherGroup.Id;
		System.Name = Named.Source.DisplayName.ToString();
		System.Target = Named.Actor;
		System.Palette = Named.Source.PaletteIndex;
		System.bActive = OtherGroup.Id == Group.Id;
		System.bPrimary = Index == OtherGroup.Primary;
		const FVector Delta = Named.Center - Observer;
		// The cruise range accounts for the authored surface radius in compressed space.
		System.RangeCentimeters = FMath::Max(0.f, Named.Source.RangeCentimeters);
		System.DistanceKm = System.RangeCentimeters / 100000.;
		System.SetRelativeCourse(Aim - ShipLocation, Ship->GetActorQuat(), FlightVelocity);
		System.ClosingKmPerSecond = FVector::DotProduct(Delta.GetSafeNormal(), Velocity) / 100000.;

		// Separate close moons without changing their angular position or steering vector.
		const double Fraction = FMath::Clamp(System.DistanceKm / OtherGroup.Extent, 0., 1.);
		System.LocalPosition = System.Position.GetSafeNormal() * (.30 + .54 * FMath::Sqrt(Fraction));
		if (bCompressed && Space->IsStellarCore(Named.Actor))
			System.Symbol = EJTSChartSymbol::Stellar;
		else if (System.bPrimary && !Named.Source.Planet)
		{
			for (int32 Member : OtherGroup.Members)
			{
				const auto* Host = Bodies[Member].Source.Planet.Get();
				if (Host && Host->GetBackgroundNavigation().ContainsByPredicate([&](const auto& Entry)
					{ return Entry.Actor == Named.Actor && Entry.CoordinateId == TEXT("Jupiter"); }))
				{
					System.Symbol = EJTSChartSymbol::JupiterBands;
					break;
				}
			}
		}

		const double Alignment = FVector::DotProduct(Ship->GetActorForwardVector(), System.Direction);
		if (Lock ? Named.Actor == Lock : Alignment > BestAim)
		{
			Frame.RouteIndex = Frame.Systems.Num() - 1;
			Frame.bAutoCruise = Lock != nullptr;
			BestAim = Alignment;
		}
	};
	if (bLocal)
	{
		// A local return is not a permanent coordinate grant.
		for (int32 Member : Group.Members)
			if (Bodies[Member].bGrouped || Bodies[Member].Source.bShowOnStarChart)
				AddContact(Group, Member);
	}
	else
	{
		// A known satellite unlocks its parent system. Name, vector, range and lock all use the primary.
		for (const auto& OtherGroup : Groups)
			if (OtherGroup.bKnown) AddContact(OtherGroup, OtherGroup.Primary);
	}
	return Frame;
}
