#include "space/Ships/JTSSpacecraftActor.h"
#include "space/Components/JTSSpacecraftDurabilityComponent.h"
#include "space/Components/JTSDiscoveryComponent.h"
// Copyright Epic Games, Inc. All Rights Reserved.

#include "space/Ships/JTSSpacecraftCollisionQuery.h"

#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Components/BoxComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "InputCoreTypes.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "Math/RotationMatrix.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "space/Components/JTSCarryComponent.h"
#include "space/Components/JTSMaterialProcessorComponent.h"
#include "space/Components/JTSShipDockComponent.h"
#include "space/Components/JTSStellarExchangeComponent.h"
#include "space/Components/JTSShipArmamentComponent.h"
#include "space/Components/JTSShipCabinCouplingComponent.h"
#include "space/Components/JTSShipScannerComponent.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Components/JTSSpacecraftFlightMovementComponent.h"
#include "space/Components/JTSSpacecraftInterferenceComponent.h"
#include "space/Components/JTSSpacecraftPresentationComponent.h"
#include "space/Components/JTSSpacecraftLandingSupportComponent.h"
#include "space/Components/JTSSpacecraftSurfaceEnvelopeComponent.h"
#include "space/Core/JTSGameState.h"
#include "space/Items/JTSItemDefinition.h"
#include "space/Items/JTSItemDefinitionLibrary.h"
#include "space/Items/JTSStellarLootTable.h"
#include "space/Items/JTSWeaponProgression.h"
#include "space/Items/JTSWorldPickupActor.h"
#include "space/Player/JTSCharacter.h"
#include "space/Player/JTSPlayerController.h"
#include "space/Player/JTSPlayerState.h"
#include "space/Systems/JTSExpeditionSubsystem.h"
#include "space/Planets/Moon/JTSMoonSurfaceController.h"
#include "space/World/JTSPlanetAnchor.h"
#include "space/World/JTSPlanetLandingManager.h"
#include "space/World/JTSPlanetLandingSite.h"
#include "space/World/JTSPlanetSurfaceAnchor.h"
#include "space/World/JTSSpaceWorldManager.h"
#include "space/World/JTSSurfacePlacementBounds.h"
#include "TimerManager.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	const TCHAR* GetResourceTypeName(EJTSResourceType ResourceType)
	{
		switch (ResourceType)
		{
		case EJTSResourceType::Fuel:
			return TEXT("Fuel");

		case EJTSResourceType::Water:
			return TEXT("Water");

		case EJTSResourceType::Food:
			return TEXT("Food");

		case EJTSResourceType::Rock:
			return TEXT("Rock");

		case EJTSResourceType::Ore:
			return TEXT("Ore");

		case EJTSResourceType::Crystal:
			return TEXT("Crystal");

		case EJTSResourceType::Organic:
			return TEXT("Organic");
		case EJTSResourceType::MoonAntCorpse:
			return TEXT("Biological Corpse");
		case EJTSResourceType::InorganicCarbon:
			return TEXT("Inorganic Carbon");

		case EJTSResourceType::ManufacturedPart: return TEXT("Manufactured Part");
		case EJTSResourceType::HighGradeAlloy: return TEXT("High Grade Alloy");
		default:
			return TEXT("Unknown");
		}
	}

	bool IsSupportedResourceType(EJTSResourceType ResourceType)
	{
		switch (ResourceType)
		{
		case EJTSResourceType::Fuel:
		case EJTSResourceType::Water:
		case EJTSResourceType::Food:
		case EJTSResourceType::Rock:
		case EJTSResourceType::Ore:
		case EJTSResourceType::Crystal:
		case EJTSResourceType::Organic:
		case EJTSResourceType::MoonAntCorpse:
		case EJTSResourceType::InorganicCarbon:
		case EJTSResourceType::ManufacturedPart:
		case EJTSResourceType::HighGradeAlloy:
			return true;

		default:
			return false;
		}
	}
}

AJTSSpacecraftActor::AJTSSpacecraftActor()
{
	CreateDefaultSubobject<UJTSSpacecraftDurabilityComponent>(TEXT("Durability"));
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	SetReplicateMovement(true);
	bAlwaysRelevant = true;
	SetNetUpdateFrequency(60.0f);
	SetMinNetUpdateFrequency(30.0f);

	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;
	AutoPossessPlayer = EAutoReceiveInput::Disabled;
	AutoPossessAI = EAutoPossessAI::Disabled;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	FlightCollision = CreateDefaultSubobject<UBoxComponent>(TEXT("FlightCollision"));
	FlightCollision->SetupAttachment(SceneRoot);
	FlightCollision->InitBoxExtent(FVector(150.0f, 100.0f, 75.0f));
	FlightCollision->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	FlightCollision->SetCollisionObjectType(ECC_Pawn);
	FlightCollision->SetCollisionResponseToAllChannels(ECR_Block);
	FlightCollision->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	FlightCollision->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	FlightCollision->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
	FlightCollision->SetGenerateOverlapEvents(false);
	FlightCollision->SetCanEverAffectNavigation(false);

	SpacecraftMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SpacecraftMesh"));
	SpacecraftMesh->SetupAttachment(SceneRoot);
	SpacecraftMesh->SetRelativeScale3D(FVector(3.0f, 2.0f, 1.5f));
	SpacecraftMesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	SpacecraftMesh->SetCollisionResponseToAllChannels(ECR_Block);
	SpacecraftMesh->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	SpacecraftMesh->SetGenerateOverlapEvents(true);
	SpacecraftMesh->SetCanEverAffectNavigation(false);
	SpacecraftMesh->SetSimulatePhysics(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMeshAsset(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeMeshAsset.Succeeded())
	{
		SpacecraftMesh->SetStaticMesh(CubeMeshAsset.Object);
	}

	FlightMovementComponent = CreateDefaultSubobject<UJTSSpacecraftFlightMovementComponent>(TEXT("FlightMovementComponent"));
	FlightMovementComponent->SetUpdatedComponent(SceneRoot);
	InterferenceComponent = CreateDefaultSubobject<UJTSSpacecraftInterferenceComponent>(TEXT("InterferenceComponent"));

	GroundProbeComponent = CreateDefaultSubobject<UJTSSpacecraftGroundProbeComponent>(TEXT("GroundProbeComponent"));
	LandingSupportComponent = CreateDefaultSubobject<UJTSSpacecraftLandingSupportComponent>(TEXT("LandingSupportComponent"));
	SurfaceEnvelopeComponent = CreateDefaultSubobject<UJTSSpacecraftSurfaceEnvelopeComponent>(TEXT("SurfaceEnvelopeComponent"));
	PresentationComponent = CreateDefaultSubobject<UJTSSpacecraftPresentationComponent>(TEXT("PresentationComponent"));
	MaterialProcessor = CreateDefaultSubobject<UJTSMaterialProcessorComponent>(TEXT("MaterialProcessor"));
	DockComponent = CreateDefaultSubobject<UJTSShipDockComponent>(TEXT("DockComponent"));
	StellarExchange = CreateDefaultSubobject<UJTSStellarExchangeComponent>(TEXT("StellarExchange"));
	Armament = CreateDefaultSubobject<UJTSShipArmamentComponent>(TEXT("Armament"));
	CabinAssemblyRoot = CreateDefaultSubobject<USceneComponent>(TEXT("CabinAssemblyRoot"));
	CabinAssemblyRoot->SetupAttachment(SceneRoot);
	CabinCoupling = CreateDefaultSubobject<UJTSShipCabinCouplingComponent>(TEXT("CabinCoupling"));
	Scanner = CreateDefaultSubobject<UJTSShipScannerComponent>(TEXT("Scanner"));
	Scanner->SetupAttachment(CabinAssemblyRoot);

	// Retain the legacy subobject name so existing Blueprint component templates keep their camera tuning.
	FlightCameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	FlightCameraBoom->SetupAttachment(SceneRoot);
	FlightCameraBoom->TargetArmLength = FlightCameraDefaultArmLength;
	FlightCameraBoom->SocketOffset = FlightCameraSocketOffset;
	FlightCameraBoom->bUsePawnControlRotation = false;
	// The ship is often parked directly on uneven terrain. A spring-arm collision retraction can
	// collapse an otherwise valid exterior view to the cockpit, so driving always keeps its full arm.
	FlightCameraBoom->bDoCollisionTest = false;
	// Translation must stay attached to the hull even during instantaneous cruise jumps.
	FlightCameraBoom->bEnableCameraLag = false;
	FlightCameraBoom->CameraLagSpeed = 14.0f;
	FlightCameraBoom->bEnableCameraRotationLag = true;
	FlightCameraBoom->CameraRotationLagSpeed = FlightCameraRotationLagSpeed;
	FlightCameraBoom->bUseCameraLagSubstepping = true;
	FlightCameraBoom->CameraLagMaxTimeStep = 1.0f / 120.0f;
	CameraBoom = FlightCameraBoom;

	FlightCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FlightCamera"));
	FlightCamera->SetupAttachment(FlightCameraBoom, USpringArmComponent::SocketName);
	FlightCamera->bUsePawnControlRotation = false;
	FlightCamera->SetFieldOfView(NormalFlightFOV);
	// Same exposure lock as the on-foot camera. A sweeping headlight was leaving
	// a ghost because exposure kept catching up after the beam moved.
	FlightCamera->PostProcessBlendWeight = 1.0f;
	FlightCamera->PostProcessSettings.bOverride_AutoExposureMethod = true;
	FlightCamera->PostProcessSettings.AutoExposureMethod = EAutoExposureMethod::AEM_Manual;
	FlightCamera->PostProcessSettings.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
	FlightCamera->PostProcessSettings.AutoExposureApplyPhysicalCameraExposure = false;
	FlightCamera->PostProcessSettings.bOverride_AutoExposureBias = true;
	FlightCamera->PostProcessSettings.AutoExposureBias = 0.0f;
	FlightCamera->PostProcessSettings.bOverride_MotionBlurAmount = true;
	FlightCamera->PostProcessSettings.MotionBlurAmount = 0.0f;
	FlightCamera->PostProcessSettings.bOverride_MotionBlurMax = true;
	FlightCamera->PostProcessSettings.MotionBlurMax = 0.0f;
	FlightCamera->PostProcessSettings.bOverride_BloomIntensity = true;
	FlightCamera->PostProcessSettings.BloomIntensity = 0.0f;
	FlightCamera->PostProcessSettings.bOverride_LocalExposureHighlightContrastScale = true;
	FlightCamera->PostProcessSettings.LocalExposureHighlightContrastScale = 1.0f;
	FlightCamera->PostProcessSettings.bOverride_LocalExposureShadowContrastScale = true;
	FlightCamera->PostProcessSettings.LocalExposureShadowContrastScale = 1.0f;
	FlightCamera->PostProcessSettings.bOverride_LocalExposureDetailStrength = true;
	FlightCamera->PostProcessSettings.LocalExposureDetailStrength = 1.0f;

	BoardingTrigger = CreateDefaultSubobject<USphereComponent>(TEXT("BoardingTrigger"));
	BoardingTrigger->SetupAttachment(SceneRoot);
	BoardingTrigger->SetSphereRadius(300.0f);
	BoardingTrigger->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	BoardingTrigger->SetCollisionObjectType(ECC_WorldDynamic);
	BoardingTrigger->SetCollisionResponseToAllChannels(ECR_Ignore);
	BoardingTrigger->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	BoardingTrigger->SetGenerateOverlapEvents(true);
	BoardingTrigger->SetCanEverAffectNavigation(false);
	BoardingTrigger->OnComponentBeginOverlap.AddDynamic(this, &AJTSSpacecraftActor::HandleBoardingTriggerBeginOverlap);
	BoardingTrigger->OnComponentEndOverlap.AddDynamic(this, &AJTSSpacecraftActor::HandleBoardingTriggerEndOverlap);

	BoardingPoint = CreateDefaultSubobject<USceneComponent>(TEXT("BoardingPoint"));
	BoardingPoint->SetupAttachment(SceneRoot);
	BoardingPoint->SetRelativeLocation(FVector(0.0f, 0.0f, 190.0f));

	ExitPoint = CreateDefaultSubobject<USceneComponent>(TEXT("ExitPoint"));
	ExitPoint->SetupAttachment(SceneRoot);
	ExitPoint->SetRelativeLocation(FVector(0.0f, -380.0f, 105.0f));

}

void AJTSSpacecraftActor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	UpdateBoardingTriggerFromSpacecraftMeshBounds();
	UpdateFlightCollisionFromSpacecraftMeshBounds();
	ConfigureCameraCollisionResponses();
}

void AJTSSpacecraftActor::UpdateFlightCollisionFromSpacecraftMeshBounds()
{
	FBox LocalBounds(ForceInit);
	if (!bAutoSizeFlightCollisionFromSpacecraftMesh || !IsValid(FlightCollision)
		|| !GetPhysicalSpacecraftMeshLocalBounds(LocalBounds))
	{
		return;
	}
	const FTransform MeshRelative = SpacecraftMesh->GetComponentTransform().GetRelativeTransform(GetActorTransform());
	FlightCollision->SetRelativeTransform(FTransform(
		MeshRelative.GetRotation(), MeshRelative.TransformPosition(LocalBounds.GetCenter()), MeshRelative.GetScale3D()));
	FlightCollision->SetBoxExtent(LocalBounds.GetExtent());
}

void AJTSSpacecraftActor::ConfigureCameraCollisionResponses()
{
	// The terrain-sweep envelope spans the empty passage between the arms. Only authored
	// physical hull components may block walkers, including on legacy Blueprint instances.
	if (FlightCollision) FlightCollision->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	TInlineComponentArray<UPrimitiveComponent*> PrimitiveComponents(this);
	for (UPrimitiveComponent* const PrimitiveComponent : PrimitiveComponents)
	{
		if (IsValid(PrimitiveComponent))
		{
			PrimitiveComponent->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
		}
	}
}

bool AJTSSpacecraftActor::GetPhysicalSpacecraftMeshLocalBounds(FBox& OutLocalBounds) const
{
	OutLocalBounds = FBox(ForceInit);
	if (!IsValid(SpacecraftMesh))
	{
		return false;
	}

	// Use physical mesh bounds for both proximity and target calculations. The local bounds are
	// transformed later, so the selected mesh's relative transform and scale remain authoritative.
	const FBoxSphereBounds LocalBounds = SpacecraftMesh->CalcBounds(FTransform::Identity);
	const float BoundsScale = FMath::Max(FMath::Abs(SpacecraftMesh->BoundsScale), KINDA_SMALL_NUMBER);
	const FVector PhysicalExtent = LocalBounds.BoxExtent.GetAbs() / BoundsScale;
	if (PhysicalExtent.IsNearlyZero())
	{
		return false;
	}

	OutLocalBounds = FBox(LocalBounds.Origin - PhysicalExtent, LocalBounds.Origin + PhysicalExtent);
	return OutLocalBounds.IsValid != 0;
}

void AJTSSpacecraftActor::UpdateBoardingTriggerFromSpacecraftMeshBounds()
{
	if (!bAutoSizeBoardingTriggerFromSpacecraftMesh || !IsValid(BoardingTrigger) || !IsValid(SceneRoot))
	{
		return;
	}

	FBox PhysicalLocalBounds(ForceInit);
	if (!GetPhysicalSpacecraftMeshLocalBounds(PhysicalLocalBounds) || !IsValid(SpacecraftMesh))
	{
		return;
	}

	const FTransform RootTransform = SceneRoot->GetComponentTransform();
	const FTransform MeshTransform = SpacecraftMesh->GetComponentTransform();
	const FVector TriggerCenter = RootTransform.InverseTransformPosition(
		MeshTransform.TransformPosition(PhysicalLocalBounds.GetCenter()));
	float RequiredRadius = 0.0f;
	for (int32 XSign = -1; XSign <= 1; XSign += 2)
	{
		for (int32 YSign = -1; YSign <= 1; YSign += 2)
		{
			for (int32 ZSign = -1; ZSign <= 1; ZSign += 2)
			{
				const FVector MeshLocalCorner(
					XSign > 0 ? PhysicalLocalBounds.Max.X : PhysicalLocalBounds.Min.X,
					YSign > 0 ? PhysicalLocalBounds.Max.Y : PhysicalLocalBounds.Min.Y,
					ZSign > 0 ? PhysicalLocalBounds.Max.Z : PhysicalLocalBounds.Min.Z);
				const FVector CornerInRoot = RootTransform.InverseTransformPosition(
					MeshTransform.TransformPosition(MeshLocalCorner));
				RequiredRadius = FMath::Max(RequiredRadius, FVector::Distance(CornerInRoot, TriggerCenter));
			}
		}
	}

	const FVector TriggerRelativeScale = BoardingTrigger->GetRelativeScale3D().GetAbs();
	const float TriggerShapeScale = FMath::Max3(
		TriggerRelativeScale.X,
		TriggerRelativeScale.Y,
		TriggerRelativeScale.Z);
	const float DesiredScaledRadius = FMath::Max(
		FMath::Max(1.0f, BoardingTriggerMinimumRadius),
		RequiredRadius + FMath::Max(0.0f, BoardingProximityMargin));
	BoardingTrigger->SetRelativeLocation(TriggerCenter, false, nullptr, ETeleportType::TeleportPhysics);
	BoardingTrigger->SetSphereRadius(DesiredScaledRadius / FMath::Max(TriggerShapeScale, KINDA_SMALL_NUMBER), true);
}

void AJTSSpacecraftActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	// Parked ships deactivate movement. Keep nearby celestial presentation current
	// for players on the surface, using the same shared craft on server and clients.
	if (FlightMovementComponent != nullptr && !FlightMovementComponent->IsActive())
	{
		if (AJTSSpaceWorldManager* const Manager = AJTSSpaceWorldManager::FindSpaceWorldManager(this))
		{
			Manager->UpdateCelestialPresentation(this);
		}
	}
	if (HasAuthority())
	{
		if (DriverPlayerState != nullptr && FlightMovementComponent != nullptr && GetWorld() != nullptr
			&& GetWorld()->GetTimeSeconds() - LastFlightInputTimeSeconds > 0.5)
		{
			FlightMovementComponent->ClearInput();
			bAutomaticLandingDescentHeld = false;
			ReplicatedPresentationForward = 0.0f;
			ReplicatedPresentationLift = 0.0f;
			bReplicatedPresentationBoost = false;
		}

	}
	UpdateDisembarkInputGate();
	UpdateFlightCamera(DeltaSeconds);
	UpdateMouseFlightSteering(DeltaSeconds);
}

void AJTSSpacecraftActor::BeginPlay()
{
	Super::BeginPlay();
	// Blueprints select the visual mesh, so size this after their component defaults have been applied.
	UpdateBoardingTriggerFromSpacecraftMeshBounds();
	UpdateFlightCollisionFromSpacecraftMeshBounds();
	ConfigureCameraCollisionResponses();
	InitializeFlightCameraDistance();
	if (FlightCamera != nullptr)
	{
		BaseFlightCameraFringeIntensity = FlightCamera->PostProcessSettings.SceneFringeIntensity;
		bBaseFlightCameraFringeOverride = FlightCamera->PostProcessSettings.bOverride_SceneFringeIntensity;
		if (IsValid(CruiseMediumDistortionMaterial))
		{
			CruiseMediumDistortionInstance = UMaterialInstanceDynamic::Create(CruiseMediumDistortionMaterial, this);
			if (CruiseMediumDistortionInstance != nullptr)
			{
				CruiseMediumDistortionInstance->SetScalarParameterValue(TEXT("WarpStrength"), 0.0f);
				CruiseMediumDistortionInstance->SetScalarParameterValue(TEXT("WaveRadius"), 0.0f);
				FlightCamera->AddOrUpdateBlendable(CruiseMediumDistortionInstance, 0.0f);
			}
		}
	}
	if (FlightMovementComponent != nullptr
		&& !FlightMovementComponent->OnBoostStateChanged.IsAlreadyBound(this, &AJTSSpacecraftActor::HandleFlightBoostStateChanged))
	{
		FlightMovementComponent->OnBoostStateChanged.AddDynamic(this, &AJTSSpacecraftActor::HandleFlightBoostStateChanged);
	}
	if (FlightMovementComponent != nullptr
		&& !FlightMovementComponent->OnAssistedLandingCompleted.IsBoundToObject(this))
	{
		FlightMovementComponent->OnAssistedLandingCompleted.AddUObject(this, &AJTSSpacecraftActor::HandleAssistedLandingCompleted);
	}
	if (FlightMovementComponent != nullptr
		&& !FlightMovementComponent->OnAssistedLandingFailed.IsBoundToObject(this))
	{
		FlightMovementComponent->OnAssistedLandingFailed.AddUObject(this, &AJTSSpacecraftActor::HandleAssistedLandingFailed);
	}
	if (FlightMovementComponent != nullptr
		&& !FlightMovementComponent->OnAssistedLandingPhaseChanged.IsBoundToObject(this))
	{
		FlightMovementComponent->OnAssistedLandingPhaseChanged.AddUObject(this, &AJTSSpacecraftActor::HandleAssistedLandingPhaseChanged);
	}
	if (HasAuthority() && FlightMovementComponent != nullptr)
	{
		const FVector ActorUp = GetActorUpVector().GetSafeNormal();
		if (!ActorUp.IsNearlyZero())
		{
			FlightInertialReferenceUp = ActorUp;
			FlightMovementComponent->CaptureInertialReferenceUp(FlightInertialReferenceUp);
		}
	}

	if (!IsValid(BoardingTrigger))
	{
		UE_LOG(LogTemp, Warning, TEXT("Spacecraft BoardingTrigger Overlap Not Bound"));
	}
	else if (!BoardingTrigger->OnComponentBeginOverlap.IsAlreadyBound(this, &AJTSSpacecraftActor::HandleBoardingTriggerBeginOverlap))
	{
		UE_LOG(LogTemp, Warning, TEXT("Spacecraft BoardingTrigger Overlap Not Bound"));
		BoardingTrigger->OnComponentBeginOverlap.AddDynamic(this, &AJTSSpacecraftActor::HandleBoardingTriggerBeginOverlap);
	}

	UWorld* const World = GetWorld();
	if (World == nullptr)
	{
		return;
	}

	RestorePersistentStorage();
	if (HasAuthority())
	{
		SyncReplicatedStorage();
	}

	if (AJTSGameState* const JTSGameState = World->GetGameState<AJTSGameState>())
	{
		if (HasAuthority() && JTSGameState->GetActiveSpacecraft() == nullptr)
		{
			JTSGameState->SetActiveSpacecraft(this);
		}
		JTSGameState->OnGameplayPhaseChanged.AddDynamic(this, &AJTSSpacecraftActor::HandleGameplayPhaseChanged);
	}

	DepositResourcesFromOverlappingPlayers();
	// A character can be spawned inside this trigger after the spacecraft's BeginPlay pass. Query
	// once more on the next game tick so NearbySpacecraft is correct even when no begin-overlap
	// notification is generated by startup ordering.
	World->GetTimerManager().SetTimerForNextTick(
		FTimerDelegate::CreateUObject(this, &AJTSSpacecraftActor::ReconcileInitialBoardingOverlaps));
	// Blueprints may retain legacy cockpit cameras. Resolve the default before this actor can ever
	// become a view target, then repeat the same selection during possession/view-target changes.
	ActivateFlightCameraThirdPerson();
}

void AJTSSpacecraftActor::PossessedBy(AController* NewController)
{
	LastFlightInputTimeSeconds = GetWorld() != nullptr ? GetWorld()->GetTimeSeconds() : 0.0;
	bDisembarkInputArmed = false;
	bFlightCameraFrameInitialized = false;
	UnregisterFlightInputMappingContext();
	Super::PossessedBy(NewController);
	EnsureFlightInputMapping();
	ActivateFlightCameraThirdPerson();
	if (AJTSPlayerController* const PlayerController = Cast<AJTSPlayerController>(NewController))
	{
		PlayerController->SetSpacecraftCameraViewTarget(this);
	}
}

void AJTSSpacecraftActor::UnPossessed()
{
	bDisembarkInputArmed = false;
	bDisembarkRequestPending = false;
	CancelDriverRelinquishHold();
	LocalFlightInput = FJTSSpacecraftInputState();
	bHasSubmittedFlightInput = false;
	FlightKeyYaw = 0.0f;
	FlightKeyPitch = 0.0f;
	bFlightFreeLookHeld = false;
	bFlightCameraRecentering = false;
	bFlightCameraFrameInitialized = false;
	UnregisterFlightInputMappingContext();
	BoundFlightInputComponent.Reset();
	if (FlightMovementComponent != nullptr)
	{
		FlightMovementComponent->ClearInput();
		if (HasAuthority())
		{
			FlightMovementComponent->SetFlightAssistEnabled(true);
			FlightMovementComponent->SetSpeedLimit(1.0f);
		}
	}
	if (HasAuthority())
	{
		bReplicatedFlightAssistEnabled = true;
		ReplicatedFlightSpeedLimit = 1.0f;
	}
	Super::UnPossessed();
}

void AJTSSpacecraftActor::OnRep_Controller()
{
	bDisembarkInputArmed = false;
	bFlightCameraFrameInitialized = false;
	FlightKeyYaw = 0.0f;
	FlightKeyPitch = 0.0f;
	bFlightFreeLookHeld = false;
	bFlightCameraRecentering = false;
	LocalFlightInput = FJTSSpacecraftInputState();
	bHasSubmittedFlightInput = false;
	UnregisterFlightInputMappingContext();
	Super::OnRep_Controller();
	EnsureFlightInputMapping();
	ActivateFlightCameraThirdPerson();
	if (AJTSPlayerController* const PlayerController = Cast<AJTSPlayerController>(GetController()))
	{
		PlayerController->SetSpacecraftCameraViewTarget(this);
	}
}

void AJTSSpacecraftActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (HasAuthority())
	{
		for (FPendingStellarReveal& Pending : PendingStellarReveals)
		{
			GetWorldTimerManager().ClearTimer(Pending.TimerHandle);
			if (AJTSPlayerState* const State = Pending.PlayerState.Get())
			{
				State->TryRevealStellarItem(Pending.SlotIndex, Pending.SlotToken);
			}
		}
		PendingStellarReveals.Reset();
	}
	bDisembarkRequestPending = false;
	UnregisterFlightInputMappingContext();
	if (FlightMovementComponent != nullptr)
	{
		FlightMovementComponent->OnBoostStateChanged.RemoveDynamic(this, &AJTSSpacecraftActor::HandleFlightBoostStateChanged);
		FlightMovementComponent->OnAssistedLandingCompleted.RemoveAll(this);
		FlightMovementComponent->OnAssistedLandingFailed.RemoveAll(this);
		FlightMovementComponent->OnAssistedLandingPhaseChanged.RemoveAll(this);
	}
	SavePersistentStorage();

	if (UWorld* const World = GetWorld())
	{
		if (AJTSGameState* const JTSGameState = World->GetGameState<AJTSGameState>())
		{
			JTSGameState->OnGameplayPhaseChanged.RemoveDynamic(this, &AJTSSpacecraftActor::HandleGameplayPhaseChanged);
		}
	}

	AJTSCharacter* const NearbyCharacter = NearbyPlayer.Get();
	for (const FJTSSpacecraftOccupantState& Occupant : Occupants)
	{
		if (HasAuthority() && Occupant.PlayerState != nullptr)
		{
			Occupant.PlayerState->SetBoarded(false);
		}
		if (AJTSCharacter* const BoardedCharacter = FindBoardedCharacterForPlayerState(Occupant.PlayerState))
		{
			BoardedCharacter->HandleSpacecraftInvalidated(this);
		}
	}
	if (NearbyCharacter != nullptr && !NearbyCharacter->IsBoarded())
	{
		NearbyCharacter->HandleSpacecraftInvalidated(this);
	}

	BoardedPlayer = nullptr;
	Occupants.Reset();
	DriverPlayerState = nullptr;
	NearbyPlayer = nullptr;

	Super::EndPlay(EndPlayReason);
}

void AJTSSpacecraftActor::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
	InitializeFlightInput();
	if (BoundFlightInputComponent.Get() == PlayerInputComponent)
	{
		RegisterFlightInputMappingContext();
		return;
	}

	UEnhancedInputComponent* const EnhancedInputComponent = Cast<UEnhancedInputComponent>(PlayerInputComponent);
	if (EnhancedInputComponent == nullptr)
	{
		UE_LOG(LogTemp, Error, TEXT("Jump to Space requires UEnhancedInputComponent for spacecraft flight input."));
		return;
	}

	EnhancedInputComponent->BindAction(FlightForwardAction, ETriggerEvent::Triggered, this, &AJTSSpacecraftActor::FlightMoveForward);
	EnhancedInputComponent->BindAction(FlightForwardAction, ETriggerEvent::Completed, this, &AJTSSpacecraftActor::FlightMoveForward);
	EnhancedInputComponent->BindAction(FlightForwardAction, ETriggerEvent::Canceled, this, &AJTSSpacecraftActor::FlightMoveForward);
	EnhancedInputComponent->BindAction(FlightRightAction, ETriggerEvent::Triggered, this, &AJTSSpacecraftActor::FlightMoveRight);
	EnhancedInputComponent->BindAction(FlightRightAction, ETriggerEvent::Completed, this, &AJTSSpacecraftActor::FlightMoveRight);
	EnhancedInputComponent->BindAction(FlightRightAction, ETriggerEvent::Canceled, this, &AJTSSpacecraftActor::FlightMoveRight);
	EnhancedInputComponent->BindAction(FlightSteerYawAction, ETriggerEvent::Triggered, this, &AJTSSpacecraftActor::FlightSteerYaw);
	EnhancedInputComponent->BindAction(FlightSteerYawAction, ETriggerEvent::Completed, this, &AJTSSpacecraftActor::FlightSteerYaw);
	EnhancedInputComponent->BindAction(FlightSteerYawAction, ETriggerEvent::Canceled, this, &AJTSSpacecraftActor::FlightSteerYaw);
	EnhancedInputComponent->BindAction(FlightTurnAroundAction, ETriggerEvent::Triggered, this, &AJTSSpacecraftActor::FlightTurnAround);
	EnhancedInputComponent->BindAction(FlightTurnAroundAction, ETriggerEvent::Completed, this, &AJTSSpacecraftActor::FlightTurnAround);
	EnhancedInputComponent->BindAction(FlightTurnAroundAction, ETriggerEvent::Canceled, this, &AJTSSpacecraftActor::FlightTurnAround);
	EnhancedInputComponent->BindAction(FlightAscendAction, ETriggerEvent::Started, this, &AJTSSpacecraftActor::FlightAscendStarted);
	EnhancedInputComponent->BindAction(FlightVerticalAction, ETriggerEvent::Triggered, this, &AJTSSpacecraftActor::FlightMoveVertical);
	EnhancedInputComponent->BindAction(FlightVerticalAction, ETriggerEvent::Completed, this, &AJTSSpacecraftActor::FlightMoveVertical);
	EnhancedInputComponent->BindAction(FlightVerticalAction, ETriggerEvent::Canceled, this, &AJTSSpacecraftActor::FlightMoveVertical);
	EnhancedInputComponent->BindAction(FlightLookYawAction, ETriggerEvent::Triggered, this, &AJTSSpacecraftActor::FlightLookYaw);
	EnhancedInputComponent->BindAction(FlightLookPitchAction, ETriggerEvent::Triggered, this, &AJTSSpacecraftActor::FlightLookPitch);
	EnhancedInputComponent->BindAction(FlightSteerPitchAction, ETriggerEvent::Triggered, this, &AJTSSpacecraftActor::FlightSteerPitch);
	EnhancedInputComponent->BindAction(FlightSteerPitchAction, ETriggerEvent::Completed, this, &AJTSSpacecraftActor::FlightSteerPitch);
	EnhancedInputComponent->BindAction(FlightSteerPitchAction, ETriggerEvent::Canceled, this, &AJTSSpacecraftActor::FlightSteerPitch);
	EnhancedInputComponent->BindAction(FlightRollAction, ETriggerEvent::Triggered, this, &AJTSSpacecraftActor::FlightRoll);
	EnhancedInputComponent->BindAction(FlightRollAction, ETriggerEvent::Completed, this, &AJTSSpacecraftActor::FlightRoll);
	EnhancedInputComponent->BindAction(FlightRollAction, ETriggerEvent::Canceled, this, &AJTSSpacecraftActor::FlightRoll);
	EnhancedInputComponent->BindAction(FlightFreeLookAction, ETriggerEvent::Started, this, &AJTSSpacecraftActor::FlightFreeLookStarted);
	EnhancedInputComponent->BindAction(FlightFreeLookAction, ETriggerEvent::Completed, this, &AJTSSpacecraftActor::FlightFreeLookStopped);
	EnhancedInputComponent->BindAction(FlightFreeLookAction, ETriggerEvent::Canceled, this, &AJTSSpacecraftActor::FlightFreeLookStopped);
	EnhancedInputComponent->BindAction(FlightRecenterCameraAction, ETriggerEvent::Started, this, &AJTSSpacecraftActor::FlightRecenterCamera);
	EnhancedInputComponent->BindAction(FlightCameraZoomAction, ETriggerEvent::Triggered, this, &AJTSSpacecraftActor::FlightCameraZoom);
	EnhancedInputComponent->BindAction(FlightBoostAction, ETriggerEvent::Started, this, &AJTSSpacecraftActor::FlightBoostStarted);
	EnhancedInputComponent->BindAction(FlightBoostAction, ETriggerEvent::Completed, this, &AJTSSpacecraftActor::FlightBoostStopped);
	EnhancedInputComponent->BindAction(FlightBoostAction, ETriggerEvent::Canceled, this, &AJTSSpacecraftActor::FlightBoostStopped);
	EnhancedInputComponent->BindAction(FlightDisembarkAction, ETriggerEvent::Started, this, &AJTSSpacecraftActor::FlightDisembarkStarted);
	EnhancedInputComponent->BindAction(FlightDisembarkAction, ETriggerEvent::Completed, this, &AJTSSpacecraftActor::FlightDisembarkReleased);
	EnhancedInputComponent->BindAction(FlightDisembarkAction, ETriggerEvent::Canceled, this, &AJTSSpacecraftActor::FlightDisembarkReleased);
	EnhancedInputComponent->BindAction(FlightHeadlightAction, ETriggerEvent::Started, this, &AJTSSpacecraftActor::FlightHeadlightStarted);

	BoundFlightInputComponent = PlayerInputComponent;
	RegisterFlightInputMappingContext();
}

void AJTSSpacecraftActor::EnsureFlightInputMapping()
{
	InitializeFlightInput();
	RegisterFlightInputMappingContext();
}

void AJTSSpacecraftActor::InitializeFlightInput()
{
	if (FlightInputMappingContext != nullptr)
	{
		return;
	}

	FlightInputMappingContext = NewObject<UInputMappingContext>(this, TEXT("JTSFlightInputMappingContext"), RF_Transient);
	FlightForwardAction = NewObject<UInputAction>(this, TEXT("FlightForwardAction"), RF_Transient);
	FlightRightAction = NewObject<UInputAction>(this, TEXT("FlightRightAction"), RF_Transient);
	FlightTurnAroundAction = NewObject<UInputAction>(this, TEXT("FlightTurnAroundAction"), RF_Transient);
	FlightVerticalAction = NewObject<UInputAction>(this, TEXT("FlightVerticalAction"), RF_Transient);
	FlightAscendAction = NewObject<UInputAction>(this, TEXT("FlightAscendAction"), RF_Transient);
	FlightLookYawAction = NewObject<UInputAction>(this, TEXT("FlightLookYawAction"), RF_Transient);
	FlightLookPitchAction = NewObject<UInputAction>(this, TEXT("FlightLookPitchAction"), RF_Transient);
	FlightSteerYawAction = NewObject<UInputAction>(this, TEXT("FlightSteerYawAction"), RF_Transient);
	FlightSteerPitchAction = NewObject<UInputAction>(this, TEXT("FlightSteerPitchAction"), RF_Transient);
	FlightRollAction = NewObject<UInputAction>(this, TEXT("FlightRollAction"), RF_Transient);
	FlightFreeLookAction = NewObject<UInputAction>(this, TEXT("FlightFreeLookAction"), RF_Transient);
	FlightRecenterCameraAction = NewObject<UInputAction>(this, TEXT("FlightRecenterCameraAction"), RF_Transient);
	FlightCameraZoomAction = NewObject<UInputAction>(this, TEXT("FlightCameraZoomAction"), RF_Transient);
	FlightBoostAction = NewObject<UInputAction>(this, TEXT("FlightBoostAction"), RF_Transient);
	FlightDisembarkAction = NewObject<UInputAction>(this, TEXT("FlightDisembarkAction"), RF_Transient);
	FlightHeadlightAction = NewObject<UInputAction>(this, TEXT("FlightHeadlightAction"), RF_Transient);

	FlightForwardAction->ValueType = EInputActionValueType::Axis1D;
	FlightRightAction->ValueType = EInputActionValueType::Axis1D;
	FlightTurnAroundAction->ValueType = EInputActionValueType::Boolean;
	FlightVerticalAction->ValueType = EInputActionValueType::Axis1D;
	FlightAscendAction->ValueType = EInputActionValueType::Boolean;
	FlightLookYawAction->ValueType = EInputActionValueType::Axis1D;
	FlightLookPitchAction->ValueType = EInputActionValueType::Axis1D;
	FlightSteerYawAction->ValueType = EInputActionValueType::Axis1D;
	FlightSteerPitchAction->ValueType = EInputActionValueType::Axis1D;
	FlightRollAction->ValueType = EInputActionValueType::Axis1D;
	FlightFreeLookAction->ValueType = EInputActionValueType::Boolean;
	FlightRecenterCameraAction->ValueType = EInputActionValueType::Boolean;
	FlightCameraZoomAction->ValueType = EInputActionValueType::Axis1D;
	FlightBoostAction->ValueType = EInputActionValueType::Boolean;
	FlightDisembarkAction->ValueType = EInputActionValueType::Boolean;
	FlightHeadlightAction->ValueType = EInputActionValueType::Boolean;

	FlightInputMappingContext->MapKey(FlightForwardAction, EKeys::W);
	FlightInputMappingContext->MapKey(FlightRightAction, EKeys::D);
	FlightInputMappingContext->MapKey(FlightTurnAroundAction, EKeys::T);
	FlightInputMappingContext->MapKey(FlightVerticalAction, EKeys::SpaceBar);
	FlightInputMappingContext->MapKey(FlightAscendAction, EKeys::SpaceBar);
	FlightInputMappingContext->MapKey(FlightLookYawAction, EKeys::MouseX);
	FlightInputMappingContext->MapKey(FlightLookPitchAction, EKeys::MouseY);
	FlightInputMappingContext->MapKey(FlightSteerYawAction, EKeys::Right);
	FlightInputMappingContext->MapKey(FlightSteerPitchAction, EKeys::Up);
	FlightInputMappingContext->MapKey(FlightRollAction, EKeys::E);
	FlightInputMappingContext->MapKey(FlightFreeLookAction, EKeys::LeftAlt);
	FlightInputMappingContext->MapKey(FlightFreeLookAction, EKeys::RightAlt);
	FlightInputMappingContext->MapKey(FlightRecenterCameraAction, EKeys::MiddleMouseButton);
	FlightInputMappingContext->MapKey(FlightCameraZoomAction, EKeys::MouseWheelAxis);
	FlightInputMappingContext->MapKey(FlightBoostAction, EKeys::LeftShift);
	FlightInputMappingContext->MapKey(FlightDisembarkAction, EKeys::R);
	FlightInputMappingContext->MapKey(FlightHeadlightAction, EKeys::L);

	auto AddNegatedMapping = [this](UInputAction* Action, const FKey& Key)
	{
		FEnhancedActionKeyMapping& Mapping = FlightInputMappingContext->MapKey(Action, Key);
		Mapping.Modifiers.Add(NewObject<UInputModifierNegate>(FlightInputMappingContext));
	};
	AddNegatedMapping(FlightForwardAction, EKeys::S);
	AddNegatedMapping(FlightRightAction, EKeys::A);
	AddNegatedMapping(FlightRollAction, EKeys::Q);
	AddNegatedMapping(FlightVerticalAction, EKeys::LeftControl);
	AddNegatedMapping(FlightVerticalAction, EKeys::RightControl);
	AddNegatedMapping(FlightSteerYawAction, EKeys::Left);
	AddNegatedMapping(FlightSteerPitchAction, EKeys::Down);
}

void AJTSSpacecraftActor::RegisterFlightInputMappingContext()
{
	if (FlightInputMappingContext == nullptr)
	{
		return;
	}

	APlayerController* const PlayerController = Cast<APlayerController>(GetController());
	if (!IsValid(PlayerController) || !PlayerController->IsLocalController())
	{
		return;
	}

	ULocalPlayer* const LocalPlayer = PlayerController->GetLocalPlayer();
	UEnhancedInputLocalPlayerSubsystem* const InputSubsystem = LocalPlayer != nullptr
		? LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>()
		: nullptr;
	if (InputSubsystem == nullptr || RegisteredFlightInputSubsystem.Get() == InputSubsystem)
	{
		return;
	}

	UnregisterFlightInputMappingContext();
	FModifyContextOptions MappingOptions;
	MappingOptions.bIgnoreAllPressedKeysUntilRelease = true;
	InputSubsystem->AddMappingContext(FlightInputMappingContext, 1, MappingOptions);
	RegisteredFlightInputSubsystem = InputSubsystem;
}

void AJTSSpacecraftActor::UnregisterFlightInputMappingContext()
{
	if (UEnhancedInputLocalPlayerSubsystem* const InputSubsystem = RegisteredFlightInputSubsystem.Get())
	{
		if (FlightInputMappingContext != nullptr)
		{
			InputSubsystem->RemoveMappingContext(FlightInputMappingContext);
		}
	}
	RegisteredFlightInputSubsystem.Reset();
}

void AJTSSpacecraftActor::FlightMoveForward(const FInputActionValue& Value)
{
	if (FlightState == EJTSSpacecraftFlightState::LandingAssist || FlightState == EJTSSpacecraftFlightState::LandingRequest) return;
	LocalFlightInput.MoveForward = Value.Get<float>();
	SubmitFlightInput();
}

void AJTSSpacecraftActor::FlightMoveRight(const FInputActionValue& Value)
{
	if (FlightState == EJTSSpacecraftFlightState::LandingAssist || FlightState == EJTSSpacecraftFlightState::LandingRequest) return;
	LocalFlightInput.MoveRight = Value.Get<float>();
	SubmitFlightInput();
}

void AJTSSpacecraftActor::FlightTurnAround(const FInputActionValue& Value)
{
	if (FlightState == EJTSSpacecraftFlightState::LandingAssist || FlightState == EJTSSpacecraftFlightState::LandingRequest) return;
	LocalFlightInput.bTurnAround = Value.Get<bool>();
	if (LocalFlightInput.bTurnAround && !bFlightFreeLookHeld) bFlightCameraRecentering = true;
	SubmitFlightInput();
}

void AJTSSpacecraftActor::FlightAscendStarted(const FInputActionValue& Value)
{
	if (!Value.Get<bool>())
	{
		return;
	}
	bFlightCameraRecentering = true;

	if (HasAuthority())
	{
		ServerRequestSurfaceTakeoff_Implementation();
	}
	else
	{
		ServerRequestSurfaceTakeoff();
	}
}

void AJTSSpacecraftActor::FlightMoveVertical(const FInputActionValue& Value)
{
    const auto* PC=Cast<APlayerController>(GetController());
    LocalFlightInput.bDescentKeyHeld=Value.Get<float>() < -0.5f
        || (PC && (PC->IsInputKeyDown(EKeys::LeftControl) || PC->IsInputKeyDown(EKeys::RightControl)));
    if (FlightState == EJTSSpacecraftFlightState::LandingAssist || FlightState == EJTSSpacecraftFlightState::LandingRequest)
    {
        SubmitFlightInput();
        return;
    }
	LocalFlightInput.Lift = Value.Get<float>();
	SubmitFlightInput();
}

void AJTSSpacecraftActor::FlightSteerYaw(const FInputActionValue& Value)
{
	if (FlightState == EJTSSpacecraftFlightState::LandingAssist || FlightState == EJTSSpacecraftFlightState::LandingRequest) return;
	FlightKeyYaw = Value.Get<float>();
	if (!FMath::IsNearlyZero(FlightKeyYaw) && !bFlightFreeLookHeld) bFlightCameraRecentering = true;
	LocalFlightInput.Yaw = FlightKeyYaw;
	SubmitFlightInput();
}

void AJTSSpacecraftActor::FlightSteerPitch(const FInputActionValue& Value)
{
	if (FlightState == EJTSSpacecraftFlightState::LandingAssist || FlightState == EJTSSpacecraftFlightState::LandingRequest) return;
	FlightKeyPitch = Value.Get<float>();
	if (!FMath::IsNearlyZero(FlightKeyPitch) && !bFlightFreeLookHeld) bFlightCameraRecentering = true;
	LocalFlightInput.Pitch = FlightKeyPitch;
	SubmitFlightInput();
}

void AJTSSpacecraftActor::FlightRoll(const FInputActionValue& Value)
{
	if (FlightState == EJTSSpacecraftFlightState::LandingAssist || FlightState == EJTSSpacecraftFlightState::LandingRequest) return;
	LocalFlightInput.Roll = Value.Get<float>();
	if (!FMath::IsNearlyZero(LocalFlightInput.Roll) && !bFlightFreeLookHeld) bFlightCameraRecentering = true;
	SubmitFlightInput();
}

void AJTSSpacecraftActor::FlightFreeLookStarted(const FInputActionValue& Value)
{
	bFlightFreeLookHeld = Value.Get<bool>();
	bFlightCameraRecentering = false;
}

void AJTSSpacecraftActor::FlightFreeLookStopped(const FInputActionValue& Value)
{
	static_cast<void>(Value);
	bFlightFreeLookHeld = false;
	bFlightCameraRecentering = true;
}

void AJTSSpacecraftActor::FlightRecenterCamera(const FInputActionValue& Value)
{
	if (Value.Get<bool>()) bFlightCameraRecentering = true;
}

void AJTSSpacecraftActor::FlightLookYaw(const FInputActionValue& Value)
{
	ApplyFlightCameraLook(Value.Get<float>() * FlightCameraLookSensitivity, 0.0f);
}

void AJTSSpacecraftActor::FlightLookPitch(const FInputActionValue& Value)
{
	const AJTSPlayerController* const PlayerController = Cast<AJTSPlayerController>(GetController());
	const float PitchDirection = PlayerController != nullptr && PlayerController->IsLookYAxisInverted() ? -1.0f : 1.0f;
	ApplyFlightCameraLook(0.0f, Value.Get<float>() * FlightCameraLookSensitivity * PitchDirection);
}

void AJTSSpacecraftActor::FlightCameraZoom(const FInputActionValue& Value)
{
	if (!bFlightFreeLookHeld)
	{
		AdjustFlightCameraDistance(Value.Get<float>());
	}
}

void AJTSSpacecraftActor::FlightBoostStarted(const FInputActionValue& Value)
{
	if (FlightState == EJTSSpacecraftFlightState::LandingAssist || FlightState == EJTSSpacecraftFlightState::LandingRequest) return;
	LocalFlightInput.bBoosting = Value.Get<bool>();
	SubmitFlightInput();
}

void AJTSSpacecraftActor::FlightBoostStopped(const FInputActionValue& Value)
{
	LocalFlightInput.bBoosting = false;
	SubmitFlightInput();
}

void AJTSSpacecraftActor::FlightHeadlightStarted(const FInputActionValue& Value)
{
	if (!Value.Get<bool>() || !IsLocallyControlled())
	{
		return;
	}
	if (HasAuthority())
	{
		ServerToggleHeadlights_Implementation();
	}
	else
	{
		ServerToggleHeadlights();
	}
}

void AJTSSpacecraftActor::ServerToggleHeadlights_Implementation()
{
	const APlayerController* const DriverController = Cast<APlayerController>(GetController());
	if (!HasAuthority() || !IsValid(DriverController) || !IsValid(DriverPlayerState)
		|| DriverController->GetPawn() != this
		|| DriverController->GetPlayerState<AJTSPlayerState>() != DriverPlayerState
		|| !IsPlayerBoarded(FindBoardedCharacterForPlayerState(DriverPlayerState)))
	{
		return;
	}
	bHeadlightsRequested = !bHeadlightsRequested;
	ForceNetUpdate();
}

bool AJTSSpacecraftActor::AreHeadlightsOn() const
{
	return bHeadlightsRequested;
}

void AJTSSpacecraftActor::OnRep_Headlights()
{
}

void AJTSSpacecraftActor::FlightDisembarkStarted(const FInputActionValue& Value)
{
	if (!Value.Get<bool>() || !bDisembarkInputArmed || bDisembarkRequestPending
		|| (!IsLanded() && !IsEarthCollectionActive()))
	{
		return;
	}
	bDisembarkInputArmed = false;

	if (HasAuthority())
	{
		if (UWorld* const World = GetWorld())
		{
			bDisembarkRequestPending = true;
			World->GetTimerManager().SetTimerForNextTick(
				FTimerDelegate::CreateUObject(this, &AJTSSpacecraftActor::ProcessDeferredDisembarkRequest));
		}
	}
	else
	{
		ServerRequestDisembark();
	}
}

void AJTSSpacecraftActor::FlightDisembarkReleased(const FInputActionValue& Value)
{
	static_cast<void>(Value);
	bDisembarkInputArmed = true;
}

void AJTSSpacecraftActor::FlightRelinquishDriverStarted(const FInputActionValue& Value)
{
	if (!Value.Get<bool>() || bDriverRelinquishHoldActive || !IsValid(DriverPlayerState))
	{
		return;
	}

	const APlayerController* const DriverController = Cast<APlayerController>(GetController());
	if (!IsValid(DriverController) || !DriverController->IsLocalController())
	{
		return;
	}

	UWorld* const World = GetWorld();
	if (World == nullptr)
	{
		return;
	}

	bDriverRelinquishHoldActive = true;
	DriverRelinquishHoldStartTime = static_cast<double>(World->GetTimeSeconds());
	World->GetTimerManager().SetTimer(
		DriverRelinquishHoldTimerHandle,
		this,
		&AJTSSpacecraftActor::CompleteDriverRelinquishHold,
		FMath::Max(0.2f, DriverRelinquishHoldDuration),
		false);
}

void AJTSSpacecraftActor::FlightRelinquishDriverReleased(const FInputActionValue& Value)
{
	static_cast<void>(Value);
	CancelDriverRelinquishHold();
}

void AJTSSpacecraftActor::CompleteDriverRelinquishHold()
{
	CancelDriverRelinquishHold();
	const APlayerController* const DriverController = Cast<APlayerController>(GetController());
	if (!IsValid(DriverController) || !DriverController->IsLocalController() || !IsValid(DriverPlayerState))
	{
		return;
	}

	if (HasAuthority())
	{
		ServerRelinquishDriverSeat_Implementation();
	}
	else
	{
		ServerRelinquishDriverSeat();
	}
}

void AJTSSpacecraftActor::CancelDriverRelinquishHold()
{
	bDriverRelinquishHoldActive = false;
	DriverRelinquishHoldStartTime = 0.0;
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(DriverRelinquishHoldTimerHandle);
	}
}

float AJTSSpacecraftActor::GetDriverRelinquishHoldProgress() const
{
	if (!bDriverRelinquishHoldActive)
	{
		return 0.0f;
	}

	const UWorld* const World = GetWorld();
	if (World == nullptr)
	{
		return 0.0f;
	}

	return FMath::Clamp(
		static_cast<float>((static_cast<double>(World->GetTimeSeconds()) - DriverRelinquishHoldStartTime)
			/ static_cast<double>(FMath::Max(0.2f, DriverRelinquishHoldDuration))),
		0.0f,
		1.0f);
}

void AJTSSpacecraftActor::ProcessDeferredDisembarkRequest()
{
	if (!bDisembarkRequestPending || !HasAuthority())
	{
		return;
	}

	bDisembarkRequestPending = false;
	ServerRequestDisembark_Implementation();
}

void AJTSSpacecraftActor::UpdateDisembarkInputGate()
{
	if (bDisembarkInputArmed)
	{
		return;
	}

	const APlayerController* const PlayerController = Cast<APlayerController>(GetController());
	if (IsValid(PlayerController)
		&& PlayerController->IsLocalController()
		&& !PlayerController->IsInputKeyDown(EKeys::R))
	{
		bDisembarkInputArmed = true;
	}
}

void AJTSSpacecraftActor::InitializeFlightCameraDistance()
{
	if (bFlightCameraDistanceInitialized || FlightCameraBoom == nullptr)
	{
		return;
	}

	const float MinimumArmLength = FMath::Min(FlightCameraMinArmLength, FlightCameraMaxArmLength);
	const float MaximumArmLength = FMath::Max(FlightCameraMinArmLength, FlightCameraMaxArmLength);
	const float ConfiguredDefaultArmLength = FMath::Clamp(
		FlightCameraDefaultArmLength,
		MinimumArmLength,
		MaximumArmLength);
	// Old Blueprints may still serialize the former 900 cm boom value. Never let that legacy value
	// pull the exterior driving view back into the spacecraft.
	CurrentFlightCameraArmLength = FMath::Clamp(
		FMath::Max(FlightCameraBoom->TargetArmLength, ConfiguredDefaultArmLength),
		MinimumArmLength,
		MaximumArmLength);
	FlightCameraBoom->TargetArmLength = CurrentFlightCameraArmLength;
	bFlightCameraDistanceInitialized = true;
}

FVector AJTSSpacecraftActor::GetFlightReferenceUp() const
{
	// A parked craft is exactly surface-aligned. During flight the movement component owns one
	// continuously blended inertial/surface frame, so the camera never crosses a binary horizon cut.
	if (const AJTSPlanetAnchor* const ReferencePlanet = GroundedPlanet.Get(); IsValid(ReferencePlanet))
	{
		const FVector PlanetUp = ReferencePlanet->GetRadialUpVector(GetActorLocation()).GetSafeNormal();
		if (!PlanetUp.IsNearlyZero())
		{
			return PlanetUp;
		}
	}

	if (FlightMovementComponent != nullptr)
	{
		const FVector FlightUp = FlightMovementComponent->GetReferenceUp().GetSafeNormal();
		if (!FlightUp.IsNearlyZero())
		{
			return FlightUp;
		}
	}

	const FVector ActorUp = GetActorUpVector().GetSafeNormal();
	return ActorUp.IsNearlyZero() ? FVector::UpVector : ActorUp;
}

void AJTSSpacecraftActor::InitializeFlightCameraFrame()
{
	if (bFlightCameraFrameInitialized)
	{
		return;
	}

	FlightCameraAimRotation = GetActorQuat();
	if (const AController* const CurrentController = GetController())
	{
		const FVector ViewForward = CurrentController->GetControlRotation().Vector().GetSafeNormal();
		if (!ViewForward.IsNearlyZero())
		{
			FlightCameraAimRotation = FRotationMatrix::MakeFromXZ(ViewForward, GetFlightReferenceUp()).ToQuat();
			bFlightCameraRecentering = true;
		}
	}
	LastFlightCameraHullRotation = GetActorQuat();
	bFlightCameraFrameInitialized = true;
	UpdateFlightCameraFrame(0.0f);
}

FVector AJTSSpacecraftActor::GetFlightCameraForward(const FVector& ReferenceUp) const
{
	static_cast<void>(ReferenceUp);
	return FlightCameraAimRotation.GetForwardVector();
}

void AJTSSpacecraftActor::ApplyFlightCameraLook(float YawDegrees, float PitchDegrees)
{
	InitializeFlightCameraFrame();
	if (FMath::IsNearlyZero(YawDegrees) && FMath::IsNearlyZero(PitchDegrees)) return;
	const FQuat YawDelta(FlightCameraAimRotation.GetUpVector(), FMath::DegreesToRadians(YawDegrees));
	const FQuat PitchDelta(FlightCameraAimRotation.GetRightVector(), FMath::DegreesToRadians(-PitchDegrees));
	const FQuat DesiredAim = (PitchDelta * YawDelta * FlightCameraAimRotation).GetNormalized();
	const FRotator Relative = (GetActorQuat().Inverse() * DesiredAim).Rotator();
	const float YawLimit = bFlightFreeLookHeld ? 180.0f : FMath::Clamp(FlightCoupledLookLimit, 1.0f, 89.0f);
	const float PitchLimit = bFlightFreeLookHeld ? 85.0f : FMath::Clamp(FlightCoupledLookLimit, 1.0f, 89.0f);
	FlightCameraAimRotation = (GetActorQuat() * FRotator(
		FMath::Clamp(FRotator::NormalizeAxis(Relative.Pitch),
			FMath::Max(-PitchLimit, FMath::Min(FlightCameraPitchMin, FlightCameraPitchMax)),
			FMath::Min(PitchLimit, FMath::Max(FlightCameraPitchMin, FlightCameraPitchMax))),
		FMath::Clamp(FRotator::NormalizeAxis(Relative.Yaw), -YawLimit, YawLimit),
		0.0f).Quaternion()).GetNormalized();
	bFlightCameraRecentering = false;
	UpdateFlightCameraFrame(0.0f);
}

void AJTSSpacecraftActor::UpdateFlightCameraFrame(float DeltaSeconds)
{
	if (!IsValid(FlightCameraBoom))
	{
		return;
	}
	if (!bFlightCameraFrameInitialized)
	{
		InitializeFlightCameraFrame();
		return;
	}

	const FQuat HullRotation = GetActorQuat();
	const FQuat HullDelta = (HullRotation * LastFlightCameraHullRotation.Inverse()).GetNormalized();
	const APlayerController* const LocalDriver = Cast<APlayerController>(GetController());
	if (!IsValid(LocalDriver) || !LocalDriver->IsLocalController()
		|| (!bFlightFreeLookHeld && (bFlightCameraRecentering
			|| !FMath::IsNearlyZero(FlightKeyYaw) || !FMath::IsNearlyZero(FlightKeyPitch)
			|| !FMath::IsNearlyZero(LocalFlightInput.Roll) || LocalFlightInput.bTurnAround)))
	{
		FlightCameraAimRotation = (HullDelta * FlightCameraAimRotation).GetNormalized();
	}
	LastFlightCameraHullRotation = HullRotation;
	if (bFlightCameraRecentering && !bFlightFreeLookHeld)
	{
		const float Alpha = 1.0f - FMath::Exp(-FMath::Max(0.1f, FlightCameraRecenterSpeed) * FMath::Max(0.0f, DeltaSeconds));
		FlightCameraAimRotation = FQuat::Slerp(FlightCameraAimRotation, HullRotation, Alpha).GetNormalized();
		if (FlightCameraAimRotation.AngularDistance(HullRotation) < FMath::DegreesToRadians(0.1f))
		{
			FlightCameraAimRotation = HullRotation;
			bFlightCameraRecentering = false;
		}
	}
	const FQuat CameraRotation = FlightCameraAimRotation;
	FlightCameraBoom->bUsePawnControlRotation = false;
	FlightCameraBoom->SetUsingAbsoluteRotation(true);
	FlightCameraBoom->SetWorldRotation(CameraRotation);
	if (APlayerController* const PlayerController = Cast<APlayerController>(GetController());
		IsValid(PlayerController) && PlayerController->IsLocalController())
	{
		PlayerController->SetControlRotation(CameraRotation.Rotator());
	}
}

void AJTSSpacecraftActor::UpdateFlightCamera(float DeltaSeconds)
{
	if (FlightCamera == nullptr)
	{
		return;
	}
	UpdateFlightCameraFrame(DeltaSeconds);

	const AJTSSpaceWorldManager* const Manager = AJTSSpaceWorldManager::FindSpaceWorldManager(this);
	const bool bCruiseMode = IsValid(Manager) && Manager->IsCruisePresentationActive(this);
	const float Attack = FMath::Max(0.01f, CruiseTransitionFOVAttack);
	const float Release = FMath::Max(0.05f, CruiseTransitionFOVRelease);
	const float TransitionDuration = Attack + Release;
	if (!bFlightModeTransitionInitialized)
	{
		bFlightCameraCruiseMode = bCruiseMode;
		SmoothedFlightBaseFOV = FlightCamera->FieldOfView;
		FlightModeTransitionElapsed = TransitionDuration;
		bFlightModeTransitionInitialized = true;
	}
	else if (bFlightCameraCruiseMode != bCruiseMode)
	{
		// If the ship skims 18 km while the first cue is still playing, withdraw it
		// smoothly. Restarting with the opposite cue would make the camera snap.
		const bool bReversingDuringTransition = FlightModeTransitionElapsed < TransitionDuration;
		bFlightCameraCruiseMode = bCruiseMode;
		FlightModeTransitionStartKick = CurrentFlightModeFOVKick;
		FlightModeTransitionStartAxialOffset = CurrentFlightModeAxialOffset;
		MediumWarpStartStrength = CurrentMediumWarpStrength;
		MediumWaveStartRadius = CurrentMediumWaveRadius;
		bMediumWaveWithdrawing = bReversingDuringTransition;
		MediumWarpPeakStrength = bReversingDuringTransition
			? 0.0f
			: (bCruiseMode ? FMath::Max(0.0f, CruiseMediumWarpStrength)
				: -FMath::Max(0.0f, CruiseMediumWarpStrength));
		if (!bReversingDuringTransition)
		{
			MediumWaveStartRadius = bCruiseMode ? 0.05f : 0.82f;
		}
		MediumWaveEndRadius = bReversingDuringTransition
			? MediumWaveStartRadius
			: (bCruiseMode ? 0.82f : 0.05f);
		FlightModeTransitionTargetKick = bReversingDuringTransition
			? 0.0f
			: (bCruiseMode ? FMath::Max(0.0f, CruiseEngageFOVKick)
				: -FMath::Max(0.0f, CruiseBrakeFOVKick));
		FlightModeTransitionTargetAxialOffset = bReversingDuringTransition
			? 0.0f
			: (bCruiseMode ? -FMath::Max(0.0f, CruiseEngageCameraPushback)
				: FMath::Max(0.0f, CruiseBrakeCameraLurch));
		FlightModeTransitionElapsed = 0.0f;
	}
	FlightModeTransitionElapsed = FMath::Min(TransitionDuration,
		FlightModeTransitionElapsed + FMath::Max(0.0f, DeltaSeconds));

	const bool bShouldBoostFOV = FlightMovementComponent != nullptr && FlightMovementComponent->IsBoosting();
	const float TargetFOV = bShouldBoostFOV ? BoostFlightFOV : NormalFlightFOV;
	SmoothedFlightBaseFOV = FMath::FInterpTo(
		SmoothedFlightBaseFOV,
		TargetFOV,
		DeltaSeconds,
		FMath::Max(0.1f, FlightFOVInterpolationSpeed));
	if (FlightModeTransitionElapsed < Attack)
	{
		const float Alpha = FMath::SmoothStep(0.0f, Attack, FlightModeTransitionElapsed);
		CurrentFlightModeFOVKick = FMath::Lerp(FlightModeTransitionStartKick, FlightModeTransitionTargetKick, Alpha);
		CurrentFlightModeAxialOffset = FMath::Lerp(
			FlightModeTransitionStartAxialOffset, FlightModeTransitionTargetAxialOffset, Alpha);
	}
	else
	{
		const float Alpha = 1.0f - FMath::SmoothStep(Attack, TransitionDuration, FlightModeTransitionElapsed);
		CurrentFlightModeFOVKick = FlightModeTransitionTargetKick * Alpha;
		CurrentFlightModeAxialOffset = FlightModeTransitionTargetAxialOffset * Alpha;
	}
	FlightCamera->SetFieldOfView(FMath::Clamp(SmoothedFlightBaseFOV + CurrentFlightModeFOVKick,
		30.0f, 170.0f));
	if (FlightCameraBoom != nullptr)
	{
		FlightCameraBoom->SocketOffset = FlightCameraSocketOffset
			+ FVector(CurrentFlightModeAxialOffset, 0.0f, 0.0f);
	}
	const float WaveTime = FMath::Clamp(FlightModeTransitionElapsed / TransitionDuration, 0.0f, 1.0f);
	const float WavePhase = FMath::SmoothStep(0.0f, 1.0f, WaveTime);
	CurrentMediumWaveRadius = FMath::Lerp(MediumWaveStartRadius, MediumWaveEndRadius, WavePhase);
	const float WaveEnvelope = FMath::Square(FMath::Sin(PI * WaveTime));
	CurrentMediumWarpStrength = bMediumWaveWithdrawing
		? MediumWarpStartStrength * (1.0f - WavePhase)
		: MediumWarpPeakStrength * WaveEnvelope;
	if (CruiseMediumDistortionInstance != nullptr)
	{
		CruiseMediumDistortionInstance->SetScalarParameterValue(TEXT("WarpStrength"), CurrentMediumWarpStrength);
		CruiseMediumDistortionInstance->SetScalarParameterValue(TEXT("WaveRadius"), CurrentMediumWaveRadius);
		FlightCamera->AddOrUpdateBlendable(CruiseMediumDistortionInstance,
			FMath::Abs(CurrentMediumWarpStrength) > KINDA_SMALL_NUMBER ? 1.0f : 0.0f);
	}
	const float InterferenceFringe = InterferenceComponent->IsControllingFlight()
		? (InterferenceComponent->GetPhase() == EJTSFlightInterferencePhase::Recovering ? 0.15f : 0.45f) : 0.0f;
	const float FringeAlpha = FMath::Max(InterferenceFringe, FMath::Clamp(FMath::Abs(CurrentMediumWarpStrength)
		/ FMath::Max(0.0001f, CruiseMediumWarpStrength), 0.0f, 1.0f));
	FlightCamera->PostProcessSettings.bOverride_SceneFringeIntensity = FringeAlpha > KINDA_SMALL_NUMBER
		|| bBaseFlightCameraFringeOverride;
	FlightCamera->PostProcessSettings.SceneFringeIntensity = BaseFlightCameraFringeIntensity
		+ FMath::Max(0.0f, CruiseMediumFringeIntensity) * FringeAlpha;
}

void AJTSSpacecraftActor::HandleFlightBoostStateChanged(bool bIsBoosting)
{
	OnBoostStateChanged.Broadcast(bIsBoosting);
}

bool AJTSSpacecraftActor::TryDepositResourcesFromPawn(APawn* InteractingPawn)
{
	if (!HasAuthority())
	{
		return false;
	}
	return DepositPlayerResources(Cast<AJTSCharacter>(InteractingPawn));
}

EJTSShopPurchaseResult AJTSSpacecraftActor::TryPurchase(AJTSCharacter* Player, EJTSItemId ItemId)
{
	// The workshop belongs exclusively to the active SpaceWorld surface phase. This validation
	// mirrors the prompt gate so a client cannot open/purchase from it during Earth collection.
	if (!HasAuthority() || !CanUseShipTerminal(Player))
	{
		return EJTSShopPurchaseResult::DeliveryFailed;
	}
	AJTSPlayerState* const BuyerState = Player->GetPlayerState<AJTSPlayerState>();
	if (!IsValid(BuyerState)) return EJTSShopPurchaseResult::DeliveryFailed;
	if (!BuyerState->HasFreeShipLockerSlot()) return EJTSShopPurchaseResult::InventoryFull;

	TMap<EJTSResourceType, int32> Costs;
	if (!BuildShopCosts(ItemId, Costs))
	{
		return EJTSShopPurchaseResult::InvalidItem;
	}
	if (!TryConsumeResourceAmounts(Costs))
	{
		return EJTSShopPurchaseResult::InsufficientResources;
	}

	if (!DeliverShopPurchase(Player, UJTSItemDefinitionLibrary::MakeInstance(ItemId)))
	{
		// A transaction either yields the requested item or restores every material.
		DepositResourceAmounts(Costs);
		return EJTSShopPurchaseResult::DeliveryFailed;
	}

	return EJTSShopPurchaseResult::Succeeded;
}

void AJTSSpacecraftActor::UpdateMouseFlightSteering(float DeltaSeconds)
{
	APlayerController* const PlayerController = Cast<APlayerController>(GetController());
	if (!IsValid(PlayerController) || !PlayerController->IsLocalController() || !bFlightCameraFrameInitialized)
	{
		return;
	}
	if (PlayerController->IsMoveInputIgnored())
	{
		const bool bAssistEnabled = LocalFlightInput.bFlightAssistEnabled;
		const float CurrentSpeedLimit = LocalFlightInput.SpeedLimit;
		LocalFlightInput = FJTSSpacecraftInputState();
		LocalFlightInput.bFlightAssistEnabled = bAssistEnabled;
		LocalFlightInput.SpeedLimit = CurrentSpeedLimit;
		FlightKeyYaw = 0.0f;
		FlightKeyPitch = 0.0f;
		bFlightFreeLookHeld = false;
		bFlightCameraRecentering = true;
		SubmitFlightInput();
		return;
	}
    if (FlightState == EJTSSpacecraftFlightState::LandingAssist || FlightState == EJTSSpacecraftFlightState::LandingRequest)
    {
        const bool Held = LocalFlightInput.bDescentKeyHeld;
        LocalFlightInput = FJTSSpacecraftInputState();
        LocalFlightInput.bDescentKeyHeld = Held;
        FlightKeyYaw = FlightKeyPitch = 0;
        SubmitFlightInput(true);
        return;
    }
	const bool bLookInputIgnored = PlayerController->IsLookInputIgnored();
	if (bLookInputIgnored)
	{
		FlightKeyYaw = 0.0f;
		FlightKeyPitch = 0.0f;
	}

	float MouseYaw = 0.0f;
	float MousePitch = 0.0f;
	if (!bLookInputIgnored && !bFlightFreeLookHeld && !bFlightCameraRecentering
		&& FlightState == EJTSSpacecraftFlightState::Flying)
	{
		const FRotator Relative = (GetActorQuat().Inverse() * FlightCameraAimRotation).Rotator();
		const float DeadAngle = FMath::Max(0.0f, FlightMouseSteerDeadAngle);
		const float Range = FMath::Max(1.0f, FlightMouseSteerFullAngle - DeadAngle);
		auto SteeringFromAngle = [DeadAngle, Range](float Angle)
		{
			return FMath::Sign(Angle) * FMath::Clamp((FMath::Abs(Angle) - DeadAngle) / Range, 0.0f, 1.0f);
		};
		MouseYaw = SteeringFromAngle(FRotator::NormalizeAxis(Relative.Yaw));
        MousePitch = SteeringFromAngle(FRotator::NormalizeAxis(Relative.Pitch));
        if (SurfaceEnvelopeComponent->IsFollowing())
        {
            const FVector N = SurfaceEnvelopeComponent->GetFrame().Normal;
            const FVector From = FVector::VectorPlaneProject(GetActorForwardVector(), N).GetSafeNormal();
            const FVector To = FVector::VectorPlaneProject(FlightCameraAimRotation.GetForwardVector(), N).GetSafeNormal();
            MouseYaw = From.IsNearlyZero() || To.IsNearlyZero() ? 0 : SteeringFromAngle(FMath::RadiansToDegrees(
                FMath::Atan2(FVector::DotProduct(FVector::CrossProduct(From, To), N), FVector::DotProduct(From, To))));
            MousePitch = 0;
        }
	}
	LocalFlightInput.Yaw = FMath::Clamp(FlightKeyYaw + MouseYaw, -1.0f, 1.0f);
	LocalFlightInput.Pitch = FMath::Clamp(FlightKeyPitch + MousePitch, -1.0f, 1.0f);
	FlightInputSendElapsed += FMath::Max(0.0f, DeltaSeconds);
	if (FlightInputSendElapsed >= 0.05f)
	{
		FlightInputSendElapsed = 0.0f;
		SubmitFlightInput(true);
	}
}

const UJTSStellarLootTable* AJTSSpacecraftActor::GetStellarLootTable() const
{
	return StellarLootTable.LoadSynchronous();
}

EJTSStellarRollResult AJTSSpacecraftActor::TryRollStellarItem(AJTSCharacter* Player, FName& OutItemId,
	int32& OutSlotIndex, const FGuid& RequestId)
{
	OutItemId = NAME_None;
	OutSlotIndex = INDEX_NONE;
	if (!HasAuthority() || !CanUseShipTerminal(Player)) return EJTSStellarRollResult::NotAvailable;
	AJTSPlayerState* const BuyerState = Player->GetPlayerState<AJTSPlayerState>();
	const UJTSStellarLootTable* const LootTable = GetStellarLootTable();
	if (!IsValid(BuyerState) || !IsValid(LootTable) || LootTable->Entries.IsEmpty())
	{
		return EJTSStellarRollResult::NotAvailable;
	}
	if (const FJTSStellarRollRecord* const Previous = BuyerState->FindStellarRollRecord(RequestId))
	{
		OutItemId = Previous->ItemId;
		OutSlotIndex = Previous->SlotIndex;
		return Previous->Result;
	}
	if (!BuyerState->HasFreeShipLockerSlot()) return EJTSStellarRollResult::InventoryFull;
	if (BuyerState->HasPendingStellarReveal()) return EJTSStellarRollResult::CoolingDown;
	const double Now = GetWorld()->GetTimeSeconds();
	if (const double* const LastTime = LastStellarRollTime.Find(BuyerState);
		LastTime && Now - *LastTime < LootTable->SpinCooldownSeconds)
	{
		return EJTSStellarRollResult::CoolingDown;
	}

	TMap<EJTSResourceType, int32> Costs;
	for (const FJTSItemCost& Cost : LootTable->SpinCosts)
	{
		if (Cost.Amount > 0) Costs.FindOrAdd(Cost.ResourceType) += Cost.Amount;
	}
	for (const TPair<EJTSResourceType, int32>& Cost : Costs)
	{
		if (!HasResource(Cost.Key, Cost.Value)) return EJTSStellarRollResult::InsufficientResources;
	}
	if (!LootTable->Roll(BuyerState->GetDiscoveredStellarCoreIds(), OutItemId))
	{
		return EJTSStellarRollResult::NotAvailable;
	}
	if (!Costs.IsEmpty() && !TryConsumeResourceAmounts(Costs))
	{
		OutItemId = NAME_None;
		return EJTSStellarRollResult::InsufficientResources;
	}
	FGuid SlotToken;
	if (!BuyerState->TryStorePendingStellarItem(OutItemId, OutSlotIndex, SlotToken))
	{
		if (!Costs.IsEmpty()) DepositResourceAmounts(Costs);
		OutItemId = NAME_None;
		return EJTSStellarRollResult::InventoryFull;
	}
	FPendingStellarReveal& Pending = PendingStellarReveals.AddDefaulted_GetRef();
	Pending.PlayerState = BuyerState;
	Pending.SlotIndex = OutSlotIndex;
	Pending.SlotToken = SlotToken;
	FTimerDelegate RevealDelegate = FTimerDelegate::CreateUObject(this,
		&AJTSSpacecraftActor::CompletePendingStellarReveal, SlotToken);
	GetWorldTimerManager().SetTimer(Pending.TimerHandle, RevealDelegate,
		UJTSStellarLootTable::RevealDurationSeconds, false);
	LastStellarRollTime.Add(BuyerState, Now);
	// Commit point: history grows only after the prize is reserved, so a refunded roll leaves U untouched.
	if (const FJTSStellarLootEntry* const Won = LootTable->FindEntry(OutItemId); Won && Won->bCore)
	{
		BuyerState->RecordDiscoveredStellarCore(OutItemId);
	}
	FJTSStellarRollRecord Record;
	Record.RequestId = RequestId;
	Record.Result = EJTSStellarRollResult::Succeeded;
	Record.ItemId = OutItemId;
	Record.SlotIndex = OutSlotIndex;
	BuyerState->AddStellarRollRecord(Record);
	return EJTSStellarRollResult::Succeeded;
}

void AJTSSpacecraftActor::CompletePendingStellarReveal(FGuid SlotToken)
{
	const int32 PendingIndex = PendingStellarReveals.IndexOfByPredicate([&SlotToken](const FPendingStellarReveal& Entry)
	{
		return Entry.SlotToken == SlotToken;
	});
	if (!HasAuthority() || !PendingStellarReveals.IsValidIndex(PendingIndex)) return;
	const FPendingStellarReveal Pending = PendingStellarReveals[PendingIndex];
	PendingStellarReveals.RemoveAtSwap(PendingIndex);
	if (AJTSPlayerState* const State = Pending.PlayerState.Get())
	{
		State->TryRevealStellarItem(Pending.SlotIndex, Pending.SlotToken);
	}
}

bool AJTSSpacecraftActor::TryGrantDebugResources(AJTSCharacter* Player)
{
	if (!HasAuthority() || !IsValid(Player) || !CanUseShipTerminal(Player))
	{
		return false;
	}

	TMap<EJTSResourceType, int32> Resources;
	for (const EJTSResourceType Resource : {
		EJTSResourceType::Fuel, EJTSResourceType::Water, EJTSResourceType::Food,
		EJTSResourceType::Rock, EJTSResourceType::Ore, EJTSResourceType::Organic,
		EJTSResourceType::MoonAntCorpse, EJTSResourceType::InorganicCarbon, EJTSResourceType::Crystal })
	{
		Resources.Add(Resource, 100);
	}
	return DepositResourceAmounts(Resources);
}

bool AJTSSpacecraftActor::TryGrantDebugStellarItems(AJTSCharacter* Player, int32& OutAddedCount, int32& OutRequestedCount)
{
	OutAddedCount = 0;
	OutRequestedCount = 0;
	if (!HasAuthority() || !IsValid(Player) || !CanUseShipTerminal(Player)) return false;
	AJTSPlayerState* const State = Player->GetPlayerState<AJTSPlayerState>();
	const UJTSStellarLootTable* const Table = GetStellarLootTable();
	if (!IsValid(State) || !IsValid(Table)) return false;

	TSet<FName> RequestedIds;
	for (const FJTSStellarLootEntry& Entry : Table->Entries)
	{
		if (Entry.ItemId.IsNone() || Entry.FirmwareUnits != 0
			|| (!Entry.bCore && Entry.CompatibleCoreId.IsNone()) || RequestedIds.Contains(Entry.ItemId)) continue;
		RequestedIds.Add(Entry.ItemId);
		++OutRequestedCount;
		if (State->TryStoreStellarItem(Entry.ItemId)) ++OutAddedCount;
	}
	return OutRequestedCount > 0;
}

bool AJTSSpacecraftActor::TryBoardPlayer(APawn* InteractingPawn)
{
	if (!HasAuthority())
	{
		return false;
	}
	AJTSCharacter* const InteractingCharacter = Cast<AJTSCharacter>(InteractingPawn);
	AJTSPlayerState* const OccupantPlayerState = IsValid(InteractingCharacter) ? InteractingCharacter->GetPlayerState<AJTSPlayerState>() : nullptr;
	const bool bEarthCollectionActive = IsEarthCollectionActive();
	const bool bSpaceWorldSurfaceActive = IsSpaceWorldSurfaceActive();
	if ((!bEarthCollectionActive && !bSpaceWorldSurfaceActive)
		|| !IsValid(InteractingCharacter)
		|| !IsValid(OccupantPlayerState)
		|| IsPlayerStateOccupying(OccupantPlayerState)
		|| Occupants.Num() >= FMath::Clamp(MaximumOccupants, 1, 4)
		|| !IsPawnInBoardingRange(InteractingCharacter))
	{
		return false;
	}

	APlayerController* const PlayerController = bSpaceWorldSurfaceActive
		? Cast<APlayerController>(InteractingCharacter->GetController())
		: nullptr;
	if (bSpaceWorldSurfaceActive && !IsValid(PlayerController))
	{
		return false;
	}

	if (!InteractingCharacter->EnterBoardedState(this))
	{
		return false;
	}
	OccupantPlayerState->SetBoarded(true);

	NearbyPlayer = InteractingCharacter;
	FJTSSpacecraftOccupantState& Occupant = Occupants.AddDefaulted_GetRef();
	Occupant.PlayerState = OccupantPlayerState;
	Occupant.Character = InteractingCharacter;
	Occupant.SeatRole = EJTSSpacecraftSeatRole::Passenger;
	if (!bSpaceWorldSurfaceActive)
	{
		OnRep_Occupants();
		return true;
	}

	if (DriverPlayerState == nullptr)
	{
		DriverPlayerState = OccupantPlayerState;
		Occupant.SeatRole = EJTSSpacecraftSeatRole::Driver;
		BoardedPlayer = InteractingCharacter;
		PlayerController->Possess(this);
		if (GetController() != PlayerController)
		{
			RemoveOccupant(OccupantPlayerState);
			OccupantPlayerState->SetBoarded(false);
			DriverPlayerState = nullptr;
			BoardedPlayer = nullptr;
			InteractingCharacter->ExitBoardedState(this);
			if (PlayerController->GetPawn() != InteractingCharacter)
			{
				PlayerController->Possess(InteractingCharacter);
			}
			return false;
		}
		if (AJTSPlayerController* const JTSPlayerController = Cast<AJTSPlayerController>(PlayerController))
		{
			JTSPlayerController->SetSpacecraftCameraViewTarget(this);
		}
	}
	OnRep_Occupants();
	return true;
}

bool AJTSSpacecraftActor::TryDisembarkPlayer(APawn* InteractingPawn)
{
	if (!HasAuthority())
	{
		return false;
	}
	AJTSCharacter* BoardedCharacter = Cast<AJTSCharacter>(InteractingPawn);
	APlayerController* const PlayerController = Cast<APlayerController>(GetController());
	if (BoardedCharacter == nullptr && InteractingPawn == this && PlayerController != nullptr)
	{
		BoardedCharacter = FindBoardedCharacterForPlayerState(PlayerController->GetPlayerState<AJTSPlayerState>());
	}
	const FJTSSpacecraftOccupantState* const Seat = Occupants.FindByPredicate(
		[BoardedCharacter](const FJTSSpacecraftOccupantState& Occupant) { return Occupant.Character == BoardedCharacter; });
	AJTSPlayerState* const OccupantPlayerState = Seat != nullptr ? Seat->PlayerState.Get() : nullptr;
	const bool bPlayerIsDriving = IsValid(PlayerController) && OccupantPlayerState != nullptr && DriverPlayerState == OccupantPlayerState;
	if (!IsValid(BoardedCharacter)
		|| !IsValid(OccupantPlayerState)
		|| !IsPlayerStateOccupying(OccupantPlayerState)
		|| !CanDisembarkPlayer(BoardedCharacter))
	{
		return false;
	}

	// Resolve a clear exit before changing possession or removing the seat.
	if (!BoardedCharacter->ExitBoardedState(this))
	{
		UE_LOG(LogTemp, Warning, TEXT("Disembark blocked: no clear exit for %s from %s."), *GetNameSafe(BoardedCharacter), *GetName());
		return false;
	}
	RemoveOccupant(OccupantPlayerState);
	OccupantPlayerState->SetBoarded(false);
	if (bPlayerIsDriving)
	{
		DriverPlayerState = nullptr;
		BoardedPlayer = nullptr;
	}
	if (bPlayerIsDriving)
	{
		PlayerController->UnPossess();
	}
	if (bPlayerIsDriving && IsValid(PlayerController))
	{
		PlayerController->Possess(BoardedCharacter);
		if (AJTSPlayerController* const JTSPlayerController = Cast<AJTSPlayerController>(PlayerController))
		{
			JTSPlayerController->RestoreCharacterCameraViewTarget(BoardedCharacter);
		}
		else
		{
			PlayerController->SetViewTargetWithBlend(BoardedCharacter, 0.35f);
		}
	}
	OnRep_Occupants();
	ForceNetUpdate();
	UE_LOG(LogTemp, Log, TEXT("Disembark complete: Player=%s Character=%s Ship=%s Location=%s"),
		*GetNameSafe(OccupantPlayerState), *GetNameSafe(BoardedCharacter), *GetName(), *BoardedCharacter->GetActorLocation().ToCompactString());
	return true;
}

bool AJTSSpacecraftActor::TryDisembarkPlayerForController(APlayerController* PlayerController)
{
	if (!HasAuthority() || PlayerController == nullptr)
	{
		return false;
	}
	AJTSPlayerState* const ControllerPlayerState = PlayerController->GetPlayerState<AJTSPlayerState>();
	AJTSCharacter* const BoardedCharacter = FindBoardedCharacterForPlayerState(ControllerPlayerState);
	return TryDisembarkPlayer(BoardedCharacter);
}

bool AJTSSpacecraftActor::IsPlayerBoarded(const APawn* InteractingPawn) const
{
	const AJTSCharacter* const InteractingCharacter = Cast<AJTSCharacter>(InteractingPawn);
	return IsValid(InteractingCharacter) && InteractingCharacter->GetBoardedSpacecraft() == this
		&& Occupants.ContainsByPredicate([InteractingCharacter](const FJTSSpacecraftOccupantState& Occupant)
		{
			return Occupant.Character == InteractingCharacter && IsValid(Occupant.PlayerState);
		});
}

bool AJTSSpacecraftActor::CanDisembarkPlayer(const APawn* InteractingPawn) const
{
	return IsPlayerBoarded(InteractingPawn)
		&& (IsEarthCollectionActive() || IsLanded());
}

bool AJTSSpacecraftActor::HasBoardedPlayer() const
{
	return !Occupants.IsEmpty();
}

AJTSCharacter* AJTSSpacecraftActor::GetBoardedPlayer() const
{
	return IsValid(BoardedPlayer) ? BoardedPlayer.Get() : FindBoardedCharacterForPlayerState(DriverPlayerState);
}

bool AJTSSpacecraftActor::IsPawnInBoardingRange(const APawn* InteractingPawn) const
{
	if (!IsValid(InteractingPawn) || !IsValid(BoardingTrigger))
	{
		return false;
	}

	return BoardingTrigger->IsOverlappingActor(InteractingPawn)
		|| FVector::DistSquared(GetBoardingInteractionCenter(), InteractingPawn->GetActorLocation())
			<= FMath::Square(GetBoardingInteractionRadius());
}

FVector AJTSSpacecraftActor::GetBoardingInteractionCenter() const
{
	return IsValid(BoardingTrigger) ? BoardingTrigger->GetComponentLocation() : GetActorLocation();
}

float AJTSSpacecraftActor::GetBoardingInteractionRadius() const
{
	return IsValid(BoardingTrigger) ? FMath::Max(0.0f, BoardingTrigger->GetScaledSphereRadius()) : 0.0f;
}

FVector AJTSSpacecraftActor::GetBoardingInteractionTargetWorldLocation(const FVector& ReferenceLocation) const
{
	FBox PhysicalLocalBounds(ForceInit);
	if (GetPhysicalSpacecraftMeshLocalBounds(PhysicalLocalBounds) && IsValid(SpacecraftMesh))
	{
		const FTransform MeshTransform = SpacecraftMesh->GetComponentTransform();
		const FVector LocalReferenceLocation = MeshTransform.InverseTransformPosition(ReferenceLocation);
		const FVector ClosestLocalPoint(
			FMath::Clamp(LocalReferenceLocation.X, PhysicalLocalBounds.Min.X, PhysicalLocalBounds.Max.X),
			FMath::Clamp(LocalReferenceLocation.Y, PhysicalLocalBounds.Min.Y, PhysicalLocalBounds.Max.Y),
			FMath::Clamp(LocalReferenceLocation.Z, PhysicalLocalBounds.Min.Z, PhysicalLocalBounds.Max.Z));
		return MeshTransform.TransformPosition(ClosestLocalPoint);
	}

	return IsValid(BoardingTrigger) ? BoardingTrigger->GetComponentLocation() : GetActorLocation();
}

float AJTSSpacecraftActor::GetSurfaceFlightFootprintRadius() const
{
    const float X = FMath::Max(GetExteriorHullSupportDistance(GetActorForwardVector()), GetExteriorHullSupportDistance(-GetActorForwardVector()));
    const float Y = FMath::Max(GetExteriorHullSupportDistance(GetActorRightVector()), GetExteriorHullSupportDistance(-GetActorRightVector()));
    return FMath::Sqrt(X * X + Y * Y);
}

float AJTSSpacecraftActor::GetExteriorHullSupportDistance(const FVector& WorldDirection) const
{
	const FVector SafeDirection = WorldDirection.GetSafeNormal();
	if (SafeDirection.IsNearlyZero())
	{
		return 0.0f;
	}

	// The Blueprint mesh is the visual hull the player must clear. Its physical local bounds retain
	// authored component scale, rotation, and offset, even when an authored movement proxy is used.
	FJTSSurfaceVisualProjectionBounds VisualBounds;
	if (IsValid(SpacecraftMesh)
		&& SpacecraftMesh->IsRegistered()
		&& JTSSurfacePlacementBounds::AccumulateVisualProjectionBounds(
			SpacecraftMesh,
			GetActorLocation(),
			SafeDirection,
			VisualBounds)
		&& VisualBounds.bIsValid)
	{
		return FMath::Max(0.0f, VisualBounds.HighestProjectionFromRoot);
	}

	if (IsValid(FlightCollision))
	{
		const FVector HullExtent = FlightCollision->GetScaledBoxExtent();
		const FTransform CollisionTransform = FlightCollision->GetComponentTransform();
		const float HullSupport = FMath::Abs(FVector::DotProduct(CollisionTransform.GetUnitAxis(EAxis::X), SafeDirection)) * HullExtent.X
			+ FMath::Abs(FVector::DotProduct(CollisionTransform.GetUnitAxis(EAxis::Y), SafeDirection)) * HullExtent.Y
			+ FMath::Abs(FVector::DotProduct(CollisionTransform.GetUnitAxis(EAxis::Z), SafeDirection)) * HullExtent.Z;
		const float CenterProjection = FVector::DotProduct(
			CollisionTransform.GetLocation() - GetActorLocation(),
			SafeDirection);
		return FMath::Max(0.0f, CenterProjection + HullSupport);
	}

	return 0.0f;
}

USceneComponent* AJTSSpacecraftActor::GetBoardingPoint() const
{
	return BoardingPoint.Get();
}

USceneComponent* AJTSSpacecraftActor::GetExitPoint() const
{
	return ExitPoint.Get();
}

UJTSSpacecraftFlightMovementComponent* AJTSSpacecraftActor::GetFlightMovementComponent() const
{
	return FlightMovementComponent.Get();
}

UJTSSpacecraftGroundProbeComponent* AJTSSpacecraftActor::GetGroundProbeComponent() const
{
	return GroundProbeComponent.Get();
}

FJTSSpacecraftGroundInfo AJTSSpacecraftActor::GetGroundInfo() const
{
	return GroundProbeComponent != nullptr
		? GroundProbeComponent->GetGroundInfo()
		: FJTSSpacecraftGroundInfo();
}

bool AJTSSpacecraftActor::RefreshGroundInfo(AJTSPlanetAnchor* Planet, float MaxProbeDistance)
{
	return GroundProbeComponent != nullptr
		&& GroundProbeComponent->ProbeGround(Planet, GetActorForwardVector(), MaxProbeDistance);
}

USpringArmComponent* AJTSSpacecraftActor::GetFlightCameraBoom() const
{
	return FlightCameraBoom.Get();
}

UCameraComponent* AJTSSpacecraftActor::GetFlightCamera() const
{
	return FlightCamera.Get();
}

void AJTSSpacecraftActor::ActivateFlightCameraThirdPerson()
{
	bFindCameraComponentWhenViewTarget = true;
	InitializeFlightCameraDistance();
	if (FlightCameraBoom != nullptr)
	{
		const float MinimumArmLength = FMath::Min(FlightCameraMinArmLength, FlightCameraMaxArmLength);
		const float MaximumArmLength = FMath::Max(FlightCameraMinArmLength, FlightCameraMaxArmLength);
		CurrentFlightCameraArmLength = FMath::Clamp(CurrentFlightCameraArmLength, MinimumArmLength, MaximumArmLength);
		FlightCameraBoom->TargetArmLength = CurrentFlightCameraArmLength;
		FlightCameraBoom->SocketOffset = FlightCameraSocketOffset;
		FlightCameraBoom->bUsePawnControlRotation = false;
		FlightCameraBoom->SetUsingAbsoluteRotation(true);
		FlightCameraBoom->bDoCollisionTest = false;
		// Existing Blueprint component defaults may still contain the old positional lag.
		FlightCameraBoom->bEnableCameraLag = false;
		FlightCameraBoom->CameraLagSpeed = 14.0f;
		FlightCameraBoom->bEnableCameraRotationLag = true;
		FlightCameraBoom->CameraRotationLagSpeed = FlightCameraRotationLagSpeed;
		FlightCameraBoom->bUseCameraLagSubstepping = true;
		FlightCameraBoom->CameraLagMaxTimeStep = 1.0f / 120.0f;
		FlightCameraBoom->bInheritPitch = true;
		FlightCameraBoom->bInheritYaw = true;
		FlightCameraBoom->bInheritRoll = false;
	}

	TArray<UCameraComponent*> CameraComponents;
	GetComponents<UCameraComponent>(CameraComponents);
	for (UCameraComponent* const CameraComponent : CameraComponents)
	{
		if (IsValid(CameraComponent))
		{
			CameraComponent->SetActive(CameraComponent == FlightCamera.Get());
		}
	}

	if (FlightCamera != nullptr)
	{
		FlightCamera->bUsePawnControlRotation = false;
		FlightCamera->SetRelativeRotation(FRotator::ZeroRotator);
		FlightCamera->SetActive(true);
	}

	InitializeFlightCameraFrame();
	UpdateFlightCameraFrame(0.0f);
	if (APlayerController* const PlayerController = Cast<APlayerController>(GetController());
		IsValid(PlayerController) && PlayerController->IsLocalController())
	{
		if (APlayerCameraManager* const CameraManager = PlayerController->PlayerCameraManager)
		{
			CameraManager->ViewPitchMin = FMath::Min(FlightCameraPitchMin, FlightCameraPitchMax);
			CameraManager->ViewPitchMax = FMath::Max(FlightCameraPitchMin, FlightCameraPitchMax);
		}
	}
}

void AJTSSpacecraftActor::AdjustFlightCameraDistance(float ScrollAmount)
{
	if (FlightCameraBoom == nullptr || FMath::IsNearlyZero(ScrollAmount))
	{
		return;
	}

	InitializeFlightCameraDistance();
	const float MinimumArmLength = FMath::Min(FlightCameraMinArmLength, FlightCameraMaxArmLength);
	const float MaximumArmLength = FMath::Max(FlightCameraMinArmLength, FlightCameraMaxArmLength);
	CurrentFlightCameraArmLength = FMath::Clamp(
		CurrentFlightCameraArmLength - ScrollAmount * FMath::Max(1.0f, FlightCameraZoomStep),
		MinimumArmLength,
		MaximumArmLength);
	FlightCameraBoom->TargetArmLength = CurrentFlightCameraArmLength;
}

bool AJTSSpacecraftActor::IsBoosting() const
{
	return FlightMovementComponent != nullptr && FlightMovementComponent->IsBoosting();
}

float AJTSSpacecraftActor::GetCurrentSpeed() const
{
	return GetFlightVelocity().Size();
}

FVector AJTSSpacecraftActor::GetFlightVelocity() const
{
	if (HasAuthority())
	{
		return FlightMovementComponent != nullptr ? FlightMovementComponent->Velocity : FVector::ZeroVector;
	}
	// Client movement is replicated by the ship actor; the authoritative movement component
	// does not simulate or update its local Velocity on clients.
	return GetReplicatedMovement().LinearVelocity;
}

float AJTSSpacecraftActor::GetSpeedNormalized() const
{
	return FlightMovementComponent != nullptr ? FlightMovementComponent->GetSpeedNormalized() : 0.0f;
}

float AJTSSpacecraftActor::GetThrottleNormalized() const
{
	return FlightMovementComponent != nullptr ? FlightMovementComponent->GetThrottleNormalized() : 0.0f;
}

bool AJTSSpacecraftActor::IsFlightAssistEnabled() const
{
	return IsLocallyControlled() ? LocalFlightInput.bFlightAssistEnabled : bReplicatedFlightAssistEnabled;
}

float AJTSSpacecraftActor::GetFlightSpeedLimit() const
{
	return IsLocallyControlled() ? LocalFlightInput.SpeedLimit : ReplicatedFlightSpeedLimit;
}

UJTSSpacecraftFlightMovementComponent* AJTSSpacecraftActor::GetFlightMovement() const
{
	return FlightMovementComponent;
}

float AJTSSpacecraftActor::GetPresentationMainThrottle() const
{
	// An external field moves the ship without firing the pilot's main drive.
	if (InterferenceComponent->IsControllingFlight()) return 0.0f;
	if (IsLanded())
	{
		return 0.0f;
	}

	const float Forward = IsLocallyControlled()
		? LocalFlightInput.MoveForward
		: ReplicatedPresentationForward;
	const bool bBoosting = IsLocallyControlled()
		? LocalFlightInput.bBoosting
		: bReplicatedPresentationBoost;
	const float ClampedForward = FMath::Clamp(Forward, 0.0f, 1.0f);
	const float Boost = bBoosting && ClampedForward > 0.05f ? 0.25f : 0.0f;
	return FMath::Clamp(ClampedForward + Boost, 0.0f, 1.0f);
}

float AJTSSpacecraftActor::GetPresentationLiftThrottle() const
{
	if (InterferenceComponent->IsControllingFlight()) return 0.0f;
	if (IsLanded())
	{
		return 0.0f;
	}

	const float Lift = IsLocallyControlled()
		? LocalFlightInput.Lift
		: ReplicatedPresentationLift;
	return FMath::Clamp(Lift, 0.0f, 1.0f);
}

void AJTSSpacecraftActor::SetFlightTargetPlanet(AJTSPlanetAnchor* Planet)
{
	if (!HasAuthority())
	{
		return;
	}
	FlightPlanet = Planet;
	if (FlightMovementComponent != nullptr)
	{
		FlightMovementComponent->SetTargetPlanet(Planet);
	}
}

void AJTSSpacecraftActor::InitializeForPlanetArrival(AJTSPlanetAnchor* Planet)
{
	if (!HasAuthority() || !IsValid(Planet))
	{
		return;
	}

	SetFlightTargetPlanet(Planet);
	GroundedPlanet = nullptr;
	bIsGroundedOnPlanet = false;
	ActiveLandingSite = nullptr;
	PendingLandingSite = nullptr;
	PendingLandingTransform = FTransform::Identity;
	PendingLandingClearance = 0.0f;
	FlightState = EJTSSpacecraftFlightState::Flying;
	LastLandingFailure = EJTSLandingValidationFailure::None;
	LandingAssistPhase = EJTSSpacecraftLandingAssistPhase::None;

	if (FlightMovementComponent != nullptr)
	{
		FlightMovementComponent->CancelAssistedLanding();
		FlightMovementComponent->ClearInput();
		FlightMovementComponent->StopMovementImmediately();
		FlightMovementComponent->Activate(true);
	}
}

bool AJTSSpacecraftActor::RequestLanding()
{
	return RequestLandingInternal(false);
}

bool AJTSSpacecraftActor::RequestLandingInternal(bool bAllowControlledDescentCapture)
{
	if (CabinCoupling && !CabinCoupling->IsCabinDocked()) return false;
	if (InterferenceComponent->IsControllingFlight()) return false;
	if (!HasAuthority())
	{
		return false;
	}
	if (FlightState != EJTSSpacecraftFlightState::Flying)
	{
		UE_LOG(LogTemp, Warning, TEXT("Landing Request ignored: Spacecraft=%s State=%d"),
			*GetName(), static_cast<int32>(FlightState));
		return false;
	}

    if (!bAllowControlledDescentCapture && !FlightMovementComponent->IsAtEnvelopeBoundary())
    {
        LastLandingFailure = EJTSLandingValidationFailure::TooHigh;
        return false;
    }
	FlightState = EJTSSpacecraftFlightState::LandingRequest;
	LastLandingFailure = EJTSLandingValidationFailure::None;
	AJTSPlanetLandingManager* const LandingManager = AJTSPlanetLandingManager::FindPlanetLandingManager(this);
	if (!IsValid(LandingManager))
	{
		CancelLandingRequest(EJTSLandingValidationFailure::NoPlanet);
		return false;
	}

	FJTSPlanetLandingValidationResult ValidationResult;
	return LandingManager->RequestLanding(this, ValidationResult, bAllowControlledDescentCapture);
}

bool AJTSSpacecraftActor::BeginLandingAssist(
	const FJTSPlanetLandingValidationResult& ValidationResult,
	float DurationSeconds)
{
	if (!HasAuthority())
	{
		return false;
	}
	if (FlightState != EJTSSpacecraftFlightState::LandingRequest
		|| !ValidationResult.bIsValid
		|| !IsValid(ValidationResult.Planet)
		|| FlightMovementComponent == nullptr)
	{
		return false;
	}

	FJTSPlanetLandingValidationResult FreshSupport;
	if (!LandingSupportComponent->ValidatePose(ValidationResult.Planet, ValidationResult.LandingTransform, FreshSupport))
	{
		return false;
	}
	SetFlightTargetPlanet(ValidationResult.Planet);
	if (!IsValid(FlightPlanet))
	{
		return false;
	}

	GroundedPlanet = nullptr;
	bIsGroundedOnPlanet = false;
	ActiveLandingSite = nullptr;
	PendingLandingSite = nullptr;
	PendingLandingTransform = ValidationResult.LandingTransform;
	PendingLandingClearance = ValidationResult.LandingClearance;
	LandingSupportComponent->SetContacts(ValidationResult.FootContacts);
	FlightState = EJTSSpacecraftFlightState::LandingAssist;
    const bool Held = LocalFlightInput.bDescentKeyHeld;
	LocalFlightInput = FJTSSpacecraftInputState();
    LocalFlightInput.bDescentKeyHeld = Held;
	FlightKeyYaw = FlightKeyPitch = 0;
	ReplicatedPresentationForward = ReplicatedPresentationLift = 0;
	bReplicatedPresentationBoost = false;
	if (!FlightMovementComponent->BeginAssistedLanding(FlightPlanet.Get(), PendingLandingTransform, DurationSeconds))
	{
		PendingLandingSite = nullptr;
		ActiveLandingSite = nullptr;
		PendingLandingClearance = 0.0f;
		LandingSupportComponent->SetContacts({});
		FlightState = EJTSSpacecraftFlightState::Flying;
		return false;
	}

	bAutomaticLandingDescentHeld = false;
	bAutomaticLandingBlockedUntilDescentReleased = false;
	FlightState = EJTSSpacecraftFlightState::LandingAssist;
	return true;
}

void AJTSSpacecraftActor::CancelLandingRequest(EJTSLandingValidationFailure Failure)
{
	if (!HasAuthority())
	{
		return;
	}
	if (FlightState == EJTSSpacecraftFlightState::LandingAssist && FlightMovementComponent != nullptr)
	{
		FlightMovementComponent->CancelAssistedLanding();
	}

	if (FlightState != EJTSSpacecraftFlightState::Landed)
	{
		FlightState = EJTSSpacecraftFlightState::Flying;
		ActiveLandingSite = nullptr;
		PendingLandingSite = nullptr;
		PendingLandingTransform = FTransform::Identity;
		PendingLandingClearance = 0.0f;
		LandingSupportComponent->SetContacts({});
	}
	LastLandingFailure = Failure;
	if (FlightState != EJTSSpacecraftFlightState::Landed)
	{
		LandingAssistPhase = EJTSSpacecraftLandingAssistPhase::None;
	}
}

bool AJTSSpacecraftActor::TryLandingAtEnvelopeBoundary()
{
    return HasAuthority() && !bAutomaticLandingBlockedUntilDescentReleased && RequestLandingInternal(true);
}

void AJTSSpacecraftActor::AbortLandingAssist()
{
	if (!HasAuthority() || FlightState != EJTSSpacecraftFlightState::LandingAssist)
	{
		return;
	}

	CancelLandingRequest(EJTSLandingValidationFailure::None);
	FlightMovementComponent->BeginEnvelopeEscape();
	bAutomaticLandingBlockedUntilDescentReleased = true;
	if (AJTSSpaceWorldManager* const SpaceWorldManager = AJTSSpaceWorldManager::FindSpaceWorldManager(this))
	{
		if (SpaceWorldManager->GetCurrentPlanet() == FlightPlanet.Get()
			&& SpaceWorldManager->GetCurrentTravelState() == EJTSSpaceTravelState::Landing)
		{
			SpaceWorldManager->SetTravelState(EJTSSpaceTravelState::Approach);
		}
	}

	UE_LOG(LogTemp, Log, TEXT("Landing Assist aborted by pilot: Spacecraft=%s"), *GetName());
}

EJTSSpacecraftFlightState AJTSSpacecraftActor::GetFlightState() const
{
	return FlightState;
}

bool AJTSSpacecraftActor::IsLanded() const
{
	return FlightState == EJTSSpacecraftFlightState::Landed
		&& bIsGroundedOnPlanet
		&& IsValid(GroundedPlanet);
}

EJTSLandingValidationFailure AJTSSpacecraftActor::GetLastLandingFailure() const
{
	return LastLandingFailure;
}

EJTSSpacecraftLandingAssistPhase AJTSSpacecraftActor::GetLandingAssistPhase() const
{
	return LandingAssistPhase;
}

AJTSPlanetAnchor* AJTSSpacecraftActor::GetLandedPlanet() const
{
	return IsLanded() ? GroundedPlanet.Get() : nullptr;
}

AJTSPlanetAnchor* AJTSSpacecraftActor::GetFlightPlanet() const
{
	return FlightPlanet.Get();
}

bool AJTSSpacecraftActor::BeginAssistedLanding(const FTransform& LandingTransform, float DurationSeconds)
{
	// Serialized Blueprint compatibility: an authored transform no longer grants landing permission.
	return RequestLandingInternal(false);
}

void AJTSSpacecraftActor::SetGroundedPlanet(AJTSPlanetAnchor* InPlanetAnchor)
{
	if (!HasAuthority())
	{
		return;
	}
	SetFlightTargetPlanet(InPlanetAnchor);
	GroundedPlanet = InPlanetAnchor;
	bIsGroundedOnPlanet = IsValid(InPlanetAnchor);
	if (!bIsGroundedOnPlanet)
	{
		FlightState = EJTSSpacecraftFlightState::Flying;
		LandingAssistPhase = EJTSSpacecraftLandingAssistPhase::None;
		return;
	}
	const FVector SurfaceReferenceUp = InPlanetAnchor->GetRadialUpVector(GetActorLocation()).GetSafeNormal();
	if (!SurfaceReferenceUp.IsNearlyZero())
	{
		FlightInertialReferenceUp = SurfaceReferenceUp;
		if (FlightMovementComponent != nullptr)
		{
			FlightMovementComponent->CaptureInertialReferenceUp(FlightInertialReferenceUp);
		}
	}
	FlightState = EJTSSpacecraftFlightState::Landed;
	LandingAssistPhase = EJTSSpacecraftLandingAssistPhase::Touchdown;
	LastLandingFailure = EJTSLandingValidationFailure::None;

	if (FlightMovementComponent != nullptr)
	{
		FlightMovementComponent->ClearInput();
		FlightMovementComponent->StopMovementImmediately();
		FlightMovementComponent->Deactivate();
	}
}

bool AJTSSpacecraftActor::BeginSurfaceTakeoff()
{
	if (!HasAuthority())
	{
		return false;
	}
	if (!IsSpaceWorldSurfaceActive() || !IsGroundedOnPlanet())
	{
		return false;
	}

	AJTSPlanetAnchor* const Planet = GetLandedPlanet();
	if (!IsValid(Planet))
	{
		return false;
	}

	const FVector DepartureReferenceUp = Planet->GetRadialUpVector(GetActorLocation()).GetSafeNormal();
	if (!DepartureReferenceUp.IsNearlyZero())
	{
		FlightInertialReferenceUp = DepartureReferenceUp;
		if (FlightMovementComponent != nullptr)
		{
			FlightMovementComponent->CaptureInertialReferenceUp(FlightInertialReferenceUp);
		}
	}
	DockComponent->NotifyTakeoff();
	SetFlightTargetPlanet(Planet);
	ClearGroundedPlanet();
	FlightMovementComponent->BeginEnvelopeEscape(true);
	LandingAssistPhase = EJTSSpacecraftLandingAssistPhase::None;
	if (AJTSSpaceWorldManager* const Manager = AJTSSpaceWorldManager::FindSpaceWorldManager(this))
	{
		Manager->SetTravelState(EJTSSpaceTravelState::Takeoff);
	}

	UE_LOG(LogTemp, Log, TEXT("Spacecraft %s began surface takeoff from %s."), *GetName(), *Planet->GetPlanetId().ToString());
	return true;
}

void AJTSSpacecraftActor::ClearGroundedPlanet()
{
	if (!HasAuthority())
	{
		return;
	}
	GroundedPlanet = nullptr;
	bIsGroundedOnPlanet = false;
	ActiveLandingSite = nullptr;
	PendingLandingSite = nullptr;
	PendingLandingTransform = FTransform::Identity;
	PendingLandingClearance = 0.0f;
	LandingSupportComponent->SetContacts({});
	LandingAssistPhase = EJTSSpacecraftLandingAssistPhase::None;
	if (FlightState == EJTSSpacecraftFlightState::Landed)
	{
		FlightState = EJTSSpacecraftFlightState::Flying;
	}
	if (FlightMovementComponent != nullptr && !FlightMovementComponent->IsActive())
	{
		FlightMovementComponent->Activate(true);
	}
}

AJTSPlanetAnchor* AJTSSpacecraftActor::GetGroundedPlanet() const
{
	return GetLandedPlanet();
}

bool AJTSSpacecraftActor::IsGroundedOnPlanet() const
{
	return IsLanded();
}

bool AJTSSpacecraftActor::SnapSpacecraftToSurfaceTransform(
	AJTSPlanetAnchor* InPlanetAnchor,
	const FTransform& SurfaceTransform)
{
	if (!HasAuthority())
	{
		return false;
	}
	if (!IsValid(InPlanetAnchor) || !InPlanetAnchor->HasGameplaySurface())
	{
		UE_LOG(LogTemp, Warning, TEXT("Grounded spacecraft %s has no valid real gameplay planet."), *GetName());
		return false;
	}

	const FVector SurfaceUp = SurfaceTransform.GetUnitAxis(EAxis::Z).GetSafeNormal();
	FVector SurfaceForward = FVector::VectorPlaneProject(SurfaceTransform.GetUnitAxis(EAxis::X), SurfaceUp).GetSafeNormal();
	if (SurfaceUp.IsNearlyZero())
	{
		UE_LOG(LogTemp, Warning, TEXT("Grounded spacecraft %s received an invalid surface frame on %s."),
			*GetName(), *InPlanetAnchor->GetPlanetId().ToString());
		return false;
	}
	if (SurfaceForward.IsNearlyZero())
	{
		SurfaceForward = InPlanetAnchor->ProjectDirectionToSurfaceTangent(GetActorForwardVector(), SurfaceTransform.GetLocation());
	}
	if (SurfaceForward.IsNearlyZero())
	{
		FVector SurfaceRight;
		SurfaceUp.FindBestAxisVectors(SurfaceForward, SurfaceRight);
	}

	if (!LandingSupportComponent->GetFeet().IsEmpty())
	{
		FJTSPlanetLandingValidationResult Fit;
		if (!LandingSupportComponent->FitAtSurface(InPlanetAnchor, SurfaceTransform.GetLocation(), SurfaceForward, Fit))
		{
			UE_LOG(LogTemp, Warning, TEXT("Authored arrival has no safe landing support: Ship=%s Failure=%d"), *GetName(), int32(Fit.Failure));
			return false;
		}
		SetActorTransform(Fit.LandingTransform, false, nullptr, ETeleportType::TeleportPhysics);
		LandingSupportComponent->SetContacts(Fit.FootContacts);
		SetGroundedPlanet(InPlanetAnchor);
		return true;
	}

	const FQuat SurfaceRotation = FRotationMatrix::MakeFromXZ(SurfaceForward, SurfaceUp).ToQuat();
	const FVector GroundedLocation = SurfaceTransform.GetLocation()
		+ SurfaceUp * GetLandingCollisionClearanceForRotation(SurfaceRotation, SurfaceUp);
	const FTransform DesiredGroundedTransform(SurfaceRotation, GroundedLocation);
	FTransform GroundedTransform;
	float ClearanceAdjustment = 0.0f;
	if (!FindClearLandingTransform(
		DesiredGroundedTransform,
		SurfaceUp,
		400.0f,
		GroundedTransform,
		ClearanceAdjustment))
	{
		UE_LOG(LogTemp, Warning, TEXT("Grounded spacecraft %s could not obtain an overlap-free surface placement on %s."),
			*GetName(), *InPlanetAnchor->GetPlanetId().ToString());
		return false;
	}
	SetActorLocationAndRotation(
		GroundedTransform.GetLocation(),
		GroundedTransform.GetRotation(),
		false,
		nullptr,
		ETeleportType::TeleportPhysics);
	SetGroundedPlanet(InPlanetAnchor);
	return true;
}

bool AJTSSpacecraftActor::SnapSpacecraftToSurfaceAnchor(AJTSPlanetSurfaceAnchor* SurfaceAnchor)
{
	if (!IsValid(SurfaceAnchor))
	{
		UE_LOG(LogTemp, Warning, TEXT("Grounded spacecraft %s received an invalid landing anchor."), *GetName());
		return false;
	}

	AJTSPlanetAnchor* const Planet = SurfaceAnchor->GetPlanetAnchor();
	FTransform SurfaceTransform;
	if (!IsValid(Planet) || !SurfaceAnchor->GetSurfaceTransform(SurfaceTransform))
	{
		UE_LOG(LogTemp, Warning, TEXT("Grounded spacecraft %s could not resolve landing anchor %s."),
			*GetName(), *SurfaceAnchor->GetName());
		return false;
	}

	return SnapSpacecraftToSurfaceTransform(Planet, SurfaceTransform);
}

bool AJTSSpacecraftActor::CanOccupyLandingTransform(const FTransform& LandingTransform) const
{
	UWorld* const World = GetWorld();
	if (World == nullptr || !IsValid(FlightCollision))
	{
		return false;
	}

	FCollisionQueryParams QueryParameters(SCENE_QUERY_STAT(JTSSpacecraftLandingClearance), false, this);
	JTSSpacecraftCollision::IgnoreSelfAndAttachments(QueryParameters, this);
	const FTransform CollisionTransform = GetFlightCollisionTransformForSpacecraftTransform(LandingTransform);
	if (World->OverlapBlockingTestByChannel(
		CollisionTransform.GetLocation(),
		CollisionTransform.GetRotation(),
		ECC_Visibility,
		FCollisionShape::MakeBox(FlightCollision->GetScaledBoxExtent()),
		QueryParameters)) return false;

	// An authored narrow movement proxy is not sufficient to clear the wings and visible hull.
	FBox Bounds(ForceInit);
	if (GetPhysicalSpacecraftMeshLocalBounds(Bounds))
	{
		const FTransform MeshRelative = SpacecraftMesh->GetComponentTransform().GetRelativeTransform(GetActorTransform());
		const FTransform MeshPose = MeshRelative * LandingTransform;
		if (World->OverlapBlockingTestByChannel(MeshPose.TransformPosition(Bounds.GetCenter()), MeshPose.GetRotation(),
			ECC_Visibility, FCollisionShape::MakeBox(Bounds.GetExtent() * MeshPose.GetScale3D().GetAbs()), QueryParameters)) return false;
	}
	return true;
}

bool AJTSSpacecraftActor::CanTraverseLandingSegment(const FVector& Start, const FVector& End, const FQuat& Rotation) const
{
	if (!GetWorld() || !FlightCollision) return false;
	const FTransform From = GetFlightCollisionTransformForSpacecraftTransform(FTransform(Rotation, Start, GetActorScale3D()));
	const FTransform To = GetFlightCollisionTransformForSpacecraftTransform(FTransform(Rotation, End, GetActorScale3D()));
	FCollisionQueryParams Params(SCENE_QUERY_STAT(JTSLandingApproach), false, this);
	JTSSpacecraftCollision::IgnoreSelfAndAttachments(Params, this);
	FHitResult Hit;
	if (GetWorld()->SweepSingleByChannel(Hit, From.GetLocation(), To.GetLocation(), From.GetRotation(),
		ECC_Visibility, FCollisionShape::MakeBox(FlightCollision->GetScaledBoxExtent()), Params)) return false;
	FBox Bounds(ForceInit);
	if (GetPhysicalSpacecraftMeshLocalBounds(Bounds))
	{
		const FTransform Relative = SpacecraftMesh->GetComponentTransform().GetRelativeTransform(GetActorTransform());
		const FTransform MeshFrom = Relative * FTransform(Rotation, Start, GetActorScale3D());
		const FTransform MeshTo = Relative * FTransform(Rotation, End, GetActorScale3D());
		if (GetWorld()->SweepSingleByChannel(Hit, MeshFrom.TransformPosition(Bounds.GetCenter()), MeshTo.TransformPosition(Bounds.GetCenter()),
			MeshFrom.GetRotation(), ECC_Visibility, FCollisionShape::MakeBox(Bounds.GetExtent() * MeshFrom.GetScale3D().GetAbs()), Params)) return false;
	}
	// Sweep contact tolerances can accept an endpoint that the resting overlap test rejects.
	// The same full-hull pose check must authorize the committed endpoint too.
	return CanOccupyLandingTransform(FTransform(Rotation, End, GetActorScale3D()));
}

bool AJTSSpacecraftActor::CanRecoverFlightPenetration(const FVector& Delta) const
{
	UWorld* const World = GetWorld();
	if (!World || !FlightCollision || Delta.IsNearlyZero() || Delta.Size() > 25.01) return false;
	bool bPenetrating = false;
	const auto CanRecoverShape = [&](const FTransform& Pose, const FCollisionShape& Shape)
	{
		FCollisionQueryParams Params(SCENE_QUERY_STAT(JTSFlightPenetrationRecovery), false, this);
		JTSSpacecraftCollision::IgnoreSelfAndAttachments(Params, this);
		TArray<FOverlapResult> Overlaps;
		World->OverlapMultiByChannel(Overlaps, Pose.GetLocation(), Pose.GetRotation(), ECC_Visibility, Shape, Params);
		TSet<UPrimitiveComponent*> Existing;
		for (const FOverlapResult& Overlap : Overlaps)
		{
			UPrimitiveComponent* const Component = Overlap.GetComponent();
			if (!Overlap.bBlockingHit || !IsValid(Component) || Existing.Contains(Component)) continue;
			Existing.Add(Component);
			FHitResult StartHit;
			const FVector ProbeStep = Delta.GetSafeNormal() * 0.01;
			if (!Component->SweepComponent(StartHit, Pose.GetLocation(), Pose.GetLocation() + ProbeStep,
				Pose.GetRotation(), Shape) || !StartHit.bStartPenetrating) return false;
			bPenetrating = true;
			// Collision normals, rather than planet up, also permit backing out of a vertical rim.
			if (FVector::DotProduct(Delta, StartHit.Normal) <= KINDA_SMALL_NUMBER) return false;
			for (const double Alpha : {0.5, 1.0})
			{
				FHitResult Check;
				const FVector Position = Pose.GetLocation() + Delta * Alpha;
				if (Component->SweepComponent(Check, Position, Position + ProbeStep, Pose.GetRotation(), Shape)
					&& Check.bStartPenetrating && Check.PenetrationDepth > StartHit.PenetrationDepth + 0.01f) return false;
			}
			Params.AddIgnoredComponent(Component);
		}
		// Ignore only verified existing overlaps for this sweep. Every other obstacle still blocks.
		FHitResult NewHit;
		return !World->SweepSingleByChannel(NewHit, Pose.GetLocation(), Pose.GetLocation() + Delta,
			Pose.GetRotation(), ECC_Visibility, Shape, Params);
	};
	if (!CanRecoverShape(GetFlightCollisionTransformForSpacecraftTransform(GetActorTransform()),
		FCollisionShape::MakeBox(FlightCollision->GetScaledBoxExtent()))) return false;
	FBox Bounds(ForceInit);
	if (GetPhysicalSpacecraftMeshLocalBounds(Bounds))
	{
		const FTransform Mesh = SpacecraftMesh->GetComponentTransform();
		const FTransform Pose(Mesh.GetRotation(), Mesh.TransformPosition(Bounds.GetCenter()));
		if (!CanRecoverShape(Pose, FCollisionShape::MakeBox(Bounds.GetExtent() * Mesh.GetScale3D().GetAbs()))) return false;
	}
	return bPenetrating;
}

bool AJTSSpacecraftActor::IsLandingGearDeployed() const
{
	return PresentationComponent && PresentationComponent->GetGearDeployAlpha() >= 0.995f;
}

bool AJTSSpacecraftActor::FindClearLandingTransform(
	const FTransform& DesiredLandingTransform,
	const FVector& SurfaceUp,
	float MaxClearanceAdjustment,
	FTransform& OutLandingTransform,
	float& OutClearanceAdjustment) const
{
	OutLandingTransform = DesiredLandingTransform;
	OutClearanceAdjustment = 0.0f;
	if (CanOccupyLandingTransform(DesiredLandingTransform))
	{
		return true;
	}

	const FVector SafeSurfaceUp = SurfaceUp.GetSafeNormal();
	const float MaximumAdjustment = FMath::Max(0.0f, MaxClearanceAdjustment);
	if (SafeSurfaceUp.IsNearlyZero() || MaximumAdjustment <= KINDA_SMALL_NUMBER)
	{
		return false;
	}

	constexpr float ClearanceSearchStep = 25.0f;
	const int32 AttemptCount = FMath::CeilToInt(MaximumAdjustment / ClearanceSearchStep);
	for (int32 AttemptIndex = 1; AttemptIndex <= AttemptCount; ++AttemptIndex)
	{
		const float ClearanceAdjustment = FMath::Min(
			ClearanceSearchStep * AttemptIndex,
			MaximumAdjustment);
		FTransform CandidateTransform = DesiredLandingTransform;
		CandidateTransform.AddToTranslation(SafeSurfaceUp * ClearanceAdjustment);
		if (CanOccupyLandingTransform(CandidateTransform))
		{
			OutLandingTransform = CandidateTransform;
			OutClearanceAdjustment = ClearanceAdjustment;
			return true;
		}
	}

	return false;
}

float AJTSSpacecraftActor::GetLandingCollisionClearance(const FVector& SurfaceUp) const
{
	return GetLandingCollisionClearanceForRotation(GetActorQuat(), SurfaceUp);
}

float AJTSSpacecraftActor::GetLandingCollisionClearanceForRotation(
	const FQuat& ShipRotation,
	const FVector& SurfaceUp) const
{
	const FVector SafeSurfaceUp = SurfaceUp.GetSafeNormal();
	if (SafeSurfaceUp.IsNearlyZero())
	{
		return FMath::Max(0.0f, ShipGroundClearance);
	}

	// Rotate the query into the current actor frame: this preserves authored mesh offsets/scales
	// while measuring the visual bottom at the requested landing attitude.
	const FVector CurrentBottomDirection = GetActorQuat().RotateVector(ShipRotation.UnrotateVector(-SafeSurfaceUp));
	const float VisualSupport = GetExteriorHullSupportDistance(CurrentBottomDirection);
	if (!IsValid(FlightCollision))
	{
		return VisualSupport + FMath::Max(0.0f, ShipGroundClearance);
	}
	const FVector HullExtent = FlightCollision->GetScaledBoxExtent();
	const FQuat CollisionRotation = (ShipRotation * FlightCollision->GetRelativeRotation().Quaternion()).GetNormalized();
	const float HullSupportDistance = FMath::Abs(FVector::DotProduct(CollisionRotation.GetAxisX(), SafeSurfaceUp)) * HullExtent.X
		+ FMath::Abs(FVector::DotProduct(CollisionRotation.GetAxisY(), SafeSurfaceUp)) * HullExtent.Y
		+ FMath::Abs(FVector::DotProduct(CollisionRotation.GetAxisZ(), SafeSurfaceUp)) * HullExtent.Z;
	const FVector CollisionCenterOffset = ShipRotation.RotateVector(
		FlightCollision->GetRelativeLocation() * GetActorScale3D().GetAbs());
	return FMath::Max(
		0.0f,
		FMath::Max(VisualSupport, HullSupportDistance - FVector::DotProduct(CollisionCenterOffset, SafeSurfaceUp))
			+ FMath::Max(0.0f, ShipGroundClearance));
}

FTransform AJTSSpacecraftActor::GetFlightCollisionTransformForSpacecraftTransform(const FTransform& SpacecraftTransform) const
{
	if (!IsValid(FlightCollision))
	{
		return SpacecraftTransform;
	}

	const FVector CollisionCenterOffset = SpacecraftTransform.GetRotation().RotateVector(
		FlightCollision->GetRelativeLocation() * GetActorScale3D().GetAbs());
	const FQuat CollisionRotation = (SpacecraftTransform.GetRotation()
		* FlightCollision->GetRelativeRotation().Quaternion()).GetNormalized();
	return FTransform(CollisionRotation, SpacecraftTransform.GetLocation() + CollisionCenterOffset);
}

float AJTSSpacecraftActor::GetLandingCollisionClearance() const
{
	return GetLandingCollisionClearance(GetActorUpVector());
}

bool AJTSSpacecraftActor::GetPlayerRespawnTransform(FJTSPlayerRespawnTransformResult& OutResult) const
{
	OutResult = FJTSPlayerRespawnTransformResult();
	if (!IsLanded())
	{
		return false;
	}

	if (AJTSPlanetLandingManager* const LandingManager = AJTSPlanetLandingManager::FindPlanetLandingManager(this))
	{
		if (LandingManager->FindPlayerRespawnTransform(this, OutResult) && OutResult.bIsValid)
		{
			return true;
		}
	}
	return false;
}

bool AJTSSpacecraftActor::GetTopRespawnTransform(FTransform& OutTransform) const
{
	AJTSPlanetAnchor* const Planet = GetLandedPlanet();
	if (!IsValid(Planet))
	{
		return false;
	}

	const FVector SurfaceUp = Planet->GetRadialUpVector(GetActorLocation()).GetSafeNormal();
	if (SurfaceUp.IsNearlyZero())
	{
		return false;
	}

	FVector Forward = FVector::VectorPlaneProject(GetActorForwardVector(), SurfaceUp).GetSafeNormal();
	if (Forward.IsNearlyZero())
	{
		FVector FallbackRight;
		SurfaceUp.FindBestAxisVectors(Forward, FallbackRight);
	}
	const float HullSupportDistance = FMath::Max(0.0f, GetLandingCollisionClearance(SurfaceUp) - ShipGroundClearance);
	OutTransform = FTransform(
		FRotationMatrix::MakeFromXZ(Forward, SurfaceUp).ToQuat(),
		GetActorLocation() + SurfaceUp * (HullSupportDistance + PlayerRespawnCapsuleHalfHeight + PlayerRespawnClearance));
	return true;
}

bool AJTSSpacecraftActor::GetExitRespawnTransform(FTransform& OutTransform) const
{
	if (IsValid(ExitPoint))
	{
		OutTransform = ExitPoint->GetComponentTransform();
		return true;
	}
	if (IsValid(BoardingPoint))
	{
		OutTransform = BoardingPoint->GetComponentTransform();
		return true;
	}
	return false;
}

float AJTSSpacecraftActor::GetPlayerRespawnSearchRadius() const
{
	return PlayerRespawnSearchRadius;
}

float AJTSSpacecraftActor::GetPlayerRespawnCapsuleRadius() const
{
	return PlayerRespawnCapsuleRadius;
}

float AJTSSpacecraftActor::GetPlayerRespawnCapsuleHalfHeight() const
{
	return PlayerRespawnCapsuleHalfHeight;
}

float AJTSSpacecraftActor::GetPlayerRespawnClearance() const
{
	return PlayerRespawnClearance;
}

void AJTSSpacecraftActor::HandleAssistedLandingCompleted()
{
	if (!HasAuthority() || FlightState != EJTSSpacecraftFlightState::LandingAssist) return;
	AJTSPlanetAnchor* Planet = FlightPlanet.Get();
	FJTSPlanetLandingValidationResult Result;
	if (!IsLandingGearDeployed() || !LandingSupportComponent->ValidatePose(Planet, GetActorTransform(), Result)
		|| FVector::DistSquared(GetActorLocation(), PendingLandingTransform.GetLocation()) > FMath::Square(12.0f))
	{
		HandleAssistedLandingFailed(Result.bIsValid ? EJTSLandingValidationFailure::InvalidLandingTarget : Result.Failure);
		return;
	}
	LandingSupportComponent->SetContacts(Result.FootContacts);
	SetGroundedPlanet(Planet);
	PendingLandingSite = nullptr;
	PendingLandingTransform = FTransform::Identity;
	PendingLandingClearance = 0;
	RefreshGroundInfo(Planet);
	if (auto* Manager = AJTSSpaceWorldManager::FindSpaceWorldManager(this))
	{
		if (Manager->GetCurrentPlanet() == Planet)
		{
			Manager->SetTravelState(EJTSSpaceTravelState::Surface);
			Manager->SetSurfaceGameplayReady(true);
		}
	}
	if (AJTSPlanetLandingManager* const LandingManager = AJTSPlanetLandingManager::FindPlanetLandingManager(this))
	{
		LandingManager->NotifySpacecraftLanded(this, Planet);
	}
	UE_LOG(LogTemp, Log, TEXT("Landing Complete: Spacecraft=%s Planet=%s Feet=%d StabilityMargin=%.1f"),
		*GetName(), *Planet->GetPlanetId().ToString(), Result.FootContacts.Num(), Result.StabilityMargin);
}

void AJTSSpacecraftActor::HandleAssistedLandingPhaseChanged(EJTSSpacecraftLandingAssistPhase NewPhase)
{
	if (HasAuthority())
	{
		LandingAssistPhase = NewPhase;
	}
}

void AJTSSpacecraftActor::HandleAssistedLandingFailed(EJTSLandingValidationFailure Failure)
{
	if (FlightState != EJTSSpacecraftFlightState::LandingAssist)
	{
		return;
	}

	CancelLandingRequest(Failure);
	if (AJTSSpaceWorldManager* const SpaceWorldManager = AJTSSpaceWorldManager::FindSpaceWorldManager(this))
	{
		if (SpaceWorldManager->GetCurrentPlanet() == FlightPlanet.Get()
			&& SpaceWorldManager->GetCurrentTravelState() == EJTSSpaceTravelState::Landing)
		{
			SpaceWorldManager->SetTravelState(EJTSSpaceTravelState::Approach);
		}
	}

	UE_LOG(LogTemp, Warning, TEXT("Landing Assist cancelled: Spacecraft=%s Reason=%d"),
		*GetName(), static_cast<int32>(Failure));
}

FBox AJTSSpacecraftActor::GetResourceExclusionBounds() const
{
	if (IsValid(SpacecraftMesh) && SpacecraftMesh->IsRegistered())
	{
		const float BoundsScale = FMath::Max(FMath::Abs(SpacecraftMesh->BoundsScale), KINDA_SMALL_NUMBER);
		const FVector PhysicalExtent = SpacecraftMesh->Bounds.BoxExtent.GetAbs() / BoundsScale;
		return FBox(
			SpacecraftMesh->Bounds.Origin - PhysicalExtent,
			SpacecraftMesh->Bounds.Origin + PhysicalExtent);
	}

	return GetComponentsBoundingBox(true);
}

FVector AJTSSpacecraftActor::GetNavigationMarkerWorldLocation() const
{
	if (const AJTSPlanetAnchor* const Planet = GetGroundedPlanet())
	{
		FVector NavigationUp = Planet->GetRadialUpVector(GetActorLocation()).GetSafeNormal();
		if (NavigationUp.IsNearlyZero())
		{
			NavigationUp = FVector::UpVector;
		}

		if (IsValid(SpacecraftMesh) && SpacecraftMesh->IsRegistered())
		{
			FBox PhysicalLocalBounds(ForceInit);
			FJTSSurfaceVisualProjectionBounds VisualBounds;
			if (GetPhysicalSpacecraftMeshLocalBounds(PhysicalLocalBounds)
				&& JTSSurfacePlacementBounds::AccumulateVisualProjectionBounds(
					SpacecraftMesh,
					GetActorLocation(),
					NavigationUp,
					VisualBounds))
			{
				// HighestPoint is an extreme bounds corner. It is useful for collision clearance, but
				// using it as a HUD anchor makes a long or tilted hull's prompt appear at one side of
				// the ship. Keep the bounds center in the tangent plane and lift it to the same
				// local-surface top projection instead.
				const FVector VisualCenter = SpacecraftMesh->GetComponentTransform().TransformPosition(
					PhysicalLocalBounds.GetCenter());
				const float CenterProjection = FVector::DotProduct(VisualCenter - GetActorLocation(), NavigationUp);
				const float CenterToTopOffset = VisualBounds.HighestProjectionFromRoot - CenterProjection;
				return VisualCenter + NavigationUp * (CenterToTopOffset + NavigationMarkerHeightOffset);
			}
		}

		return GetActorLocation() + NavigationUp * NavigationMarkerHeightOffset;
	}

	// Earth and other non-planet contexts retain World-Z marker behavior.
	if (IsValid(SpacecraftMesh) && SpacecraftMesh->IsRegistered())
	{
		const float BoundsScale = FMath::Max(FMath::Abs(SpacecraftMesh->BoundsScale), KINDA_SMALL_NUMBER);
		const FVector PhysicalExtent = SpacecraftMesh->Bounds.BoxExtent.GetAbs() / BoundsScale;
		return SpacecraftMesh->Bounds.Origin + FVector(0.0f, 0.0f, PhysicalExtent.Z + NavigationMarkerHeightOffset);
	}

	const FBox ActorBounds = GetComponentsBoundingBox(true);
	return ActorBounds.IsValid
		? FVector(ActorBounds.GetCenter().X, ActorBounds.GetCenter().Y, ActorBounds.Max.Z + NavigationMarkerHeightOffset)
		: GetActorLocation() + FVector(0.0f, 0.0f, NavigationMarkerHeightOffset);
}

bool AJTSSpacecraftActor::CanInteract_Implementation(APawn* InteractingPawn) const
{
    if (const auto* H=FindComponentByClass<UJTSSpacecraftDurabilityComponent>(); H && H->bDisabled)
        return InteractingPawn && FVector::DistSquared(InteractingPawn->GetActorLocation(),GetActorLocation())<=FMath::Square(1800.f);
	if (!IsValid(InteractingPawn))
	{
		return false;
	}

	if (IsPlayerBoarded(InteractingPawn))
	{
		return CanDisembarkPlayer(InteractingPawn);
	}

	return (IsEarthCollectionActive() || IsSpaceWorldSurfaceActive())
		&& IsPawnInBoardingRange(InteractingPawn);
}

UPrimitiveComponent* AJTSSpacecraftActor::GetFlightCollisionComponent() const { return FlightCollision; }

bool AJTSSpacecraftActor::CanUseShipTerminal(APawn* InteractingPawn) const
{
    if (const auto* H=FindComponentByClass<UJTSSpacecraftDurabilityComponent>(); H && H->bDisabled) return false;
	return HasAuthority()
		&& IsSpaceWorldSurfaceActive()
		&& DockComponent->CanUseService(EJTSShipDockService::ShipTerminal, InteractingPawn);
}

FText AJTSSpacecraftActor::GetInteractionPrompt_Implementation(APawn* InteractingPawn) const
{
    if (const auto* H=FindComponentByClass<UJTSSpacecraftDurabilityComponent>(); H && H->bDisabled) return NSLOCTEXT("JTS","ReconstructShip","[E] 重构飞船（共享仓库及附近背包）");
	if (!CanInteract_Implementation(InteractingPawn))
	{
		return FText::GetEmpty();
	}

	if (!IsPlayerBoarded(InteractingPawn))
	{
		if (IsEarthCollectionActive())
		{
			return FText::FromString(TEXT("HOLD [R] BOARD"));
		}

		return FText::FromString(TEXT("HOLD [R] BOARD"));
	}

	return CanDisembarkPlayer(InteractingPawn)
		? FText::FromString(TEXT("[R] DISEMBARK"))
		: FText::GetEmpty();
}

bool AJTSSpacecraftActor::CanExecuteInteraction_Implementation(APawn* Pawn) const
{ const auto* H=FindComponentByClass<UJTSSpacecraftDurabilityComponent>(); return H && H->bDisabled && CanInteract_Implementation(Pawn); }
void AJTSSpacecraftActor::Interact_Implementation(APawn* InteractingPawn)
{
    if (auto* H=FindComponentByClass<UJTSSpacecraftDurabilityComponent>(); H && H->bDisabled) { H->Reconstruct(InteractingPawn); return; }
	// Earth exposes the ship as an interaction target solely so its hold-R boarding path and prompt
	// use the shared interaction validation. The supply screen remains a SpaceWorld-only feature.
	if (!CanUseShipTerminal(InteractingPawn))
	{
		return;
	}

	if (AJTSPlayerController* const PlayerController = Cast<AJTSPlayerController>(InteractingPawn->GetController()))
	{
		PlayerController->ClientOpenSpaceShop(this);
	}
}

int32 AJTSSpacecraftActor::GetResourceAmount(EJTSResourceType ResourceType) const
{
	const int32* const ResourceAmount = Storage.Find(ResourceType);
	return ResourceAmount != nullptr ? FMath::Max(0, *ResourceAmount) : 0;
}

int64 AJTSSpacecraftActor::GetResourceHalfUnits(EJTSResourceType ResourceType) const
{
	return int64(GetResourceAmount(ResourceType)) * 2 + FMath::Clamp(StorageHalfUnitRemainders.FindRef(ResourceType), 0, 1);
}

bool AJTSSpacecraftActor::ApplyMaterialDeltas(const TMap<EJTSResourceType, int64>& Deltas)
{
	if (!HasAuthority()) return false;
	for (const auto& Entry : Deltas)
	{
		if (!IsSupportedResourceType(Entry.Key) || Entry.Value < -int64(MAX_int32) * 2 - 1
			|| Entry.Value > int64(MAX_int32) * 2 + 1) return false;
		const int64 Result = GetResourceHalfUnits(Entry.Key) + Entry.Value;
		if (Result < 0 || Result > int64(MAX_int32) * 2 + 1) return false;
	}
	for (const auto& Entry : Deltas)
	{
		const int64 Result = GetResourceHalfUnits(Entry.Key) + Entry.Value;
		if (Result / 2) Storage.Add(Entry.Key, int32(Result / 2)); else Storage.Remove(Entry.Key);
		if (Result % 2) StorageHalfUnitRemainders.Add(Entry.Key, 1); else StorageHalfUnitRemainders.Remove(Entry.Key);
	}
	SyncReplicatedStorage();
	SavePersistentStorage();
	return true;
}

TArray<FJTSResourceAmount> AJTSSpacecraftActor::ExportStorageSnapshot() const
{
	TArray<FJTSResourceAmount> Result;
	for (uint8 I = 0; I <= uint8(EJTSResourceType::HighGradeAlloy); ++I)
	{
		const EJTSResourceType Type = EJTSResourceType(I);
		const int64 HalfUnits = GetResourceHalfUnits(Type);
		if (!HalfUnits) continue;
		FJTSResourceAmount& Entry = Result.AddDefaulted_GetRef();
		Entry.ResourceType = Type; Entry.Amount = int32(HalfUnits / 2); Entry.HalfUnitRemainder = int32(HalfUnits % 2);
	}
	return Result;
}

void AJTSSpacecraftActor::RestoreStorageSnapshot(const TArray<FJTSResourceAmount>& Snapshot)
{
	if (!HasAuthority()) return;
	Storage.Reset(); StorageHalfUnitRemainders.Reset();
	for (const FJTSResourceAmount& Entry : Snapshot)
	{
		if (!IsSupportedResourceType(Entry.ResourceType) || Entry.Amount < 0) continue;
		Storage.Add(Entry.ResourceType, Entry.Amount);
		StorageHalfUnitRemainders.Add(Entry.ResourceType, FMath::Clamp(Entry.HalfUnitRemainder, 0, 1));
	}
	SyncReplicatedStorage();
}

bool AJTSSpacecraftActor::HasResource(EJTSResourceType ResourceType, int32 ResourceAmount) const
{
	return IsSupportedResourceType(ResourceType)
		&& ResourceAmount > 0
		&& GetResourceAmount(ResourceType) >= ResourceAmount;
}

bool AJTSSpacecraftActor::TryConsumeResource(EJTSResourceType ResourceType, int32 ResourceAmount)
{
	TMap<EJTSResourceType, int32> ResourceAmounts;
	ResourceAmounts.Add(ResourceType, ResourceAmount);
	return TryConsumeResourceAmounts(ResourceAmounts);
}

bool AJTSSpacecraftActor::TryConsumeResourceAmounts(const TMap<EJTSResourceType, int32>& ResourceAmounts)
{
	if (!HasAuthority() || ResourceAmounts.IsEmpty())
	{
		return false;
	}

	for (const TPair<EJTSResourceType, int32>& Resource : ResourceAmounts)
	{
		if (!HasResource(Resource.Key, Resource.Value))
		{
			return false;
		}
	}

	for (const TPair<EJTSResourceType, int32>& Resource : ResourceAmounts)
	{
		int32* const StoredAmount = Storage.Find(Resource.Key);
		if (StoredAmount == nullptr)
		{
			return false;
		}

		*StoredAmount -= Resource.Value;
		if (*StoredAmount == 0)
		{
			Storage.Remove(Resource.Key);
		}
	}

	SyncReplicatedStorage();
	SavePersistentStorage();
	OnShipResourcesChanged.Broadcast(GetFuelCount(), GetWaterCount(), GetFoodCount());
	return true;
}

int32 AJTSSpacecraftActor::GetFuelCount() const
{
	return GetResourceAmount(EJTSResourceType::Fuel);
}

int32 AJTSSpacecraftActor::GetWaterCount() const
{
	return GetResourceAmount(EJTSResourceType::Water);
}

int32 AJTSSpacecraftActor::GetFoodCount() const
{
	return GetResourceAmount(EJTSResourceType::Food);
}

int32 AJTSSpacecraftActor::GetTotalResourceCount() const
{
	int32 TotalResourceCount = 0;
	for (const TPair<EJTSResourceType, int32>& Resource : Storage)
	{
		TotalResourceCount += FMath::Max(0, Resource.Value);
	}

	return TotalResourceCount;
}

bool AJTSSpacecraftActor::DepositResources(const TArray<EJTSResourceType>& Resources)
{
	if (Resources.IsEmpty())
	{
		return false;
	}

	TMap<EJTSResourceType, int32> ResourceAmounts;
	for (const EJTSResourceType ResourceType : Resources)
	{
		++ResourceAmounts.FindOrAdd(ResourceType);
	}

	return DepositResourceAmounts(ResourceAmounts);
}
bool AJTSSpacecraftActor::DepositResourceAmounts(const TMap<EJTSResourceType, int32>& ResourceAmounts)
{
	if (!HasAuthority() || ResourceAmounts.IsEmpty())
	{
		return false;
	}

	for (const TPair<EJTSResourceType, int32>& Resource : ResourceAmounts)
	{
		if (!IsSupportedResourceType(Resource.Key) || Resource.Value <= 0
			|| int64(GetResourceAmount(Resource.Key)) + Resource.Value > MAX_int32)
		{
			return false;
		}
	}

	for (const TPair<EJTSResourceType, int32>& Resource : ResourceAmounts)
	{
		Storage.FindOrAdd(Resource.Key) += Resource.Value;
		UE_LOG(LogTemp, Log, TEXT("Spacecraft Deposit: Type=%s Amount=%d"), GetResourceTypeName(Resource.Key), Resource.Value);
	}

	SyncReplicatedStorage();
	SavePersistentStorage();
	OnShipResourcesChanged.Broadcast(GetFuelCount(), GetWaterCount(), GetFoodCount());
	return true;
}

const TMap<EJTSResourceType, int32>& AJTSSpacecraftActor::GetStorage() const
{
	return Storage;
}

void AJTSSpacecraftActor::SyncReplicatedStorage()
{
	if (!HasAuthority()) return;
	ReplicatedStorage = ExportStorageSnapshot();
	OnRep_Storage();
}

void AJTSSpacecraftActor::RebuildStorageFromReplicatedArray()
{
	Storage.Reset();
	StorageHalfUnitRemainders.Reset();
	for (const FJTSResourceAmount& Entry : ReplicatedStorage)
	{
		if (IsSupportedResourceType(Entry.ResourceType) && Entry.Amount >= 0)
		{
			Storage.Add(Entry.ResourceType, Entry.Amount);
			StorageHalfUnitRemainders.Add(Entry.ResourceType, FMath::Clamp(Entry.HalfUnitRemainder, 0, 1));
		}
	}
}

void AJTSSpacecraftActor::OnRep_Storage()
{
	RebuildStorageFromReplicatedArray();
	OnShipResourcesChanged.Broadcast(GetFuelCount(), GetWaterCount(), GetFoodCount());
}

void AJTSSpacecraftActor::OnRep_Occupants()
{
	// Character attachment and its replicated BoardedSpacecraft property drive visual presentation.
	// This callback exists for UI/Blueprint observers of seat changes.
}

void AJTSSpacecraftActor::OnRep_FlightState()
{
	// FlightPlanet is replicated through this callback too. A planet handoff must not rebuild the
	// local view from a new reference Up; that can roll a level camera by 90 degrees in one frame.
	if (FlightState == EJTSSpacecraftFlightState::Landed || bIsGroundedOnPlanet)
	{
		bFlightCameraFrameInitialized = false;
	}
	if (FlightMovementComponent == nullptr)
	{
		return;
	}

	FlightMovementComponent->SetTargetPlanet(FlightPlanet);
	FlightMovementComponent->CaptureInertialReferenceUp(FlightInertialReferenceUp);
	if (FlightState == EJTSSpacecraftFlightState::Landed || bIsGroundedOnPlanet)
	{
		FlightMovementComponent->ClearInput();
		FlightMovementComponent->Deactivate();
	}
	else if (!FlightMovementComponent->IsActive())
	{
		FlightMovementComponent->Activate(true);
	}
}

bool AJTSSpacecraftActor::IsPlayerStateOccupying(const AJTSPlayerState* InPlayerState) const
{
	return InPlayerState != nullptr && Occupants.ContainsByPredicate([InPlayerState](const FJTSSpacecraftOccupantState& Occupant)
	{
		return Occupant.PlayerState == InPlayerState;
	});
}

AJTSCharacter* AJTSSpacecraftActor::FindBoardedCharacterForPlayerState(const AJTSPlayerState* InPlayerState) const
{
	if (InPlayerState == nullptr) return nullptr;
	const FJTSSpacecraftOccupantState* const Seat = Occupants.FindByPredicate(
		[InPlayerState](const FJTSSpacecraftOccupantState& Occupant) { return Occupant.PlayerState == InPlayerState; });
	return Seat != nullptr && IsValid(Seat->Character) && Seat->Character->GetBoardedSpacecraft() == this
		? Seat->Character.Get() : nullptr;
}

void AJTSSpacecraftActor::RemoveOccupant(const AJTSPlayerState* InPlayerState)
{
	if (!HasAuthority() || InPlayerState == nullptr) return;
	Occupants.RemoveAll([InPlayerState](const FJTSSpacecraftOccupantState& Occupant)
	{
		return Occupant.PlayerState == InPlayerState;
	});
}

void AJTSSpacecraftActor::SubmitFlightInput(bool bHeartbeat)
{
	const FJTSSpacecraftInputState& Previous = LastSubmittedFlightInput;
	if (!bHeartbeat && bHasSubmittedFlightInput
		&& FMath::IsNearlyEqual(LocalFlightInput.MoveForward, Previous.MoveForward)
		&& FMath::IsNearlyEqual(LocalFlightInput.MoveRight, Previous.MoveRight)
		&& FMath::IsNearlyEqual(LocalFlightInput.Lift, Previous.Lift)
		&& FMath::IsNearlyEqual(LocalFlightInput.Yaw, Previous.Yaw)
		&& FMath::IsNearlyEqual(LocalFlightInput.Pitch, Previous.Pitch)
		&& FMath::IsNearlyEqual(LocalFlightInput.Roll, Previous.Roll)
		&& LocalFlightInput.bDescentKeyHeld == Previous.bDescentKeyHeld
		&& LocalFlightInput.bTurnAround == Previous.bTurnAround
		&& LocalFlightInput.bBoosting == Previous.bBoosting
		&& LocalFlightInput.bBraking == Previous.bBraking
		&& LocalFlightInput.bFlightAssistEnabled == Previous.bFlightAssistEnabled
		&& FMath::IsNearlyEqual(LocalFlightInput.SpeedLimit, Previous.SpeedLimit))
	{
		return;
	}
	LastSubmittedFlightInput = LocalFlightInput;
	bHasSubmittedFlightInput = true;
	if (HasAuthority())
	{
		ApplyFlightInputOnServer(LocalFlightInput);
	}
	else
	{
		ServerSetFlightInput(LocalFlightInput);
	}
}

void AJTSSpacecraftActor::ApplyFlightInputOnServer(const FJTSSpacecraftInputState& InputState)
{
	if (!HasAuthority() || FlightMovementComponent == nullptr) return;
	if (InterferenceComponent->IsControllingFlight())
	{
		FlightMovementComponent->ClearInput();
		bAutomaticLandingDescentHeld = false;
		ReplicatedPresentationForward = ReplicatedPresentationLift = 0.0f;
		bReplicatedPresentationBoost = false;
		return;
	}
	auto SafeAxis = [](float Value)
	{
		return FMath::IsFinite(Value) ? FMath::Clamp(Value, -1.0f, 1.0f) : 0.0f;
	};
	LastFlightInputTimeSeconds = GetWorld() != nullptr ? GetWorld()->GetTimeSeconds() : 0.0;
    const float ClampedLift = SafeAxis(InputState.Lift);
    bAutomaticLandingDescentHeld = InputState.bDescentKeyHeld || ClampedLift <= -FMath::Clamp(AutomaticLandingDescentInputThreshold,0.05f,1.0f);
    if (!bAutomaticLandingDescentHeld) bAutomaticLandingBlockedUntilDescentReleased = false;
    if (FlightState == EJTSSpacecraftFlightState::LandingAssist || FlightState == EJTSSpacecraftFlightState::LandingRequest)
    {
        FlightMovementComponent->ClearInput();
        ReplicatedPresentationForward = ReplicatedPresentationLift = 0;
        bReplicatedPresentationBoost = false;
        return;
    }
	if (IsLanded())
	{
		bAutomaticLandingDescentHeld = false;
		bAutomaticLandingBlockedUntilDescentReleased = false;
		FlightMovementComponent->ClearInput();
		return;
	}
	const FVector2D MoveInput(
		SafeAxis(InputState.MoveRight),
		SafeAxis(InputState.MoveForward));
	FlightMovementComponent->SetMoveInput(MoveInput);
	FlightMovementComponent->SetVerticalInput(ClampedLift);
	FlightMovementComponent->SetSteeringInput(FVector2D(
		SafeAxis(InputState.Yaw),
		SafeAxis(InputState.Pitch)));
	FlightMovementComponent->SetRollInput(SafeAxis(InputState.Roll));
	// Retired driver shortcuts are fixed gameplay defaults, including for older or forged RPCs.
	FlightMovementComponent->SetFlightAssistEnabled(true);
	bReplicatedFlightAssistEnabled = true;
	FlightMovementComponent->SetSpeedLimit(1.0f);
	ReplicatedFlightSpeedLimit = 1.0f;
	FlightMovementComponent->SetTurnAround(InputState.bTurnAround);
	FlightMovementComponent->SetBoosting(InputState.bBoosting);
	FlightMovementComponent->SetBraking(false);
	ReplicatedPresentationForward = IsLanded()
		? 0.0f
		: FMath::Max(0.0f, SafeAxis(InputState.MoveForward));
	ReplicatedPresentationLift = IsLanded()
		? 0.0f
		: FMath::Max(0.0f, ClampedLift);
	bReplicatedPresentationBoost = !IsLanded() && InputState.bBoosting && ReplicatedPresentationForward > 0.05f;
}

void AJTSSpacecraftActor::ServerSetFlightInput_Implementation(const FJTSSpacecraftInputState& InputState)
{
	const APlayerController* const DriverController = Cast<APlayerController>(GetController());
	if (DriverController != nullptr && DriverController->GetPlayerState<AJTSPlayerState>() == DriverPlayerState)
	{
		ApplyFlightInputOnServer(InputState);
	}
}

void AJTSSpacecraftActor::ServerRequestSurfaceTakeoff_Implementation()
{
	const APlayerController* const DriverController = Cast<APlayerController>(GetController());
	if (!IsValid(DriverController) || DriverController->GetPlayerState<AJTSPlayerState>() != DriverPlayerState)
	{
		return;
	}

	if (FlightState == EJTSSpacecraftFlightState::LandingAssist)
	{
		AbortLandingAssist();
		return;
	}

	BeginSurfaceTakeoff();
}

void AJTSSpacecraftActor::ServerRequestDisembark_Implementation()
{
	APlayerController* const DriverController = Cast<APlayerController>(GetController());
	if (!IsValid(DriverController)
		|| DriverController->GetPlayerState<AJTSPlayerState>() != DriverPlayerState)
	{
		return;
	}

	TryDisembarkPlayerForController(DriverController);
}

void AJTSSpacecraftActor::ServerRelinquishDriverSeat_Implementation()
{
	APlayerController* const DriverController = Cast<APlayerController>(GetController());
	if (!HasAuthority()
		|| !IsValid(DriverController)
		|| DriverController->GetPlayerState<AJTSPlayerState>() != DriverPlayerState)
	{
		return;
	}

	AJTSCharacter* const DriverCharacter = FindBoardedCharacterForPlayerState(DriverPlayerState);
	for (FJTSSpacecraftOccupantState& Occupant : Occupants)
	{
		if (Occupant.PlayerState == DriverPlayerState)
		{
			Occupant.SeatRole = EJTSSpacecraftSeatRole::Passenger;
		}
	}

	DriverPlayerState = nullptr;
	BoardedPlayer = nullptr;
	LocalFlightInput = FJTSSpacecraftInputState();
	if (FlightMovementComponent != nullptr)
	{
		FlightMovementComponent->ClearInput();
	}
	DriverController->UnPossess();
	if (IsValid(DriverCharacter))
	{
		DriverController->Possess(DriverCharacter);
		if (AJTSPlayerController* const JTSPlayerController = Cast<AJTSPlayerController>(DriverController))
		{
			JTSPlayerController->SetSpacecraftCameraViewTarget(this);
		}
		else
		{
			DriverController->SetViewTarget(this);
		}
	}
	OnRep_Occupants();
	ForceNetUpdate();
}

bool AJTSSpacecraftActor::TryClaimDriverSeat(APlayerController* RequestingController)
{
	if (!HasAuthority() || !IsValid(RequestingController) || IsValid(DriverPlayerState))
	{
		return false;
	}

	AJTSPlayerState* const RequestingPlayerState = RequestingController->GetPlayerState<AJTSPlayerState>();
	AJTSCharacter* const RequestingCharacter = FindBoardedCharacterForPlayerState(RequestingPlayerState);
	if (!IsValid(RequestingPlayerState) || !IsValid(RequestingCharacter) || RequestingController->GetPawn() != RequestingCharacter)
	{
		return false;
	}

	FJTSSpacecraftOccupantState* const Seat = Occupants.FindByPredicate(
		[RequestingPlayerState](const FJTSSpacecraftOccupantState& Occupant)
		{
			return Occupant.PlayerState == RequestingPlayerState;
		});
	if (Seat == nullptr)
	{
		return false;
	}

	DriverPlayerState = RequestingPlayerState;
	Seat->SeatRole = EJTSSpacecraftSeatRole::Driver;
	BoardedPlayer = RequestingCharacter;
	RequestingController->Possess(this);
	if (GetController() != RequestingController)
	{
		DriverPlayerState = nullptr;
		Seat->SeatRole = EJTSSpacecraftSeatRole::Passenger;
		BoardedPlayer = nullptr;
		if (RequestingController->GetPawn() != RequestingCharacter)
		{
			RequestingController->Possess(RequestingCharacter);
		}
		return false;
	}

	if (AJTSPlayerController* const JTSPlayerController = Cast<AJTSPlayerController>(RequestingController))
	{
		JTSPlayerController->SetSpacecraftCameraViewTarget(this);
	}
	OnRep_Occupants();
	ForceNetUpdate();
	return true;
}

void AJTSSpacecraftActor::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AJTSSpacecraftActor, ReplicatedStorage);
	DOREPLIFETIME(AJTSSpacecraftActor, Occupants);
	DOREPLIFETIME(AJTSSpacecraftActor, DriverPlayerState);
	DOREPLIFETIME(AJTSSpacecraftActor, GroundedPlanet);
	DOREPLIFETIME(AJTSSpacecraftActor, bIsGroundedOnPlanet);
	DOREPLIFETIME(AJTSSpacecraftActor, FlightPlanet);
	DOREPLIFETIME(AJTSSpacecraftActor, FlightInertialReferenceUp);
	DOREPLIFETIME(AJTSSpacecraftActor, ActiveLandingSite);
	DOREPLIFETIME(AJTSSpacecraftActor, FlightState);
	DOREPLIFETIME(AJTSSpacecraftActor, LastLandingFailure);
	DOREPLIFETIME(AJTSSpacecraftActor, LandingAssistPhase);
	DOREPLIFETIME(AJTSSpacecraftActor, ReplicatedPresentationForward);
	DOREPLIFETIME(AJTSSpacecraftActor, ReplicatedPresentationLift);
	DOREPLIFETIME(AJTSSpacecraftActor, bReplicatedPresentationBoost);
	DOREPLIFETIME(AJTSSpacecraftActor, bReplicatedFlightAssistEnabled);
	DOREPLIFETIME(AJTSSpacecraftActor, ReplicatedFlightSpeedLimit);
	DOREPLIFETIME(AJTSSpacecraftActor, bHeadlightsRequested);
}

void AJTSSpacecraftActor::RestoreStorageFromExpedition(const TMap<EJTSResourceType, int32>& NewStorage)
{
	if (!HasAuthority())
	{
		return;
	}
	Storage.Reset();
	StorageHalfUnitRemainders.Reset();
	for (const TPair<EJTSResourceType, int32>& Entry : NewStorage)
	{
		if (IsSupportedResourceType(Entry.Key) && Entry.Value > 0)
		{
			Storage.Add(Entry.Key, Entry.Value);
		}
	}
	SyncReplicatedStorage();
	OnShipResourcesChanged.Broadcast(GetFuelCount(), GetWaterCount(), GetFoodCount());
}

bool AJTSSpacecraftActor::IsEarthCollectionActive() const
{
	UWorld* const World = GetWorld();
	const AJTSGameState* const JTSGameState = World != nullptr ? World->GetGameState<AJTSGameState>() : nullptr;
	return IsValid(JTSGameState) && JTSGameState->IsEarthCollectionActive();
}

bool AJTSSpacecraftActor::IsMoonExplorationActive() const
{
	UWorld* const World = GetWorld();
	const AJTSGameState* const JTSGameState = World != nullptr ? World->GetGameState<AJTSGameState>() : nullptr;
	return IsValid(JTSGameState) && JTSGameState->IsMoonExploration();
}

bool AJTSSpacecraftActor::IsSpaceWorldSurfaceActive() const
{
	const AJTSSpaceWorldManager* const Manager = AJTSSpaceWorldManager::FindSpaceWorldManager(this);
	return IsValid(Manager) && Manager->IsSurfaceGameplayReady();
}

bool AJTSSpacecraftActor::IsSpaceWorldRuntimeActive() const
{
	return IsValid(AJTSSpaceWorldManager::FindSpaceWorldManager(this));
}

bool AJTSSpacecraftActor::IsMoonSurfaceRuntimeActive() const
{
	if (const AJTSMoonSurfaceController* const SurfaceController = AJTSMoonSurfaceController::FindMoonSurfaceController(this))
	{
		return SurfaceController->OwnsSurfaceActor(this);
	}

	return false;
}

bool AJTSSpacecraftActor::DepositPlayerResources(AJTSCharacter* Player)
{
	if (!IsValid(Player))
	{
		return false;
	}
	// Rock and Ore enter the ship wallet immediately on overlap. There is deliberately no separate
	// deposit interaction: gathering near the craft is enough to fund the shared supply screen.
	if (IsSpaceWorldRuntimeActive())
	{
		return TryDepositPlayerMaterials(Player);
	}

	UJTSCarryComponent* const CarryComponent = Player->FindComponentByClass<UJTSCarryComponent>();
	if (!IsValid(CarryComponent))
	{
		return false;
	}

	TMap<EJTSResourceType, int32> ResourcesToDeposit;
	if (!CarryComponent->TryTakeAllResources(ResourcesToDeposit) || ResourcesToDeposit.IsEmpty())
	{
		return false;
	}

	TMap<EJTSResourceType, int32> ShipResourceAmounts;
	for (const TPair<EJTSResourceType, int32>& Resource : ResourcesToDeposit)
	{
		ShipResourceAmounts.FindOrAdd(Resource.Key) += Resource.Value;
	}

	if (!DepositResourceAmounts(ShipResourceAmounts))
	{
		for (const TPair<EJTSResourceType, int32>& Resource : ResourcesToDeposit)
		{
			CarryComponent->TryAddResources(Resource.Key, Resource.Value);
		}
		return false;
	}

	return true;
}

bool AJTSSpacecraftActor::TryDepositPlayerMaterials(AJTSCharacter* Player)
{
	if(!HasAuthority() || !IsValid(Player) || !IsPawnInBoardingRange(Player)) return false;
	auto* Inventory=Player->GetInventoryComponent(); if(!Inventory) return false;
	TArray<FJTSItemInstance> Removed; TMap<EJTSResourceType,int32> Materials;
	const auto Slots=Inventory->GetItemSlots();
	for(int32 Index=0;Index<Slots.Num();++Index)
	{
		const auto& Item=Slots[Index]; EJTSResourceType Resource;
		if(Item.IsEmpty() || !UJTSDiscoveryComponent::IsKnown(this,Item)
			|| !UJTSItemDefinitionLibrary::TryGetResourceType(Item.ItemId,Resource)
			|| (Resource!=EJTSResourceType::Rock && Resource!=EJTSResourceType::Ore && Resource!=EJTSResourceType::Crystal
				&& Resource!=EJTSResourceType::InorganicCarbon && Resource!=EJTSResourceType::MoonAntCorpse)) continue;
		FJTSItemInstance Extracted;
		if(Inventory->TryExtractItemAtSlot(Index,Item.InstanceId,Extracted))
		{ Removed.Add(Extracted); Materials.FindOrAdd(Resource)+=Extracted.StackCount; }
	}
	if(Removed.IsEmpty()) return false;
	if(DepositResourceAmounts(Materials)) return true;
	// Keep exact sample provenance/identity if storage refuses the transaction.
	for(const auto& Item:Removed) { int32 Remaining=0; Inventory->TryAddItem(Item,Remaining); }
	return false;
}

bool AJTSSpacecraftActor::BuildShopCosts(EJTSItemId ItemId, TMap<EJTSResourceType, int32>& OutCosts) const
{
	OutCosts.Reset();
	const UJTSItemDefinition* const Definition = UJTSItemDefinitionLibrary::GetItemDefinition(this, ItemId);
	if (!IsValid(Definition) || !Definition->IsShopPurchasable())
	{
		return false;
	}

	for (const FJTSItemCost& Cost : Definition->ShopCosts)
	{
		if (Cost.Amount > 0)
		{
			OutCosts.FindOrAdd(Cost.ResourceType) += Cost.Amount;
		}
	}
	return !OutCosts.IsEmpty();
}

bool AJTSSpacecraftActor::DeliverShopPurchase(AJTSCharacter* Player, const FJTSItemInstance& Item)
{
	if (!IsValid(Player) || Item.IsEmpty())
	{
		return false;
	}

	const UJTSItemDefinition* const Definition = UJTSItemDefinitionLibrary::GetItemDefinition(this, Item.ItemId);
	if (!IsValid(Definition))
	{
		return false;
	}

	AJTSPlayerState* const BuyerState = Player->GetPlayerState<AJTSPlayerState>();
	return IsValid(BuyerState) && BuyerState->TryStorePurchasedItem(Item);
}

void AJTSSpacecraftActor::DepositResourcesFromOverlappingPlayers()
{
	if (!HasAuthority() || !IsValid(BoardingTrigger))
	{
		return;
	}

	TArray<AActor*> OverlappingActors;
	BoardingTrigger->GetOverlappingActors(OverlappingActors, AJTSCharacter::StaticClass());
	for (AActor* const OverlappingActor : OverlappingActors)
	{
		AJTSCharacter* const OverlappingCharacter = Cast<AJTSCharacter>(OverlappingActor);
		if (!IsValid(OverlappingCharacter))
		{
			continue;
		}

		NearbyPlayer = OverlappingCharacter;
		DepositPlayerResources(OverlappingCharacter);
		OverlappingCharacter->NotifySpacecraftEntered(this);
	}
}

void AJTSSpacecraftActor::ReconcileInitialBoardingOverlaps()
{
	DepositResourcesFromOverlappingPlayers();
}

void AJTSSpacecraftActor::RestorePersistentStorage()
{
	UWorld* const World = GetWorld();
	if (!HasAuthority() || World == nullptr || World->GetGameInstance() == nullptr || (!IsSpaceWorldRuntimeActive() && !IsMoonSurfaceRuntimeActive()))
	{
		return;
	}

	if (!bPersistedStorageRestoreAttempted)
	{
		bPersistedStorageRestoreAttempted = true;
		if (UJTSExpeditionSubsystem* const Expedition = World->GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>())
		{
			Expedition->RestoreSpacecraft(this);
			UE_LOG(
				LogTemp,
				Log,
				TEXT("JumpToSpace Persistent Spacecraft Storage Restored: Fuel=%d Water=%.1f Food=%.1f Rock=%d Ore=%d Organic=%d"),
				GetResourceAmount(EJTSResourceType::Fuel),
				static_cast<float>(GetResourceAmount(EJTSResourceType::Water)),
				static_cast<float>(GetResourceAmount(EJTSResourceType::Food)),
				GetResourceAmount(EJTSResourceType::Rock),
				GetResourceAmount(EJTSResourceType::Ore),
				GetResourceAmount(EJTSResourceType::Organic));
		}
	}

}

void AJTSSpacecraftActor::RestoreStorageForMoonTravel()
{
	RestorePersistentStorage();
}

void AJTSSpacecraftActor::SavePersistentStorage() const
{
	UWorld* const World = GetWorld();
	if (!HasAuthority() || World == nullptr || World->GetGameInstance() == nullptr || (!IsSpaceWorldRuntimeActive() && !IsMoonSurfaceRuntimeActive()))
	{
		return;
	}

	if (UJTSExpeditionSubsystem* const Expedition = World->GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>())
	{
		Expedition->CaptureSpacecraftState(this);
		Expedition->RequestSave();
	}
}

void AJTSSpacecraftActor::HandleGameplayPhaseChanged(EJTSGameplayPhase NewGameplayPhase)
{
	if (NewGameplayPhase == EJTSGameplayPhase::EarthCollection
		|| NewGameplayPhase == EJTSGameplayPhase::MoonExploration)
	{
		DepositResourcesFromOverlappingPlayers();
	}
}

void AJTSSpacecraftActor::HandleBoardingTriggerBeginOverlap(
	UPrimitiveComponent* OverlappedComponent,
	AActor* OtherActor,
	UPrimitiveComponent* OtherComp,
	int32 OtherBodyIndex,
	bool bFromSweep,
	const FHitResult& SweepResult)
{
	if (!HasAuthority())
	{
		return;
	}
	AJTSCharacter* const OverlappingCharacter = Cast<AJTSCharacter>(OtherActor);
	if (!IsValid(OverlappingCharacter))
	{
		return;
	}

	UE_LOG(LogTemp, Log, TEXT("Spacecraft BoardingTrigger Enter Player=%s"), *OverlappingCharacter->GetName());

	NearbyPlayer = OverlappingCharacter;
	DepositPlayerResources(OverlappingCharacter);
	OverlappingCharacter->NotifySpacecraftEntered(this);
}

void AJTSSpacecraftActor::HandleBoardingTriggerEndOverlap(
	UPrimitiveComponent* OverlappedComponent,
	AActor* OtherActor,
	UPrimitiveComponent* OtherComp,
	int32 OtherBodyIndex)
{
	if (!HasAuthority())
	{
		return;
	}
	AJTSCharacter* const OverlappingCharacter = Cast<AJTSCharacter>(OtherActor);
	if (!IsValid(OverlappingCharacter) || NearbyPlayer.Get() != OverlappingCharacter)
	{
		return;
	}

	NearbyPlayer = nullptr;
	OverlappingCharacter->NotifySpacecraftExited(this);
}

bool AJTSSpacecraftActor::TryUpgradeLockerWeapon(AJTSCharacter* Player, int32 SlotIndex, FGuid ExpectedToken)
{
	AJTSPlayerState* const State = IsValid(Player) ? Player->GetPlayerState<AJTSPlayerState>() : nullptr;
	if (!HasAuthority() || !IsValid(State) || !DockComponent->CanUseService(EJTSShipDockService::WeaponModification, Player)) return false;
	const FJTSShipLockerSlot Slot = State->GetShipLockerSlot(SlotIndex);
	const UJTSItemDefinition* const Definition = UJTSItemDefinitionLibrary::GetItemDefinition(this, Slot.StandardItem.ItemId);
	TArray<FJTSItemCost> Cost;
	if (!ExpectedToken.IsValid() || Slot.SlotToken != ExpectedToken || Slot.bPendingStellarReveal || Slot.StandardItem.IsEmpty()
		|| !FJTSWeaponProgression::IsUpgradeable(Slot.StandardItem.ItemId)
		|| !FJTSWeaponProgression::GetUpgradeCost(Definition, Slot.StandardItem.WeaponBodyLevel, Cost)) return false;
	TMap<EJTSResourceType, int32> Charges;
	for (const FJTSItemCost& Entry : Cost) Charges.FindOrAdd(Entry.ResourceType) += Entry.Amount;
	for (const TPair<EJTSResourceType, int32>& Charge : Charges)
	{
		if (!HasResource(Charge.Key, Charge.Value)) return false;
	}
	// Every precondition was checked above, so raising the level after the charge cannot fail on a valid slot.
	return TryConsumeResourceAmounts(Charges) && State->TryRaiseWeaponBodyLevel(SlotIndex, ExpectedToken);
}
