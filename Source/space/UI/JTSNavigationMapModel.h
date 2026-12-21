#pragma once

#include "CoreMinimal.h"
#include "UObject/WeakObjectPtr.h"
#include "space/World/JTSNavigationStage.h"

class AActor;
class AJTSCharacter;
class AJTSPlanetAnchor;
class AJTSSpacecraftActor;
class AJTSSpaceWorldManager;

/** Presentation only. Flight/landing authority remains with the existing gameplay systems. */


enum class EJTSChartSymbol : uint8 { Default, JupiterBands, Stellar };

struct FJTSNavigationMapBody
{
	FName Id;
	FString Name;
	FVector2D Position = FVector2D::ZeroVector;
	FVector2D PlanePosition = FVector2D::ZeroVector;
	float Height = 0.0f;
	float Radius = 0.05f;
	float Gravity = 1.0f;
	int32 Palette = 2;
	bool bCharted = true;
	bool bOrbit = false;
	bool bFocus = false;
	bool bPrimary = false;
};

struct FJTSNavigationMapSystem
{
	FName Id;
	FString Name;
	FVector2D Position = FVector2D::ZeroVector;
	float Bearing = 0.0f;
	float Elevation = 0.0f;
	float AimError = 180.0f;
	float TravelAlignment = 0.0f;
	bool bMoving = false;
	bool IsLevel() const { return FMath::Abs(Elevation) < 0.5f; }
	bool IsAligned() const { return AimError <= 2.f; }
	void SetRelativeCourse(const FVector& WorldDirection, const FQuat& Hull, const FVector& FlightVelocity);
	float RangeCentimeters = 0.0f;
	int32 Palette = 2;
	// Two range scales, both measured from the ship along the same bearing.
	FVector2D LocalPosition = FVector2D::ZeroVector;
	bool bPrimary = false;
	bool bActive = false;
	EJTSChartSymbol Symbol = EJTSChartSymbol::Default;
	TWeakObjectPtr<const AActor> Target;
	FVector Direction = FVector::ZeroVector;
	double DistanceKm = 0;
	double ClosingKmPerSecond = 0;
};

/** Current orthographic surface view. Updated continuously around the local player. */
struct FJTSNavigationTerrainPatch
{
	FVector Origin = FVector::ZeroVector;
	FVector Up = FVector::UpVector;
	FVector Right = FVector::RightVector;
	FVector Forward = FVector::ForwardVector;
	TWeakObjectPtr<const AJTSPlanetAnchor> Planet;
	double Radius = 1.0;
	float HalfWidth = 6000.0f;
	FVector2D Project(const FVector& WorldPosition, const FVector& PlanetCenter) const;
	void AlignToView(const FVector& ViewForward);
};

struct FJTSNavigationMapFrame
{
    struct FWaypoint { FString Name; FVector2D Position; float Meters=0; };
    TArray<FWaypoint> Waypoints;
    bool bIndoor=false;
    FString InteriorName;
	EJTSNavigationMapStage Stage = EJTSNavigationMapStage::Interstellar;
	FName SystemId;
	FString SystemName;
	FString SystemTitle() const { return SystemName.IsEmpty() ? TEXT("未标定星域") : SystemName + TEXT("星域"); }
	TWeakObjectPtr<const AJTSSpacecraftActor> DriverShip;
	int32 RouteIndex = INDEX_NONE;
	bool bAutoCruise = false;
	FString PlanetName;
	FString Coordinates;
	TArray<FJTSNavigationMapBody> Bodies;
	TArray<FJTSNavigationMapSystem> Systems;
	TSharedPtr<const FJTSNavigationTerrainPatch> Terrain;
	FVector2D ShipPosition = FVector2D::ZeroVector;
	FVector2D PlayerPosition = FVector2D::ZeroVector;
	FVector2D PlayerHeading = FVector2D(0, -1);
	FVector2D ShipHeading = FVector2D(0, -1);
	FVector2D NorthHeading = FVector2D(0, -1);
	float Altitude = 0.0f;
	float ShipSurfaceDistance = 0.0f;
	float GroundHalfWidth = 6000.0f;
	float TransitionSeconds = 1.4f;
	bool bGroundMap = false;
	bool bPlayerOnFoot = false;
	bool bHasShip = false;
};

/** Collects local UI data. No Actor Tick, RPC, spawning, or gameplay mutations. */
class SPACE_API FJTSNavigationMapModel
{
public:
	FJTSNavigationMapFrame Build(const AJTSSpaceWorldManager* Manager,
		const AJTSSpacecraftActor* Ship, const AJTSCharacter* Character, FVector2D Pan=FVector2D::ZeroVector, float Scale=1.f);
	static FString DistanceText(double Km);
	static FString EtaText(double Km, double ClosingKmPerSecond);
	static FBox2D PlaceLabel(FVector2D Size, FVector2D Desired, FVector2D Extent, const TArray<FBox2D>& Occupied);
	static FVector2D SurfaceCoordinates(const FVector& Position, const FVector& Center, const FQuat& PlanetRotation);
	static double AdvanceZoom(double Current, double Target, double DeltaSeconds, double TransitionSeconds);
	static FVector2D SystemDialPosition(float BearingDegrees, float RangeCentimeters);
	/** Ship-local spherical scanner: X forward, Y right, Z up. Same mapping for every contact. */
	static FVector ProjectSystemContact(const FVector& Delta, const FQuat& ShipRotation, double Range);

private:
	FName ActiveSystem;
	EJTSNavigationMapStage PreviousStage = EJTSNavigationMapStage::Interstellar;
	TWeakObjectPtr<const AActor> FocusBody;
	TSharedPtr<FJTSNavigationTerrainPatch> Terrain;
	void UpdateTerrain(const AJTSPlanetAnchor* Planet, const FVector& Position, const FVector& ViewForward, float HalfWidth);
};
