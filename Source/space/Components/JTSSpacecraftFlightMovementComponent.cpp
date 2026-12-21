// Copyright Epic Games, Inc. All Rights Reserved.

#include "space/Components/JTSSpacecraftFlightMovementComponent.h"
#include "space/Components/JTSSpacecraftDurabilityComponent.h"
#include "space/Components/JTSSolarHeat.h"
#include "space/Core/JTSGameState.h"
#include "space/Ships/JTSSpacecraftCollisionQuery.h"

#include "CollisionQueryParams.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Math/RotationMatrix.h"
#include "space/Ships/JTSSpacecraftActor.h"
#include "space/Components/JTSSpacecraftLandingSupportComponent.h"
#include "space/Components/JTSSpacecraftInterferenceComponent.h"
#include "space/Components/JTSCompressedSpaceComponent.h"
#include "space/Components/JTSSpacecraftSurfaceEnvelopeComponent.h"
#include "space/World/JTSPlanetAnchor.h"
#include "space/World/JTSSpaceWorldManager.h"

namespace
{
	FVector BlendUnitDirections(const FVector& From, const FVector& To, float Alpha)
	{
		const FVector SafeFrom = From.GetSafeNormal();
		const FVector SafeTo = To.GetSafeNormal();
		if (SafeFrom.IsNearlyZero())
		{
			return SafeTo.IsNearlyZero() ? FVector::UpVector : SafeTo;
		}
		if (SafeTo.IsNearlyZero())
		{
			return SafeFrom;
		}

		const float SafeAlpha = FMath::Clamp(Alpha, 0.0f, 1.0f);
		if (SafeAlpha <= KINDA_SMALL_NUMBER)
		{
			return SafeFrom;
		}
		if (SafeAlpha >= 1.0f - KINDA_SMALL_NUMBER)
		{
			return SafeTo;
		}

		const FQuat DeltaRotation = FQuat::FindBetweenNormals(SafeFrom, SafeTo);
		return FQuat::Slerp(FQuat::Identity, DeltaRotation, SafeAlpha)
			.RotateVector(SafeFrom)
			.GetSafeNormal();
	}
}

UJTSSpacecraftFlightMovementComponent::UJTSSpacecraftFlightMovementComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
	bAutoActivate = true;
}

void UJTSSpacecraftFlightMovementComponent::BeginPlay()
{
	Super::BeginPlay();
	EffectiveStats = BaseStats;
	if (const APawn* const OwningPawn = GetPawnOwner())
	{
		const FVector ActorUp = OwningPawn->GetActorUpVector().GetSafeNormal();
		InertialReferenceUp = ActorUp.IsNearlyZero() ? FVector::UpVector : ActorUp;
		CurrentReferenceUp = InertialReferenceUp;
		bInertialReferenceUpInitialized = true;
	}
}

void UJTSSpacecraftFlightMovementComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!IsActive() || GetOwner() == nullptr || ShouldSkipUpdate(DeltaTime) || !IsValid(UpdatedComponent))
	{
		return;
	}

	// Clients do not simulate authoritative movement, but they maintain the same inexpensive,
	// throttled real-surface sample so their camera/HUD blend matches the server's flight frame.
	RefreshSurfaceProximity(DeltaTime);
	UpdateReferenceFrame();
	if (!GetOwner()->HasAuthority())
	{
		// Planet scale and surface-content visibility are local presentation. Clients
		// must observe the same mesh shrink before their HUD/field enters cruise.
		if (AJTSSpaceWorldManager* const Manager = AJTSSpaceWorldManager::FindSpaceWorldManager(this))
		{
			Manager->UpdateCelestialPresentation(Cast<AJTSSpacecraftActor>(GetPawnOwner()));
		}
		return;
	}

	const FVector Start = GetOwner()->GetActorLocation();
	auto* Hull = GetOwner()->FindComponentByClass<UJTSSpacecraftDurabilityComponent>();
	if (Hull && Hull->bDisabled)
	{
		LocalTurnRate = FVector::ZeroVector;
		BankRadians = 0.0f;
		const auto* State = GetWorld()->GetGameState<AJTSGameState>();
		if (State && State->GetSolarHeat().IsTerminal()) return;

		FQuat Rotation = UpdatedComponent->GetComponentQuat();
		const auto* Manager = AJTSSpaceWorldManager::FindSpaceWorldManager(this);
		const auto* Space = Manager ? Manager->CompressedSpace.Get() : nullptr;
		const auto* Core = Space ? Space->Star.Core.Get() : nullptr;
		const FVector Acceleration = IsValid(Core)
			? JTSSolarHeat::WreckAcceleration(Space->AuthoredCenter(Core) - Start, Space->AuthoredRadius(Core), Velocity)
			: FVector::ZeroVector;
		// Sample at the start only. A fast incoming chord must keep its original endpoints.
		if (!Acceleration.IsZero())
		{
			Velocity += Acceleration * DeltaTime;
			SolarTumbleSeconds += DeltaTime;
			const double T = SolarTumbleSeconds;
			const FRotator Rate(3.2 * FMath::Sin(.48 * T), 2.8 * FMath::Cos(.37 * T),
				6.5 + 2.2 * FMath::Sin(.63 * T));
			Rotation = (Rotation * (Rate * (FMath::SmoothStep(0., 2., T) * DeltaTime)).Quaternion()).GetNormalized();
			UpdateComponentVelocity();
		}
		else SolarTumbleSeconds = 0.;
		FHitResult DriftHit;
		SafeMoveUpdatedComponent(Velocity * DeltaTime, Rotation, true, DriftHit);
		Hull->ProcessSolarSegment(Start, DeltaTime);
		SubmitExteriorAltitude(DeltaTime);
		return;
	}
	SolarTumbleSeconds = 0.;
	auto* Interference = GetOwner()->FindComponentByClass<UJTSSpacecraftInterferenceComponent>();
	if (Interference && Interference->UpdateFlight(DeltaTime, this))
	{
		if (Hull) Hull->ProcessSolarSegment(Start, DeltaTime);
	}
	else if (bAssistedLanding)
	{
		TickAssistedLanding(DeltaTime);
		if (Hull) Hull->ProcessSolarSegment(Start, DeltaTime);
	}
	else
	{
		TickFlight(DeltaTime, Hull);
	}
	SubmitExteriorAltitude(DeltaTime);
}

void UJTSSpacecraftFlightMovementComponent::SetMoveInput(const FVector2D& Value)
{
	if (bAssistedLanding)
	{
		return;
	}
	MoveInput = Value.GetClampedToMaxSize(1.0f);
}

void UJTSSpacecraftFlightMovementComponent::SetVerticalInput(float Value)
{
	if (bAssistedLanding)
	{
		return;
	}
	VerticalInput = FMath::Clamp(Value, -1.0f, 1.0f);
}

void UJTSSpacecraftFlightMovementComponent::SetSteeringInput(const FVector2D& Value)
{
	if (bAssistedLanding)
	{
		return;
	}
	SteeringInput = FVector2D(
		FMath::Clamp(Value.X, -1.0f, 1.0f),
		FMath::Clamp(Value.Y, -1.0f, 1.0f));
}

void UJTSSpacecraftFlightMovementComponent::SetRollInput(float Value)
{
	if (!bAssistedLanding)
	{
		RollInput = FMath::Clamp(Value, -1.0f, 1.0f);
	}
}

void UJTSSpacecraftFlightMovementComponent::SetFlightAssistEnabled(bool bEnabled)
{
	bFlightAssistEnabled = bEnabled;
}

void UJTSSpacecraftFlightMovementComponent::SetSpeedLimit(float NewLimit)
{
	SpeedLimit = FMath::Clamp(NewLimit, 0.1f, 1.0f);
}

void UJTSSpacecraftFlightMovementComponent::SetTurnAround(bool bNewTurnAround)
{
	if (bAssistedLanding)
	{
		return;
	}
	bTurnAround = bNewTurnAround;
}

void UJTSSpacecraftFlightMovementComponent::SetBoosting(bool bNewBoosting)
{
	SetBoostState(bNewBoosting && !bAssistedLanding);
}

void UJTSSpacecraftFlightMovementComponent::SetBraking(bool bNewBraking)
{
	bBraking = bNewBraking && !bAssistedLanding;
}

void UJTSSpacecraftFlightMovementComponent::ClearInput()
{
	MoveInput = FVector2D::ZeroVector;
	VerticalInput = 0.0f;
	SteeringInput = FVector2D::ZeroVector;
	RollInput = 0.0f;
	bTurnAround = false;
	bTurnAroundLatched = false;
	TurnAroundTargetForward = FVector::ZeroVector;
	TurnAroundDeckUp = FVector::ZeroVector;
	CurrentFacingTurnSpeedRadians = 0.0f;
	LocalTurnRate = FVector::ZeroVector;
	BankRadians = 0.0f;
	bBraking = false;
	SetBoostState(false);
}

bool UJTSSpacecraftFlightMovementComponent::BeginAssistedLanding(
	AJTSPlanetAnchor* Planet,
	const FTransform& LandingPose,
	float DurationSeconds)
{
	if (!IsValid(UpdatedComponent) || !IsValid(Planet))
	{
		return false;
	}

	ClearInput();
	bAssistedLanding = true;
	EnvelopeLandingRetryElapsed = 0;
	Velocity = FVector::ZeroVector;
	TargetPlanet = Planet;
	SetAssistedLandingPhase(EJTSSpacecraftLandingAssistPhase::Aligning);
	AssistedLandingPose = LandingPose;
	const FVector Up = LandingPose.GetUnitAxis(EAxis::Z);
	LandingSupportCheckElapsed = 0;
	AssistedLandingDescentSpeed = AssistedLandingMaximumDescentSpeed;
	if (AJTSSpacecraftActor* const Spacecraft = Cast<AJTSSpacecraftActor>(GetPawnOwner()))
	{
		const FJTSSpacecraftGroundInfo GroundInfo = Spacecraft->GetGroundInfo();
		if (GroundInfo.bHasGround)
		{
			const float DesiredDuration = FMath::Max(
				0.1f,
				DurationSeconds > 0.0f ? DurationSeconds : DefaultLandingDuration);
			const float HeightToLose = FMath::Max(0.0f,
				float(FVector::DotProduct(Spacecraft->GetActorLocation() - LandingPose.GetLocation(), Up)));
			AssistedLandingDescentSpeed = FMath::Clamp(
				HeightToLose / DesiredDuration,
				AssistedLandingMinimumDescentSpeed,
				AssistedLandingMaximumDescentSpeed);
		}
	}
	AssistedLandingElapsed = 0.0f;
	return true;
}

void UJTSSpacecraftFlightMovementComponent::CancelAssistedLanding()
{
	if (!bAssistedLanding)
	{
		return;
	}

	bAssistedLanding = false;
	ClearInput();
	Velocity = FVector::ZeroVector;
	AssistedLandingDescentSpeed = 0.0f;
	SetAssistedLandingPhase(EJTSSpacecraftLandingAssistPhase::None);
}

bool UJTSSpacecraftFlightMovementComponent::IsBoosting() const
{
	return bBoosting;
}

bool UJTSSpacecraftFlightMovementComponent::IsAssistedLanding() const
{
	return bAssistedLanding;
}

bool UJTSSpacecraftFlightMovementComponent::IsUsingPlanetSurfaceFlightFrame() const
{
	return GetSurfaceFlightAssistAlpha() > KINDA_SMALL_NUMBER;
}

float UJTSSpacecraftFlightMovementComponent::GetSurfaceFlightAssistAlpha() const
{
	return bUsePlanetSurfaceFlightFrame ? FMath::Clamp(SurfaceFlightAssistAlpha, 0.0f, 1.0f) : 0.0f;
}

bool UJTSSpacecraftFlightMovementComponent::GetResolvedSurfaceAltitude(
	const AJTSPlanetAnchor* Planet,
	float& OutAltitude) const
{
	if (!bHasSurfaceProximity || !IsValid(Planet) || TargetPlanet.Get() != Planet)
	{
		return false;
	}

	OutAltitude = CachedSurfaceAltitude;
	return FMath::IsFinite(OutAltitude);
}

float UJTSSpacecraftFlightMovementComponent::GetCurrentSpeed() const
{
	return Velocity.Size();
}

float UJTSSpacecraftFlightMovementComponent::GetFlightSpeedMultiplier() const
{
	return ResolveFlightSpeedMultiplier(BuildTargetVelocity(GetReferenceUp()));
}

float UJTSSpacecraftFlightMovementComponent::ResolveFlightSpeedMultiplier(const FVector& Command) const
{
	const auto* Ship = Cast<AJTSSpacecraftActor>(GetPawnOwner());
	const auto* Manager = AJTSSpaceWorldManager::FindSpaceWorldManager(this);
	if (!Manager || !Ship) return 1.0f;
	if (Manager->CompressedSpace->IsConfigured())
	{
		// Evaluate the perceptual field at ordinary thrust; Shift then keeps its
		// authored propulsion ratio instead of disappearing into an angular-rate cap.
		FVector ReferenceCommand = Command;
		if (bBoosting && MoveInput.Y > FMath::Clamp(MovementDeadZone, 0.0f, 1.0f))
			ReferenceCommand -= Ship->GetActorForwardVector() * EffectiveStats.MaxMoveSpeed
				* (FMath::Max(1.0f, EffectiveStats.BoostMultiplier) - 1.0f)
				* FMath::Clamp(MoveInput.Y, 0.0f, 1.0f) * SpeedLimit;
		return Manager->CompressedSpace->CruiseApproachMultiplier(Ship->GetActorLocation(),
			ReferenceCommand.IsNearlyZero() ? Ship->GetActorForwardVector() : ReferenceCommand,
			EffectiveStats.CruiseSpeedMultiplier, EffectiveStats.CruiseApproachNearSpeedMultiplier,
			EffectiveStats.CruiseApproachExponent);
	}
	return Manager->IsCruisePresentationActive(Ship) ? FMath::Max(1.0f, EffectiveStats.CruiseSpeedMultiplier) : 1.0f;
}

float UJTSSpacecraftFlightMovementComponent::GetSpeedNormalized() const
{
	const float MaximumPlanarSpeed = EffectiveStats.MaxMoveSpeed * FMath::Max(1.0f, EffectiveStats.BoostMultiplier);
	const float MaximumSpeed = FMath::Max(1.0f, FMath::Max(MaximumPlanarSpeed, EffectiveStats.LiftSpeed) * GetFlightSpeedMultiplier());
	return FMath::Clamp(GetCurrentSpeed() / MaximumSpeed, 0.0f, 1.0f);
}

float UJTSSpacecraftFlightMovementComponent::GetThrottleNormalized() const
{
	return MoveInput.Y;
}

float UJTSSpacecraftFlightMovementComponent::GetVerticalInput() const
{
	return VerticalInput;
}

FJTSSpacecraftFlightStats UJTSSpacecraftFlightMovementComponent::GetBaseStats() const
{
	return BaseStats;
}

FJTSSpacecraftFlightStats UJTSSpacecraftFlightMovementComponent::GetEffectiveStats() const
{
	return EffectiveStats;
}

void UJTSSpacecraftFlightMovementComponent::SetEffectiveStats(const FJTSSpacecraftFlightStats& NewEffectiveStats)
{
	EffectiveStats = NewEffectiveStats;
}

void UJTSSpacecraftFlightMovementComponent::ResetEffectiveStats()
{
	EffectiveStats = BaseStats;
}

void UJTSSpacecraftFlightMovementComponent::SetTargetPlanet(AJTSPlanetAnchor* NewTargetPlanet)
{
	if (TargetPlanet.Get() == NewTargetPlanet)
	{
		return;
	}

	LevelStrength = AvoidanceLift = 0.f;
	bApproachingSurface = false;
	TargetPlanet = NewTargetPlanet;
	if (auto* Ship = Cast<AJTSSpacecraftActor>(GetPawnOwner()); Ship && Ship->HasAuthority())
		Ship->GetSurfaceEnvelopeComponent()->Reset();
	EnvelopeLandingRetryElapsed = 0;
	bTakeoffClearance = false;
	TakeoffClearanceRadius = 0;
	bEnvelopeEscape = false;
	bHasSurfaceProximity = false;
	SurfaceFlightAssistAlpha = 0.0f;
	SurfaceProximityProbeElapsed = FMath::Max(0.0f, SurfaceProximityProbeInterval);
}

void UJTSSpacecraftFlightMovementComponent::CaptureInertialReferenceUp(const FVector& NewReferenceUp)
{
	const FVector SafeReferenceUp = NewReferenceUp.GetSafeNormal();
	if (SafeReferenceUp.IsNearlyZero())
	{
		return;
	}

	InertialReferenceUp = SafeReferenceUp;
	bInertialReferenceUpInitialized = true;
	if (GetSurfaceFlightAssistAlpha() <= KINDA_SMALL_NUMBER)
	{
		CurrentReferenceUp = InertialReferenceUp;
	}
}

void UJTSSpacecraftFlightMovementComponent::TickAssistedLanding(float DeltaTime)
{
	auto* Ship = Cast<AJTSSpacecraftActor>(GetPawnOwner());
	auto* Planet = TargetPlanet.Get();
	auto* Support = Ship ? Ship->GetLandingSupportComponent() : nullptr;
	if (!Ship || !IsValid(Planet) || !Support) { FailAssistedLanding(EJTSLandingValidationFailure::NoPlanet); return; }
	AssistedLandingElapsed += DeltaTime;
	LandingSupportCheckElapsed += DeltaTime;
	if (AssistedLandingElapsed >= FMath::Max(1.0f, AssistedLandingTimeout))
	{
		FailAssistedLanding(EJTSLandingValidationFailure::ApproachBlocked); return;
	}
	// The plan stays inside the original bounded correction. Never chase successive moving targets.
	if (LandingSupportCheckElapsed >= 0.2f)
	{
		LandingSupportCheckElapsed = 0;
		FJTSPlanetLandingValidationResult Check;
		if (!Support->ValidatePose(Planet, AssistedLandingPose, Check))
		{
			FailAssistedLanding(Check.Failure); return;
		}
		Support->SetContacts(Check.FootContacts);
	}
	const FVector Up = AssistedLandingPose.GetUnitAxis(EAxis::Z);
	const FVector Current = UpdatedComponent->GetComponentLocation();
	const FQuat DesiredRotation = AssistedLandingPose.GetRotation();
	const FQuat CurrentRotation = UpdatedComponent->GetComponentQuat();
	const float RotationAlpha = FMath::Clamp(1 - FMath::Exp(-AssistedLandingRotationInterpolationSpeed * DeltaTime), 0.0f, 1.0f);
	const FQuat NewRotation = FQuat::Slerp(CurrentRotation, DesiredRotation, RotationAlpha).GetNormalized();
	const float AlignmentDegrees = FMath::RadiansToDegrees(NewRotation.AngularDistance(DesiredRotation));
    const FVector Error = AssistedLandingPose.GetLocation() - Current;
    const float Height = FMath::Max(0.0f, -float(FVector::DotProduct(Error, Up)));
    const float Braking = FMath::SmoothStep(0.0f, FMath::Max(1.0f, AssistedLandingBrakingDistance), Height);
    const float CruiseSpeed = FMath::Clamp(FMath::Max(AssistedLandingDescentSpeed, Height * 1.8f),
        AssistedLandingMinimumDescentSpeed, AssistedLandingMaximumDescentSpeed);
    const float Speed = FMath::Min(float(Error.Size()) * 4.0f, FMath::Lerp(AssistedLandingTouchdownSpeed, CruiseSpeed, Braking));
    FVector Delta = FVector::VectorPlaneProject(Error, Up).GetClampedToMaxSize(AssistedLandingCorrectionSpeed * DeltaTime);
    float DownStep = FMath::Min(Height, FMath::Max(1.0f, Speed) * DeltaTime);
    // Feet must finish deploying before final contact, while the initial descent never waits for gear.
    if (!Ship->IsLandingGearDeployed()) DownStep = FMath::Min(DownStep, FMath::Max(0.0f, Height - 20.0f));
    Delta -= Up * DownStep;
    if (AlignmentDegrees <= AssistedLandingAlignmentToleranceDegrees && Ship->IsLandingGearDeployed())
        SetAssistedLandingPhase(EJTSSpacecraftLandingAssistPhase::Descending);
	if (!Ship->CanTraverseLandingSegment(Current, Current + Delta, NewRotation)
		|| !Ship->CanOccupyLandingTransform(FTransform(NewRotation, Current + Delta, Ship->GetActorScale3D())))
	{
		FailAssistedLanding(EJTSLandingValidationFailure::CollisionBlocked); return;
	}
	FHitResult Hit;
	MoveWithCollisionSweep(Delta, NewRotation, Hit);
	Velocity = Delta / FMath::Max(DeltaTime, SMALL_NUMBER);
	if (Hit.IsValidBlockingHit()) { FailAssistedLanding(EJTSLandingValidationFailure::CollisionBlocked); return; }
	if (Error.Size() <= FMath::Clamp(LandingContactTolerance, 0.25f, 2.0f)
		&& AlignmentDegrees <= LandingCompletionAlignmentDegrees && Ship->IsLandingGearDeployed())
	{
		// Finish the remaining centimetre with a sweep. A fully extended leg cannot support a
		// hull that stops just above its fitted stance, even when the navigation tolerance passes.
		if (!Ship->CanOccupyLandingTransform(AssistedLandingPose))
		{
			FailAssistedLanding(EJTSLandingValidationFailure::CollisionBlocked); return;
		}
		FHitResult FinalHit;
		MoveWithCollisionSweep(AssistedLandingPose.GetLocation() - UpdatedComponent->GetComponentLocation(),
			DesiredRotation, FinalHit);
		if (FinalHit.IsValidBlockingHit()) { FailAssistedLanding(EJTSLandingValidationFailure::CollisionBlocked); return; }
		FJTSPlanetLandingValidationResult Check;
		if (!Support->ValidatePose(Planet, Ship->GetActorTransform(), Check)) { FailAssistedLanding(Check.Failure); return; }
		Support->SetContacts(Check.FootContacts);
		CompleteAssistedLanding();
	}
}

void UJTSSpacecraftFlightMovementComponent::TickFlight(float DeltaTime, UJTSSpacecraftDurabilityComponent* Hull)
{
	const auto* Ship = Cast<AJTSSpacecraftActor>(GetPawnOwner());
	const auto* Manager = AJTSSpaceWorldManager::FindSpaceWorldManager(this);
	if (!EffectiveStats.bInstantVelocityResponse || EffectiveStats.CruiseApproachExponent <= 0
		|| !Manager || !Manager->CompressedSpace->IsConfigured() || !Manager->IsCruisePresentationActive(Ship))
	{
		const FVector Start = GetOwner()->GetActorLocation();
		TickFlightStep(DeltaTime);
		if (Hull) Hull->ProcessSolarSegment(Start, DeltaTime);
		return;
	}
	double Remaining = DeltaTime;
	for (int32 Step = 0; Step < 128 && Remaining > UE_SMALL_NUMBER; ++Step)
	{
		const FVector Command = BuildTargetVelocity(GetReferenceUp());
		const FVector DriveVelocity = Command * ResolveFlightSpeedMultiplier(Command);
		const double Seconds = Manager->CompressedSpace->CruiseSimulationStep(Ship->GetActorLocation(), DriveVelocity, Remaining);
		const FVector Start = Ship->GetActorLocation();
		TickFlightStep(Seconds);
		Remaining -= Seconds;
		if (Hull) Hull->ProcessSolarSegment(Start, Seconds, Remaining);
		// Preserve the crossing-frame rule: never spend leftover cruise time inside near space.
		if (!Manager->IsCruisePresentationActive(Ship)
			|| Ship->GetInterferenceComponent()->IsControllingFlight() || (Hull && Hull->bDisabled)) break;
	}
	if (Hull && Remaining > 0.) Hull->ProcessSolarSegment(Ship->GetActorLocation(), Remaining);
}

void UJTSSpacecraftFlightMovementComponent::TickFlightStep(float DeltaTime)
{
	const auto* ShipOwner = Cast<AJTSSpacecraftActor>(GetPawnOwner());
	const auto* Shell = ShipOwner ? ShipOwner->GetSurfaceEnvelopeComponent() : nullptr;
	const FVector ReferenceUp = Shell && Shell->IsFollowing() ? Shell->GetFrame().RadialUp : GetReferenceUp();
	if (bTurnAround)
	{
		if (!bTurnAroundLatched && IsValid(GetPawnOwner()))
		{
			// Latch the deck the ship is already flying in. T yaws inside that plane.
			const FVector DeckUp = GetPawnOwner()->GetActorUpVector().GetSafeNormal();
			const FVector HullForward = GetPawnOwner()->GetActorForwardVector().GetSafeNormal();
			TurnAroundDeckUp = DeckUp;
			TurnAroundTargetForward = FVector::VectorPlaneProject(-HullForward, DeckUp).GetSafeNormal();
			bTurnAroundLatched = !TurnAroundDeckUp.IsNearlyZero() && !TurnAroundTargetForward.IsNearlyZero();
		}
	}
	else
	{
		bTurnAroundLatched = false;
		TurnAroundTargetForward = FVector::ZeroVector;
		TurnAroundDeckUp = FVector::ZeroVector;
	}

	const FVector NearTargetVelocity = BuildTargetVelocity(ReferenceUp);
	const float StartSpeedMultiplier = ResolveFlightSpeedMultiplier(NearTargetVelocity);
	const FVector TargetVelocity = NearTargetVelocity * StartSpeedMultiplier;
	const float Rate = bBraking ? EffectiveStats.BrakeStrength : GetAccelerationRate();
	if (EffectiveStats.bInstantVelocityResponse)
	{
		Velocity = TargetVelocity;
	}
	else if (bBraking || bFlightAssistEnabled)
	{
		// Normalize by nominal drive speed so the time response survives changes of space scale.
		const bool bReverse = FVector::DotProduct(Velocity, TargetVelocity) < 0.;
		const bool bSlowing = TargetVelocity.SizeSquared() < Velocity.SizeSquared();
		const float Nominal = FMath::Max(1.f, EffectiveStats.MaxMoveSpeed);
		const float Response = (bBraking ? 7.f * EffectiveStats.BrakeStrength
			: bReverse ? 5.f * FMath::Max(EffectiveStats.Deceleration, EffectiveStats.BrakeStrength)
			: bSlowing ? 5.f * EffectiveStats.Deceleration : 3.f * Rate) / Nominal;
		Velocity = FMath::Lerp(Velocity, TargetVelocity, 1.f - FMath::Exp(-FMath::Max(0.f, Response) * DeltaTime));
		if (Velocity.Equals(TargetVelocity, 0.5 * StartSpeedMultiplier)) Velocity = TargetVelocity;
	}
	else if (!TargetVelocity.IsNearlyZero())
	{
		const float MaximumSpeed = FMath::Max3(EffectiveStats.MaxMoveSpeed
			* (bBoosting ? FMath::Max(1.0f, EffectiveStats.BoostMultiplier) : 1.0f),
			EffectiveStats.LiftSpeed, EffectiveStats.StrafeSpeed) * SpeedLimit * StartSpeedMultiplier;
		const float ExistingSpeed = Velocity.Size();
		Velocity += TargetVelocity.GetSafeNormal() * FMath::Max(0.0f, Rate) * DeltaTime
			* FMath::Clamp(TargetVelocity.Size() / FMath::Max(1.0f, MaximumSpeed), 0.0f, 1.0f);
		Velocity = Velocity.GetClampedToMaxSize(FMath::Max(ExistingSpeed, MaximumSpeed));
	}
	ApplyPlanetGravity(DeltaTime);
	if (ApplySurfaceEnvelope(DeltaTime, NearTargetVelocity)) return;

	FHitResult Hit;
	float NextBank = 0.f;
	const FQuat RequestedRotation = UpdateRotation(DeltaTime, StartSpeedMultiplier, NextBank);
	FQuat Rotation = RequestedRotation;
	FVector Delta = Velocity * DeltaTime;
	const FVector IncomingVelocity = Velocity;
	FHitResult HullContact;
	bool bEnteredNearBubble = false;
	bool bRefreshCruiseVelocity = false;
	if (auto* Ship = Cast<AJTSSpacecraftActor>(GetPawnOwner()))
	{
		const FVector Start = Ship->GetActorLocation();
		FVector InterceptEntry;
		if (Ship->GetInterferenceComponent()->InterceptSegment(Start, Start + Delta, InterceptEntry))
		{
			// Stop precisely on the external field. Never spend this frame's remaining time inside it.
			MoveWithCollisionSweep(InterceptEntry - Start, Ship->GetActorQuat(), Hit);
			return;
		}
		if (const auto* Manager = AJTSSpaceWorldManager::FindSpaceWorldManager(this);
			Manager && Manager->IsCruisePresentationActive(Ship))
			{
				bRefreshCruiseVelocity = true;
				FVector Entry;
				if (Manager->CompressedSpace->ClipAtFirstBubbleEntry(Start, Start + Delta, Entry))
				{
					Delta = Entry - Start;
					bEnteredNearBubble = true;
				}
			}
		// The authored movement proxy may be narrower than the visible hull. Guard both.
		if (!Ship->CanOccupyLandingTransform(Ship->GetActorTransform()))
		{
			RecoverHullOverlap(*Ship, Delta, DeltaTime);
			return;
		}
		else
		{
			if (!Ship->CanOccupyLandingTransform(FTransform(Rotation, Start, Ship->GetActorScale3D())))
				Rotation = Ship->GetActorQuat();
			if (!Ship->CanTraverseLandingSegment(Start, Start + Delta, Rotation, &HullContact))
			{
				bRefreshCruiseVelocity = false;
				float Safe = 0, Blocked = 1;
				for (int32 I = 0; I < 10; ++I)
				{
					const float Alpha = (Safe + Blocked) * 0.5f;
					if (Ship->CanTraverseLandingSegment(Start, Start + Delta * Alpha, Rotation)) Safe = Alpha;
					else Blocked = Alpha;
				}
				// A clipped step should not pin the nose to a wall while thrust is held.
				const FVector Remaining = Delta * (1.f - Safe);
				Delta *= Safe;
				if (bTakeoffClearance && Safe < 0.01f)
				{
					// Contact may block the requested tangent thrust, but must not pin the
					// automatic departure lift against a crater wall. Test that lift separately.
					const auto Frame = Ship->GetSurfaceEnvelopeComponent()->GetFrame();
					const double LiftDistance = FMath::Max(0.0, FVector::DotProduct(Velocity, Frame.RadialUp)) * DeltaTime;
					// The current radial can point into a vertical rim after travelling around
					// a small sphere. Prefer the canopy normal, then the departure vertical.
					for (const FVector Direction : {Frame.Normal, InertialReferenceUp, Frame.RadialUp})
					{
						const FVector LiftDelta = Direction.GetSafeNormal() * LiftDistance;
						if (Ship->CanTraverseLandingSegment(Start, Start + LiftDelta, Rotation))
						{
							Delta = LiftDelta;
							break;
						}
					}
				}
				else if (!bTakeoffClearance && Shell->GetFrame().bValid && TargetPlanet.IsValid()
					&& !TargetPlanet->IsFragmentedGameplaySurface() && VerticalInput >= -MovementDeadZone)
				{
					const FVector Up = Shell->GetFrame().RadialUp;
					const FVector Face = HullContact.ImpactNormal.GetSafeNormal(UE_SMALL_NUMBER, Shell->GetFrame().Normal);
					const FVector Slide = FVector::VectorPlaneProject(Remaining, Face);
					const double Lift = FMath::Max(double(SurfaceClearanceRecoverySpeed), .6 * EffectiveStats.LiftSpeed) * DeltaTime;
					const FVector Escape = Up * Lift + Face * (.2 * Lift);
					for (const FVector Step : {Slide + Escape, Escape, Up * Lift})
					{
						if (Ship->CanTraverseLandingSegment(Start + Delta, Start + Delta + Step, Rotation))
						{
							Delta += Step;
							break;
						}
					}
				}
				Velocity = Delta / FMath::Max(DeltaTime, SMALL_NUMBER);
			}
		}
	}
	MoveWithCollisionSweep(Delta, Rotation, Hit);
	// A blocked attitude must not leave a fictitious bank to unwind on the next step.
	if (UpdatedComponent->GetComponentQuat().Equals(RequestedRotation, 1.e-6)) BankRadians = NextBank;
	// The clearance sweep can clip the movement before the final sweep reaches the obstacle.
	const FHitResult& Contact = HullContact.IsValidBlockingHit() ? HullContact : Hit;
	if (Contact.IsValidBlockingHit())
	{
		const double Now = GetWorld()->GetTimeSeconds();
		const double ClosingSpeed = -FVector::DotProduct(IncomingVelocity, Contact.ImpactNormal);
		if (Now - LastHullContactTime > .25 && ClosingSpeed > 300.)
			if (auto* Hull = GetOwner()->FindComponentByClass<UJTSSpacecraftDurabilityComponent>())
				Hull->RecordCollision(Contact);
		LastHullContactTime = Now;
	}
	if (bEnteredNearBubble) Velocity = NearTargetVelocity * ResolveFlightSpeedMultiplier(NearTargetVelocity);
	if (Hit.IsValidBlockingHit())
	{
		Velocity = FVector::VectorPlaneProject(Velocity, Hit.Normal);
	}
	else if (!bEnteredNearBubble && bRefreshCruiseVelocity && EffectiveStats.bInstantVelocityResponse)
	{
		// The coordinate metric can change substantially during one frame. Resolve the
		// actual drive velocity at the new position as well, so the NAV derivative does
		// not momentarily undershoot the envelope and then rebound on the next frame.
		Velocity = NearTargetVelocity * ResolveFlightSpeedMultiplier(NearTargetVelocity);
	}
}

void UJTSSpacecraftFlightMovementComponent::RecoverHullOverlap(const AJTSSpacecraftActor& Ship, const FVector& Delta, float DeltaTime)
{
	const auto Frame = Ship.GetSurfaceEnvelopeComponent()->GetFrame();
	const bool bTerrain = Frame.bValid && TargetPlanet.IsValid() && !TargetPlanet->IsFragmentedGameplaySurface();
	const double Speed = FMath::Max(1.f, SurfaceClearanceRecoverySpeed);
	const double Limit = FMath::Min(100., (bTerrain ? FMath::Max(Speed, .55 * EffectiveStats.LiftSpeed) : Speed) * DeltaTime);
	FVector Step = Delta.GetClampedToMaxSize(Limit);
	if (bTerrain && Step.IsNearlyZero()) Step = Frame.Normal * Limit;
	FVector Face = FVector::ZeroVector;
	for (int32 Attempt = 0; Attempt < 4; ++Attempt)
	{
		if (Ship.CanRecoverFlightPenetration(Step, &Face))
		{
			// Both proxy and exterior validated this fixed-attitude move, including secondary blockers.
			MoveUpdatedComponent(Step, Ship.GetActorQuat(), false, nullptr, ETeleportType::None);
			Velocity = Step / FMath::Max(DeltaTime, SMALL_NUMBER);
			return;
		}
		if (!TargetPlanet.IsValid()) break;
		const FVector Up = Frame.bValid ? Frame.Normal : TargetPlanet->GetRadialUpVector(Ship.GetActorLocation());
		if (bTerrain && !Face.IsNearlyZero())
		{
			// Retain lateral steering while accumulating separating normals in a corner.
			Step = (FVector::VectorPlaneProject(Step, Face) + (Face + Up) * Limit).GetClampedToMaxSize(Limit);
		}
		else Step = Up * Limit;
		if (Attempt == 2) Step *= .5;
	}
	// No authorised translation. Never build up thrust into an unresolved contact.
	Velocity = FVector::ZeroVector;
}

void UJTSSpacecraftFlightMovementComponent::RefreshSurfaceProximity(float DeltaTime)
{
	APawn* const OwningPawn = GetPawnOwner();
	AJTSPlanetAnchor* const Planet = TargetPlanet.Get();
	if (!IsValid(OwningPawn) || !IsValid(Planet))
	{
		bHasSurfaceProximity = false;
		SurfaceFlightAssistAlpha = 0.0f;
		return;
	}

	SurfaceProximityProbeElapsed += FMath::Max(0.0f, DeltaTime);
	const float ProbeInterval = FMath::Max(0.0f, SurfaceProximityProbeInterval);
	const FVector CraftLocation = OwningPawn->GetActorLocation();
	const float ProbeDistance = FMath::Max(1.0f, SurfaceProximityProbeDistance);
	const bool bMovedBeyondCachedSample = FVector::DistSquared(CraftLocation, CachedSurfaceProbeLocation)
		>= FMath::Square(ProbeDistance);
	if (bHasSurfaceProximity
		&& !bMovedBeyondCachedSample
		&& ProbeInterval > 0.0f
		&& SurfaceProximityProbeElapsed < ProbeInterval)
	{
		return;
	}
	SurfaceProximityProbeElapsed = 0.0f;

	FJTSPlanetSurfaceHit SurfaceHit;
	if (!Planet->TraceToSurface(CraftLocation, SurfaceHit) || !SurfaceHit.bBlockingHit)
	{
		bHasSurfaceProximity = false;
		SurfaceFlightAssistAlpha = 0.0f;
		return;
	}

	const FVector RadialUp = Planet->GetRadialUpVector(CraftLocation).GetSafeNormal();
	if (RadialUp.IsNearlyZero())
	{
		bHasSurfaceProximity = false;
		SurfaceFlightAssistAlpha = 0.0f;
		return;
	}

	const FVector SurfaceSeparation = CraftLocation - SurfaceHit.ImpactPoint;
	CachedSurfaceAltitude = FVector::DotProduct(SurfaceSeparation, RadialUp);
	CachedSurfaceProbeLocation = CraftLocation;
	bHasSurfaceProximity = FMath::IsFinite(CachedSurfaceAltitude);
	if (!bHasSurfaceProximity)
	{
		SurfaceFlightAssistAlpha = 0.0f;
		return;
	}

	const float TransitionAltitude = FMath::Max(0.0f, Planet->GetTakeoffTransitionAltitude());
	if (TransitionAltitude <= KINDA_SMALL_NUMBER || CachedSurfaceAltitude >= TransitionAltitude)
	{
		SurfaceFlightAssistAlpha = 0.0f;
		return;
	}

	const float FullStrengthAltitude = TransitionAltitude
		* FMath::Clamp(SurfaceAssistFullStrengthAltitudeRatio, 0.0f, 0.95f);
	const float SafeAltitude = FMath::Max(0.0f, CachedSurfaceAltitude);
	SurfaceFlightAssistAlpha = SafeAltitude <= FullStrengthAltitude
		? 1.0f
		: 1.0f - FMath::SmoothStep(FullStrengthAltitude, TransitionAltitude, SafeAltitude);
}

void UJTSSpacecraftFlightMovementComponent::UpdateReferenceFrame()
{
	const APawn* const OwningPawn = GetPawnOwner();
	if (!bInertialReferenceUpInitialized && IsValid(OwningPawn))
	{
		const FVector ActorUp = OwningPawn->GetActorUpVector().GetSafeNormal();
		InertialReferenceUp = ActorUp.IsNearlyZero() ? FVector::UpVector : ActorUp;
		bInertialReferenceUpInitialized = true;
	}

	const AJTSPlanetAnchor* const Planet = TargetPlanet.Get();
	if (!IsValid(OwningPawn) || !IsValid(Planet) || GetSurfaceFlightAssistAlpha() <= KINDA_SMALL_NUMBER)
	{
		CurrentReferenceUp = InertialReferenceUp.GetSafeNormal();
		if (CurrentReferenceUp.IsNearlyZero())
		{
			CurrentReferenceUp = FVector::UpVector;
		}
		return;
	}

	const FVector RadialUp = Planet->GetRadialUpVector(OwningPawn->GetActorLocation()).GetSafeNormal();
	if (RadialUp.IsNearlyZero())
	{
		return;
	}

	const float AssistAlpha = GetSurfaceFlightAssistAlpha();
	CurrentReferenceUp = BlendUnitDirections(InertialReferenceUp, RadialUp, AssistAlpha);
}

void UJTSSpacecraftFlightMovementComponent::ApplyPlanetGravity(float DeltaTime)
{
	if (EffectiveStats.bInstantVelocityResponse || PlanetGravityScale <= 0.0f || DeltaTime <= 0.0f)
	{
		return;
	}

	AJTSPlanetAnchor* const Planet = TargetPlanet.Get();
	APawn* const OwningPawn = GetPawnOwner();
	if (!IsValid(Planet) || !IsValid(OwningPawn)
		|| !Planet->IsGravityEnabled()
		|| !Planet->IsWithinGravityInfluence(OwningPawn->GetActorLocation()))
	{
		return;
	}

	const FVector GravityDirection = Planet->GetGravityDirection(OwningPawn->GetActorLocation());
	if (GravityDirection.IsNearlyZero())
	{
		return;
	}

	// The planet binding now stays through the 18 km navigation handoff. Ease gravity
	// to zero before its influence edge so passing the old 14-15 km dial band cannot
	// change acceleration in a single frame.
	const float InfluenceRange = FMath::Max(1.0f, Planet->GetGravityInfluenceRange());
	const float Altitude = FMath::Max(0.0f, Planet->GetApproximateAltitude(OwningPawn->GetActorLocation()));
	const float InfluenceAlpha = 1.0f - FMath::SmoothStep(InfluenceRange * 0.5f, InfluenceRange, Altitude);
	Velocity += GravityDirection * Planet->GetGravityStrength() * PlanetGravityScale
		* InfluenceAlpha * DeltaTime;
}

void UJTSSpacecraftFlightMovementComponent::BeginEnvelopeEscape(bool bRequireTakeoffClearance)
{
    bEnvelopeEscape = true;
    bTakeoffClearance = bRequireTakeoffClearance;
    TakeoffClearanceRadius = 0;
    EnvelopeLandingRetryElapsed = 0;
    ClearInput();
    if (bTakeoffClearance)
    {
        Velocity = FVector::ZeroVector;
        if (auto* Ship = Cast<AJTSSpacecraftActor>(GetPawnOwner()))
            Ship->GetSurfaceEnvelopeComponent()->Reset();
    }
}

bool UJTSSpacecraftFlightMovementComponent::IsAtEnvelopeBoundary() const
{
    const auto* Ship = Cast<AJTSSpacecraftActor>(GetPawnOwner());
    const auto Frame = Ship ? Ship->GetSurfaceEnvelopeComponent()->GetFrame() : FJTSSurfaceEnvelopeFrame();
    return Frame.bValid && FVector::DotProduct(Ship->GetActorLocation() - Frame.Location, Frame.RadialUp) <= 1.0;
}

bool UJTSSpacecraftFlightMovementComponent::ApplySurfaceEnvelope(float DeltaTime, const FVector& Command)
{
    auto* Ship = Cast<AJTSSpacecraftActor>(GetPawnOwner());
    if (!Ship) return false;
    auto* Envelope = Ship->GetSurfaceEnvelopeComponent();
    auto* Planet = TargetPlanet.Get();
    const bool bPlanet = IsValid(Planet) && !Planet->IsFragmentedGameplaySurface();
    const float Climb = bPlanet && VerticalInput >= -MovementDeadZone && MoveInput.Y > MovementDeadZone
        ? FMath::SmoothStep(.08f, .7f, float(SteeringInput.Y)) : 0.f;
    const bool bDepart = VerticalInput > MovementDeadZone || Climb > 0.f;
    Envelope->Refresh(Planet, Ship->GetActorLocation(), Velocity,
        bHasSurfaceProximity ? CachedSurfaceAltitude : BIG_NUMBER, DeltaTime,
        (bDepart || bEnvelopeEscape) && !bTakeoffClearance, bTakeoffClearance);
    const auto Frame = Envelope->GetFrame();
    LevelStrength = 0.f;
    if (!Frame.bValid || !bPlanet || bTakeoffClearance)
    {
        bApproachingSurface = false;
        AvoidanceLift = 0.f;
    }
    if (!Frame.bValid)
    {
        // Without a departure surface there is no authorised horizontal path out of the crater.
        if (bTakeoffClearance)
        {
            if (IsValid(Planet) && Planet->IsFragmentedGameplaySurface()) bTakeoffClearance = false;
            else Velocity = FVector::ZeroVector;
        }
        return false;
    }
    const auto& Settings = Envelope->GetSettings();
    const FVector Current = Ship->GetActorLocation();
    const FVector Up = Frame.RadialUp;
    const float Height = FVector::DotProduct(Current - Frame.Location, Up);
    if (bTakeoffClearance)
    {
        double RequiredRadius = 0;
        const bool bFragment = Planet->IsFragmentedGameplaySurface();
        if (!bFragment && !Envelope->GetTakeoffClearanceRadius(RequiredRadius))
        {
            Velocity = FVector::ZeroVector;
            return false;
        }
        // Complete the departure lift after a short Space press, while leaving all tangent
        // thrust under pilot control. The envelope and whole-hull sweep guard the path.
        TakeoffClearanceRadius = FMath::Max(TakeoffClearanceRadius, RequiredRadius);
        const double Remaining = bFragment ? Settings.HoverOffset - Height
            : TakeoffClearanceRadius - FVector::Distance(Current, Planet->GetPlanetCenter());
        if (Remaining > 1.0)
        {
            const float LiftSpeed = FMath::Max(1.0f, EffectiveStats.LiftSpeed);
            const float RadialSpeed = FMath::Max(0.0f, float(FVector::DotProduct(Velocity, Up)));
            const float Speed = EffectiveStats.bInstantVelocityResponse ? LiftSpeed
                : FMath::FInterpConstantTo(RadialSpeed, LiftSpeed, DeltaTime,
                    FMath::Max(1.0f, EffectiveStats.Acceleration));
            Velocity = FVector::VectorPlaneProject(Velocity, Up)
                + Up * FMath::Min(double(Speed), Remaining / FMath::Max(DeltaTime, SMALL_NUMBER));
        }
        else
        {
            bTakeoffClearance = false;
            bEnvelopeEscape = false;
            // A correction well above departure clearance has already left surface flight.
            if (Remaining < -Settings.FollowingExitHeight)
                Envelope->Refresh(Planet, Current, Velocity, bHasSurfaceProximity ? CachedSurfaceAltitude : BIG_NUMBER,
                    0, true);
        }
    }
    if (bEnvelopeEscape && !bTakeoffClearance && Height >= Settings.HoverOffset) bEnvelopeEscape = false;
    const bool bFollowing = Envelope->IsFollowing();
    const bool bAssist = bPlanet && !bTakeoffClearance && !bEnvelopeEscape;
    const float RadialSpeed = FVector::DotProduct(Velocity, Up);
    const float Response = (1 - FMath::Exp(-Settings.HeightResponse * DeltaTime)) / FMath::Max(DeltaTime, SMALL_NUMBER);
    if (bAssist)
    {
        // Increase lead for a fast dive. Keep the capture latched as the nose levels and
        // the closing speed falls, so W does not strand the ship just outside the shell.
        if (bDepart || bFollowing || MoveInput.IsNearlyZero()) bApproachingSurface = false;
        else if (RadialSpeed < -150.f && Height < Settings.ActivationAltitude * .85f) bApproachingSurface = true;
        const float Band = bApproachingSurface ? Settings.ActivationAltitude * .85f : Settings.FollowingExitHeight * 3.5f;
        LevelStrength = 1.f - FMath::SmoothStep(Settings.FollowingEnterHeight, Band, Height);
        if (bDepart) LevelStrength *= 1.f - FMath::SmoothStep(0.f, Settings.FollowingExitHeight, Height);
        if (!bFollowing && VerticalInput >= -MovementDeadZone && !bDepart)
        {
            const float Sink = bApproachingSurface ? FMath::Min(.65f * EffectiveStats.LiftSpeed, Height * 1.8f) : 0.f;
            const float SafeSpeed = FMath::Max(-Height * 2.f, FMath::Lerp(RadialSpeed, -Sink, LevelStrength));
            Velocity += Up * (SafeSpeed - RadialSpeed);
        }
    }
    if (bFollowing)
    {
        FVector Tangent = FVector::VectorPlaneProject(Velocity, Up);
        const float TangentSpeed = Tangent.Size();
        Tangent = FVector::VectorPlaneProject(Tangent, Frame.Normal).GetSafeNormal() * TangentSpeed;
        Velocity = Tangent;
        if (FMath::Abs(VerticalInput) > MovementDeadZone || bTakeoffClearance)
            Velocity += Up * (RadialSpeed - FVector::DotProduct(Tangent, Up));
        else if (Climb > 0.f)
        {
            const float Lift = Climb * EffectiveStats.LiftSpeed * .75f;
            Velocity += Up * FMath::Lerp(RadialSpeed - float(Tangent.Dot(Up)), Lift, LevelStrength);
        }
        else
        {
            const float Error = Settings.HoverOffset - Height;
            const float Rate = bAssist && Error < 0.f
                ? FMath::Lerp(Response, 1.8f, FMath::SmoothStep(Settings.HoverOffset, Settings.FollowingEnterHeight, Height))
                : Response;
            Velocity += Up * FMath::Clamp(Error * Rate, -EffectiveStats.LiftSpeed, SurfaceClearanceRecoverySpeed);
        }
    }
    if (bAssist && VerticalInput >= -MovementDeadZone && !bBraking)
    {
        FVector Face = FVector::ZeroVector;
        const float Risk = Envelope->ProbeObstacles(Velocity, Command, Face);
        // Redirect closing momentum along the face. At a head-on wall give the pilot
        // a consistent lateral route even when the normal has no lateral component.
        const FVector Side = FVector::VectorPlaneProject(Face, Up).GetSafeNormal();
        const double Closing = FMath::Max(0., -FVector::DotProduct(Velocity, Side));
        const FVector Along = FVector::CrossProduct(Side, Up);
        const double Drift = FVector::DotProduct(Velocity, Along);
        // A changing radial can flip the sign of tiny tangential velocities every frame.
        // Prefer the right at normal incidence, yielding to a definite leftward course.
        const double Sign = Drift < -.12 * Closing ? -1. : 1.;
        const double Bypass = Sign * FMath::Max(0., .32 * Closing - Sign * Drift);
        Velocity += Risk * (Side * Closing + Along * Bypass);
        AvoidanceLift = FMath::Lerp(AvoidanceLift, Risk, 1.f - FMath::Exp(-(Risk > AvoidanceLift ? 12.f : 4.f) * DeltaTime));
        if (AvoidanceLift > .001f)
        {
            const float Lift = FMath::Max(AvoidanceLift, Risk * .6f) * EffectiveStats.LiftSpeed;
            const float V = FVector::DotProduct(Velocity, Up);
            const float Target = Lift + FMath::Min(0.f, V) * (1.f - AvoidanceLift);
            Velocity += Up * FMath::Max(0.f, Target - V);
        }
    }
    else AvoidanceLift = 0.f;
    // Planet handling can multiply normal lift above the landing capture limit.
    // Holding descent at the terrain envelope must slow into capture, otherwise
    // every retry rejects the same full-throttle command as TooFast forever.
    if (bFollowing && !bEnvelopeEscape && VerticalInput < -MovementDeadZone)
    {
        const float Limit = FMath::Max(0.0f, Ship->GetLandingSupportComponent()->GetSettings().MaxCaptureDescentSpeed);
        const float DescentSpeed = -FVector::DotProduct(Velocity, Up);
        if (DescentSpeed > Limit) Velocity += Up * (DescentSpeed - Limit);
    }
    FJTSSurfaceEnvelopeFrame Next;
    const FVector Proposed = Current + Velocity * DeltaTime;
    if (!Envelope->Evaluate(Planet, Proposed, Next)) return false;
    const float NextHeight = FVector::DotProduct(Proposed - Next.Location, Next.RadialUp);
    EnvelopeLandingRetryElapsed += DeltaTime;
    // Test the attempted crossing before committing it. An invalid stance cannot enter the shell.
    // A rising mountain is not a landing command; takeoff and Space abort can escape from below.
    if (!bEnvelopeEscape && VerticalInput < -MovementDeadZone && NextHeight < 0
        && EnvelopeLandingRetryElapsed >= 0.2f)
    {
        EnvelopeLandingRetryElapsed = 0;
        if (Ship->TryLandingAtEnvelopeBoundary()) return true;
    }
    const float FloorHeight = VerticalInput < -MovementDeadZone ? 0.0f : Settings.HoverOffset;
    if (NextHeight < FloorHeight && (!bEnvelopeEscape || VerticalInput <= 0 || bTakeoffClearance))
    {
        const float RequiredLift = (FloorHeight - NextHeight) / FMath::Max(DeltaTime, SMALL_NUMBER);
        // Recover already displaced hulls gradually; ordinary flight clamps precisely at the shell.
        const float RecoveryCap = Height < 0
            ? FMath::Max(0.0f, SurfaceClearanceRecoverySpeed - float(FVector::DotProduct(Velocity, Up))) : BIG_NUMBER;
        Velocity += (Planet->IsFragmentedGameplaySurface() ? Next.RadialUp : Up) * FMath::Min(RequiredLift, RecoveryCap);
    }
    return false;
}

FVector UJTSSpacecraftFlightMovementComponent::GetReferenceUp() const
{
	const FVector SafeReferenceUp = CurrentReferenceUp.GetSafeNormal();
	return SafeReferenceUp.IsNearlyZero() ? FVector::UpVector : SafeReferenceUp;
}

FQuat UJTSSpacecraftFlightMovementComponent::GetUnbankedRotation() const
{
	// Only strip the bank we applied. A pilot's roll (including inverted flight) defines the deck.
	return UpdatedComponent->GetComponentQuat() * FQuat(FVector::ForwardVector, -BankRadians);
}

FQuat UJTSSpacecraftFlightMovementComponent::UpdateRotation(float DeltaTime, float SpeedMultiplier, float& NextBank)
{
	const FQuat Current = UpdatedComponent->GetComponentQuat();
	const auto* Ship = Cast<AJTSSpacecraftActor>(GetPawnOwner());
	const auto* Envelope = Ship ? Ship->GetSurfaceEnvelopeComponent() : nullptr;
	const bool bSurface = Envelope && (bTakeoffClearance
		|| (Envelope->IsFollowing() && TargetPlanet.IsValid() && TargetPlanet->IsFragmentedGameplaySurface()));
	if (bSurface || bTurnAroundLatched)
	{
		LocalTurnRate = FVector::ZeroVector;
		FQuat Desired = bTurnAroundLatched
			? FRotationMatrix::MakeFromXZ(TurnAroundTargetForward, TurnAroundDeckUp).ToQuat() : Current;
		if (bSurface && Envelope->GetFrame().bValid)
		{
			const FVector Normal = Envelope->GetFrame().Normal;
			FVector Forward = FVector::VectorPlaneProject(Current.GetForwardVector(), Normal).GetSafeNormal();
			if (Forward.IsNearlyZero()) Forward = FVector::VectorPlaneProject(Current.GetUpVector(), Normal).GetSafeNormal();
			if (bTurnAroundLatched) Forward = FVector::VectorPlaneProject(TurnAroundTargetForward, Normal).GetSafeNormal();
			else Forward = FQuat(Normal, SteeringInput.X * FMath::DegreesToRadians(12.0f)).RotateVector(Forward);
			if (!Forward.IsNearlyZero()) Desired = FRotationMatrix::MakeFromXZ(Forward, Normal).ToQuat();
		}
		return InterpolateTowardRotation(DeltaTime, Current, Desired);
	}

	CurrentFacingTurnSpeedRadians = 0.f;
	const float Rated = FMath::Max(0.f, EffectiveStats.FacingTurnRate);
	const float MaxRate = FMath::DegreesToRadians(Rated * (bBoosting ? FMath::Max(0.f, EffectiveStats.BoostTurnMultiplier) : 1.f));
	const bool bManualRoll = FMath::Abs(RollInput) > MovementDeadZone;
	const FVector Input(bManualRoll ? RollInput : 0.f, -SteeringInput.Y * (1.f - LevelStrength), SteeringInput.X);
	const FVector TargetRate = Input.GetClampedToMaxSize(1.) * MaxRate;

	// Integrate the exponential analytically so substeps and low frame rates travel the same arc.
	const float Accel = EffectiveStats.FacingTurnAcceleration;
	const double Attack = Accel > 0.f && Rated > 0.f ? 6. * Accel / Rated : 0.;
	FVector Arc = TargetRate * DeltaTime;
	for (int32 Axis = 0; Axis < 3; ++Axis)
	{
		const double From = LocalTurnRate[Axis], To = TargetRate[Axis];
		const bool bStopping = From * To < 0. || FMath::Abs(To) < FMath::Abs(From);
		const double K = Attack * (bStopping ? 2.5 : 1.);
		if (K > 0. && MaxRate > 0.f)
		{
			const double Decay = FMath::Exp(-K * DeltaTime);
			Arc[Axis] += (From - To) * (1. - Decay) / K;
			LocalTurnRate[Axis] = To + (From - To) * Decay;
			if (FMath::Abs(LocalTurnRate[Axis] - To) < 0.0005) LocalTurnRate[Axis] = To;
		}
		else LocalTurnRate[Axis] = To;
	}

	// Q/E takes over the current attitude. Never unwind against manual roll.
	const bool bRolling = bManualRoll || !FMath::IsNearlyZero(LocalTurnRate.X);
	const FQuat Deck = bRolling ? Current : GetUnbankedRotation();
	if (!bRolling && MaxRate > 0.f)
	{
		const float Speed = Velocity.Size() / FMath::Max(1.f, EffectiveStats.MaxMoveSpeed * SpeedMultiplier);
		const float Yaw = LocalTurnRate.Z / MaxRate;
		const float Lean = FMath::Clamp(9.f * Yaw + 6.f * float(MoveInput.X), -11.f, 11.f);
		const float TargetBank = -FMath::DegreesToRadians(Lean) * FMath::Clamp(Speed, 0.f, 1.f);
		NextBank = FMath::Lerp(BankRadians, TargetBank, 1.f - FMath::Exp(-8.f * DeltaTime));
		if (FMath::Abs(NextBank) < 1.e-5f && TargetBank == 0.f) NextBank = 0.f;
	}
	FQuat Attitude = Deck * FQuat::MakeFromRotationVector(Arc);
	if (LevelStrength > 0.f && !bRolling && Envelope)
	{
		const FVector Normal = Envelope->GetFrame().Normal;
		FVector Heading = FVector::VectorPlaneProject(Attitude.GetForwardVector(), Normal).GetSafeNormal();
		if (Heading.IsNearlyZero()) Heading = Attitude.GetUpVector();
		const float Pitch = FMath::Max(0.f, VerticalInput) * 7.f
			+ SteeringInput.Y * (SteeringInput.Y > 0. ? 18.f : 2.f) + 10.f * AvoidanceLift;
		const FQuat Level = FRotationMatrix::MakeFromXZ(Heading, Normal).ToQuat() * FRotator(Pitch, 0., 0.).Quaternion();
		const double Limit = MaxRate * DeltaTime / FMath::Max(Attitude.AngularDistance(Level), UE_DOUBLE_SMALL_NUMBER);
		const double Alpha = 1. - FMath::Exp(-Envelope->Settings.NormalResponse * LevelStrength * DeltaTime);
		Attitude = FQuat::Slerp(Attitude, Level, FMath::Min(Alpha, Limit));
	}
	return (Attitude * FQuat(FVector::ForwardVector, NextBank)).GetNormalized();
}

FQuat UJTSSpacecraftFlightMovementComponent::InterpolateTowardRotation(
	float DeltaTime,
	const FQuat& CurrentRotation,
	const FQuat& DesiredRotation)
{
	const float TurnMultiplier = bBoosting ? FMath::Max(0.0f, EffectiveStats.BoostTurnMultiplier) : 1.0f;
	const float MaximumTurnSpeedRadians = FMath::DegreesToRadians(
		FMath::Max(0.0f, EffectiveStats.FacingTurnRate) * TurnMultiplier);
	const float AngularDistance = DesiredRotation.AngularDistance(CurrentRotation);
	if (AngularDistance <= KINDA_SMALL_NUMBER)
	{
		CurrentFacingTurnSpeedRadians = 0.0f;
		return DesiredRotation;
	}
	if (MaximumTurnSpeedRadians <= 0.0f)
	{
		CurrentFacingTurnSpeedRadians = 0.0f;
		return CurrentRotation;
	}

	const float TurnAccelerationRadians = FMath::DegreesToRadians(
		FMath::Max(0.0f, EffectiveStats.FacingTurnAcceleration));
	if (TurnAccelerationRadians <= 0.0f)
	{
		return FMath::QInterpConstantTo(
			CurrentRotation,
			DesiredRotation,
			FMath::Max(0.0f, DeltaTime),
			MaximumTurnSpeedRadians).GetNormalized();
	}

	const float BrakingLimitedSpeed = FMath::Sqrt(2.0f * TurnAccelerationRadians * AngularDistance);
	const float TargetTurnSpeed = FMath::Min(MaximumTurnSpeedRadians, BrakingLimitedSpeed);
	CurrentFacingTurnSpeedRadians = FMath::FInterpConstantTo(
		CurrentFacingTurnSpeedRadians,
		TargetTurnSpeed,
		FMath::Max(0.0f, DeltaTime),
		TurnAccelerationRadians);
	const float TurnStep = FMath::Min(AngularDistance, CurrentFacingTurnSpeedRadians * FMath::Max(0.0f, DeltaTime));
	return FQuat::Slerp(CurrentRotation, DesiredRotation, TurnStep / AngularDistance).GetNormalized();
}

void UJTSSpacecraftFlightMovementComponent::SubmitExteriorAltitude(float DeltaTime)
{
	AJTSSpacecraftActor* const Spacecraft = Cast<AJTSSpacecraftActor>(GetPawnOwner());
	if (!IsValid(Spacecraft))
	{
		return;
	}

	if (AJTSSpaceWorldManager* const Manager = AJTSSpaceWorldManager::FindSpaceWorldManager(this))
	{
		// The persistent world, not a retained departure planet, owns travel-state transitions and
		// target handoff. This runs after the authoritative movement step so all players receive the
		// same departure/arrival decision.
		Manager->UpdateSpacecraftFlightState(Spacecraft);
		Manager->UpdateCelestialPresentation(Spacecraft);
	}
}

void UJTSSpacecraftFlightMovementComponent::CompleteAssistedLanding()
{
	bAssistedLanding = false;
	ClearInput();
	Velocity = FVector::ZeroVector;
	AssistedLandingDescentSpeed = 0.0f;
	SetAssistedLandingPhase(EJTSSpacecraftLandingAssistPhase::Touchdown);
	OnAssistedLandingCompleted.Broadcast();
}

void UJTSSpacecraftFlightMovementComponent::FailAssistedLanding(EJTSLandingValidationFailure Failure)
{
	bAssistedLanding = false;
	ClearInput();
	Velocity = FVector::ZeroVector;
	AssistedLandingDescentSpeed = 0.0f;
	SetAssistedLandingPhase(EJTSSpacecraftLandingAssistPhase::None);
	OnAssistedLandingFailed.Broadcast(Failure);
}

void UJTSSpacecraftFlightMovementComponent::SetAssistedLandingPhase(EJTSSpacecraftLandingAssistPhase NewPhase)
{
	if (AssistedLandingPhase == NewPhase)
	{
		return;
	}

	AssistedLandingPhase = NewPhase;
	OnAssistedLandingPhaseChanged.Broadcast(AssistedLandingPhase);
}

void UJTSSpacecraftFlightMovementComponent::MoveInterferenceStep(const FVector& Delta, const FQuat& Rotation, float DeltaTime)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !UpdatedComponent) return;
	const FVector Start = UpdatedComponent->GetComponentLocation();
	FHitResult Hit;
	MoveWithCollisionSweep(Delta, Rotation, Hit);
	Velocity = (UpdatedComponent->GetComponentLocation() - Start) / FMath::Max(DeltaTime, UE_SMALL_NUMBER);
	UpdateComponentVelocity();
}

bool UJTSSpacecraftFlightMovementComponent::MoveWithCollisionSweep(const FVector& Delta, const FQuat& NewRotation, FHitResult& OutHit)
{
	OutHit = FHitResult();
	if (!IsValid(UpdatedComponent))
	{
		return false;
	}

	APawn* const OwningPawn = GetPawnOwner();
	UWorld* const World = GetWorld();
	UBoxComponent* const FlightCollision = IsValid(OwningPawn) ? OwningPawn->FindComponentByClass<UBoxComponent>() : nullptr;
	if (World == nullptr || FlightCollision == nullptr)
	{
		MoveUpdatedComponent(Delta, NewRotation, false, &OutHit, ETeleportType::None);
		return !OutHit.IsValidBlockingHit();
	}

	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(JTSSpacecraftFlight), false, OwningPawn);
	JTSSpacecraftCollision::IgnoreSelfAndAttachments(QueryParams, OwningPawn);
	// The Blueprint may offset and rotate the hull relative to the root.
	const FTransform HullRelative = FlightCollision->GetComponentTransform().GetRelativeTransform(OwningPawn->GetActorTransform());
	const FTransform TargetRoot(NewRotation, UpdatedComponent->GetComponentLocation(), OwningPawn->GetActorScale3D());
	const FTransform TargetHull = HullRelative * TargetRoot;
	const FVector Start = TargetHull.GetLocation();
	const FVector End = Start + Delta;
	// A fragmented surface needs clearance on its sides and undersides too, where
	// radial terrain following cannot describe the obstacle. Sweeping an expanded
	// whole hull offsets every fragment's real collision without filling the gaps.
	const AJTSPlanetAnchor* const Planet = TargetPlanet.Get();
	const float SurfaceClearance = IsValid(Planet) && !bTakeoffClearance ? Planet->GetFlightCollisionClearance() : 0.0f;
	const FCollisionShape HullShape = FCollisionShape::MakeBox(
		FlightCollision->GetScaledBoxExtent() + FVector(SurfaceClearance));
	const bool bTargetRotationBlocked = World->OverlapBlockingTestByChannel(
		Start,
		TargetHull.GetRotation(),
		ECC_Visibility,
		HullShape,
		QueryParams);
	if (bTargetRotationBlocked && Delta.IsNearlyZero())
	{
		OutHit.bBlockingHit = true;
		OutHit.bStartPenetrating = true;
		return false;
	}
	if (Delta.IsNearlyZero())
	{
		MoveUpdatedComponent(Delta, NewRotation, false, nullptr, ETeleportType::None);
		return true;
	}
	if (bTargetRotationBlocked)
	{
		// A long hull may need altitude before a requested pitch/roll is physically possible. Keep
		// its current attitude while applying the safe translation (normally the clearance recovery
		// lift), then retry the rotation on a later frame instead of rotating into terrain.
		const FQuat CurrentRotation = UpdatedComponent->GetComponentQuat();
		const FTransform CurrentRoot(
			CurrentRotation,
			UpdatedComponent->GetComponentLocation(),
			OwningPawn->GetActorScale3D());
		const FTransform CurrentHull = HullRelative * CurrentRoot;
		FHitResult TranslationHit;
		const bool bTranslationHit = World->SweepSingleByChannel(
			TranslationHit,
			CurrentHull.GetLocation(),
			CurrentHull.GetLocation() + Delta,
			CurrentHull.GetRotation(),
			ECC_Visibility,
			HullShape,
			QueryParams);
		const FVector AllowedTranslation = bTranslationHit
			? Delta * FMath::Clamp(TranslationHit.Time, 0.0f, 1.0f)
			: Delta;
		MoveUpdatedComponent(AllowedTranslation, CurrentRotation, false, nullptr, ETeleportType::None);
		if (bTranslationHit)
		{
			OutHit = TranslationHit;
		}
		return false;
	}
	const bool bHit = World->SweepSingleByChannel(
		OutHit,
		Start,
		End,
		TargetHull.GetRotation(),
		ECC_Visibility,
		HullShape,
		QueryParams);
	const FVector AllowedDelta = bHit ? Delta * FMath::Clamp(OutHit.Time, 0.0f, 1.0f) : Delta;
	MoveUpdatedComponent(AllowedDelta, NewRotation, false, nullptr, ETeleportType::None);
	return !bHit;
}

FVector UJTSSpacecraftFlightMovementComponent::BuildTargetVelocity(const FVector& ReferenceUp) const
{
	if (bBraking)
	{
		return FVector::ZeroVector;
	}

	const APawn* const OwningPawn = GetPawnOwner();
	if (!IsValid(OwningPawn))
	{
		return FVector::ZeroVector;
	}
	const FVector HullForward = OwningPawn->GetActorForwardVector().GetSafeNormal();
	const FQuat Deck = UpdatedComponent ? GetUnbankedRotation() : OwningPawn->GetActorQuat();
	const FVector HullRight = Deck.GetRightVector();
	const float DeadZone = FMath::Clamp(MovementDeadZone, 0.0f, 1.0f);
	const float ForwardThrottle = FMath::Clamp(MoveInput.Y, -1.0f, 1.0f);
	const float AssistAlpha = GetSurfaceFlightAssistAlpha();
	const float SurfaceAxisAlpha = FMath::SmoothStep(0.0f, 0.4f, AssistAlpha);
	const FVector LiftDirection = FMath::Lerp(Deck.GetUpVector(), ReferenceUp, SurfaceAxisAlpha).GetSafeNormal();

	const float MoveSpeed = EffectiveStats.MaxMoveSpeed
		* (bBoosting && ForwardThrottle > DeadZone ? FMath::Max(1.0f, EffectiveStats.BoostMultiplier) : 1.0f);
	return (HullForward * (ForwardThrottle >= 0.0f ? MoveSpeed : EffectiveStats.ReverseSpeed) * ForwardThrottle
		+ HullRight * MoveInput.X * EffectiveStats.StrafeSpeed
		+ LiftDirection * VerticalInput * EffectiveStats.LiftSpeed) * SpeedLimit;
}

float UJTSSpacecraftFlightMovementComponent::GetAccelerationRate() const
{
	const bool bHasMoveInput = !MoveInput.IsNearlyZero() || !FMath::IsNearlyZero(VerticalInput);
	return bHasMoveInput && bBoosting
		? EffectiveStats.Acceleration * FMath::Max(0.0f, EffectiveStats.BoostAccelerationMultiplier)
		: (bHasMoveInput ? EffectiveStats.Acceleration : EffectiveStats.Deceleration);
}

void UJTSSpacecraftFlightMovementComponent::SetBoostState(bool bNewBoosting)
{
	if (bBoosting == bNewBoosting)
	{
		return;
	}

	bBoosting = bNewBoosting;
	OnBoostStateChanged.Broadcast(bBoosting);
}
