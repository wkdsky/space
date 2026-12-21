// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineTypes.h"
#include "GameFramework/Actor.h"
#include "space/World/JTSCelestialNavigationTypes.h"

#include "JTSPlanetAnchor.generated.h"

class AActor;
class UPrimitiveComponent;
class USceneComponent;
class UWorld;
class UJTSPlanetFragmentEnvelopeComponent;
class UJTSPlanetSurfaceCutComponent;

/** Result from one radial query against a planet's real gameplay mesh collision. */
USTRUCT(BlueprintType)
struct SPACE_API FJTSPlanetSurfaceHit
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Planet|Surface")
	bool bBlockingHit = false;

	UPROPERTY(BlueprintReadOnly, Category = "Planet|Surface")
	FVector ImpactPoint = FVector::ZeroVector;

	/** The actual collision normal from the gameplay mesh, oriented outward when necessary. */
	UPROPERTY(BlueprintReadOnly, Category = "Planet|Surface")
	FVector ImpactNormal = FVector::UpVector;

	UPROPERTY(BlueprintReadOnly, Category = "Planet|Surface")
	FVector TraceStart = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "Planet|Surface")
	FVector TraceEnd = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "Planet|Surface")
	float Distance = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Planet|Surface")
	TObjectPtr<AActor> HitActor = nullptr;

	UPROPERTY(BlueprintReadOnly, Category = "Planet|Surface")
	TObjectPtr<UPrimitiveComponent> HitComponent = nullptr;
};

/** A small authored/runtime surface frame for POIs, spawn anchors, and future region generation. */
USTRUCT(BlueprintType)
struct SPACE_API FJTSPlanetSurfaceFrame
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Planet|Surface")
	FVector Location = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "Planet|Surface")
	FVector Up = FVector::UpVector;

	UPROPERTY(BlueprintReadOnly, Category = "Planet|Surface")
	FVector Forward = FVector::ForwardVector;

	UPROPERTY(BlueprintReadOnly, Category = "Planet|Surface")
	FVector Right = FVector::RightVector;

	UPROPERTY(BlueprintReadOnly, Category = "Planet|Surface")
	FTransform Transform = FTransform::Identity;
};

/**
 * Gameplay definition for one real spherical planet in the persistent SpaceWorld.
 *
 * The manually placed GameplaySurfaceActor / GameplaySurfaceComponent owns the visible mesh and
 * collision. This actor only supplies centre-relative queries, future non-surface gravity bounds, travel thresholds,
 * and authored surface-anchor helpers. It never loads a local mesh asset and never owns a fake
 * tangent-plane gameplay surface.
 */
UCLASS(BlueprintType)
class SPACE_API AJTSPlanetAnchor : public AActor
{
	GENERATED_BODY()

public:
	AJTSPlanetAnchor();
	/** Placement limit relative to the local radial up vector; each planet authors its own limit. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Planet|Surface", meta=(ClampMin="0", ClampMax="90"))
	float MaximumPlacementSlopeDegrees = 90;
	UFUNCTION(BlueprintPure, Category="Planet|Surface")
	bool IsSurfacePlacementAllowed(const FJTSPlanetSurfaceHit& Hit) const;
	/** Find nearby supported ground at a slope-foot transition without accepting the steep face. */
	UFUNCTION(BlueprintCallable, Category="Planet|Surface")
	bool FindSurfacePlacementSupport(const FVector& WorldPoint, float SearchRadius, FJTSPlanetSurfaceHit& OutHit) const;

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UFUNCTION(BlueprintPure, Category = "Planet")
	FName GetPlanetId() const;

	FText GetNavigationDisplayName() const { return NavigationDisplayName.IsEmpty() ? FText::FromName(PlanetId) : NavigationDisplayName; }
	bool ShouldShowOnStarChart() const { return bShowOnStarChart; }
	bool ShouldShowScreenMarker() const { return bShowScreenMarker; }
	int32 GetNavigationPaletteIndex() const { return NavigationPaletteIndex; }
	float GetNavigationMarkerDistance() const { return NavigationMarkerDistance; }
	float GetNavigationMarkerRangeKilometers() const { return NavigationMarkerRangeKilometers; }
	/** A UI discovery requirement; never changes physical travel or landing. */
	bool IsNavigationDiscovered() const;
	bool IsNavigationCoordinateDiscovered(FName CoordinateId) const;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Planet|Navigation") FName NavigationRequiredImportantItem;
	double GetCruiseApproachExponent(double Fallback) const { return CruiseApproachExponentOverride > 0.0f ? CruiseApproachExponentOverride : Fallback; }
	float GetCruiseApproachExpansionDegreesPerSecond() const { return CruiseApproachExpansionDegreesPerSecond; }
	/** Uses full authored size, never the changing distant presentation scale. */
	UFUNCTION(BlueprintPure, Category = "Planet|Flight")
	double GetNearFlightSpeedMultiplier(double AuthoredRadius) const;
	const TArray<FJTSCelestialBackgroundNavigation>& GetBackgroundNavigation() const { return BackgroundNavigation; }

	/** Centre of this gameplay planet. By default it is this actor's location. */
	UFUNCTION(BlueprintPure, Category = "Planet")
	FVector GetPlanetCenter() const;

	/** Coarse radius for UI, altitude approximation, approach, arc distance, and a lower bound for radial trace coverage; never authoritative ground or gravity direction. */
	UFUNCTION(BlueprintPure, Category = "Planet")
	float GetApproximateRadius() const;

	/** Radius used for angular size. Prefers the authored surface mesh bounds, then ApproximateRadius. */
	UFUNCTION(BlueprintPure, Category = "Planet|Presentation")
	float GetVisualRadius() const;

	/** Compatibility name retained for existing flight/Blueprint references. */
	UFUNCTION(BlueprintPure, Category = "Planet", meta = (DeprecatedFunction, DeprecationMessage = "Use GetApproximateRadius."))
	float GetPlanetRadius() const;

	UFUNCTION(BlueprintPure, Category = "Planet|Surface")
	AActor* GetGameplaySurfaceActor() const;

	UFUNCTION(BlueprintPure, Category = "Planet|Surface")
	UPrimitiveComponent* GetGameplaySurfaceComponent() const;

	UFUNCTION(BlueprintPure, Category = "Planet|Surface")
	bool HasGameplaySurface() const;

	/** Extra clearance around every real surface, including disconnected fragments. */
	UFUNCTION(BlueprintPure, Category = "Planet|Surface")
	float GetFlightCollisionClearance() const { return FMath::IsFinite(FlightCollisionClearance) ? FMath::Max(0.0f, FlightCollisionClearance) : 0.0f; }

	/** A debris field has one near-flight region, but no continuous radial terrain canopy. */
	UFUNCTION(BlueprintPure, Category = "Planet|Surface")
	bool IsFragmentedGameplaySurface() const { return bFragmentedGameplaySurface; }
	UFUNCTION(BlueprintPure, Category = "Planet|Surface")
	UJTSPlanetFragmentEnvelopeComponent* GetFragmentEnvelope() const { return FragmentEnvelope; }
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Planet|Surface")
	TObjectPtr<UJTSPlanetFragmentEnvelopeComponent> FragmentEnvelope;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Planet|Surface")
	TObjectPtr<UJTSPlanetSurfaceCutComponent> SurfaceCuts;

	/** Query the configured real mesh directly, including meshes that ignore Visibility. */
	bool TraceGameplaySurfaceSegment(const FVector& TraceStart, const FVector& TraceEnd, FHitResult& OutTraceHit) const;

	/** True for the configured mesh actor/component and actors attached to it. */
	bool OwnsGameplaySurfaceActor(const AActor* Candidate) const;

	UFUNCTION(BlueprintPure, Category = "Planet|Gravity")
	bool IsGravityEnabled() const;

	UFUNCTION(BlueprintPure, Category = "Planet|Gravity")
	float GetGravityStrength() const;

	/** Future non-Surface altitude gate, measured above ApproximateRadius. Surface characters ignore it. */
	UFUNCTION(BlueprintPure, Category = "Planet|Gravity")
	float GetGravityInfluenceRange() const;

	/** Broad proximity query retained for Blueprint compatibility; it never controls spacecraft orientation. */
	UFUNCTION(BlueprintPure, Category = "Planet|Travel")
	float GetSpaceExitRange() const;

	UFUNCTION(BlueprintPure, Category = "Planet|Travel")
	bool IsWithinSpaceExitRange(const FVector& WorldPosition) const;

	UFUNCTION(BlueprintPure, Category = "Planet|Gravity")
	bool IsWithinGravityInfluence(const FVector& WorldPosition) const;

	UFUNCTION(BlueprintPure, Category = "Planet|Surface")
	FVector GetRadialUpVector(const FVector& WorldPosition) const;

	UFUNCTION(BlueprintPure, Category = "Planet|Gravity")
	FVector GetGravityDirection(const FVector& WorldPosition) const;

	UFUNCTION(BlueprintPure, Category = "Planet|Surface")
	float GetApproximateAltitude(const FVector& WorldPosition) const;

	/**
	 * Resolves signed altitude from the real mesh along this position's radial direction. Positive is
	 * outside the surface. ApproximateRadius is deliberately not involved.
	 */
	UFUNCTION(BlueprintPure, Category = "Planet|Surface")
	bool GetAltitudeAboveSurface(const FVector& WorldPosition, float& OutAltitude) const;

	/**
	 * Traces across the configured gameplay mesh and accepts its real collision surface.
	 * This intentionally uses mesh collision rather than an approximate-radius sphere.
	 */
	UFUNCTION(BlueprintCallable, Category = "Planet|Surface")
	bool TraceToSurface(const FVector& WorldPosition, FJTSPlanetSurfaceHit& OutSurfaceHit) const;

	UFUNCTION(BlueprintCallable, Category = "Planet|Surface")
	bool ProjectPointToSurface(const FVector& WorldPosition, FJTSPlanetSurfaceHit& OutSurfaceHit) const;

	/**
	 * Performs a short, local trace in the current radial gravity direction. Unlike TraceToSurface,
	 * this never crosses the entire planet and is therefore suitable for landing checks, caves, pits,
	 * uneven terrain, and future procedural collision.
	 */
	UFUNCTION(BlueprintCallable, Category = "Planet|Surface")
	bool ProbeSurfaceAlongGravity(
		const FVector& StartLocation,
		float MaxDistance,
		FJTSPlanetSurfaceHit& OutSurfaceHit) const;

	UFUNCTION(BlueprintCallable, Category = "Planet|Surface")
	bool GetSurfaceNormalAt(const FVector& WorldPosition, FVector& OutSurfaceNormal) const;

	/** Builds an X-forward/Y-right/Z-up frame from actual mesh collision. */
	UFUNCTION(BlueprintCallable, Category = "Planet|Surface")
	bool GetSurfaceFrameAt(
		const FVector& WorldPosition,
		const FVector& PreferredForward,
		FJTSPlanetSurfaceFrame& OutSurfaceFrame) const;

	/** Builds a real-mesh surface frame from a local gravity-direction probe. */
	UFUNCTION(BlueprintCallable, Category = "Planet|Surface")
	bool GetSurfaceFrameAlongGravity(
		const FVector& StartLocation,
		float MaxDistance,
		const FVector& PreferredForward,
		FJTSPlanetSurfaceFrame& OutSurfaceFrame) const;

	UFUNCTION(BlueprintPure, Category = "Planet|Surface")
	FVector ProjectDirectionToSurfaceTangent(const FVector& WorldDirection, const FVector& WorldPosition) const;

	UFUNCTION(BlueprintPure, Category = "Planet|Surface")
	FRotator MakeSurfaceAlignedRotation(const FVector& WorldPosition, const FVector& PreferredForward) const;

	/** Snaps an authored actor to the real mesh and aligns its local Z axis with the actual surface normal. */
	UFUNCTION(BlueprintCallable, Category = "Planet|Surface")
	bool SnapActorToPlanetSurface(AActor* ActorToSnap, float SurfaceOffset = 0.0f);

	/** Uniform random outward unit vector, for future spherical placement helpers. */
	UFUNCTION(BlueprintPure, Category = "Planet|Generation")
	FVector RandomDirectionOnSphere() const;

	/** Converts a coarse surface arc distance into its central angle for spherical-cap generation. */
	UFUNCTION(BlueprintPure, Category = "Planet|Generation")
	float ArcDistanceToAngleRadians(float ArcDistance) const;

	/** Picks a point within a spherical cap, then resolves it against real mesh collision. */
	UFUNCTION(BlueprintCallable, Category = "Planet|Generation")
	bool RandomPointInSurfaceCap(
		const FVector& CenterDirection,
		float ArcDistance,
		FJTSPlanetSurfaceHit& OutSurfaceHit) const;

	/** Approximate geodesic distance using the planet radius and radial directions. */
	UFUNCTION(BlueprintPure, Category = "Planet|Generation")
	float ApproximateSurfaceArcDistance(const FVector& WorldPositionA, const FVector& WorldPositionB) const;

	/** Generic landing/POI transform. An authored LandingAnchorActor wins; fallback comes from real surface collision. */
	UFUNCTION(BlueprintPure, Category = "Planet|Landing")
	FTransform GetLandingTransform() const;

	/**
	 * Resolves LandingAnchorActor against the real gameplay mesh. This deliberately has no legacy
	 * transform fallback so real-planet startup can require an authored landing anchor.
	 */
	UFUNCTION(BlueprintCallable, Category = "Planet|Landing")
	bool GetLandingSurfaceTransform(FTransform& OutLandingTransform) const;

	/** Generic approach transform around the real planet centre. */
	UFUNCTION(BlueprintPure, Category = "Planet|Approach")
	FTransform GetApproachEntryTransform() const;

	UFUNCTION(BlueprintPure, Category = "Planet|Content")
	bool HasPlanetContentLevel() const;

	const TSoftObjectPtr<UWorld>& GetPlanetContentLevel() const;
	FTransform GetPlanetContentTransform() const;

	/** Compatibility alias. Exterior is no longer separate from gameplay; returns PlanetCenter. */
	UFUNCTION(BlueprintPure, Category = "Planet|LegacyFlatSurface", meta = (DeprecatedFunction, DeprecationMessage = "Use GetPlanetCenter."))
	FVector GetExteriorCenter() const;

	UFUNCTION(BlueprintPure, Category = "Planet|LegacyFlatSurface", meta = (DeprecatedFunction, DeprecationMessage = "Use GetApproximateAltitude."))
	float GetExteriorAltitude(const FVector& WorldPosition) const;

	UFUNCTION(BlueprintPure, Category = "Planet|LegacyFlatSurface", meta = (DeprecatedFunction, DeprecationMessage = "Use GetGravityDirection."))
	FVector GetDirectionToPlanet(const FVector& WorldPosition) const;

	UFUNCTION(BlueprintPure, Category = "Planet|LegacyFlatSurface", meta = (DeprecatedFunction, DeprecationMessage = "A real gameplay mesh is configured through GameplaySurfaceActor."))
	AActor* GetExteriorVisualActor() const;

	/** Legacy flat-streamed-surface frame retained only for serialized Blueprint compatibility. */
	UFUNCTION(BlueprintPure, Category = "Planet|LegacyFlatSurface", meta = (DeprecatedFunction, DeprecationMessage = "Real planets have no authoritative flat surface frame."))
	FTransform GetSurfaceFrameTransform() const;

	UFUNCTION(BlueprintPure, Category = "Planet|LegacyFlatSurface", meta = (DeprecatedFunction, DeprecationMessage = "Use GetRadialUpVector or GetSurfaceFrameAt."))
	FVector SurfaceLocalToWorld(const FVector& SurfaceLocalPosition) const;

	UFUNCTION(BlueprintPure, Category = "Planet|LegacyFlatSurface", meta = (DeprecatedFunction, DeprecationMessage = "Real planets have no authoritative flat surface frame."))
	FVector WorldToSurfaceLocal(const FVector& WorldPosition) const;

	UFUNCTION(BlueprintPure, Category = "Planet|LegacyFlatSurface", meta = (DeprecatedFunction, DeprecationMessage = "Use GetRadialUpVector or GetSurfaceNormalAt."))
	FVector GetSurfaceUpVector() const;

	UFUNCTION(BlueprintPure, Category = "Planet|LegacyFlatSurface", meta = (DeprecatedFunction, DeprecationMessage = "Use GetApproximateAltitude or TraceToSurface."))
	float GetSurfaceAltitude(const FVector& WorldPosition) const;

	UFUNCTION(BlueprintPure, Category = "Planet|LegacyFlatSurface", meta = (DeprecatedFunction, DeprecationMessage = "A real planet centre is its actor location or CenterActor."))
	FVector GetRecommendedExteriorCenter() const;

	UFUNCTION(BlueprintCallable, Category = "Planet|LegacyFlatSurface", meta = (DeprecatedFunction, DeprecationMessage = "A real planet centre is configured by the anchor transform or CenterActor."))
	void SetExteriorCenterToRecommended();

	bool HasSurfaceLevel() const;
	const TSoftObjectPtr<UWorld>& GetSurfaceLevel() const;

	/** This body's distance from the Sun, in kilometres. Any two bodies derive their route from these. */
	UFUNCTION(BlueprintPure, Category = "Planet|Cruise")
	float GetHeliocentricDistanceKilometers() const;

	/** Parent body for a short local transfer, such as Deimos orbiting Mars. None for an independent body. */
	UFUNCTION(BlueprintPure, Category = "Planet|Cruise")
	FName GetParentPlanetId() const;

	/** Optional paired presentation; the references and visual separation are authored in the level. */
	AJTSPlanetAnchor* GetCelestialCompanion() const { return CelestialCompanion; }
	/** Non-interactive bodies that share this anchor's local sky and cruise presentation. */
	const TArray<TObjectPtr<AActor>>& GetCelestialBackgroundActors() const { return CelestialBackgroundActors; }
	AActor* GetCelestialBackgroundCompanion() const { return CelestialBackgroundCompanion; }
	float GetCompanionApparentSeparationCentimeters() const { return CompanionApparentSeparationCentimeters; }
	float GetCompanionDistantSizeMultiplier() const { return FMath::IsFinite(CompanionDistantSizeMultiplier) ? FMath::Max(0.01f, CompanionDistantSizeMultiplier) : 1.0f; }

	/**
	 * Altitude at which the flight HUD leaves the near-surface tape and shows a planet bearing.
	 * The value sits inside the existing takeoff-to-space-flight band.
	 */
	UFUNCTION(BlueprintPure, Category = "Planet|Travel")
	float GetNavigationHandoffAltitude() const;

	UFUNCTION(BlueprintPure, Category = "Planet|Travel")
	float GetTakeoffTransitionAltitude() const;

	UFUNCTION(BlueprintPure, Category = "Planet|Travel")
	float GetSpaceFlightAltitude() const;

	UFUNCTION(BlueprintPure, Category = "Planet|LegacyFlatSurface", meta = (DeprecatedFunction, DeprecationMessage = "Use planet content streaming instead of a flat surface level."))
	float GetSurfaceUnloadAltitude() const;

	UFUNCTION(BlueprintPure, Category = "Planet|LegacyFlatSurface", meta = (DeprecatedFunction, DeprecationMessage = "Use planet content streaming instead of a flat surface level."))
	float GetSurfaceLoadAltitude() const;

	UFUNCTION(BlueprintPure, Category = "Planet|Travel")
	float GetApproachTransitionAltitude() const;

	UFUNCTION(BlueprintPure, Category = "Planet|Landing")
	float GetLandingApproachRange() const;

	UFUNCTION(BlueprintPure, Category = "Planet|Landing")
	float GetLandingAssistAltitude() const;

	UFUNCTION(BlueprintPure, Category = "Planet|State")
	bool IsActivePlanet() const;

	void SetActivePlanet(bool bInIsActivePlanet);

private:
	bool TraceRadialDirectionToSurface(const FVector& RadialDirection, float CandidateDistance, FJTSPlanetSurfaceHit& OutSurfaceHit) const;
	FVector GetFallbackTangent(const FVector& UpVector) const;
	FTransform BuildSurfaceTransform(const FJTSPlanetSurfaceHit& SurfaceHit, const FVector& PreferredForward) const;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Planet", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<USceneComponent> SceneRoot;

	/** Stable logical identifier. It intentionally does not depend on a LocalAssets mesh. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Planet", meta = (AllowPrivateAccess = "true"))
	FName PlanetId = TEXT("Moon");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Planet|Navigation", meta = (AllowPrivateAccess = "true"))
	FText NavigationDisplayName;
	/** Navigation discovery is independent of gameplay registration, collision and gravity. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Planet|Navigation", meta = (AllowPrivateAccess = "true"))
	bool bShowOnStarChart = true;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Planet|Navigation", meta = (AllowPrivateAccess = "true"))
	bool bShowScreenMarker = true;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Planet|Navigation", meta = (AllowPrivateAccess = "true", ClampMin = "0", ClampMax = "2"))
	int32 NavigationPaletteIndex = 2;
	/** Fixed ship-to-centre range for every occupant's marker. Authored independently of the camera and visual scaling. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Planet|Navigation", meta = (AllowPrivateAccess = "true", ClampMin = "0", Units = "cm"))
	float NavigationMarkerDistance = 100000.0f;
	/** Fixed simulated ship-to-centre trigger distance. Zero retains the legacy world-distance setting. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Planet|Navigation", meta = (AllowPrivateAccess = "true", ClampMin = "0", Units = "km"))
	float NavigationMarkerRangeKilometers = 0.0f;
	/** Per-body approach curve for compressed space. Zero uses the spacecraft's fallback.
	 * Smaller positive strengths give gentler attenuation inside the same wide region. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Planet|Navigation", meta = (AllowPrivateAccess = "true", ClampMin = "0", ClampMax = "12"))
	float CruiseApproachExponentOverride = 0.0f;
	/** Legacy marker-envelope setting, retained for serialized assets. Geometric change
	 * adaptation is configured for every body on CompressedSpace, including visual-only bodies. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Planet|Navigation", meta = (AllowPrivateAccess = "true", ClampMin = "0", Units = "deg/s"))
	float CruiseApproachExpansionDegreesPerSecond = 0.0f;
	/** Zero disables size adaptation. Set a shared reference radius in level/Blueprint tuning. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Planet|Flight", meta = (AllowPrivateAccess = "true", ClampMin = "0", Units = "cm"))
	float NearFlightReferenceRadius = 0.0f;
	/** Sublinear growth preserves precise control on large planets and debris fields. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Planet|Flight", meta = (AllowPrivateAccess = "true", ClampMin = "0", ClampMax = "1"))
	float NearFlightSizeExponent = 0.5f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Planet|Flight", meta = (AllowPrivateAccess = "true", ClampMin = "1"))
	float NearFlightMaxSpeedMultiplier = 3.0f;
	/** Labels for existing backgrounds; membership still comes from CelestialBackgroundActors. */
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Planet|Navigation", meta = (AllowPrivateAccess = "true"))
	TArray<FJTSCelestialBackgroundNavigation> BackgroundNavigation;

	/** Optional centre override. If unset, GetActorLocation() is the planet centre. */
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Planet", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<AActor> CenterActor;

	/** Coarse radius for altitude approximation, approach, spherical spawning, and arc distance; never gravity direction. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Planet", meta = (AllowPrivateAccess = "true", ClampMin = "1.0", UIMin = "1.0"))
	float ApproximateRadius = 1800.0f;

	/** The manually placed real gameplay mesh actor, for example MoonPlanet in L_SpaceWorld. */
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Planet|Surface", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<AActor> GameplaySurfaceActor;

	/** Preferred component when GameplaySurfaceActor has more than one collision primitive. If it cannot answer a surface trace, sibling collision components on the configured actor are tried automatically. */
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Planet|Surface", meta = (AllowPrivateAccess = "true", UseComponentPicker, AllowAnyActor))
	TObjectPtr<UPrimitiveComponent> GameplaySurfaceComponent;

	/** Expands the whole spacecraft sweep in near flight. Zero preserves existing planet behavior. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Planet|Surface", meta = (AllowPrivateAccess = "true", ClampMin = "0.0", Units = "cm"))
	float FlightCollisionClearance = 0.0f;

	/** Treat the full authored bounds as the near-flight region. Individual real surfaces use whole-hull clearance sweeps. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Planet|Surface", meta = (AllowPrivateAccess = "true"))
	bool bFragmentedGameplaySurface = false;

	/** Retained for serialized Blueprint/API compatibility. Configured real planets use a direct GameplaySurfaceComponent trace instead of a world channel trace. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Planet|Surface", meta = (AllowPrivateAccess = "true"))
	TEnumAsByte<ECollisionChannel> SurfaceTraceChannel = ECC_Visibility;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Planet|Surface", meta = (AllowPrivateAccess = "true", ClampMin = "1.0", UIMin = "1.0"))
	float SurfaceTraceOuterPadding = 500.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Planet|Debug", meta = (AllowPrivateAccess = "true"))
	bool bDebugPlanetSurface = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Planet|Gravity", meta = (AllowPrivateAccess = "true"))
	bool bEnableGravity = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Planet|Gravity", meta = (AllowPrivateAccess = "true", ClampMin = "0.0", UIMin = "0.0"))
	float GravityStrength = 980.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Planet|Gravity", meta = (AllowPrivateAccess = "true", ClampMin = "0.0", UIMin = "0.0"))
	float GravityInfluenceRange = 12000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Planet|Travel", meta = (AllowPrivateAccess = "true", ClampMin = "0.0", UIMin = "0.0"))
	float SpaceExitRange = 15000.0f;

	/**
	 * Distance from the Sun in kilometres. The felt route between two bodies is the difference of
	 * these values, so a newly placed body can be flown to every existing body without a route table.
	 * Zero keeps the body local-only, which is how an unconfigured test planet stays inert.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Planet|Cruise", meta = (AllowPrivateAccess = "true", ClampMin = "0.0", UIMin = "0.0"))
	float HeliocentricDistanceKilometers = 0.0f;

	/** Set on a moon so Mars↔Deimos stays a local transfer instead of another interplanetary cruise. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Planet|Cruise", meta = (AllowPrivateAccess = "true"))
	FName ParentPlanetId = NAME_None;

	/** Reciprocal companion for a compact local route with synchronized, reversible scale changes. */
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Planet|Presentation", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<AJTSPlanetAnchor> CelestialCompanion;

	/** Visual-only members of this local sky. They are never registered as gameplay planets. */
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Planet|Presentation", meta = (AllowPrivateAccess = "true"))
	TArray<TObjectPtr<AActor>> CelestialBackgroundActors;

	/** Optional visual member used as this body's local-route companion, without creating gameplay there. */
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Planet|Presentation", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<AActor> CelestialBackgroundCompanion;

	/** Separation used to calibrate the distant disk, in this level's full-size body units. Zero disables pairing. */
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Planet|Presentation", meta = (AllowPrivateAccess = "true", ClampMin = "0.0", UIMin = "0.0"))
	float CompanionApparentSeparationCentimeters = 0.0f;

	/** Apparent size of this body at its companion; does not change its full local size. */
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Planet|Presentation", meta = (AllowPrivateAccess = "true", ClampMin = "0.01"))
	float CompanionDistantSizeMultiplier = 1.0f;

	/** Optional future per-planet content level. It is not a flat gameplay-surface authority. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Planet|Content", meta = (AllowPrivateAccess = "true"))
	TSoftObjectPtr<UWorld> PlanetContentLevel;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Planet|Content", meta = (AllowPrivateAccess = "true"))
	FTransform PlanetContentTransform = FTransform::Identity;

	/** An authored landing/POI actor remains valid on a real mesh. */
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Planet|Landing", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<AActor> LandingAnchorActor;

	/** Retained solely for existing Blueprint defaults. New content should use LandingAnchorActor or surface queries. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Planet|LegacyFlatSurface", meta = (AllowPrivateAccess = "true", DeprecatedProperty, DeprecationMessage = "Use LandingAnchorActor or SnapActorToPlanetSurface."))
	FTransform LandingAnchorTransform = FTransform::Identity;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Planet|LegacyFlatSurface", meta = (AllowPrivateAccess = "true", DeprecatedProperty, DeprecationMessage = "Use LandingAnchorActor or surface queries."))
	bool bUseLegacyLandingAnchorTransform = false;

	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Planet|Approach", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<AActor> ApproachEntryAnchorActor;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Planet|Approach", meta = (AllowPrivateAccess = "true"))
	bool bUseApproachEntryTransform = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Planet|Approach", meta = (AllowPrivateAccess = "true", EditCondition = "bUseApproachEntryTransform"))
	FTransform ApproachEntryTransform = FTransform::Identity;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Planet|Approach", meta = (AllowPrivateAccess = "true", ClampMin = "0.0", UIMin = "0.0"))
	float DefaultApproachEntryDistance = 8000.0f;

	/** Height above the coarse surface where tangent/planet-radial flight releases to free flight. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Planet|Travel", meta = (AllowPrivateAccess = "true", ClampMin = "0.0", UIMin = "0.0"))
	float TakeoffTransitionAltitude = 3000.0f;

	/** Height above the coarse surface where Takeoff hands over to deep-space flight and releases the departure target. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Planet|Travel", meta = (AllowPrivateAccess = "true", ClampMin = "0.0", UIMin = "0.0"))
	float SpaceFlightAltitude = 6000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Planet|LegacyFlatSurface", meta = (AllowPrivateAccess = "true", DeprecatedProperty, DeprecationMessage = "Use optional planet content streaming thresholds."))
	float SurfaceUnloadAltitude = 15000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Planet|LegacyFlatSurface", meta = (AllowPrivateAccess = "true", DeprecatedProperty, DeprecationMessage = "Use optional planet content streaming thresholds."))
	float SurfaceLoadAltitude = 12000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Planet|Approach", meta = (AllowPrivateAccess = "true", ClampMin = "0.0", UIMin = "0.0"))
	float ApproachTransitionAltitude = 8000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Planet|Landing", meta = (AllowPrivateAccess = "true", ClampMin = "0.0", UIMin = "0.0"))
	float LandingApproachRange = 6000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Planet|Landing", meta = (AllowPrivateAccess = "true", ClampMin = "0.0", UIMin = "0.0"))
	float LandingAssistAltitude = 1200.0f;

	/** ---- Retained flat-surface fields: serialized compatibility only; no real-planet runtime path reads them. ---- */

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Planet|LegacyFlatSurface", meta = (AllowPrivateAccess = "true", DeprecatedProperty, DeprecationMessage = "Use ApproximateRadius."))
	float PlanetRadius = 1800.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Planet|LegacyFlatSurface", meta = (AllowPrivateAccess = "true", DeprecatedProperty, DeprecationMessage = "A real planet centre comes from the anchor transform or CenterActor."))
	FVector ExteriorCenter = FVector::ZeroVector;

	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Planet|LegacyFlatSurface", meta = (AllowPrivateAccess = "true", DeprecatedProperty, DeprecationMessage = "The gameplay mesh itself is the planet visual."))
	TObjectPtr<AActor> ExteriorVisualActor;

	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Planet|LegacyFlatSurface", meta = (AllowPrivateAccess = "true", DeprecatedProperty, DeprecationMessage = "Real planets have no authoritative flat surface anchor."))
	TObjectPtr<AActor> SurfaceAnchorActor;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Planet|LegacyFlatSurface", meta = (AllowPrivateAccess = "true", DeprecatedProperty, DeprecationMessage = "Real planets have no authoritative flat surface frame."))
	FTransform SurfaceAnchorTransform = FTransform::Identity;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Planet|LegacyFlatSurface", meta = (AllowPrivateAccess = "true", DeprecatedProperty, DeprecationMessage = "Use PlanetContentLevel only for optional future content streaming."))
	TSoftObjectPtr<UWorld> SurfaceLevel;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Transient, Category = "Planet|State", meta = (AllowPrivateAccess = "true"))
	bool bIsActivePlanet = false;
};
