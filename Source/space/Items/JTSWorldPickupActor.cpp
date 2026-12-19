#include "space/Items/JTSWorldPickupActor.h"
#include "space/Components/JTSCharacterVitalsComponent.h"
#include "space/Components/JTSStellarLoadoutComponent.h"
#include "space/Player/JTSPlayerState.h"
#include "Components/MaterialBillboardComponent.h"
#include "GameFramework/GameStateBase.h"
#include "space/Components/JTSDiscoveryComponent.h"
#include "space/Components/JTSCorpseMeshComponent.h"
#include "Components/BoxComponent.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "CollisionQueryParams.h"
#include "Engine/Level.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/TriggerBox.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PhysicsVolume.h"
#include "space/Systems/JTSMarsPerceptionSubsystem.h"
#include "space/Planets/Mars/JTSMarsB3Devices.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Items/JTSItemDefinition.h"
#include "space/Items/JTSPortableCredentialDock.h"
#include "space/Items/JTSItemDefinitionLibrary.h"
#include "space/Items/JTSResourceType.h"
#include "space/Player/JTSCharacter.h"
#include "space/Ships/JTSSpacecraftActor.h"
#include "space/Systems/JTSWorldPickupRegistrySubsystem.h"
#include "space/Planets/Moon/JTSMoonResourceActor.h"
#include "space/World/Facility/JTSInteriorZone.h"
#include "space/Planets/Moon/JTSMoonSurfaceController.h"
#include "space/Planets/Moon/JTSMoonSurfaceGameplaySettings.h"
#include "space/World/JTSPlanetAnchor.h"
#include "space/World/JTSSpaceWorldManager.h"
#include "space/World/JTSSurfacePlacementBounds.h"
#include "UObject/ConstructorHelpers.h"
#include "TimerManager.h"

namespace
{
	constexpr float DefaultPickupDropUpwardSpeed = 340.0f;
	constexpr float DefaultPickupDropHorizontalSpeed = 150.0f;
	constexpr float PickupDropSpawnHeight = 85.0f;
	constexpr float PickupDropHorizontalDamping = 3.5f;
	constexpr float PickupDropMaximumDuration = 12.0f;
	constexpr double ShortDropGravity = 780.;

	bool IsInCurrentMoonSurface(const AJTSMoonSurfaceController* SurfaceController, const AActor* Candidate)
	{
		return !IsValid(SurfaceController) || SurfaceController->OwnsSurfaceActor(Candidate);
	}

	FVector GetPickupGravityAcceleration(UWorld* World, APawn* SafetyPawn)
	{
		if (const ACharacter* const Character = Cast<ACharacter>(SafetyPawn))
		{
			if (const UCharacterMovementComponent* const MovementComponent = Character->GetCharacterMovement())
			{
				FVector GravityDirection = MovementComponent->GetGravityDirection();
				if (!GravityDirection.Normalize())
				{
					GravityDirection = FVector::DownVector;
				}
				return GravityDirection * FMath::Abs(MovementComponent->GetGravityZ());
			}
		}

		return World != nullptr ? FVector(0.0f, 0.0f, World->GetGravityZ()) : FVector::ZeroVector;
	}

	void GetPickupDropLaunchSpeeds(UWorld* World, float& OutUpwardSpeed, float& OutHorizontalSpeed)
	{
		OutUpwardSpeed = DefaultPickupDropUpwardSpeed;
		OutHorizontalSpeed = DefaultPickupDropHorizontalSpeed;
		if (const AJTSMoonSurfaceController* const SurfaceController = AJTSMoonSurfaceController::FindMoonSurfaceController(World))
		{
			if (const IJTSMoonSurfaceGameplaySettings* const MoonSettings = SurfaceController->GetMoonSettings())
			{
				OutUpwardSpeed = MoonSettings->GetPickupDropUpwardSpeed();
				OutHorizontalSpeed = MoonSettings->GetPickupDropHorizontalSpeed();
			}
		}
	}

	bool TryGetResourceType(EJTSWorldPickupItemType ItemType, EJTSResourceType& OutResourceType)
	{
		switch (ItemType)
		{
		case EJTSWorldPickupItemType::Fuel:
			OutResourceType = EJTSResourceType::Fuel;
			return true;

		case EJTSWorldPickupItemType::Water:
			OutResourceType = EJTSResourceType::Water;
			return true;

		case EJTSWorldPickupItemType::Food:
			OutResourceType = EJTSResourceType::Food;
			return true;

		case EJTSWorldPickupItemType::Rock:
			OutResourceType = EJTSResourceType::Rock;
			return true;

		case EJTSWorldPickupItemType::Ore:
			OutResourceType = EJTSResourceType::Ore;
			return true;

		case EJTSWorldPickupItemType::Crystal:
			OutResourceType = EJTSResourceType::Crystal;
			return true;
		case EJTSWorldPickupItemType::InorganicCarbon:
			OutResourceType = EJTSResourceType::InorganicCarbon;
			return true;

		case EJTSWorldPickupItemType::MoonAntCorpse:
			OutResourceType = EJTSResourceType::MoonAntCorpse;
			return true;

		default:
			return false;
		}
	}

	AJTSPlanetAnchor* FindRealSurfacePlanet(const UObject* WorldContextObject)
	{
		const AJTSMoonSurfaceController* const SurfaceController = AJTSMoonSurfaceController::FindMoonSurfaceController(WorldContextObject);
		return IsValid(SurfaceController) && SurfaceController->IsUsingRealPlanetSurfaceGameplay()
			? SurfaceController->GetOwningPlanet()
			: nullptr;
	}

	FVector BuildTangentDirection(
		const AJTSPlanetAnchor* Planet,
		const FVector& Origin,
		const FVector& PreferredDirection,
		const float RandomAngleRadians)
	{
		if (!IsValid(Planet))
		{
			return FVector::ZeroVector;
		}

		FJTSPlanetSurfaceFrame SurfaceFrame;
		if (!Planet->GetSurfaceFrameAt(Origin, PreferredDirection, SurfaceFrame))
		{
			return Planet->ProjectDirectionToSurfaceTangent(PreferredDirection, Origin);
		}

		const FVector BaseDirection = Planet->ProjectDirectionToSurfaceTangent(PreferredDirection, Origin);
		if (!BaseDirection.IsNearlyZero())
		{
			return FQuat(SurfaceFrame.Up, RandomAngleRadians).RotateVector(BaseDirection).GetSafeNormal();
		}

		return (SurfaceFrame.Forward * FMath::Cos(RandomAngleRadians)
			+ SurfaceFrame.Right * FMath::Sin(RandomAngleRadians)).GetSafeNormal();
	}
}

AJTSWorldPickupActor* AJTSWorldPickupActor::SpawnInitialGroundedPickup(
	UWorld* World,
	EJTSWorldPickupItemType NewItemType,
	const FVector& GroundLocation,
	AActor* SourceActor,
	const FTransform* AuthoredPose,
	int32 VisualVariant)
{
	if (World == nullptr || World->GetNetMode() == NM_Client)
	{
		return nullptr;
	}

	AJTSPlanetAnchor* const Planet = FindRealSurfacePlanet(SourceActor);
	FRotator SpawnRotation = AuthoredPose ? AuthoredPose->Rotator() : FRotator(0.0f, FMath::FRandRange(0.0f, 360.0f), 0.0f);
	if (IsValid(Planet) && !AuthoredPose)
	{
		FJTSPlanetSurfaceFrame SurfaceFrame;
		if (Planet->GetSurfaceFrameAt(GroundLocation, FVector::ForwardVector, SurfaceFrame))
		{
			const FVector SurfaceForward = FQuat(
				SurfaceFrame.Up,
				FMath::DegreesToRadians(SpawnRotation.Yaw)).RotateVector(SurfaceFrame.Forward);
			SpawnRotation = FRotationMatrix::MakeFromXZ(SurfaceForward, SurfaceFrame.Up).Rotator();
		}
	}
	const FTransform SpawnTransform(
		SpawnRotation,
		GroundLocation);
	AJTSWorldPickupActor* const Pickup = World->SpawnActorDeferred<AJTSWorldPickupActor>(
		AJTSWorldPickupActor::StaticClass(),
		SpawnTransform,
		SourceActor,
		nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!IsValid(Pickup))
	{
		return nullptr;
	}

	Pickup->SurfaceVisualVariant = VisualVariant;
	Pickup->InitializeItem(NewItemType);
	Pickup->FinishSpawning(SpawnTransform);
	if (IsValid(Planet))
	{
		Pickup->PlaceOnPlanetSurface(Planet, GroundLocation, SpawnRotation.Vector());
	}
	else
	{
		Pickup->AdjustToGround(GroundLocation);
	}
	return Pickup;
}

AJTSWorldPickupActor* AJTSWorldPickupActor::SpawnGameplayDrop(
	UWorld* World,
	EJTSWorldPickupItemType NewItemType,
	const FVector& Origin,
	APawn* SafetyPawn,
	AActor* SourceActor,
	const FVector& PreferredDirection)
{
	if (World == nullptr || World->GetNetMode() == NM_Client)
	{
		return nullptr;
	}

	AJTSMoonSurfaceController* SurfaceController = AJTSMoonSurfaceController::FindMoonSurfaceController(
		SourceActor != nullptr ? static_cast<const UObject*>(SourceActor) : static_cast<const UObject*>(SafetyPawn));
	const AJTSCharacter* DropCharacter = Cast<AJTSCharacter>(SafetyPawn);
	AJTSPlanetAnchor* Planet = DropCharacter ? DropCharacter->GetGameplayPlanet() : nullptr;
	if (!Planet)
		if (const auto* Manager = AJTSSpaceWorldManager::FindSpaceWorldManager(World)) Planet = Manager->GetCurrentPlanet();
	if (!Planet && IsValid(SurfaceController) && SurfaceController->IsUsingRealPlanetSurfaceGameplay())
		Planet = SurfaceController->GetOwningPlanet();
	// A previously visited Moon controller must not claim a drop made on another body.
	if (SurfaceController && Planet && SurfaceController->GetOwningPlanet() != Planet) SurfaceController = nullptr;
	FVector GravityAcceleration = GetPickupGravityAcceleration(World, SafetyPawn);
	if (IsValid(Planet))
	{
		GravityAcceleration = Planet->GetGravityDirection(Origin) * Planet->GetGravityStrength();
	}
	FVector DropUpDirection = -GravityAcceleration.GetSafeNormal();
	if (DropUpDirection.IsNearlyZero())
	{
		DropUpDirection = IsValid(Planet) ? Planet->GetRadialUpVector(Origin) : FVector::UpVector;
	}

	float DropUpwardSpeed = DefaultPickupDropUpwardSpeed;
	float DropHorizontalSpeed = DefaultPickupDropHorizontalSpeed;
	GetPickupDropLaunchSpeeds(World, DropUpwardSpeed, DropHorizontalSpeed);

	FVector SafePreferredDirection = IsValid(Planet)
		? Planet->ProjectDirectionToSurfaceTangent(PreferredDirection, Origin)
		: FVector(PreferredDirection.X, PreferredDirection.Y, 0.0f).GetSafeNormal();
	TArray<AJTSWorldPickupActor*> ExistingPickups;
	if (UJTSWorldPickupRegistrySubsystem* const Registry = World->GetSubsystem<UJTSWorldPickupRegistrySubsystem>())
	{
		Registry->GetRegisteredPickups(ExistingPickups);
	}
	for (int32 AttemptIndex = 0; AttemptIndex < 12; ++AttemptIndex)
	{
		FVector HorizontalDirection;
		const bool bUsePreferredDirection = !SafePreferredDirection.IsNearlyZero() && AttemptIndex < 4;
		if (IsValid(Planet))
		{
			const float DirectionAngle = bUsePreferredDirection
				? FMath::DegreesToRadians(FMath::FRandRange(-36.0f, 36.0f))
				: FMath::FRandRange(0.0f, UE_TWO_PI);
			HorizontalDirection = BuildTangentDirection(
				Planet,
				Origin,
				bUsePreferredDirection ? SafePreferredDirection : FVector::ZeroVector,
				DirectionAngle);
		}
		else if (bUsePreferredDirection)
		{
			const float SideAngle = FMath::DegreesToRadians(FMath::FRandRange(-36.0f, 36.0f));
			HorizontalDirection = SafePreferredDirection.RotateAngleAxis(SideAngle, FVector::UpVector);
		}
		else
		{
			const float Angle = FMath::FRandRange(0.0f, UE_TWO_PI);
			HorizontalDirection = FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.0f);
		}

		const float Distance = bUsePreferredDirection
			? FMath::FRandRange(140.0f, 230.0f)
			: FMath::FRandRange(70.0f, 170.0f);
		if (HorizontalDirection.IsNearlyZero())
		{
			continue;
		}

		FVector CandidateLocation = Origin + HorizontalDirection * Distance;
		FVector GroundLocation;
		if (IsValid(Planet))
		{
			FJTSPlanetSurfaceHit SurfaceHit;
			if (!Planet->ProjectPointToSurface(CandidateLocation, SurfaceHit))
			{
				continue;
			}
			CandidateLocation = SurfaceHit.ImpactPoint;
			GroundLocation = SurfaceHit.ImpactPoint;
		}

		if (IsValid(SafetyPawn))
		{
			const float PawnRadius = Cast<ACharacter>(SafetyPawn) != nullptr
				? Cast<ACharacter>(SafetyPawn)->GetSimpleCollisionRadius()
				: 45.0f;
			const bool bTooCloseToPawn = IsValid(Planet)
				? Planet->ApproximateSurfaceArcDistance(CandidateLocation, SafetyPawn->GetActorLocation()) < PawnRadius + 85.0f
				: FVector::DistSquared2D(CandidateLocation, SafetyPawn->GetActorLocation()) < FMath::Square(PawnRadius + 85.0f);
			if (bTooCloseToPawn)
			{
				continue;
			}
		}

		bool bOverlapsShip = false;
		auto DoesOverlapShip = [World, Planet, &CandidateLocation, &bOverlapsShip](const AJTSSpacecraftActor* Spacecraft)
		{
			if (!IsValid(Spacecraft))
			{
				return;
			}

			const FBox ShipBounds = Spacecraft->GetResourceExclusionBounds();
			if (ShipBounds.IsValid)
			{
				if (IsValid(Planet))
				{
					// Resource exclusion bounds deliberately leave a large empty region around
					// the ship. A hand-dropped item only needs clearance from its physical hull.
					TArray<FOverlapResult> Overlaps;
					World->OverlapMultiByChannel(Overlaps,
						CandidateLocation + Planet->GetRadialUpVector(CandidateLocation) * PickupDropSpawnHeight,
						FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(35.0f));
					bOverlapsShip = Overlaps.ContainsByPredicate([Spacecraft](const FOverlapResult& Hit)
					{
						return Hit.bBlockingHit && Hit.GetActor() == Spacecraft;
					});
					return;
				}

				const FVector ShipCenter = ShipBounds.GetCenter();
				const FVector ShipExtent = ShipBounds.GetExtent() + FVector(70.0f, 70.0f, 0.0f);
				if (FMath::Abs(CandidateLocation.X - ShipCenter.X) <= ShipExtent.X
					&& FMath::Abs(CandidateLocation.Y - ShipCenter.Y) <= ShipExtent.Y)
				{
					bOverlapsShip = true;
					return;
				}
			}
		};
		if (IsValid(SurfaceController))
		{
			DoesOverlapShip(SurfaceController->GetSpacecraft());
		}
		else
		{
			for (TActorIterator<AJTSSpacecraftActor> ShipIt(World); ShipIt; ++ShipIt)
			{
				DoesOverlapShip(*ShipIt);
				if (bOverlapsShip)
				{
					break;
				}
			}
		}
		if (bOverlapsShip)
		{
			continue;
		}

		bool bTooCloseToPickup = false;
		for (const AJTSWorldPickupActor* const ExistingPickup : ExistingPickups)
		{
			if (IsValid(ExistingPickup)
				&& IsInCurrentMoonSurface(SurfaceController, ExistingPickup)
				&& (!Planet || ExistingPickup->GetSurfacePlanet() == Planet)
				&& (IsValid(Planet)
					? Planet->ApproximateSurfaceArcDistance(CandidateLocation, ExistingPickup->GetActorLocation()) < 60.0f
					: FVector::DistSquared2D(CandidateLocation, ExistingPickup->GetActorLocation()) < FMath::Square(60.0f)))
			{
				bTooCloseToPickup = true;
				break;
			}
		}
		if (bTooCloseToPickup)
		{
			continue;
		}

		if (!IsValid(Planet))
		{
			FCollisionQueryParams GroundTraceParams(SCENE_QUERY_STAT(JTSWorldPickupGroundTrace), false, SourceActor);
			if (SourceActor != nullptr)
			{
				GroundTraceParams.AddIgnoredActor(SourceActor);
			}
			if (SafetyPawn != nullptr)
			{
				GroundTraceParams.AddIgnoredActor(SafetyPawn);
			}
			if (IsValid(SurfaceController))
			{
				GroundTraceParams.AddIgnoredActor(SurfaceController->GetSpacecraft());
				if (ULevel* const SurfaceLevel = SurfaceController->GetSurfaceLevel())
				{
					for (AActor* const Actor : SurfaceLevel->Actors)
					{
						if (AJTSMoonResourceActor* const Resource = Cast<AJTSMoonResourceActor>(Actor); IsValid(Resource))
						{
							GroundTraceParams.AddIgnoredActor(Resource);
						}
					}
				}
			}
			else
			{
				for (TActorIterator<AJTSSpacecraftActor> ShipIt(World); ShipIt; ++ShipIt)
				{
					GroundTraceParams.AddIgnoredActor(*ShipIt);
				}
				for (TActorIterator<AJTSMoonResourceActor> ResourceIt(World); ResourceIt; ++ResourceIt)
				{
					GroundTraceParams.AddIgnoredActor(*ResourceIt);
				}
			}
			for (AJTSWorldPickupActor* const ExistingPickup : ExistingPickups)
			{
				if (IsValid(ExistingPickup) && IsInCurrentMoonSurface(SurfaceController, ExistingPickup))
				{
					GroundTraceParams.AddIgnoredActor(ExistingPickup);
				}
			}

			FHitResult GroundHit;
			const FVector TraceStart(CandidateLocation.X, CandidateLocation.Y, Origin.Z + 1200.0f);
			const FVector TraceEnd(CandidateLocation.X, CandidateLocation.Y, Origin.Z - 2500.0f);
			if (!World->LineTraceSingleByChannel(GroundHit, TraceStart, TraceEnd, ECC_Visibility, GroundTraceParams)
				|| !GroundHit.bBlockingHit)
			{
				continue;
			}

			GroundLocation = GroundHit.ImpactPoint;
		}

		FRotator SpawnRotation(0.0f, FMath::FRandRange(0.0f, 360.0f), 0.0f);
		if (IsValid(Planet))
		{
			FJTSPlanetSurfaceFrame SurfaceFrame;
			if (Planet->GetSurfaceFrameAt(GroundLocation, HorizontalDirection, SurfaceFrame))
			{
				const FVector SurfaceForward = FQuat(
					SurfaceFrame.Up,
					FMath::DegreesToRadians(SpawnRotation.Yaw)).RotateVector(SurfaceFrame.Forward);
				SpawnRotation = FRotationMatrix::MakeFromXZ(SurfaceForward, SurfaceFrame.Up).Rotator();
			}
		}
		const FTransform SpawnTransform(
			SpawnRotation,
			GroundLocation + DropUpDirection * PickupDropSpawnHeight);
		AJTSWorldPickupActor* const Pickup = World->SpawnActorDeferred<AJTSWorldPickupActor>(
			AJTSWorldPickupActor::StaticClass(),
			SpawnTransform,
			SourceActor,
			SafetyPawn,
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (!IsValid(Pickup))
		{
			continue;
		}

		Pickup->InitializeItem(NewItemType);
		Pickup->FinishSpawning(SpawnTransform);
		if (IsValid(SurfaceController))
		{
			SurfaceController->RegisterSurfaceRuntimeActor(Pickup);
		}

		if (IsValid(Planet))
		{
			Pickup->PlaceOnPlanetSurface(Planet, GroundLocation, SpawnRotation.Vector(), PickupDropSpawnHeight);
		}
		else
		{
			const FVector GroundDirection = GravityAcceleration.IsNearlyZero()
				? FVector::DownVector
				: GravityAcceleration.GetSafeNormal();
			const float VisualSupportDistance = Pickup->GetVisualSupportDistance(GroundDirection);
			Pickup->SetActorLocation(
				GroundLocation + DropUpDirection * (VisualSupportDistance + PickupDropSpawnHeight),
				false,
				nullptr,
				ETeleportType::TeleportPhysics);
		}

		FVector HorizontalLaunchDirection = GravityAcceleration.IsNearlyZero()
			? HorizontalDirection
			: FVector::VectorPlaneProject(HorizontalDirection, GravityAcceleration.GetSafeNormal()).GetSafeNormal();
		if (HorizontalLaunchDirection.IsNearlyZero())
		{
			HorizontalLaunchDirection = HorizontalDirection;
		}
		const float HorizontalSpeed = DropHorizontalSpeed * FMath::FRandRange(0.65f, 1.0f);
		Pickup->StartDropMotion(
			DropUpDirection * DropUpwardSpeed + HorizontalLaunchDirection * HorizontalSpeed,
			GravityAcceleration,
			GroundLocation,
			SourceActor,
			SafetyPawn);
		return Pickup;
	}

	return nullptr;
}

AJTSWorldPickupActor* AJTSWorldPickupActor::SpawnGameplayDrop(
	UWorld* World,
	const FJTSItemInstance& NewItem,
	const FVector& Origin,
	APawn* SafetyPawn,
	AActor* SourceActor,
	const FVector& PreferredDirection)
{
	if (NewItem.IsEmpty())
	{
		return nullptr;
	}

	if (World && World->GetNetMode() != NM_Client)
	{
		const auto* Perception = World->GetSubsystem<UJTSMarsPerceptionSubsystem>();
		const auto* Pool = Perception ? Perception->FindIcePool(Origin) : nullptr;
		if (Pool)
		{
			const FVector Up = Pool->GetActorUpVector();
			const FVector Forward = FVector::VectorPlaneProject(PreferredDirection, Up).GetSafeNormal();
			FCollisionQueryParams Query(SCENE_QUERY_STAT(B3PoolDrop), false, SourceActor);
			Query.AddIgnoredActor(SafetyPawn);
			const FVector Ahead = Origin + Forward * 55;
			const FVector Start = World->LineTraceTestByChannel(Origin, Ahead, ECC_Visibility, Query) ? Origin : Ahead;
			FHitResult Ground;
			const bool bGrounded = World->LineTraceSingleByChannel(Ground, Start, Start - Up * 600, ECC_Visibility, Query);
			const FVector PlannedGround = bGrounded ? FVector(Ground.ImpactPoint) : Pool->GetCellCenter(Pool->CellAt(Origin));
			const FVector Heading = Forward.IsNearlyZero() ? Pool->GetActorForwardVector() : Forward;
			const FTransform Pose(FRotationMatrix::MakeFromZX(Up, Heading).ToQuat(), Start);
			auto* Pickup = World->SpawnActorDeferred<AJTSWorldPickupActor>(StaticClass(), Pose, SourceActor, SafetyPawn,
				ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
			if (Pickup)
			{
				Pickup->InitializeItemInstance(NewItem);
				Pickup->FinishSpawning(Pose);
				const auto* Planet = Cast<AJTSPlanetAnchor>(Pool->GetOwner());
				const FVector Gravity = Planet ? Planet->GetGravityDirection(Start) * Planet->GetGravityStrength()
					: -Up * FMath::Abs(World->GetGravityZ());
				Pickup->StartDropMotion(Heading * 45, Gravity, PlannedGround, SourceActor, SafetyPawn);
			}
			return Pickup;
		}
	}

	const bool bCommunicator = NewItem.ItemId == EJTSItemId::PortableCommunicator;
	if (World && World->GetNetMode() != NM_Client
		&& (bCommunicator || NewItem.IsBiologicalCorpse() || (SafetyPawn && SourceActor == SafetyPawn)))
	{
		if (const auto* Interior = AJTSInteriorZone::FindAt(World, Origin); Interior && Interior->Planet)
		{
			const FVector Up = Interior->Planet->GetRadialUpVector(Origin);
			FVector Tangent = FVector::VectorPlaneProject(PreferredDirection, Up).GetSafeNormal();
			if (Tangent.IsNearlyZero())
			{
				FVector Right;
				Up.FindBestAxisVectors(Tangent, Right);
			}
			const FVector Ahead = Origin + Tangent * 75.f;
			FCollisionQueryParams Params(SCENE_QUERY_STAT(InteriorItemDrop), false, SourceActor);
			Params.AddIgnoredActor(SafetyPawn);
			FVector Ground = Origin;
			bool bGrounded = false;
			if (bCommunicator)
			{
				FHitResult Floor;
				bGrounded = World->LineTraceSingleByChannel(Floor, Ahead, Ahead - Up * 600.f, ECC_Visibility, Params);
				if (bGrounded) Ground = Floor.ImpactPoint;
			}
			else
			{
				// A hand drop in a pocket uses its authored floor, not the planet mesh above it.
				const FVector Start = World->LineTraceTestByChannel(Origin, Ahead, ECC_Visibility, Params) ? Origin : Ahead;
				FJTSPlanetSurfaceHit Floor;
				bGrounded = AJTSInteriorZone::ProjectFloor(Interior->Planet, Start, Floor)
					|| AJTSInteriorZone::ProjectFloor(Interior->Planet, Origin, Floor);
				if (!bGrounded) return nullptr;
				Ground = Floor.ImpactPoint;
			}
			const FTransform Pose(FRotationMatrix::MakeFromZX(Up, Tangent).ToQuat(), Ground + (bGrounded ? Up * 15.f : FVector::ZeroVector));
			auto* Pickup=World->SpawnActorDeferred<AJTSWorldPickupActor>(StaticClass(),Pose,SourceActor,SafetyPawn,
				ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
			if (Pickup)
			{
				Pickup->InitializeItemInstance(NewItem);
				Pickup->FinishSpawning(Pose);
				if (!bCommunicator)
				{
					Pickup->SurfaceUp = Up;
					FJTSSurfaceVisualProjectionBounds VisualBounds;
					const UPrimitiveComponent* Visual = Pickup->OriginalCorpseVisual->IsVisible()
						? static_cast<UPrimitiveComponent*>(Pickup->OriginalCorpseVisual) : Pickup->PickupMesh.Get();
					if (JTSSurfacePlacementBounds::AccumulateVisualProjectionBounds(Visual, Pose.GetLocation(), Up, VisualBounds))
						Pickup->SetActorLocation(Ground + Up * (VisualBounds.GetRootToLowestSupport()
							+ JTSSurfacePlacementBounds::DefaultSurfaceClearance));
				}
				else if (!bGrounded)
					Pickup->GetWorldTimerManager().SetTimer(Pickup->CommunicatorRecoveryWatch,Pickup,
						&ThisClass::MarkCommunicatorUnreachable,.5f,false);
			}
			return Pickup;
		}
	}

	AJTSWorldPickupActor* const Pickup = SpawnGameplayDrop(
		World,
		ItemIdToItemType(NewItem.ItemId),
		Origin,
		SafetyPawn,
		SourceActor,
		PreferredDirection);
	if (IsValid(Pickup))
	{
		Pickup->InitializeItemInstance(NewItem);
	}
	return Pickup;
}

AJTSWorldPickupActor* AJTSWorldPickupActor::SpawnDispensedPickup(
	AActor& Dispenser, const FJTSItemInstance& Item, const FTransform& Outlet, const FVector& Gravity)
{
	UWorld* World = Dispenser.GetWorld();
	if (!Dispenser.HasAuthority() || !World || Item.IsEmpty() || Gravity.IsNearlyZero())
	{
		return nullptr;
	}

	auto* Pickup = World->SpawnActorDeferred<AJTSWorldPickupActor>(StaticClass(), Outlet, &Dispenser, nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Pickup)
	{
		return nullptr;
	}

	Pickup->bManualPickupOnly = true;
	Pickup->SurfaceUp = -Gravity.GetSafeNormal();
	Pickup->InitializeItemInstance(Item);
	Pickup->FinishSpawning(Outlet);
	const FVector Origin = Outlet.GetLocation();
	// Clear the outlet lip, then settle on the tray under the local gravity.
	const FVector ExitVelocity = Outlet.GetRotation().GetForwardVector() * 165.f + Pickup->SurfaceUp * 60.f;
	Pickup->StartDropMotion(ExitVelocity, Gravity, Origin, &Dispenser, nullptr);
	FHitResult Ground;
	if (!Pickup->TraceDropGround(Origin, Origin - Pickup->SurfaceUp * 250.f, Ground))
	{
		Pickup->Destroy();
		return nullptr;
	}
	Pickup->PlannedGroundLocation = Ground.ImpactPoint;
	return Pickup;
}

AJTSWorldPickupActor::AJTSWorldPickupActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	SetActorTickEnabled(false);
	bReplicates = true;
	SetReplicateMovement(true);

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	PickupMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PickupMesh"));
	PickupMesh->SetupAttachment(SceneRoot);
	PickupMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PickupMesh->SetGenerateOverlapEvents(false);
	PickupMesh->SetSimulatePhysics(false);
	PickupMesh->SetCanEverAffectNavigation(false);
	PickupMesh->SetCastShadow(true);
	PickupMesh->bCastDynamicShadow = true;
	PickupGlint=CreateDefaultSubobject<UMaterialBillboardComponent>(TEXT("PickupGlint")); PickupGlint->SetupAttachment(SceneRoot);
	PickupGlint->SetCollisionEnabled(ECollisionEnabled::NoCollision); PickupGlint->SetVisibility(false);
	OriginalCorpseVisual=CreateDefaultSubobject<UJTSCorpseMeshComponent>(TEXT("OriginalCorpseMesh")); OriginalCorpseVisual->SetupAttachment(SceneRoot);
	CorpseTarget=CreateDefaultSubobject<UBoxComponent>(TEXT("CorpseTarget")); CorpseTarget->SetupAttachment(SceneRoot);
	CorpseTarget->SetCollisionEnabled(ECollisionEnabled::NoCollision); CorpseTarget->SetGenerateOverlapEvents(false);
	CorpseTarget->SetCanEverAffectNavigation(false); CorpseTarget->SetCollisionObjectType(ECC_WorldDynamic);
	CorpseTarget->SetCollisionResponseToAllChannels(ECR_Ignore); CorpseTarget->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);
	PickupMesh->SetHiddenInGame(false);
	PickupMesh->SetVisibility(true, true);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMeshAsset(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (SphereMeshAsset.Succeeded())
	{
		RockMesh = SphereMeshAsset.Object;
		PickupMesh->SetStaticMesh(RockMesh);
	}

	static ConstructorHelpers::FObjectFinder<UStaticMesh> ConeMeshAsset(TEXT("/Engine/BasicShapes/Cone.Cone"));
	if (ConeMeshAsset.Succeeded())
	{
		OreMesh = ConeMeshAsset.Object;
	}

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMeshAsset(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeMeshAsset.Succeeded())
	{
		EquipmentMesh = CubeMeshAsset.Object;
	}

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> BasicMaterialAsset(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	if (BasicMaterialAsset.Succeeded())
	{
		RealPlanetSurfaceMaterial = BasicMaterialAsset.Object;
		PickupMesh->SetMaterial(0, BasicMaterialAsset.Object);
	}
}

EJTSWorldPickupItemType AJTSWorldPickupActor::GetItemType() const
{
	return ItemType;
}

FText AJTSWorldPickupActor::GetItemDisplayName() const
{
	const EJTSItemId Id=ItemInstance.IsEmpty()?ItemTypeToItemId(ItemType):ItemInstance.ItemId;
	if (ItemInstance.IsBiologicalCorpse() || ItemInstance.bNeedsHandScan) return UJTSDiscoveryComponent::DisplayName(this, ItemInstance);
	if(!UJTSDiscoveryComponent::IsKnown(this,Id,ItemInstance.SpecimenId) || ItemInstance.CustomDisplayName.IsEmpty()) return UJTSDiscoveryComponent::DisplayName(this,Id,ItemInstance.SpecimenId);
	return ItemInstance.CustomDisplayName;
}

FJTSItemInstance AJTSWorldPickupActor::GetItemInstance() const
{
	return ItemInstance;
}

void AJTSWorldPickupActor::SetNeedsHandScan(bool bNeedsScan)
{
	if (!HasAuthority() || ItemInstance.bNeedsHandScan == bNeedsScan) return;
	ItemInstance.bNeedsHandScan = bNeedsScan;
	ForceNetUpdate();
}

FVector AJTSWorldPickupActor::GetInteractionTargetWorldLocation() const
{
	if(OriginalCorpseVisual->IsVisible()) return OriginalCorpseVisual->Bounds.Origin;
	if (IsValid(PickupMesh) && PickupMesh->IsRegistered())
	{
		return PickupMesh->Bounds.Origin;
	}

	return GetActorLocation();
}

FVector AJTSWorldPickupActor::GetInteractionAnchorWorldLocation() const
{
	const FVector PromptUp = bManualPickupOnly ? GetActorUpVector() : SurfaceUp;
	if(OriginalCorpseVisual->IsVisible())
	{
		FVector Top; if(JTSSurfacePlacementBounds::GetVisualTopCenter(OriginalCorpseVisual, PromptUp, 22.f, Top)) return Top;
	}
	if (IsValid(PickupMesh) && PickupMesh->IsRegistered())
	{
		FVector TopCenter;
		if (JTSSurfacePlacementBounds::GetVisualTopCenter(PickupMesh, PromptUp, 22.0f, TopCenter))
		{
			return TopCenter;
		}
	}

	return GetActorLocation() + PromptUp * 70.0f;
}

void AJTSWorldPickupActor::InitializeItem(EJTSWorldPickupItemType NewItemType)
{
	if (!HasAuthority())
	{
		return;
	}
	ItemType = NewItemType;
	ItemInstance = UJTSItemDefinitionLibrary::MakeInstance(ItemTypeToItemId(NewItemType));
	bPickupConsumed = false;
	ApplyItemAppearance();
}

void AJTSWorldPickupActor::InitializeItemInstance(const FJTSItemInstance& NewItem)
{
	if (!HasAuthority() || NewItem.IsEmpty())
	{
		return;
	}

	ItemInstance = NewItem;
	if(ItemInstance.SampleSpanCm>0) SurfaceVisualVariant = ItemInstance.SampleVisualVariant;
	if (!ItemInstance.InstanceId.IsValid())
	{
		ItemInstance.InstanceId = FGuid::NewGuid();
	}
	ItemType = ItemIdToItemType(ItemInstance.ItemId);
	bPickupConsumed = false;
	ApplyItemAppearance();
	if (HasActorBegunPlay()) StartCommunicatorRecoveryWatch();
}

bool AJTSWorldPickupActor::RecordItemCredential(EJTSItemId ItemId, FName CredentialId, bool bGrant)
{
	if (!HasAuthority() || bPickupConsumed || ItemInstance.IsEmpty() || ItemInstance.ItemId!=ItemId
		|| CredentialId.IsNone() || ItemInstance.CredentialIds.Contains(CredentialId) == bGrant) return false;
	if (bGrant) ItemInstance.CredentialIds.Add(CredentialId);
	else ItemInstance.CredentialIds.Remove(CredentialId);
	ForceNetUpdate();
	return true;
}

void AJTSWorldPickupActor::MarkCommunicatorUnreachable()
{
	if (!HasAuthority() || IsActorBeingDestroyed() || bPickupConsumed || ItemInstance.ItemId!=EJTSItemId::PortableCommunicator) return;
	for (TActorIterator<AJTSPortableCredentialDock> It(GetWorld()); It; ++It)
		if (It->RecoverDroppedDevice(this)) return;
	Destroy();
}

void AJTSWorldPickupActor::StartCommunicatorRecoveryWatch()
{
	if (!HasAuthority() || ItemInstance.ItemId!=EJTSItemId::PortableCommunicator) return;
	if (CommunicatorRecoverySeconds>0) SetLifeSpan(CommunicatorRecoverySeconds);
	GetWorldTimerManager().SetTimer(CommunicatorRecoveryWatch,this,&ThisClass::CheckCommunicatorReachability,.5f,true);
}

void AJTSWorldPickupActor::CheckCommunicatorReachability()
{
	const FVector Location=GetActorLocation();
	if (Location.ContainsNaN() || Location.GetAbsMax()>HALF_WORLD_MAX)
	{
		MarkCommunicatorUnreachable();
		return;
	}
	if (!CheckStillInWorld()) return;
	if (const auto* Perception = GetWorld()->GetSubsystem<UJTSMarsPerceptionSubsystem>())
		if (const auto* Pool = Perception->FindIcePool(Location); Pool && Pool->NeedsPickupRecovery(*this)) return;
	if (const auto* Volume=GetPhysicsVolume(); Volume && Volume->bWaterVolume)
	{
		MarkCommunicatorUnreachable();
		return;
	}
	for (TActorIterator<ATriggerBox> It(GetWorld()); It; ++It)
	{
		if (!It->ActorHasTag(TEXT("RecoverDroppedCommunicator"))) continue;
		const auto* Box=Cast<UBoxComponent>(It->GetCollisionComponent());
		if (!Box) continue;
		const FVector Point=Box->GetComponentTransform().InverseTransformPosition(Location).GetAbs();
		const FVector Extent=Box->GetUnscaledBoxExtent();
		if (Point.X<=Extent.X && Point.Y<=Extent.Y && Point.Z<=Extent.Z)
		{
			MarkCommunicatorUnreachable();
			return;
		}
	}
}

void AJTSWorldPickupActor::FellOutOfWorld(const UDamageType& DamageType)
{
	if (HasAuthority() && ItemInstance.ItemId==EJTSItemId::PortableCommunicator) MarkCommunicatorUnreachable();
	else Super::FellOutOfWorld(DamageType);
}

void AJTSWorldPickupActor::LifeSpanExpired()
{
	if (HasAuthority() && ItemInstance.ItemId==EJTSItemId::PortableCommunicator) MarkCommunicatorUnreachable();
	else Super::LifeSpanExpired();
}

FVector AJTSWorldPickupActor::GetVisualBoundsExtent() const
{
	if(OriginalCorpseVisual->IsVisible()) return OriginalCorpseVisual->Bounds.BoxExtent;
	if (IsValid(PickupMesh) && PickupMesh->IsRegistered())
	{
		const float BoundsScale = FMath::Max(FMath::Abs(PickupMesh->BoundsScale), KINDA_SMALL_NUMBER);
		const FVector BoundsExtent = PickupMesh->Bounds.BoxExtent.GetAbs() / BoundsScale;
		if (!BoundsExtent.IsNearlyZero())
		{
			return BoundsExtent;
		}
	}

	return FVector(25.0f);
}

float AJTSWorldPickupActor::GetVisualSupportDistance(const FVector& GravityDirection) const
{
	const FVector VisualExtent = GetVisualBoundsExtent();
	FVector SafeGravityDirection = GravityDirection;
	if (!SafeGravityDirection.Normalize())
	{
		SafeGravityDirection = FVector::DownVector;
	}
	if (OriginalCorpseVisual->IsVisible() || bManualPickupOnly)
	{
		const UPrimitiveComponent* Visual = OriginalCorpseVisual->IsVisible()
			? static_cast<const UPrimitiveComponent*>(OriginalCorpseVisual.Get()) : PickupMesh.Get();
		FJTSSurfaceVisualProjectionBounds Bounds;
		if (JTSSurfacePlacementBounds::AccumulateVisualProjectionBounds(Visual, GetActorLocation(), -SafeGravityDirection, Bounds))
			return Bounds.GetRootToLowestSupport()+3.f;
	}
	return FMath::Abs(SafeGravityDirection.X) * VisualExtent.X
		+ FMath::Abs(SafeGravityDirection.Y) * VisualExtent.Y
		+ FMath::Abs(SafeGravityDirection.Z) * VisualExtent.Z
		+ 3.0f;
}

void AJTSWorldPickupActor::AdjustToGround(const FVector& GroundHitLocation)
{
	if (HasAuthority() && !bPickupConsumed && ItemInstance.ItemId != EJTSItemId::PortableCommunicator)
	{
		const auto* Perception = GetWorld()->GetSubsystem<UJTSMarsPerceptionSubsystem>();
		const auto* Pool = Perception ? Perception->FindIcePool(GetActorLocation()) : nullptr;
		if (Pool && Pool->NeedsPickupRecovery(*this) && !Pool->IsSubmergedAt(GroundHitLocation))
		{
			DropVelocity = FVector::ZeroVector;
			bIsDropping = false;
			DropTraceIgnoredActors.Reset();
			SetActorTickEnabled(false);
			SurfaceUp = Pool->GetActorUpVector();
			SetActorRotation(FRotationMatrix::MakeFromZX(SurfaceUp, GetActorForwardVector()).ToQuat(), ETeleportType::TeleportPhysics);
			SetActorLocation(GroundHitLocation + SurfaceUp * (GetVisualSupportDistance(-SurfaceUp) + 4),
				false, nullptr, ETeleportType::TeleportPhysics);
			ForceNetUpdate();
			return;
		}
	}
	bUsesRealPlanetSurface = false;
	SurfacePlanet.Reset();
	SurfaceUp = FVector::UpVector;
	ApplyItemAppearance();
	if (!IsValid(PickupMesh) || !PickupMesh->IsRegistered())
	{
		return;
	}

	PickupMesh->UpdateBounds();
	const FVector BoundsExtent = GetVisualBoundsExtent();
	SetActorLocation(
		FVector(GetActorLocation().X, GetActorLocation().Y, GroundHitLocation.Z + BoundsExtent.Z + 3.0f),
		false,
		nullptr,
		ETeleportType::TeleportPhysics);
}

void AJTSWorldPickupActor::PlaceOnPlanetSurface(
	AJTSPlanetAnchor* Planet,
	const FVector& GroundLocation,
	const FVector& PreferredForward,
	const float SurfaceOffset)
{
	if (!IsValid(Planet) || !IsValid(PickupMesh))
	{
		AdjustToGround(GroundLocation);
		return;
	}

	FJTSPlanetSurfaceFrame SurfaceFrame;
	if (!Planet->GetSurfaceFrameAt(GroundLocation, PreferredForward, SurfaceFrame))
	{
		UE_LOG(LogTemp, Warning, TEXT("JTSWorldPickupActor %s could not resolve a real Moon surface frame."), *GetName());
		return;
	}

	bUsesRealPlanetSurface = true;
	SurfacePlanet = Planet;
	SurfaceUp = SurfaceFrame.Up.GetSafeNormal();
	SetActorRotation(SurfaceFrame.Transform.Rotator(), ETeleportType::TeleportPhysics);
	ApplyItemAppearance();
	UPrimitiveComponent* Visual=OriginalCorpseVisual->IsVisible()?static_cast<UPrimitiveComponent*>(OriginalCorpseVisual):PickupMesh.Get();
	Visual->UpdateBounds();
	FJTSSurfaceVisualProjectionBounds VisualBounds;
	const float VisualSupportDistance = JTSSurfacePlacementBounds::AccumulateVisualProjectionBounds(
		Visual,
		GetActorLocation(),
		SurfaceUp,
		VisualBounds)
		? VisualBounds.GetRootToLowestSupport()
		: 0.0f;
	SetActorLocation(
		SurfaceFrame.Location + SurfaceUp * (
			VisualSupportDistance
			+ JTSSurfacePlacementBounds::DefaultSurfaceClearance
			+ FMath::Max(0.0f, SurfaceOffset)),
		false,
		nullptr,
		ETeleportType::TeleportPhysics);

}

bool AJTSWorldPickupActor::IsUsingRealPlanetSurface() const
{
	return bUsesRealPlanetSurface && SurfacePlanet.IsValid();
}

AJTSPlanetAnchor* AJTSWorldPickupActor::GetSurfacePlanet() const
{
	return SurfacePlanet.Get();
}

void AJTSWorldPickupActor::StartDropMotionFromGround(const FVector& GroundOrigin, const FVector& InitialVelocity,
	const FVector& GravityAcceleration, const FVector& SafeGroundLocation, AActor* SourceActor, APawn* SafetyPawn)
{
	if (!HasAuthority()) return;

	const FVector Up = -GravityAcceleration.GetSafeNormal();
	SetActorLocation(GroundOrigin + Up * (GetVisualSupportDistance(-Up) + 5.0f), false, nullptr, ETeleportType::TeleportPhysics);
	StartDropMotion(InitialVelocity, GravityAcceleration, SafeGroundLocation, SourceActor, SafetyPawn);
	ForceNetUpdate();
}

void AJTSWorldPickupActor::StartDropMotion(
	const FVector& InitialVelocity,
	const FVector& GravityAcceleration,
	const FVector& SafeGroundLocation,
	AActor* SourceActor,
	APawn* SafetyPawn)
{
	if (!HasAuthority())
	{
		return;
	}
	ShortGroundDrop.Reset();
	DropVelocity = InitialVelocity;
	DropGravityAcceleration = GravityAcceleration;
	PlannedGroundLocation = SafeGroundLocation;
	DropElapsedSeconds = 0.0f;
	BuildDropTraceIgnoredActors(SourceActor, SafetyPawn);

	if (DropGravityAcceleration.IsNearlyZero())
	{
		if (AJTSPlanetAnchor* const Planet = GetSurfacePlanet())
		{
			PlaceOnPlanetSurface(Planet, PlannedGroundLocation, GetActorForwardVector());
		}
		else
		{
			AdjustToGround(PlannedGroundLocation);
		}
		DropVelocity = FVector::ZeroVector;
		bIsDropping = false;
		SetActorTickEnabled(false);
		DropTraceIgnoredActors.Reset();
		UE_LOG(LogTemp, Log, TEXT("JumpToSpace Pickup Landed: Item=%s Reason=ZeroGravity"), *ItemTypeToString(ItemType));
		return;
	}

	bIsDropping = true;
	SetActorTickEnabled(true);
	UE_LOG(
		LogTemp,
		Log,
		TEXT("JumpToSpace Pickup Drop: Item=%s Source=%s"),
		*ItemTypeToString(ItemType),
		*GetNameSafe(SourceActor));
}

void AJTSWorldPickupActor::StartShortGroundDrop(const FVector& GroundLocation, const FVector& Up, float BounceHeight)
{
	if (!HasAuthority()) return;
	const FVector Rest = GroundLocation + Up * (GetVisualSupportDistance(-Up) + 2.);
	const double Height = FMath::Max(0., FVector::DotProduct(GetActorLocation() - Rest, Up));
	ShortGroundDrop = FShortGroundDrop{Rest, Up, FMath::Sqrt(2. * Height / ShortDropGravity),
		FMath::Sqrt(2. * FMath::Max(0.f, BounceHeight) / ShortDropGravity)};
	DropElapsedSeconds = 0.f;
	bIsDropping = true;
	SetActorTickEnabled(true);
	ForceNetUpdate();
}

bool AJTSWorldPickupActor::CanInteract_Implementation(APawn* InteractingPawn) const
{
	return !bIsDropping && !bPickupConsumed && !IsPendingKillPending() && IsValid(InteractingPawn);
}

FText AJTSWorldPickupActor::GetInteractionPrompt_Implementation(APawn* InteractingPawn) const
{
	if (!CanInteract_Implementation(InteractingPawn))
	{
		return FText::GetEmpty();
	}

	const FText FailureFeedback = GetFailureFeedback();
	if (!FailureFeedback.IsEmpty())
	{
		return FailureFeedback;
	}
	if (ItemInstance.IsBiologicalCorpse())
	{
		const auto* Vitals = InteractingPawn->FindComponentByClass<UJTSCharacterVitalsComponent>();
		if (Vitals && Vitals->CanConsumeSupply(ItemInstance.ItemId))
			return NSLOCTEXT("JTS", "CorpsePickupAndConsume", "[E] 拾取   [G] 生吃");
	}
	return FText::FromString(TEXT("[E] 拾取"));
}

void AJTSWorldPickupActor::Interact_Implementation(APawn* InteractingPawn)
{
	if (!HasAuthority() || !CanInteract_Implementation(InteractingPawn))
	{
		return;
	}

	bPickupConsumed = true;
	FString FailureReason;
	if (TryPickup(InteractingPawn, FailureReason))
	{
		if (AJTSCharacter* const Character = Cast<AJTSCharacter>(InteractingPawn); Character && !bManualPickupOnly)
		{
			// The ship overlap owns material submission. Picking up beside it should fund the
			// shared wallet immediately, without a second deposit button or interaction.
			Character->TryDepositCarriedResourcesToNearbySpacecraft();
		}
		OnCollected.Broadcast(this);
		UE_LOG(LogTemp, Log, TEXT("JumpToSpace Pickup: Item=%s Success=true"), *ItemTypeToString(ItemType));
		Destroy();
		return;
	}

	bPickupConsumed = false;
	ShowFailureFeedback(FailureReason);
	UE_LOG(LogTemp, Log, TEXT("JumpToSpace Pickup: Item=%s Success=false Reason=%s"), *ItemTypeToString(ItemType), *FailureReason);
}

bool AJTSWorldPickupActor::TryConsumeSupply(APawn* InteractingPawn)
{
	if (!HasAuthority() || bManualPickupOnly || !CanInteract_Implementation(InteractingPawn) || ItemInstance.IsEmpty()) return false;
	auto* Vitals = InteractingPawn->FindComponentByClass<UJTSCharacterVitalsComponent>();
	if (!Vitals || !Vitals->CanConsumeSupply(ItemInstance.ItemId)) return false;
	bPickupConsumed = true;
	if (!Vitals->TryConsumeSupply(ItemInstance.ItemId, ItemInstance.CreatureLifeStage))
	{
		bPickupConsumed = false;
		return false;
	}
	if (--ItemInstance.StackCount <= 0) Destroy();
	else
	{
		bPickupConsumed = false;
		ForceNetUpdate();
	}
	return true;
}

void AJTSWorldPickupActor::BeginPlay()
{
	Super::BeginPlay();
	if (HasAuthority() && ItemInstance.IsEmpty())
	{
		InitializeItem(ItemType);
	}
	ApplyItemAppearance();
	OnRep_CollectionEffect();
	StartCommunicatorRecoveryWatch();

	if (UJTSWorldPickupRegistrySubsystem* const Registry = GetWorld() != nullptr
		? GetWorld()->GetSubsystem<UJTSWorldPickupRegistrySubsystem>()
		: nullptr)
	{
		Registry->RegisterPickup(this);
	}

}

void AJTSWorldPickupActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (auto* World=GetWorld()) World->GetTimerManager().ClearTimer(CommunicatorRecoveryWatch);
	bIsDropping = false;
	SetActorTickEnabled(false);
	DropTraceIgnoredActors.Reset();

	if (UJTSWorldPickupRegistrySubsystem* const Registry = GetWorld() != nullptr
		? GetWorld()->GetSubsystem<UJTSWorldPickupRegistrySubsystem>()
		: nullptr)
	{
		Registry->UnregisterPickup(this);
	}

	Super::EndPlay(EndPlayReason);
}

void AJTSWorldPickupActor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplyItemAppearance();
}

void AJTSWorldPickupActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if(CollectionEffect.StartedAt>0)
	{
		const auto* State=GetWorld()->GetGameState();
		const double Now=State?State->GetServerWorldTimeSeconds():GetWorld()->GetTimeSeconds();
		const float P=FMath::Clamp(float((Now-CollectionEffect.StartedAt)/CollectionEffect.Duration),0.f,1.f);
		for(UMaterialInstanceDynamic* Material:CollectionMaterials) Material->SetScalarParameterValue(TEXT("Progress"),P);
		if(P>=1) { SetActorHiddenInGame(true); SetActorTickEnabled(false); if(HasAuthority()) Destroy(); }
		return;
	}
	if (!HasAuthority())
	{
		SetActorTickEnabled(false);
		return;
	}

	if (!bIsDropping)
	{
		SetActorTickEnabled(false);
		return;
	}

	const float SafeDeltaSeconds = FMath::Max(0.0f, DeltaSeconds);
	DropElapsedSeconds += SafeDeltaSeconds;
	if (ShortGroundDrop.IsSet())
	{
		const FShortGroundDrop& Drop = ShortGroundDrop.GetValue();
		const double Elapsed = DropElapsedSeconds;
		const double BounceTime = Elapsed - Drop.FallSeconds;
		const double BounceEnd = 2. * Drop.BounceApexSeconds;
		const double Height = Elapsed < Drop.FallSeconds
			? .5 * ShortDropGravity * (FMath::Square(Drop.FallSeconds) - FMath::Square(Elapsed))
			: .5 * ShortDropGravity * BounceTime * FMath::Max(0., BounceEnd - BounceTime);
		SetActorLocation(Drop.RestLocation + Drop.Up * Height, false, nullptr, ETeleportType::TeleportPhysics);
		if (BounceTime >= BounceEnd)
		{
			ShortGroundDrop.Reset();
			bIsDropping = false;
			SetActorTickEnabled(false);
			ForceNetUpdate();
		}
		return;
	}
	if (DropElapsedSeconds >= PickupDropMaximumDuration)
	{
		SettleDropOnGround(PlannedGroundLocation);
		return;
	}

	const FVector CurrentLocation = GetActorLocation();
	if (AJTSPlanetAnchor* const Planet = GetSurfacePlanet())
	{
		DropGravityAcceleration = Planet->GetGravityDirection(CurrentLocation) * Planet->GetGravityStrength();
	}

	const FVector GravityDirection = DropGravityAcceleration.GetSafeNormal();
	if (GravityDirection.IsNearlyZero())
	{
		SettleDropOnGround(PlannedGroundLocation);
		return;
	}

	DropVelocity += DropGravityAcceleration * SafeDeltaSeconds;
	const float GravitySpeed = FVector::DotProduct(DropVelocity, GravityDirection);
	const FVector HorizontalVelocity = DropVelocity - GravityDirection * GravitySpeed;
	DropVelocity = HorizontalVelocity * FMath::Exp(-PickupDropHorizontalDamping * SafeDeltaSeconds)
		+ GravityDirection * GravitySpeed;

	const FVector NextLocation = CurrentLocation + DropVelocity * SafeDeltaSeconds;
	const float VisualSupportDistance = GetVisualSupportDistance(GravityDirection);
	const FVector TraceStart = CurrentLocation + GravityDirection * FMath::Max(0.0f, VisualSupportDistance - 2.0f);
	const FVector TraceEnd = NextLocation + GravityDirection * (VisualSupportDistance + 2.0f);

	FHitResult GroundHit;
	if (TraceDropGround(TraceStart, TraceEnd, GroundHit))
	{
		SettleDropOnGround(GroundHit.ImpactPoint);
		return;
	}

	SetActorLocation(NextLocation, false, nullptr, ETeleportType::TeleportPhysics);
}

void AJTSWorldPickupActor::SetScannerCollisionSuppressed(const UObject* Scanner, bool bSuppress)
{
    if (!HasAuthority()) return;
    if (bSuppress) SuppressingScanners.Add(Scanner);
    else SuppressingScanners.Remove(Scanner);
    const bool bSuppressed = !SuppressingScanners.IsEmpty();
    if (bScannerCollisionSuppressed == bSuppressed) return;
    bScannerCollisionSuppressed = bSuppressed;
    OnRep_ScannerCollision();
    ForceNetUpdate();
}

void AJTSWorldPickupActor::OnRep_ScannerCollision()
{
    if (bScannerCollisionSuppressed)
    {
        for (UPrimitiveComponent* Part : TInlineComponentArray<UPrimitiveComponent*>(this))
        {
            if (Part->GetCollisionEnabled() == ECollisionEnabled::NoCollision) continue;
            if (!SavedPickupCollision.Contains(Part))
                SavedPickupCollision.Add(Part, {Part->GetCollisionEnabled(), Part->GetCollisionResponseToChannels()});
            const auto Visibility = Part->GetCollisionResponseToChannel(ECC_Visibility);
            Part->SetCollisionResponseToAllChannels(ECR_Ignore);
            Part->SetCollisionResponseToChannel(ECC_Visibility, Visibility);
            Part->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        }
        return;
    }
    for (const auto& Pair : SavedPickupCollision)
    {
        if (auto* Part = Pair.Key.Get())
        {
            Part->SetCollisionResponseToChannels(Pair.Value.Responses);
            Part->SetCollisionEnabled(Pair.Value.Enabled);
        }
    }
    SavedPickupCollision.Reset();
}

void AJTSWorldPickupActor::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AJTSWorldPickupActor, bScannerCollisionSuppressed);

	DOREPLIFETIME(AJTSWorldPickupActor, ItemType);
	DOREPLIFETIME(AJTSWorldPickupActor, ItemInstance);
	DOREPLIFETIME(AJTSWorldPickupActor, FeedRoute);
	DOREPLIFETIME(AJTSWorldPickupActor, SurfaceUp);
	DOREPLIFETIME(AJTSWorldPickupActor, SurfaceVisualVariant);
	DOREPLIFETIME(AJTSWorldPickupActor, bIsDropping);
	DOREPLIFETIME(AJTSWorldPickupActor, bPlayerDiscard);
	DOREPLIFETIME(AJTSWorldPickupActor, bPickupConsumed);
	DOREPLIFETIME_CONDITION(AJTSWorldPickupActor, bManualPickupOnly, COND_InitialOnly);
	DOREPLIFETIME(AJTSWorldPickupActor, bUsesRealPlanetSurface);
	DOREPLIFETIME(AJTSWorldPickupActor, CollectionEffect);
}

bool AJTSWorldPickupActor::ReserveForShipScan()
{
	if(!HasAuthority() || !IsAvailableForShipScan()) return false;
	bPickupConsumed=true; return true;
}
void AJTSWorldPickupActor::CancelShipScanReservation()
{ if(HasAuthority() && CollectionEffect.StartedAt<=0) bPickupConsumed=false; }
void AJTSWorldPickupActor::CompleteShipCollection(UMaterialInterface* Material)
{
	if(!HasAuthority() || !bPickupConsumed) return;
	const auto* State=GetWorld()->GetGameState();
	CollectionEffect.Material=Material;
	CollectionEffect.StartedAt=FMath::Max(.001,State?State->GetServerWorldTimeSeconds():double(GetWorld()->GetTimeSeconds()));
	SetActorEnableCollision(false); OnRep_CollectionEffect(); ForceNetUpdate();
}
void AJTSWorldPickupActor::OnRep_CollectionEffect()
{
	if(CollectionEffect.StartedAt<=0) return;
	PickupGlint->SetVisibility(false);
	SetActorEnableCollision(false); SetActorTickEnabled(true);
	CollectionMaterials.Reset();
	if(CollectionEffect.Material && GetNetMode()!=NM_DedicatedServer)
	{
		TInlineComponentArray<UMeshComponent*> Meshes(this);
		for(auto* Mesh:Meshes) if(Mesh->IsVisible()) for(int32 Index=0;Index<Mesh->GetNumMaterials();++Index)
		{
			auto* MID=UMaterialInstanceDynamic::Create(CollectionEffect.Material,this);
			Mesh->SetMaterial(Index,MID); CollectionMaterials.Add(MID);
		}
	}
}

void AJTSWorldPickupActor::OnRep_ItemState()
{
	ApplyItemAppearance();
	OnRep_CollectionEffect();
}

void AJTSWorldPickupActor::OnRep_DropState()
{
	// Movement is replicated by the server; clients never simulate a second drop trajectory.
	SetActorTickEnabled(CollectionEffect.StartedAt>0);
}

void AJTSWorldPickupActor::OnRep_SurfacePresentation()
{
	ApplyItemAppearance();
	OnRep_CollectionEffect();
}

bool AJTSWorldPickupActor::TraceDropGround(
	const FVector& TraceStart,
	const FVector& TraceEnd,
	FHitResult& OutGroundHit) const
{
	if (AJTSPlanetAnchor* const Planet = GetSurfacePlanet())
	{
		FJTSPlanetSurfaceHit SurfaceHit;
		if (!Planet->ProbeSurfaceAlongGravity(
			TraceStart,
			FVector::Distance(TraceStart, TraceEnd),
			SurfaceHit))
		{
			return false;
		}

		OutGroundHit = FHitResult();
		OutGroundHit.bBlockingHit = true;
		OutGroundHit.ImpactPoint = SurfaceHit.ImpactPoint;
		OutGroundHit.ImpactNormal = SurfaceHit.ImpactNormal;
		return true;
	}

	UWorld* const World = GetWorld();
	if (World == nullptr)
	{
		return false;
	}

	FCollisionQueryParams GroundTraceParams(SCENE_QUERY_STAT(JTSWorldPickupDropGroundTrace), bManualPickupOnly, this);
	GroundTraceParams.AddIgnoredActor(this);
	for (const TWeakObjectPtr<AActor>& IgnoredActor : DropTraceIgnoredActors)
	{
		if (const AActor* const Actor = IgnoredActor.Get())
		{
			GroundTraceParams.AddIgnoredActor(Actor);
		}
	}

	return World->LineTraceSingleByChannel(OutGroundHit, TraceStart, TraceEnd, ECC_Visibility, GroundTraceParams)
		&& OutGroundHit.bBlockingHit;
}

void AJTSWorldPickupActor::BuildDropTraceIgnoredActors(AActor* SourceActor, APawn* SafetyPawn)
{
	DropTraceIgnoredActors.Reset();
	auto AddIgnoredActor = [this](AActor* Actor)
	{
		if (IsValid(Actor) && Actor != this)
		{
			DropTraceIgnoredActors.Add(Actor);
		}
	};

	AddIgnoredActor(SourceActor);
	AddIgnoredActor(SafetyPawn);

	UWorld* const World = GetWorld();
	if (World == nullptr)
	{
		return;
	}

	AJTSMoonSurfaceController* const SurfaceController = AJTSMoonSurfaceController::FindMoonSurfaceController(this);
	if (IsValid(SurfaceController))
	{
		AddIgnoredActor(SurfaceController->GetSpacecraft());
		if (ULevel* const SurfaceLevel = SurfaceController->GetSurfaceLevel())
		{
			for (AActor* const Actor : SurfaceLevel->Actors)
			{
				if (AJTSMoonResourceActor* const Resource = Cast<AJTSMoonResourceActor>(Actor); IsValid(Resource))
				{
					AddIgnoredActor(Resource);
				}
			}
		}
	}
	else
	{
		for (TActorIterator<AJTSSpacecraftActor> ShipIt(World); ShipIt; ++ShipIt)
		{
			AddIgnoredActor(*ShipIt);
		}
		for (TActorIterator<AJTSMoonResourceActor> ResourceIt(World); ResourceIt; ++ResourceIt)
		{
			AddIgnoredActor(*ResourceIt);
		}
		for (TActorIterator<APawn> PawnIt(World); PawnIt; ++PawnIt)
		{
			AddIgnoredActor(*PawnIt);
		}
	}
}

void AJTSWorldPickupActor::SettleDropOnGround(const FVector& GroundHitLocation)
{
	if (AJTSPlanetAnchor* const Planet = GetSurfacePlanet())
	{
		PlaceOnPlanetSurface(Planet, GroundHitLocation, GetActorForwardVector());
		DropVelocity = FVector::ZeroVector;
		bIsDropping = false;
		SetActorTickEnabled(false);
		DropTraceIgnoredActors.Reset();
		UE_LOG(LogTemp, Log, TEXT("JumpToSpace Pickup Landed: Item=%s"), *ItemTypeToString(ItemType));
		return;
	}

	FVector GravityDirection = DropGravityAcceleration.GetSafeNormal();
	if (GravityDirection.IsNearlyZero())
	{
		GravityDirection = FVector::DownVector;
	}

	const float VisualSupportDistance = GetVisualSupportDistance(GravityDirection);
	SetActorLocation(
		GroundHitLocation - GravityDirection * VisualSupportDistance,
		false,
		nullptr,
		ETeleportType::TeleportPhysics);

	DropVelocity = FVector::ZeroVector;
	bIsDropping = false;
	SetActorTickEnabled(false);
	DropTraceIgnoredActors.Reset();
	UE_LOG(LogTemp, Log, TEXT("JumpToSpace Pickup Landed: Item=%s"), *ItemTypeToString(ItemType));
}

UStaticMeshComponent* AJTSWorldPickupActor::GetPickupMeshComponent() const
{
	return PickupMesh.Get();
}

bool AJTSWorldPickupActor::TryPickup(APawn* InteractingPawn, FString& OutFailureReason)
{
	if (!IsValid(InteractingPawn) || ItemInstance.IsEmpty())
	{
		OutFailureReason = TEXT("UnsupportedItem");
		return false;
	}

	if (ItemInstance.IsStellar())
	{
		auto* PS=InteractingPawn->GetPlayerState<AJTSPlayerState>();
		if (PS && PS->GetStellarLoadout()->TryStoreItem(ItemInstance)) return true;
		OutFailureReason=TEXT("InventoryFull"); return false;
	}
	const UJTSItemDefinition* const Definition = UJTSItemDefinitionLibrary::GetItemDefinition(this, ItemInstance.ItemId);
	if (!IsValid(Definition))
	{
		OutFailureReason = TEXT("UnsupportedItem");
		return false;
	}

	UJTSInventoryComponent* const Inventory = InteractingPawn->FindComponentByClass<UJTSInventoryComponent>();
	if (!IsValid(Inventory))
	{
		OutFailureReason = TEXT("InventoryUnavailable");
		return false;
	}
	if (!Inventory->CanAddItemInstance(ItemInstance))
	{
		OutFailureReason = TEXT("InventoryFull");
		return false;
	}
	int32 VisualVariant=FMath::Max(0,SurfaceVisualVariant);
	if(Definition)
	{
		const int32 Selected=Definition->WorldPickupMeshVariants.IndexOfByKey(PickupMesh->GetStaticMesh());
		if(Selected!=INDEX_NONE) VisualVariant=Selected;
	}
	UJTSDiscoveryComponent::StampPickup(this,ItemInstance,GetVisualBoundsExtent().GetMax()*2.f,VisualVariant);
	int32 Remaining = ItemInstance.StackCount;
	if (!Inventory->TryAddItem(ItemInstance, Remaining) || Remaining != 0)
	{
		OutFailureReason = TEXT("InventoryFull");
		return false;
	}
	if(auto* Discovery=UJTSDiscoveryComponent::Find(this)) Discovery->ObservePickup(ItemInstance);
	return true;
}

bool AJTSWorldPickupActor::IsResourceItem() const
{
	EJTSResourceType ResourceType = EJTSResourceType::Rock;
	return UJTSItemDefinitionLibrary::TryGetResourceType(ItemInstance.IsEmpty() ? ItemTypeToItemId(ItemType) : ItemInstance.ItemId, ResourceType);
}

void AJTSWorldPickupActor::ConfigureAppearance()
{
	if (!IsValid(PickupMesh))
	{
		return;
	}

	if(OriginalCorpseVisual->SetSample(ItemInstance))
	{
		PickupMesh->SetVisibility(false); OriginalCorpseVisual->PlaceAt(FVector::ZeroVector,false);
		OriginalCorpseVisual->UpdateBounds(); CorpseTarget->SetBoxExtent(OriginalCorpseVisual->GetSourceBounds().GetExtent().ComponentMax(FVector(2)));
		CorpseTarget->SetCollisionEnabled(ECollisionEnabled::QueryOnly); return;
	}
	CorpseTarget->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	const UJTSItemDefinition* Definition = UJTSItemDefinitionLibrary::GetItemDefinition(this,
		ItemInstance.IsEmpty() ? ItemTypeToItemId(ItemType) : ItemInstance.ItemId);
	PickupGlint->Elements.Reset();
	PickupGlint->SetVisibility(Definition && Definition->PickupGlintMaterial && !bPickupConsumed);
	if (Definition && Definition->PickupGlintMaterial)
	{
		PickupGlint->AddElement(Definition->PickupGlintMaterial,nullptr,false,Definition->PickupGlintSize,Definition->PickupGlintSize,nullptr);
		PickupGlint->SetRelativeLocation(FVector(0,0,Definition->WorldPickupWidth*.18f));
	}
	if (Definition && IsValid(Definition->WorldPickupMesh))
	{
		UStaticMesh* Mesh = Definition->WorldPickupMesh.Get();
		if (!Definition->WorldPickupMeshVariants.IsEmpty())
		{
			const uint32 Index = (SurfaceVisualVariant >= 0 ? uint32(SurfaceVisualVariant) : GetTypeHash(ItemInstance.InstanceId))
				% Definition->WorldPickupMeshVariants.Num();
			if (IsValid(Definition->WorldPickupMeshVariants[Index])) Mesh = Definition->WorldPickupMeshVariants[Index];
		}
		if (PickupMesh->GetStaticMesh() != Mesh)
		{
			PickupMesh->SetStaticMesh(Mesh);
		}
		PickupMesh->EmptyOverrideMaterials();
		PickupMaterial = nullptr;
		AppliedPresentationMaterial = nullptr;
		const FBox Bounds = Mesh->GetBoundingBox();
		// Sample spans are recorded from world bounds and can change with the pickup's rotation.
		// A firearm using its held model has a fixed authored length on every drop.
		const bool bUseSampleSpan = ItemInstance.SampleSpanCm > 0.f
			&& !(Definition->IsRangedWeapon() && Mesh == Definition->HeldPresentation.Mesh.Get());
		const float Width = ItemInstance.bAmberBlock ? Definition->WorldPickupWidth * 1.65f : bUseSampleSpan ? ItemInstance.SampleSpanCm : Definition->WorldPickupWidth;
		const float Scale = FMath::Max(1.0f, Width) / FMath::Max(1.0f, Bounds.GetSize().GetAbs().GetMax());
		PickupMesh->SetRelativeScale3D(FVector(Scale));
		PickupMesh->SetRelativeLocation(-Bounds.GetCenter() * Scale);
		PickupMesh->SetHiddenInGame(false);
		PickupMesh->SetVisibility(true, true);
		PickupMesh->UpdateBounds();
		return;
	}
	PickupMesh->SetRelativeLocation(FVector::ZeroVector);
	UStaticMesh* DesiredMesh = RockMesh.Get();
	FVector DesiredScale(0.32f);
	if (ItemType == EJTSWorldPickupItemType::Ore)
	{
		DesiredMesh = OreMesh.Get();
		DesiredScale = FVector(0.28f, 0.28f, 0.42f);
	}
	else if (!IsResourceItem())
	{
		DesiredMesh = EquipmentMesh.Get();
		if (ItemType == EJTSWorldPickupItemType::Pickaxe)
		{
			DesiredScale = FVector(0.92f, 0.13f, 0.13f);
		}
		else if (ItemType == EJTSWorldPickupItemType::Axe)
		{
			DesiredScale = FVector(0.96f, 0.28f, 0.20f);
		}
		else if (ItemType == EJTSWorldPickupItemType::MachineGun)
		{
			DesiredScale = FVector(1.02f, 0.24f, 0.18f);
		}
		else if (ItemType == EJTSWorldPickupItemType::Pistol)
		{
			DesiredScale = FVector(0.72f, 0.22f, 0.18f);
		}
		else if (ItemType == EJTSWorldPickupItemType::Knife)
		{
			DesiredScale = FVector(0.78f, 0.14f, 0.09f);
		}
		else if (ItemType == EJTSWorldPickupItemType::WaistLamp)
		{
			DesiredScale = FVector(0.22f, 0.16f, 0.28f);
		}
		else if (ItemType == EJTSWorldPickupItemType::IceAxe)
		{
			DesiredScale = FVector(0.72f, 0.22f, 0.18f);
		}
		else
		{
			DesiredScale = FVector(0.62f, 0.16f, 0.12f);
		}
	}

	if (IsValid(DesiredMesh) && PickupMesh->GetStaticMesh() != DesiredMesh)
	{
		PickupMesh->SetStaticMesh(DesiredMesh);
	}
	PickupMesh->SetRelativeScale3D(DesiredScale);
	PickupMesh->SetHiddenInGame(false);
	PickupMesh->SetVisibility(true, true);
	PickupMesh->UpdateBounds();
	UE_LOG(
		LogTemp,
		Log,
		TEXT("JTS pickup visual: Item=%s Mesh=%s Scale=%s Visible=%d"),
		*ItemTypeToString(ItemType),
		*GetNameSafe(DesiredMesh),
		*DesiredScale.ToCompactString(),
		PickupMesh->IsVisible() && !PickupMesh->bHiddenInGame);
}

void AJTSWorldPickupActor::ApplySurfacePresentationMaterial()
{
	if (!IsValid(PickupMesh))
	{
		return;
	}

	UMaterialInterface* const DesiredMaterial = RealPlanetSurfaceMaterial.Get();
	if (!IsValid(DesiredMaterial) || AppliedPresentationMaterial == DesiredMaterial)
	{
		return;
	}

	PickupMaterial = nullptr;
	PickupMesh->SetMaterial(0, DesiredMaterial);
	AppliedPresentationMaterial = DesiredMaterial;
}

void AJTSWorldPickupActor::ApplyItemAppearance()
{
	if (!IsValid(PickupMesh))
	{
		return;
	}

	ConfigureAppearance();
	if(OriginalCorpseVisual->IsVisible()) return;
	if (const UJTSItemDefinition* Definition = UJTSItemDefinitionLibrary::GetItemDefinition(this,
		ItemInstance.IsEmpty() ? ItemTypeToItemId(ItemType) : ItemInstance.ItemId);
		Definition && IsValid(Definition->WorldPickupMesh))
	{
		return;
	}
	ApplySurfacePresentationMaterial();
	PickupMesh->SetHiddenInGame(false);
	PickupMesh->SetVisibility(true, true);
	if (!IsValid(PickupMaterial))
	{
		PickupMaterial = PickupMesh->CreateAndSetMaterialInstanceDynamic(0);
	}
	if (!IsValid(PickupMaterial))
	{
		PickupMesh->MarkRenderStateDirty();
		return;
	}
	if (!ItemInstance.IsEmpty())
	{
		if (const UJTSItemDefinition* const Definition = UJTSItemDefinitionLibrary::GetItemDefinition(this, ItemInstance.ItemId))
		{
			PickupMaterial->SetVectorParameterValue(TEXT("BaseColor"), Definition->AccentColor);
			PickupMaterial->SetVectorParameterValue(TEXT("Color"), Definition->AccentColor);
		}
	}

	FLinearColor ItemColor = FLinearColor(0.35f, 0.35f, 0.40f, 1.0f);
	switch (ItemType)
	{
	case EJTSWorldPickupItemType::Ore:
		ItemColor = FLinearColor(0.10f, 0.62f, 0.84f, 1.0f);
		break;

	case EJTSWorldPickupItemType::Pickaxe:
		ItemColor = FLinearColor(0.90f, 0.68f, 0.18f, 1.0f);
		break;

	case EJTSWorldPickupItemType::Knife:
		ItemColor = FLinearColor(0.82f, 0.86f, 0.92f, 1.0f);
		break;

	case EJTSWorldPickupItemType::Pistol:
		ItemColor = FLinearColor(0.24f, 0.62f, 1.0f, 1.0f);
		break;

	case EJTSWorldPickupItemType::MachineGun:
		ItemColor = FLinearColor(1.0f, 0.30f, 0.16f, 1.0f);
		break;

	case EJTSWorldPickupItemType::Axe:
		ItemColor = FLinearColor(0.88f, 0.30f, 0.12f, 1.0f);
		break;

	case EJTSWorldPickupItemType::WaistLamp:
		ItemColor = FLinearColor(0.92f, 0.95f, 1.0f, 1.0f);
		break;

	case EJTSWorldPickupItemType::IceAxe:
		ItemColor = FLinearColor(0.24f, 0.62f, 1.0f, 1.0f);
		break;

	default:
		break;
	}

	PickupMaterial->SetVectorParameterValue(TEXT("ResourceColor"), ItemColor);
	PickupMaterial->SetVectorParameterValue(TEXT("Color"), ItemColor);
	PickupMaterial->SetVectorParameterValue(TEXT("BaseColor"), ItemColor);
	PickupMaterial->SetVectorParameterValue(TEXT("Tint"), ItemColor);
	PickupMesh->MarkRenderStateDirty();
}

void AJTSWorldPickupActor::ShowFailureFeedback(const FString& FailureReason)
{
	FailureFeedbackText = FailureReason;
	if (FailureReason == TEXT("InventoryFull"))
	{
		FailureFeedbackText = TEXT("INVENTORY FULL");
	}
	else if (FailureReason == TEXT("InventoryUnavailable"))
	{
		FailureFeedbackText = TEXT("INVENTORY UNAVAILABLE");
	}
	else if (FailureReason == TEXT("EquipmentUnavailable"))
	{
		FailureFeedbackText = TEXT("EQUIPMENT UNAVAILABLE");
	}
	else if (FailureReason == TEXT("AlreadyEquipped"))
	{
		FailureFeedbackText = TEXT("ALREADY EQUIPPED");
	}
	else if (FailureReason == TEXT("EquipmentFull"))
	{
		FailureFeedbackText = TEXT("EQUIPMENT FULL");
	}
	else if (FailureFeedbackText.IsEmpty())
	{
		FailureFeedbackText = TEXT("CANNOT PICK UP");
	}

	const UWorld* const World = GetWorld();
	FailureFeedbackEndTime = World != nullptr
		? static_cast<double>(World->GetTimeSeconds()) + static_cast<double>(FMath::Max(0.1f, FailureFeedbackDuration))
		: 0.0;
}

FText AJTSWorldPickupActor::GetFailureFeedback() const
{
	const UWorld* const World = GetWorld();
	if (!FailureFeedbackText.IsEmpty()
		&& World != nullptr
		&& static_cast<double>(World->GetTimeSeconds()) < FailureFeedbackEndTime)
	{
		return FText::FromString(FailureFeedbackText);
	}

	return FText::GetEmpty();
}

FString AJTSWorldPickupActor::ItemTypeToString(EJTSWorldPickupItemType InItemType)
{
	switch (InItemType)
	{
	case EJTSWorldPickupItemType::Fuel:
		return TEXT("FUEL");

	case EJTSWorldPickupItemType::Water:
		return TEXT("WATER");

	case EJTSWorldPickupItemType::Food:
		return TEXT("FOOD");

	case EJTSWorldPickupItemType::Rock:
		return TEXT("ROCK");

	case EJTSWorldPickupItemType::Ore:
		return TEXT("ORE");
	case EJTSWorldPickupItemType::InorganicCarbon:
		return TEXT("INORGANIC CARBON");

	case EJTSWorldPickupItemType::Vermicake:
		return TEXT("VERMICAKE");

	case EJTSWorldPickupItemType::MoonAntCorpse:
		return TEXT("MOON ANT CORPSE");

	case EJTSWorldPickupItemType::Pickaxe:
		return TEXT("PICKAXE");

	case EJTSWorldPickupItemType::Backpack:
		return TEXT("RETIRED ITEM");

	case EJTSWorldPickupItemType::Knife:
		return TEXT("KNIFE");

	case EJTSWorldPickupItemType::Pistol:
		return TEXT("PISTOL");

	case EJTSWorldPickupItemType::MachineGun:
		return TEXT("MACHINE GUN");

	case EJTSWorldPickupItemType::Axe:
		return TEXT("AXE");

	case EJTSWorldPickupItemType::WaistLamp:
		return TEXT("HEADLAMP");

	case EJTSWorldPickupItemType::IceAxe:
		return TEXT("DUAL PISTOLS");

	default:
		return TEXT("UNKNOWN");
	}
}

EJTSItemId AJTSWorldPickupActor::ItemTypeToItemId(EJTSWorldPickupItemType InItemType)
{
	switch (InItemType)
	{
	case EJTSWorldPickupItemType::Vermicake: return EJTSItemId::Vermicake;
	case EJTSWorldPickupItemType::Fuel: return EJTSItemId::Fuel;
	case EJTSWorldPickupItemType::Water: return EJTSItemId::Water;
	case EJTSWorldPickupItemType::Food: return EJTSItemId::Food;
	case EJTSWorldPickupItemType::Rock: return EJTSItemId::Rock;
	case EJTSWorldPickupItemType::Ore: return EJTSItemId::Ore;
	case EJTSWorldPickupItemType::Crystal: return EJTSItemId::Crystal;
	case EJTSWorldPickupItemType::InorganicCarbon: return EJTSItemId::InorganicCarbon;
	case EJTSWorldPickupItemType::MoonAntCorpse: return EJTSItemId::MoonAntCorpse;
	case EJTSWorldPickupItemType::Pickaxe: return EJTSItemId::Pickaxe;
	case EJTSWorldPickupItemType::Backpack: return EJTSItemId::Backpack;
	case EJTSWorldPickupItemType::Knife: return EJTSItemId::Knife;
	case EJTSWorldPickupItemType::Pistol: return EJTSItemId::Pistol;
	case EJTSWorldPickupItemType::MachineGun: return EJTSItemId::MachineGun;
	case EJTSWorldPickupItemType::Axe: return EJTSItemId::Axe;
	case EJTSWorldPickupItemType::WaistLamp: return EJTSItemId::WaistLamp;
	case EJTSWorldPickupItemType::IceAxe: return EJTSItemId::IceAxe;
	default: return EJTSItemId::None;
	}
}

EJTSWorldPickupItemType AJTSWorldPickupActor::ItemIdToItemType(EJTSItemId ItemId)
{
	switch (ItemId)
	{
	case EJTSItemId::Vermicake: return EJTSWorldPickupItemType::Vermicake;
	case EJTSItemId::Fuel: return EJTSWorldPickupItemType::Fuel;
	case EJTSItemId::Water: return EJTSWorldPickupItemType::Water;
	case EJTSItemId::Food: return EJTSWorldPickupItemType::Food;
	case EJTSItemId::Rock: return EJTSWorldPickupItemType::Rock;
	case EJTSItemId::Ore: return EJTSWorldPickupItemType::Ore;
	case EJTSItemId::Crystal: return EJTSWorldPickupItemType::Crystal;
	case EJTSItemId::InorganicCarbon: return EJTSWorldPickupItemType::InorganicCarbon;
	case EJTSItemId::MoonAntCorpse: return EJTSWorldPickupItemType::MoonAntCorpse;
	case EJTSItemId::Backpack: return EJTSWorldPickupItemType::Backpack;
	case EJTSItemId::WaistLamp: return EJTSWorldPickupItemType::WaistLamp;
	default: return EJTSWorldPickupItemType::Rock;
	}
}
