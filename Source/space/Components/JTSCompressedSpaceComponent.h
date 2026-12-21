#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "space/Components/JTSSpacecraftInterferenceComponent.h"
#include "JTSCompressedSpaceComponent.generated.h"

class AJTSPlanetAnchor;
class UDirectionalLightComponent;
class UPointLightComponent;
class UPostProcessComponent;
class UMaterialInstanceDynamic;

USTRUCT(BlueprintType)
struct SPACE_API FJTSSystemLighting
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FName Group;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0")) float Lux = 1;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="1700", ClampMax="12000")) float Kelvin = 6500;
};

USTRUCT(BlueprintType)
struct SPACE_API FJTSStellarPresentation
{
	GENERATED_BODY()
	/** References a single independent entry in Bodies. Its attached effects share its projection. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TObjectPtr<AActor> Core;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TArray<FJTSSystemLighting> Systems;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0")) float MinimumLux = 1;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float NearExposureEV = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float ShipFillCandela = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float DiscStartDegrees = 1.2f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float DiscEndDegrees = .6f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FName RadianceParameter;
};

/** All concrete references, astronomical coordinates and art adjustments belong to the level. */
USTRUCT(BlueprintType)
struct SPACE_API FJTSCompressedCelestialBody
{
	GENERATED_BODY()
	/** A gameplay PlanetAnchor, or a visual-only background actor. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TObjectPtr<AActor> Actor;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FVector NavigationPositionKilometers = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0.001")) double RadiusKilometers = 1.0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="1.0")) double VisualRadiusMultiplier = 1.0;
	/** Bodies in one local system retain their authored size/separation ratios through one shared transform.
	 * None keeps the independent presentation used for isolated bodies. Does not merge gameplay bubbles. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FName PresentationGroup;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bOverrideCenter = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(EditCondition="bOverrideCenter")) FVector CenterCm = FVector::ZeroVector;
	/** Zero uses the existing mesh or fragment hull calculation. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0")) double CoreRadiusCm = 0;
	/** Non-empty only for independently charted scenery without a host anchor. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FText IndependentDisplayName;
	/** Map-only field contribution for visual scenery; gameplay anchors use their existing gravity strength.
	 * Zero hides this body's field. Never enables physical gravity, collision or landing. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0")) double NavigationSurfaceGravity = 980.0;
	/** Opt visual-only bodies into flight proximity without creating gravity, landing or collision. Gameplay anchors always participate. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bEnableNearFlight = true;
	/** Keep the local cruise curve this far beyond the near shell, e.g. between close companions. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0", Units="cm")) double LocalFlightPadding = 0.0;
	/** Optional server-driven narrative intercept before this body's near-flight boundary. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FJTSFlightInterferenceSettings Interference;
	/** Local handling for a visual-only body; gameplay anchors use their own size adaptation. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="1.0")) double NearFlightSpeedMultiplier = 1.0;
	/** Reference for local handling and large-body transit. Zero disables both size adjustments. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0", Units="cm")) double NearFlightReferenceRadius = 21000.0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0", ClampMax="1")) double NearFlightSizeExponent = 0.5;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="1")) double NearFlightMaxSpeedMultiplier = 3.0;
	/** Width outside the near shell, proportional to the full authored radius; independent of navigation markers. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0.01")) double FlightTransitionDistanceRadii = 80.0;
	/** Level-owned retained width: resizing or retuning cannot shrink an established slowdown region. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0", Units="cm")) double FlightTransitionMinimumWidth = 0.0;
	/** Smaller positive values make attenuation gentler without moving the outer boundary. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0.01", ClampMax="12")) double FlightApproachExponent = 1.0;
	/** Soft geometric change budget, combined with the relative budget below. Zero for both disables adaptation. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0", Units="deg/s")) double FlightAngularChangeDegreesPerSecond = 8.0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0")) double FlightRelativeAngularChangePerSecond = 0.65;
};

/** Continuous compressed coordinates shared by distance, velocity and celestial presentation.
 * No Tick, authority mutations, asset selection, or planet gameplay lives here.
 */
UCLASS(ClassGroup=(Space), meta=(BlueprintSpawnableComponent))
class SPACE_API UJTSCompressedSpaceComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UJTSCompressedSpaceComponent();
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Space") TArray<FJTSCompressedCelestialBody> Bodies;
	/** Additional cruise scale in open space. One disables the deep-space ramp. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Space|Flight", meta=(ClampMin="1")) double DeepSpaceCruiseMultiplier = 1.0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Space|Flight", meta=(ClampMin="1", Units="cm")) double DeepSpaceBlendWidth = 1500000.0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Space", meta=(ClampMin="1.0")) double NearAltitudeCentimeters = 17690.0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Space", meta=(ClampMin="0.001")) double FreeSpaceKilometersPerCentimeter = 60.0;
	/** Padding beyond the entire group's enclosed near-flight shells, in group radii. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Space|Presentation", meta=(ClampMin="0")) double GroupLocalPaddingRadii = 0.25;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Space|Presentation", meta=(ClampMin="1")) double GroupTransitionRadii = 4.0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Space|Presentation") FJTSStellarPresentation Star;
	/** Driven by the finished local camera, independently of replicated flight updates. */
	void UpdateStellarView(const FVector& Camera, const AActor* Ship, double HorizontalFov, int32 Width);
	struct FWarpEnvelope
	{
		FVector Center;
		double Inner, Outer;
		double LeaveRadius() const { return Inner + .05 * (Outer - Inner); }
	};
	int32 NumWarpEnvelopes() const { return Groups.Num(); }
	FWarpEnvelope GetWarpEnvelope(int32 Index) const;
	bool OutsideLocalSystems(const FVector& Position, bool bWasOutside) const;
	bool IsStellarCore(const AActor* Actor) const { return Actor && Star.Core == Actor; }
	bool IsConfigured() const { return !Bodies.IsEmpty(); }
	UFUNCTION(BlueprintCallable, Category="Space") void CaptureAuthoredBodies(bool bRestorePrevious = true);
	UFUNCTION(BlueprintPure, Category="Space") FVector NavigationPosition(const FVector& WorldPosition) const;
	UFUNCTION(BlueprintPure, Category="Space") FVector NavigationVelocity(const FVector& Position, const FVector& Velocity) const;
	UFUNCTION(BlueprintPure, Category="Space") double RangeCentimeters(const FVector& Position, const AActor* Body) const;
	UFUNCTION(BlueprintPure, Category="Space") double RouteKilometers(const AActor* First, const AActor* Second) const;
	UFUNCTION(BlueprintPure, Category="Space") AJTSPlanetAnchor* ContainingPlanet(const FVector& Position) const;
	/** Includes opted-in non-collidable bodies; never makes them a gameplay/landing planet. */
	UFUNCTION(BlueprintPure, Category="Space") AActor* ContainingNearFlightBody(const FVector& Position) const;
	UFUNCTION(BlueprintPure, Category="Space") double AuthoredRadius(const AActor* Body) const;
	UFUNCTION(BlueprintPure, Category="Space") FVector AuthoredCenter(const AActor* Body) const;
	/** Rendered centre, which follows the group's shared transform; never a gravity/landing reference. */
	UFUNCTION(BlueprintPure, Category="Space") FVector PresentationCenter(const FVector& Position, const AActor* Body) const;
	UFUNCTION(BlueprintPure, Category="Space") double FlightTransitionWidth(const AActor* Body) const;
	UFUNCTION(BlueprintPure, Category="Space") double VisualScale(const FVector& Position, const AActor* Body) const;
	UFUNCTION(BlueprintPure, Category="Space") double DisplayRadiusKilometers(const AActor* Body) const;
	double ApparentDiameterRadians(const FVector& Position, const AActor* Body) const;
	UFUNCTION(BlueprintPure, Category="Space") double BubbleRadius(const AActor* Body) const;
	/** Continuous physical speed field: all overlapping body contributions are normalized and blended in log-speed space.
	 * The unboosted FlightDirection command supplies geometric growth/shrink rate; reversing it gives the same field.
	 * Ordinary/Shift retain their input ratio. No camera, visibility or marker query participates.
	 * Marker distances and anisotropic NAV derivatives cannot cause a physical crawl. Exponent <= 0 disables outer fields.
	 * NearBoundaryMultiplier is retained for existing Blueprint callers; the field joins local handling directly.
	 */
	UFUNCTION(BlueprintPure, Category="Space") double CruiseApproachMultiplier(const FVector& Position,
		const FVector& FlightDirection, double CruiseMultiplier, double NearBoundaryMultiplier, double Exponent) const;
	/** Bounds a cruise simulation step by remaining near-bubble clearance, including before marker entry. */
	double CruiseSimulationStep(const FVector& Position, const FVector& WorldVelocity, double RemainingSeconds) const;
	/** Finds the earliest gameplay bubble crossed by a movement segment, including fast fly-throughs. */
	bool ClipAtFirstBubbleEntry(const FVector& Start, const FVector& End, FVector& OutPosition) const;
	double LocalKilometersPerCentimeter() const { return 14.0 / NearAltitudeCentimeters; }
	bool ContainsBody(const AActor* Body) const;
	void ApplyPresentation(const FVector& Position);
	void RestorePresentation();
private:
	struct FCapturedBody
	{
		TWeakObjectPtr<AActor> Body;
		TWeakObjectPtr<AActor> Visual;
		FVector Center, Location, Scale, Navigation;
		FName GroupName;
		int32 GroupIndex = INDEX_NONE;
		double Radius = 1.0, PhysicalRadius = 1.0, Multiplier = 1.0;
		bool bCollisionEnabled = false;
		bool bNearFlight = false;
		double DeepSpaceStart = 0.0, DeepSpaceWidth = 1.0;
		// Extra allowance for passing large non-landable bodies, in base speed units.
		double FlybyAllowance = 0.;
		double NearSpeed = 1.0, TransitionWidth = 1.0, ApproachExponent = 1.0;
		double AngularChange = 0.0, RelativeAngularChange = 0.0;
	};
	struct FCapturedGroup
	{
		FName Name;
		int32 PrimaryIndex = INDEX_NONE;
		double Inner = 1.0, Outer = 1.0;
	};
	struct FCoordinateKnot { double World, Navigation; };
	struct FLightSample
	{
		int32 Group;
		double Distance;
		FVector2D LuxKelvin;
	};
	TArray<FLightSample> LightSamples;
	UPROPERTY(Transient) TObjectPtr<UDirectionalLightComponent> LocalKey;
	UPROPERTY(Transient) TObjectPtr<UPointLightComponent> LocalFill;
	UPROPERTY(Transient) TObjectPtr<UPostProcessComponent> LocalExposure;
	struct FStellarLayer
	{
		TWeakObjectPtr<class UStaticMeshComponent> Mesh;
		TWeakObjectPtr<UMaterialInstanceDynamic> Material;
		float Radiance;
	};
	TArray<FStellarLayer> Layers;
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInterface>> Originals;
	void RestoreStellarView();
	double StellarScale(const FCapturedBody& Core, const FVector& Camera) const;
	TArray<FCapturedBody> Captured;
	TArray<FCapturedGroup> Groups;
	TArray<FCoordinateKnot> Axes[3];
	const FCapturedBody* Find(const AActor* Body) const;
	double MapAxis(int32 Axis, double Value) const;
	FVector BasePosition(const FVector& Position) const;
	double GroupVisualScale(const FVector& Position, const FCapturedGroup& Group) const;
};
