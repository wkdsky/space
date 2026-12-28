#include "space/Player/JTSCharacter.h"
#include "HAL/IConsoleManager.h"
#include "space/Planets/Mars/EcoBase/JTSMarsMixFocusController.h"
#include "space/Planets/Mars/EcoBase/JTSMarsEcoStation.h"
#include "space/Components/JTSInteriorStateComponent.h"
// Copyright Epic Games, Inc. All Rights Reserved.

#include "JTSCharacter.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequenceBase.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "CollisionShape.h"
#include "CollisionQueryParams.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "InputCoreTypes.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "Math/BoxSphereBounds.h"
#include "Math/RotationMatrix.h"
#include "Net/UnrealNetwork.h"
#include "space/Components/JTSCarryComponent.h"
#include "space/Components/JTSCharacterVitalsComponent.h"
#include "space/Components/JTSCharacterVitalsVisualComponent.h"
#include "space/Components/JTSCombatFacingComponent.h"
#include "space/Components/JTSHandScannerComponent.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Components/JTSMeleeComponent.h"
#include "space/Components/JTSMiningStrikeComponent.h"
#include "space/Components/JTSPlanetGravityComponent.h"
#include "space/Components/JTSRangedWeaponComponent.h"
#include "space/Components/JTSStellarWeaponComponent.h"
#include "space/Components/JTSStellarAbilityComponent.h"
#include "space/Components/JTSStellarSupportComponent.h"
#include "space/Components/JTSStaminaComponent.h"
#include "space/Components/JTSWallClimbComponent.h"
#if !UE_BUILD_SHIPPING
#include "Components/PointLightComponent.h"
#endif
#include "space/Components/JTSWeaponVisualComponent.h"
#include "space/Animation/JTSAnimInstance.h"
#include "space/Interaction/InteractionComponent.h"
#include "space/Items/JTSItemTypes.h"
#include "space/Modes/JTSSpaceWorldGameMode.h"
#include "space/Player/JTSPlayerController.h"
#include "space/Player/JTSPlayerState.h"
#include "space/Ships/JTSSpacecraftActor.h"
#include "space/Systems/JTSMarsPerceptionSubsystem.h"
#include "space/Planets/Mars/JTSMarsB3Devices.h"
#include "space/Planets/Mars/JTSMarsBioDevices.h"
#include "space/World/Facility/JTSInteriorZone.h"
#include "space/World/Facility/JTSPhysicalElevator.h"
#include "space/World/JTSPlanetAnchor.h"
#include "space/Components/JTSAvatarAppearanceComponent.h"
#include "space/Systems/JTSLocalProfileSubsystem.h"
#include "space/UI/JTSCommunicatorScreen.h"
#include "EngineUtils.h"
#include "space/Items/JTSItemDefinition.h"
#include "space/Items/JTSItemDefinitionLibrary.h"
#include "space/World/JTSSpaceWorldManager.h"
#include "UObject/ConstructorHelpers.h"
#include "space/Player/JTSCharacterMovementComponent.h"
#include "space/Planets/Mars/JTSMarsB4Devices.h"

AJTSCharacter::AJTSCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UJTSCharacterMovementComponent>(ACharacter::CharacterMovementComponentName))
{
	CreateDefaultSubobject<UJTSInteriorStateComponent>(TEXT("InteriorState"));
	PrimaryActorTick.bCanEverTick = true;
	AvatarAppearance = CreateDefaultSubobject<UJTSAvatarAppearanceComponent>(TEXT("AvatarAppearance"));

	GetCapsuleComponent()->InitCapsuleSize(42.0f, 96.0f);

	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	UCharacterMovementComponent* MovementComponent = GetCharacterMovement();
	MovementComponent->bOrientRotationToMovement = true;
	MovementComponent->RotationRate = FRotator(0.0f, 540.0f, 0.0f);
	MovementComponent->JumpZVelocity = UJTSCharacterMovementComponent::JumpTakeoffSpeed;
	MovementComponent->AirControl = 0.55f;
	MovementComponent->AirControlBoostMultiplier = 1.5f;
	MovementComponent->AirControlBoostVelocityThreshold = 150.0f;
	MovementComponent->BrakingDecelerationFalling = 500.0f;
	JumpMaxHoldTime = 0.f;
	MovementComponent->MaxWalkSpeed = WalkingSpeed;
	MovementComponent->MinAnalogWalkSpeed = 20.0f;
	MovementComponent->BrakingDecelerationWalking = 2000.0f;
	MovementComponent->GravityScale = 1.0f;
	ApplySurfaceMovementSettings();

	CreateDefaultSubobject<UJTSMarsMixFocusController>(TEXT("EcoFocus"));
	InteractionComponent = CreateDefaultSubobject<UInteractionComponent>(TEXT("InteractionComponent"));
	InventoryComponent = CreateDefaultSubobject<UJTSInventoryComponent>(TEXT("InventoryComponent"));
	CarryComponent = CreateDefaultSubobject<UJTSCarryComponent>(TEXT("CarryComponent"));
	HealthComponent = CreateDefaultSubobject<UJTSHealthComponent>(TEXT("HealthComponent"));
	VitalsComponent = CreateDefaultSubobject<UJTSCharacterVitalsComponent>(TEXT("VitalsComponent"));
	VitalsVisual = CreateDefaultSubobject<UJTSCharacterVitalsVisualComponent>(TEXT("VitalsVisual"));
	StaminaComponent = CreateDefaultSubobject<UJTSStaminaComponent>(TEXT("StaminaComponent"));
	MeleeComponent = CreateDefaultSubobject<UJTSMeleeComponent>(TEXT("MeleeComponent"));
	CreateDefaultSubobject<UJTSCombatFacingComponent>(TEXT("CombatFacing"));
	MiningStrikeComponent = CreateDefaultSubobject<UJTSMiningStrikeComponent>(TEXT("MiningStrike"));
	RangedWeaponComponent = CreateDefaultSubobject<UJTSRangedWeaponComponent>(TEXT("RangedWeaponComponent"));
	StellarWeaponComponent = CreateDefaultSubobject<UJTSStellarWeaponComponent>(TEXT("StellarWeaponComponent"));
	CreateDefaultSubobject<UJTSStellarAbilityComponent>(TEXT("StellarAbilities"));
	CreateDefaultSubobject<UJTSStellarSupportComponent>(TEXT("StellarSupport"));
	WeaponVisualComponent = CreateDefaultSubobject<UJTSWeaponVisualComponent>(TEXT("WeaponVisualComponent"));
	HandScanner = CreateDefaultSubobject<UJTSHandScannerComponent>(TEXT("HandScanner"));
	HandScanner->AddTickPrerequisiteComponent(WeaponVisualComponent);
	WallClimbComponent = CreateDefaultSubobject<UJTSWallClimbComponent>(TEXT("WallClimbComponent"));
	PlanetGravityComponent = CreateDefaultSubobject<UJTSPlanetGravityComponent>(TEXT("PlanetGravityComponent"));
	MovementComponent->AddTickPrerequisiteComponent(PlanetGravityComponent);

	CameraPivot = CreateDefaultSubobject<USceneComponent>(TEXT("CameraPivot"));
	CameraPivot->SetupAttachment(GetCapsuleComponent());
	CameraPivot->SetRelativeLocation(FVector(0.0f, 0.0f, CameraPivotHeight));

	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(CameraPivot);
	CameraBoom->TargetArmLength = ThirdPersonArmLength;
	CameraBoom->SocketOffset = FVector(ThirdPersonShoulderOffset.X, ThirdPersonShoulderOffset.Y, 0.0f);
	CameraBoom->bUsePawnControlRotation = true;
	CameraBoom->bDoCollisionTest = true;
	CameraBoom->bEnableCameraLag = false;
	CameraBoom->bEnableCameraRotationLag = false;

	FollowCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
	FollowCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
    StowedCommunicator=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("StowedCommunicator"));
    StowedCommunicator->SetupAttachment(GetMesh(), TEXT("CommunicatorClip"));
    StowedCommunicator->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    StowedCommunicator->SetGenerateOverlapEvents(false);
    StowedCommunicator->SetVisibility(false);
    CommunicatorBody=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CommunicatorBody"));
    CommunicatorBody->SetupAttachment(GetRootComponent());
    CommunicatorBody->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    CommunicatorBody->SetCastShadow(false);
    CommunicatorBody->SetVisibility(false);
    CommunicatorScreen=CreateDefaultSubobject<UJTSCommunicatorDisplay>(TEXT("CommunicatorScreen"));
    CommunicatorScreen->SetupAttachment(CommunicatorBody);
    CommunicatorScreen->SetVisibility(false);
    CommunicatorPointer=CreateDefaultSubobject<UJTSCommunicatorPointer>(TEXT("CommunicatorPointer"));
    CommunicatorPointer->SetupAttachment(FollowCamera);
    CommunicatorPointer->InteractionSource=EWidgetInteractionSource::Custom;
    CommunicatorPointer->SetAutoActivate(false);
	FollowCamera->bUsePawnControlRotation = false;
	// Auto exposure was the smear: it brightened the whole frame for the lamp,
	// then took a second to darken again after the beam moved, so the old
	// patch stayed grey. Manual exposure holds one brightness.
	FollowCamera->PostProcessBlendWeight = 1.0f;
	FollowCamera->PostProcessSettings.bOverride_AutoExposureMethod = true;
	FollowCamera->PostProcessSettings.AutoExposureMethod = EAutoExposureMethod::AEM_Manual;
	FollowCamera->PostProcessSettings.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
	FollowCamera->PostProcessSettings.AutoExposureApplyPhysicalCameraExposure = false;
	FollowCamera->PostProcessSettings.bOverride_AutoExposureBias = true;
	FollowCamera->PostProcessSettings.AutoExposureBias = 0.0f;
	FollowCamera->PostProcessSettings.bOverride_MotionBlurAmount = true;
	FollowCamera->PostProcessSettings.MotionBlurAmount = 0.0f;
	FollowCamera->PostProcessSettings.bOverride_MotionBlurMax = true;
	FollowCamera->PostProcessSettings.MotionBlurMax = 0.0f;
	FollowCamera->PostProcessSettings.bOverride_BloomIntensity = true;
	FollowCamera->PostProcessSettings.BloomIntensity = 0.0f;
	FollowCamera->PostProcessSettings.bOverride_LensFlareIntensity = true;
	FollowCamera->PostProcessSettings.LensFlareIntensity = 0.0f;
	FollowCamera->PostProcessSettings.bOverride_SceneFringeIntensity = true;
	FollowCamera->PostProcessSettings.SceneFringeIntensity = 0.0f;
	// Local exposure was still lifting the patch the beam just left, which
	// reads as a ghost that fades a moment later. The beam edge is the falloff.
	FollowCamera->PostProcessSettings.bOverride_LocalExposureHighlightContrastScale = true;
	FollowCamera->PostProcessSettings.LocalExposureHighlightContrastScale = 1.0f;
	FollowCamera->PostProcessSettings.bOverride_LocalExposureShadowContrastScale = true;
	FollowCamera->PostProcessSettings.LocalExposureShadowContrastScale = 1.0f;
	FollowCamera->PostProcessSettings.bOverride_LocalExposureDetailStrength = true;
	FollowCamera->PostProcessSettings.LocalExposureDetailStrength = 1.0f;

	DebugVisual = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DebugVisual"));
	DebugVisual->SetupAttachment(GetCapsuleComponent());
	DebugVisual->SetRelativeLocation(FVector(0.0f, 0.0f, -16.0f));
	DebugVisual->SetRelativeScale3D(FVector(0.55f, 0.45f, 1.6f));
	DebugVisual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	DebugVisual->SetGenerateOverlapEvents(false);
	DebugVisual->SetCanEverAffectNavigation(false);

#if !UE_BUILD_SHIPPING
	DebugBodyLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("DebugBodyLight"));
	DebugBodyLight->SetupAttachment(GetCapsuleComponent());
	DebugBodyLight->SetRelativeLocation(FVector(0.0f, 0.0f, 25.0f));
	DebugBodyLight->SetLightColor(FLinearColor(0.72f, 0.84f, 1.0f));
	DebugBodyLight->SetIntensity(300.0f);
	DebugBodyLight->SetAttenuationRadius(260.0f);
	DebugBodyLight->SetCastShadows(false);
	DebugBodyLight->SetIndirectLightingIntensity(0.0f);
	DebugBodyLight->SetVolumetricScatteringIntensity(0.0f);
	DebugBodyLight->SetSpecularScale(0.0f);
	DebugBodyLight->SetVisibility(false);
#endif

	static ConstructorHelpers::FObjectFinder<UStaticMesh> DebugMeshAsset(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (DebugMeshAsset.Succeeded())
	{
		DebugVisual->SetStaticMesh(DebugMeshAsset.Object);
	}
}

UJTSCarryComponent* AJTSCharacter::GetCarryComponent() const
{
	return CarryComponent.Get();
}

UJTSInventoryComponent* AJTSCharacter::GetInventoryComponent() const
{
	return InventoryComponent.Get();
}

UJTSHealthComponent* AJTSCharacter::GetHealthComponent() const
{
	return HealthComponent.Get();
}

UJTSStaminaComponent* AJTSCharacter::GetStaminaComponent() const
{
	return StaminaComponent.Get();
}

void AJTSCharacter::RefreshClimbEquipmentPresentation()
{
	const auto* Movement = Cast<UJTSCharacterMovementComponent>(GetCharacterMovement());
	const bool bClimbing = (IsValid(WallClimbComponent) && WallClimbComponent->IsClimbing())
		|| (Movement && (Movement->IsPoolSwimming() || Movement->IsPoolClimbing()));
	const UJTSAnimInstance* const Pose = IsValid(GetMesh())
		? Cast<UJTSAnimInstance>(GetMesh()->GetAnimInstance()) : nullptr;
	const bool bStowForPose = bClimbing || (IsValid(ActiveWindrowTurner) && ActiveWindrowTurner->bRideable)
		|| (IsValid(Pose) && (Pose->IsClimbPoseActive() || Pose->IsWaterPoseActive()));
	if (bClimbing)
	{
		TurnShuffleAlpha = 0.0f;
		TurnVelocityDegreesPerSecond = 0.0f;
		AimCameraAlpha = 0.0f;
		if (IsValid(RangedWeaponComponent)) RangedWeaponComponent->CancelForClimb();
		if (IsValid(MeleeComponent))
		{
			if ((HasAuthority() || IsLocallyControlled()) && MeleeComponent->IsAttackInputHeld())
			{
				MeleeComponent->AttackReleased();
			}
			MeleeComponent->StopAttack();
		}
	}
	if (UJTSWeaponVisualComponent* Visual = FindComponentByClass<UJTSWeaponVisualComponent>())
	{
		Visual->SetClimbStowed(bStowForPose);
	}
	bWasClimbPoseStowed = bStowForPose;
	if (bClimbing) UpdateAimCamera(0.0f);
}

bool AJTSCharacter::IsFirstPersonView() const
{
	return bFirstPersonView;
}

void AJTSCharacter::AdjustThirdPersonCameraDistance(float ScrollAmount)
{
	if (bFirstPersonView || CameraBoom == nullptr || FMath::IsNearlyZero(ScrollAmount))
	{
		return;
	}

	InitializeThirdPersonCameraDistance();
	const float MinimumArmLength = FMath::Min(ThirdPersonCameraMinArmLength, ThirdPersonCameraMaxArmLength);
	const float MaximumArmLength = FMath::Max(ThirdPersonCameraMinArmLength, ThirdPersonCameraMaxArmLength);
	CurrentThirdPersonCameraArmLength = FMath::Clamp(
		CurrentThirdPersonCameraArmLength - ScrollAmount * FMath::Max(1.0f, ThirdPersonCameraZoomStep),
		MinimumArmLength,
		MaximumArmLength);
	CameraBoom->TargetArmLength = CurrentThirdPersonCameraArmLength;
}

void AJTSCharacter::SetGameplayPlanet(AJTSPlanetAnchor* InPlanetAnchor)
{
	if (GameplayPlanet.Get() != InPlanetAnchor)
	{
		GameplayPlanet = InPlanetAnchor;
		bPlanetFrameInitialized = false;
		bPlanetCameraFrameInitialized = false;
		PlanetCameraPitch = 0.0f;
	}

	if (IsValid(PlanetGravityComponent))
	{
		PlanetGravityComponent->SetPlanetAnchor(InPlanetAnchor);
	}
}

void AJTSCharacter::ApplySurfaceMovementSettings()
{
	if (UCharacterMovementComponent* const MovementComponent = GetCharacterMovement())
	{
		MovementComponent->SetWalkableFloorAngle(FMath::Clamp(MaxWalkableSlopeDegrees, 0.0f, 89.0f));
	}
}

void AJTSCharacter::ApplyProgressionMovementSpeed()
{
	if (UCharacterMovementComponent* const MovementComponent = GetCharacterMovement())
	{
		const float BaseSpeed = CanSprintNow() ? GetSprintSpeedLimit() : GetWalkSpeedLimit();
		const float NewSpeed = BaseSpeed * UJTSMarsPerceptionSubsystem::GetSubmergedSpeedMultiplier(this);
		if (!FMath::IsNearlyEqual(MovementComponent->MaxWalkSpeed, NewSpeed)) MovementComponent->MaxWalkSpeed = NewSpeed;
	}
}

bool AJTSCharacter::CanSprintNow() const
{
	return bSprintInputActive && !ActiveWindrowTurner && !IsBoarded() && !IsWindCarried()
		&& StaminaComponent->CanSprint() && !WallClimbComponent->IsClimbing();
}

bool AJTSCharacter::IsActivelySprinting() const
{
	const auto* Movement = GetCharacterMovement();
	return CanSprintNow() && (Movement->IsMovingOnGround() || IsSupportedByFloor())
		&& FVector::VectorPlaneProject(Movement->Velocity, Movement->GetGravityDirection()).SizeSquared() > FMath::Square(30.0f);
}

AJTSPlanetAnchor* AJTSCharacter::GetGameplayPlanet() const
{
	return GameplayPlanet.Get();
}

AJTSPlayerState* AJTSCharacter::GetProgressionPlayerState() const
{
	if (auto* State = GetPlayerState<AJTSPlayerState>()) return State;
	if (const auto* Ship = GetBoardedSpacecraft())
	{
		for (const auto& Occupant : Ship->GetOccupants())
		{
			if (Occupant.Character == this) return Occupant.PlayerState;
		}
	}
	return nullptr;
}

FVector AJTSCharacter::GetPawnViewLocation() const
{
	const AJTSPlanetAnchor* Planet = GameplayPlanet.Get();
	return IsValid(Planet) && IsPlanetGravityEnabled()
		? GetActorLocation() + GetDesiredPlanetUp() * BaseEyeHeight
		: Super::GetPawnViewLocation();
}

void AJTSCharacter::InitializePlanetFrame()
{
	AJTSPlanetAnchor* const Planet = GameplayPlanet.Get();
	if (!IsValid(Planet))
	{
		return;
	}

	const FVector PlanetUp = AJTSInteriorZone::GetGameplayUp(*Planet, GetActorLocation());
	if (PlanetUp.IsNearlyZero())
	{
		return;
	}

	const FVector PlanetForward = GetStablePlanetTangent(PlanetUp, GetActorForwardVector());
	SetActorRotation(FRotationMatrix::MakeFromXZ(PlanetForward, PlanetUp).ToQuat());
	LastPlanetUp = PlanetUp;
	PlanetBodyForward = PlanetForward;
	PlanetCameraTangentForward = PlanetForward;
	LastPlanetCameraUp = PlanetUp;
	bPlanetFrameInitialized = true;
	bPlanetCameraFrameInitialized = true;
	UpdatePlanetCameraFrame(PlanetUp, 0.0f, true);
}

void AJTSCharacter::BeginPlanetFalling()
{
	if (UCharacterMovementComponent* const MovementComponent = GetCharacterMovement())
	{
		MovementComponent->SetMovementMode(MOVE_Falling);
	}
}

bool AJTSCharacter::MoveToPlanetRespawnPoint(AJTSPlanetAnchor* Planet, const FTransform& Transform)
{
	if (!HasAuthority() || !IsValid(Planet) || IsBoarded() || HealthComponent->IsDead()
		|| !TeleportTo(Transform.GetLocation(), Transform.Rotator())) return false;

	if (WallClimbComponent->IsClimbing()) WallClimbComponent->SubmitClimbDrop();
	StopJumping();
	ResetJumpState();
	SetBase(static_cast<FMovementBaseInterfaceData*>(nullptr));
	auto* Movement = GetCharacterMovement();
	Movement->StopMovementImmediately();
	Movement->ClearAccumulatedForces();
	SetGameplayPlanet(Planet);
	PlanetCameraPitch = 0.0f;
	InitializePlanetFrame();
	Movement->SetMovementMode(MOVE_Walking);
	if (auto* Interior = FindComponentByClass<UJTSInteriorStateComponent>()) Interior->UpdateZone();
	UpdateDebugBodyLight();
	if (auto* PC = Cast<APlayerController>(GetController()))
	{
		PC->SetControlRotation(GetActorRotation());
		PC->ClientSetRotation(GetActorRotation(), true);
	}
	ForceNetUpdate();
	return true;
}

bool AJTSCharacter::IsPlanetGravityEnabled() const
{
	return IsValid(PlanetGravityComponent) && PlanetGravityComponent->IsUsingPlanetGravity();
}

bool AJTSCharacter::SnapToPlanetSurface(AJTSPlanetAnchor* InPlanetAnchor, const FVector& TraceReferenceLocation)
{
	if (!IsValid(InPlanetAnchor) || !IsValid(GetCapsuleComponent()))
	{
		return false;
	}

	SetGameplayPlanet(InPlanetAnchor);

	FJTSPlanetSurfaceFrame SurfaceFrame;
	FVector SurfaceLocation;
	if (!FindSafeCharacterSurfaceLocation(
		InPlanetAnchor,
		TraceReferenceLocation,
		GetActorForwardVector(),
		nullptr,
		SurfaceLocation,
		&SurfaceFrame))
	{
		return false;
	}

	const FVector SurfaceUp = SurfaceFrame.Up.GetSafeNormal();
	const FVector GravityUp = InPlanetAnchor->GetRadialUpVector(SurfaceFrame.Location).GetSafeNormal();
	if (SurfaceUp.IsNearlyZero() || GravityUp.IsNearlyZero())
	{
		return false;
	}

	if (const UCharacterMovementComponent* const MovementComponent = GetCharacterMovement();
		MovementComponent != nullptr
		&& FVector::DotProduct(GravityUp, SurfaceUp) < MovementComponent->GetWalkableFloorZ())
	{
		return false;
	}

	const FVector SurfaceForward = GetStablePlanetTangent(GravityUp, SurfaceFrame.Forward);
	const FQuat SurfaceRotation = FRotationMatrix::MakeFromXZ(SurfaceForward, GravityUp).ToQuat();

	SetActorLocationAndRotation(SurfaceLocation, SurfaceRotation, false, nullptr, ETeleportType::TeleportPhysics);
	LastPlanetUp = GravityUp;
	PlanetBodyForward = SurfaceForward;
	PlanetCameraTangentForward = SurfaceForward;
	LastPlanetCameraUp = GravityUp;
	bPlanetFrameInitialized = true;
	bPlanetCameraFrameInitialized = true;
	UpdatePlanetCameraFrame(GravityUp, 0.0f, true);

	if (UCharacterMovementComponent* const MovementComponent = GetCharacterMovement())
	{
		MovementComponent->Velocity = FVector::ZeroVector;
		MovementComponent->SetMovementMode(MOVE_Walking);
	}

	return true;
}

bool AJTSCharacter::FindSafeCharacterSurfaceLocation(
	AJTSPlanetAnchor* InPlanetAnchor,
	const FVector& TraceReferenceLocation,
	const FVector& PreferredForward,
	const AActor* AdditionalIgnoredActor,
	FVector& OutLocation,
	FJTSPlanetSurfaceFrame* OutSurfaceFrame) const
{
	if (!IsValid(InPlanetAnchor) || !InPlanetAnchor->HasGameplaySurface() || !IsValid(GetCapsuleComponent()))
	{
		return false;
	}

	UWorld* const World = GetWorld();
	if (World == nullptr)
	{
		return false;
	}

	FJTSPlanetSurfaceFrame SurfaceFrame;
	if (!InPlanetAnchor->GetSurfaceFrameAt(TraceReferenceLocation, PreferredForward, SurfaceFrame)
		|| SurfaceFrame.Up.IsNearlyZero())
	{
		return false;
	}

	const FVector SurfaceUp = SurfaceFrame.Up.GetSafeNormal();
	const FVector GravityUp = InPlanetAnchor->GetRadialUpVector(SurfaceFrame.Location).GetSafeNormal();
	if (SurfaceUp.IsNearlyZero() || GravityUp.IsNearlyZero())
	{
		return false;
	}

	const FVector SurfaceForward = GetStablePlanetTangent(GravityUp, SurfaceFrame.Forward);
	const FQuat CapsuleRotation = FRotationMatrix::MakeFromXZ(SurfaceForward, GravityUp).ToQuat();
	const FVector SurfaceLocation = SurfaceFrame.Location
		+ SurfaceUp * (GetCapsuleSupportDistanceAlongDirection(SurfaceUp, CapsuleRotation) + PlanetSurfaceSnapClearance);
	FCollisionQueryParams PlacementParams(SCENE_QUERY_STAT(JTSCharacterPlanetSurfacePlacement), false, this);
	PlacementParams.AddIgnoredActor(this);
	if (IsValid(AdditionalIgnoredActor))
	{
		PlacementParams.AddIgnoredActor(AdditionalIgnoredActor);
	}

	if (World->OverlapBlockingTestByChannel(
		SurfaceLocation,
		CapsuleRotation,
		ECC_Pawn,
		GetCapsuleComponent()->GetCollisionShape(),
		PlacementParams))
	{
		return false;
	}

	OutLocation = SurfaceLocation;
	if (OutSurfaceFrame != nullptr)
	{
		*OutSurfaceFrame = SurfaceFrame;
	}
	return true;
}

float AJTSCharacter::GetCapsuleSupportDistanceAlongDirection(const FVector& SupportDirection, const FQuat& CapsuleRotation) const
{
	const UCapsuleComponent* const Capsule = GetCapsuleComponent();
	const FVector SafeSupportDirection = SupportDirection.GetSafeNormal();
	if (!IsValid(Capsule) || SafeSupportDirection.IsNearlyZero())
	{
		return 0.0f;
	}

	const float CapsuleRadius = Capsule->GetScaledCapsuleRadius();
	const float CapsuleCylinderHalfHeight = FMath::Max(0.0f, Capsule->GetScaledCapsuleHalfHeight() - CapsuleRadius);
	return CapsuleRadius + CapsuleCylinderHalfHeight * FMath::Abs(FVector::DotProduct(CapsuleRotation.GetAxisZ(), SafeSupportDirection));
}

float AJTSCharacter::GetWalkSpeedLimit() const
{
	const auto* Progression = GetProgressionPlayerState();
	return WalkingSpeed + (Progression ? Progression->GetRunSpeedBonus() : 0.0f);
}

float AJTSCharacter::GetSprintSpeedLimit() const
{
	return GetWalkSpeedLimit() + (SprintingSpeed - WalkingSpeed);
}

float AJTSCharacter::GetPresentationAimYaw() const
{
	const auto* Facing = FindComponentByClass<UJTSCombatFacingComponent>();
	FVector Target;
	return Facing && Facing->GetPresentationFacing(Target) ? GetViewBodyYawDeltaDegrees(Target) : 0.0f;
}

float AJTSCharacter::GetAimPitch() const
{
	return IsValid(WallClimbComponent) && WallClimbComponent->IsClimbing() ? 0.0f : AimPitch;
}

void AJTSCharacter::ShiftLocalViewPitch(float DeltaDegrees)
{
	if (!IsLocallyControlled() || (Controller && Controller->IsLookInputIgnored()) || FMath::IsNearlyZero(DeltaDegrees))
	{
		return;
	}

	if (IsRealPlanetGameplayActive())
	{
		PlanetCameraPitch += DeltaDegrees;
		UpdatePlanetCameraFrame(GetActivePlanetCameraUp(), 0.0f, false);
	}
	else if (Controller != nullptr)
	{
		FRotator ViewRotation = Controller->GetControlRotation();
		ViewRotation.Pitch = FMath::Clamp(FRotator::NormalizeAxis(ViewRotation.Pitch) + DeltaDegrees,
			FMath::Min(AimPitchMin, AimPitchMax), FMath::Max(AimPitchMin, AimPitchMax));
		Controller->SetControlRotation(ViewRotation);
	}
}

void AJTSCharacter::ApplyWeaponViewKick(float PitchDegrees)
{
	if (!IsLocallyControlled() || PitchDegrees <= 0.0f)
	{
		return;
	}
	const float Before = IsRealPlanetGameplayActive() ? PlanetCameraPitch
		: (Controller != nullptr ? FRotator::NormalizeAxis(Controller->GetControlRotation().Pitch) : 0.0f);
	ShiftLocalViewPitch(FMath::Clamp(PitchDegrees, 0.0f, 8.0f));
	const float After = IsRealPlanetGameplayActive() ? PlanetCameraPitch
		: (Controller != nullptr ? FRotator::NormalizeAxis(Controller->GetControlRotation().Pitch) : Before);
	PendingViewRecoilDegrees = FMath::Clamp(PendingViewRecoilDegrees + FMath::Max(0.0f, After - Before), 0.0f, 12.0f);
}

void AJTSCharacter::ServerUpdateAimPitch_Implementation(float NewPitch)
{
	ReplicatedAimPitch = FMath::Clamp(NewPitch, FMath::Min(AimPitchMin, AimPitchMax), FMath::Max(AimPitchMin, AimPitchMax));
}

int32 AJTSCharacter::GetItemDiscardHoldSlotIndex() const
{
	if (bItemDiscardHoldCompleted || !IsValid(InventoryComponent)
		|| HeldItemDiscardSlotIndex < 0
		|| InventoryComponent->GetItemAtSlot(HeldItemDiscardSlotIndex).IsEmpty())
	{
		return INDEX_NONE;
	}

	return HeldItemDiscardSlotIndex;
}

float AJTSCharacter::GetItemDiscardHoldProgress() const
{
	if (GetItemDiscardHoldSlotIndex() == INDEX_NONE)
	{
		return 0.0f;
	}

	const UWorld* const World = GetWorld();
	if (World == nullptr)
	{
		return 0.0f;
	}

	return FMath::Clamp(
		static_cast<float>((static_cast<double>(World->GetTimeSeconds()) - ItemDiscardHoldStartTime)
			/ static_cast<double>(FMath::Max(0.1f, ItemDestroyHoldDuration))),
		0.0f,
		1.0f);
}

bool AJTSCharacter::IsBoardingHoldActive() const
{
	return bBoardingHoldActive;
}

float AJTSCharacter::GetBoardingHoldProgress() const
{
	if (!bBoardingHoldActive)
	{
		return 0.0f;
	}

	const UWorld* const World = GetWorld();
	if (World == nullptr)
	{
		return 0.0f;
	}

	return FMath::Clamp(
		static_cast<float>((static_cast<double>(World->GetTimeSeconds()) - BoardingHoldStartTime)
			/ static_cast<double>(FMath::Max(0.1f, BoardingHoldDuration))),
		0.0f,
		1.0f);
}

float AJTSCharacter::GetBoardingHoldRemainingTime() const
{
	if (!bBoardingHoldActive)
	{
		return 0.0f;
	}

	return FMath::Max(0.0f, FMath::Max(0.1f, BoardingHoldDuration) * (1.0f - GetBoardingHoldProgress()));
}

bool AJTSCharacter::IsBoarded() const
{
	return IsValid(BoardedSpacecraft.Get());
}

AJTSSpacecraftActor* AJTSCharacter::GetNearbySpacecraft() const
{
	return NearbySpacecraft.Get();
}

AJTSSpacecraftActor* AJTSCharacter::GetBoardedSpacecraft() const
{
	return BoardedSpacecraft.Get();
}

bool AJTSCharacter::TryDepositCarriedResourcesToNearbySpacecraft()
{
	if (!HasAuthority())
	{
		return false;
	}

	AJTSSpacecraftActor* const Spacecraft = NearbySpacecraft.Get();
	return IsValid(Spacecraft)
		&& Spacecraft->IsPawnInBoardingRange(this)
		&& Spacecraft->TryDepositResourcesFromPawn(this);
}

void AJTSCharacter::NotifySpacecraftEntered(AJTSSpacecraftActor* Spacecraft)
{
	if (!IsValid(Spacecraft))
	{
		return;
	}

	if (NearbySpacecraft.Get() != Spacecraft)
	{
		CancelBoardingHold();
	}

	NearbySpacecraft = Spacecraft;
	// A startup overlap can arrive after Enhanced Input has already observed a held F key.
	// Re-evaluate the same view-gated boarding path once the known nearby candidate is available.
	if (bInteractKeyHeld && !bBoardingHoldActive)
	{
		BeginBoardingHold();
	}
}

void AJTSCharacter::NotifySpacecraftExited(AJTSSpacecraftActor* Spacecraft)
{
	if (NearbySpacecraft.Get() != Spacecraft)
	{
		return;
	}

	NearbySpacecraft = nullptr;
	if (BoardedSpacecraft.Get() != Spacecraft)
	{
		bInteractKeyHeld = false;
		CancelBoardingHold();
		if (AJTSPlayerController* const PlayerController = Cast<AJTSPlayerController>(GetController()))
		{
			PlayerController->CloseMoonShop();
		}
	}
}

bool AJTSCharacter::EnterBoardedState(AJTSSpacecraftActor* Spacecraft)
{
	if (!HasAuthority() || !IsValid(Spacecraft) || IsBoarded() || bWindCarried || !IsValid(GetCapsuleComponent()))
	{
		return false;
	}

	USceneComponent* const BoardingPoint = Spacecraft->GetBoardingPoint();
	if (!IsValid(BoardingPoint))
	{
		return false;
	}

	CancelBoardingHold();
	CancelItemDiscardHold();
	bInteractKeyHeld = false;
	NearbySpacecraft = Spacecraft;
    if (bCommunicatorFocus) ServerFocusCommunicator_Implementation(false, false, CommunicatorFocusRequest);
	BoardedSpacecraft = Spacecraft;
	ApplyBoardedPresentation();

	if (!AttachToComponent(BoardingPoint, FAttachmentTransformRules::SnapToTargetNotIncludingScale))
	{
		RestoreAfterBoarding(Spacecraft, false);
		return false;
	}

	SetActorRelativeLocation(FVector::ZeroVector);
	VitalsComponent->Refill();
	return true;
}

bool AJTSCharacter::ExitBoardedState(AJTSSpacecraftActor* Spacecraft)
{
	if (!HasAuthority() || BoardedSpacecraft.Get() != Spacecraft)
	{
		return false;
	}

	return RestoreAfterBoarding(Spacecraft, true);
}

void AJTSCharacter::HandleSpacecraftInvalidated(AJTSSpacecraftActor* Spacecraft)
{
	if (HasAuthority() && BoardedSpacecraft.Get() == Spacecraft)
	{
		RestoreAfterBoarding(Spacecraft, false);
	}

	if (NearbySpacecraft.Get() == Spacecraft)
	{
		NearbySpacecraft = nullptr;
	}
	if (bBoardingHoldActive)
	{
		bInteractKeyHeld = false;
		CancelBoardingHold();
	}
}

void AJTSCharacter::BeginPlay()
{
	Super::BeginPlay();
	// Older character Blueprints can carry serialized overrides of the old jump.
	GetCharacterMovement()->JumpZVelocity = UJTSCharacterMovementComponent::JumpTakeoffSpeed;
	JumpMaxHoldTime = 0.f;
	if (GetNetMode() != NM_DedicatedServer)
	{
		FirstPersonArms = FindComponentByTag<USkeletalMeshComponent>(TEXT("JTS.FirstPersonArms"));
		if (FirstPersonArms && FirstPersonArms->GetSkeletalMeshAsset())
		{
			FirstPersonArms->AttachToComponent(GetMesh(), FAttachmentTransformRules::SnapToTargetIncludingScale);
			FirstPersonArms->SetLeaderPoseComponent(GetMesh());
		}
	}
	if (AvatarAppearance && AvatarCatalog)
	{
		AvatarAppearance->Catalog = AvatarCatalog;
	}
	// Server hit checks use the posed wrists and held-item muzzle even on a dedicated server.
	if (HasAuthority() && IsValid(GetMesh()))
	{
		GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	}
	ApplySurfaceMovementSettings();
	if (IsValid(StaminaComponent)) StaminaComponent->RefreshCapacity();

	if (IsValid(HealthComponent))
	{
		HealthComponent->SetMaxHealth(PlayerMaxHealth * VitalsComponent->GetHealthCapacityMultiplier(), true);
		if (!HealthComponent->OnDeath.IsAlreadyBound(this, &AJTSCharacter::HandleHealthDeath))
		{
			HealthComponent->OnDeath.AddDynamic(this, &AJTSCharacter::HandleHealthDeath);
		}
	}
	if (IsValid(MeleeComponent) && !MeleeComponent->OnAttackStarted.IsAlreadyBound(this, &AJTSCharacter::HandleMeleeAttackStarted))
	{
		MeleeComponent->OnAttackStarted.AddDynamic(this, &AJTSCharacter::HandleMeleeAttackStarted);
	}
	if (IsValid(MeleeComponent) && !MeleeComponent->OnAttackFinished.IsAlreadyBound(this, &AJTSCharacter::HandleMeleeAttackFinished))
	{
		MeleeComponent->OnAttackFinished.AddDynamic(this, &AJTSCharacter::HandleMeleeAttackFinished);
	}

	InitializeThirdPersonCameraDistance();
	ApplyCameraView();
	BindPlayerState();
	BindGameState();
	UE_LOG(LogTemp, Log, TEXT("Jump to Space character initialized."));

	if (UJTSWeaponVisualComponent* Visual = FindComponentByClass<UJTSWeaponVisualComponent>())
	{
		Visual->Activate(true);
		Visual->RefreshWeaponVisual();
	}

	RegisterInputMappingContext();
	if (DebugBodyLight) DebugBodyLight->SetVisibility(false);
}

void AJTSCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdateDebugBodyLight();
	ApplyProgressionMovementSpeed();
	const auto* Movement = GetCharacterMovement();
	const auto* FloorActor = Movement->CurrentFloor.HitResult.GetActor();
	if (HasAuthority() && (Movement->IsMovingOnGround()
		|| (Cast<AJTSIcePoolGrid>(FloorActor) && IsSupportedByFloor())))
	{
		if (auto* Perception = GetWorld()->GetSubsystem<UJTSMarsPerceptionSubsystem>())
		{
			const float Speed = FVector::VectorPlaneProject(GetVelocity(), GetActorUpVector()).Size();
			const float WalkLimit = GetWalkSpeedLimit();
			Perception->ReportFootstep(this, Speed, WalkLimit, bSprintInputActive);
		}
	}
	const auto* WaterMovement = Cast<UJTSCharacterMovementComponent>(GetCharacterMovement());
	const bool bClimbingNow = (IsValid(WallClimbComponent) && WallClimbComponent->IsClimbing())
		|| (WaterMovement && (WaterMovement->IsPoolSwimming() || WaterMovement->IsPoolClimbing()));
	const UJTSAnimInstance* const ClimbPose = IsValid(GetMesh())
		? Cast<UJTSAnimInstance>(GetMesh()->GetAnimInstance()) : nullptr;
	const bool bStowForPose = bClimbingNow || (IsValid(ActiveWindrowTurner) && ActiveWindrowTurner->bRideable)
		|| (IsValid(ClimbPose) && (ClimbPose->IsClimbPoseActive() || ClimbPose->IsWaterPoseActive()));
	if (bWasClimbingForVisual != bClimbingNow || bWasClimbPoseStowed != bStowForPose)
	{
		bWasClimbingForVisual = bClimbingNow;
		RefreshClimbEquipmentPresentation();
	}

	const bool bUsingRealPlanetFrame = IsRealPlanetGameplayActive();
	if (bUsingRealPlanetFrame)
	{
		UpdatePlanetGameplayFrame(DeltaSeconds);
	}
	else
	{
		UpdateFacingPresentation(DeltaSeconds);
		UpdateWindrowSteerCameraFollow(GetActorUpVector());
	}
	if (GetNetMode() != NM_DedicatedServer)
	{
		if (auto* Turner = GetActiveWindrowTurner()) Turner->UpdateWheelPresentation();
	}
	if (IsLocallyControlled() && PendingViewRecoilDegrees > KINDA_SMALL_NUMBER)
	{
		const float Remaining = FMath::FInterpTo(PendingViewRecoilDegrees, 0.0f, DeltaSeconds, 10.0f);
		ShiftLocalViewPitch(Remaining - PendingViewRecoilDegrees);
		PendingViewRecoilDegrees = Remaining;
	}

	const float MinimumAimPitch = FMath::Min(AimPitchMin, AimPitchMax);
	const float MaximumAimPitch = FMath::Max(AimPitchMin, AimPitchMax);
	if (IsLocallyControlled())
	{
		const float ControllerPitch = bUsingRealPlanetFrame ? PlanetCameraPitch
			: (Controller != nullptr ? FRotator::NormalizeAxis(Controller->GetControlRotation().Pitch) : 0.0f);
		AimPitch = FMath::Clamp(ControllerPitch, MinimumAimPitch, MaximumAimPitch);
		if (HasAuthority())
		{
			ReplicatedAimPitch = AimPitch;
		}
		else if (GetWorld() != nullptr && FMath::Abs(AimPitch - LastSentAimPitch) >= 0.75f
			&& GetWorld()->GetTimeSeconds() - LastAimPitchSendSeconds >= 0.05)
		{
			ServerUpdateAimPitch(AimPitch);
			LastSentAimPitch = AimPitch;
			LastAimPitchSendSeconds = GetWorld()->GetTimeSeconds();
		}
	}
	else
	{
		AimPitch = FMath::FInterpTo(AimPitch, ReplicatedAimPitch, DeltaSeconds, 20.0f);
	}
	UpdateCommunicator(DeltaSeconds);
	UpdateAimCamera(DeltaSeconds);
}

void AJTSCharacter::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);
	if (HasAuthority() && UJTSMarsPerceptionSubsystem::IsActivePlayer(this))
	{
		if (auto* Pool = Cast<AJTSIcePoolGrid>(Hit.GetActor()); Pool && FVector::DotProduct(GetVelocity(), Pool->GetActorUpVector()) < -150)
			Pool->DamageCell(Pool->CellAt(Hit.ImpactPoint), Pool->bVoronoi && JumpCurrentCount > 0 ? 70.f : 15.f);
		if (auto* Perception = GetWorld()->GetSubsystem<UJTSMarsPerceptionSubsystem>())
			Perception->ReportGroundAction(Hit.ImpactPoint, this, EJTSMarsVibration::Landing);
	}
	if (IsValid(WallClimbComponent)) WallClimbComponent->TryJumpLandingGrip(Hit);
}

void AJTSCharacter::MoveBlockedBy(const FHitResult& Impact)
{
	Super::MoveBlockedBy(Impact);
	if (IsValid(WallClimbComponent)) WallClimbComponent->TryJumpImpactGrip(Impact);
}

void AJTSCharacter::FaceRotation(FRotator NewControlRotation, float DeltaTime)
{
	// The camera can look freely while a climb or the turner track controls the capsule's facing.
	if (GetActiveWindrowTurner() || (IsValid(WallClimbComponent) && WallClimbComponent->IsClimbing())) return;
	Super::FaceRotation(NewControlRotation, DeltaTime);
}

void AJTSCharacter::ApplyThirdPersonCameraOffset()
{
	if (!bFirstPersonView)
	{
		ApplyCameraView();
	}
}

void AJTSCharacter::PossessedBy(AController* NewController)
{
	UnregisterInputMappingContext();
	Super::PossessedBy(NewController);
	// Authority can begin play before possession. Bind here as well so the listen
	// host observes remote crew appearance changes just as replicated clients do.
	BindPlayerState();
	if (StellarWeaponComponent) StellarWeaponComponent->RefreshEquipmentBinding();

	ApplyCameraView();
	RegisterInputMappingContext();
}

void AJTSCharacter::UnPossessed()
{
    if (HasAuthority())
    {
        bCommunicatorFocus = false;
        bCommunicatorFocusFirstPerson = false;
    }
    bLocalCommunicatorFocus=false;
    ReleaseCommunicatorCursor();
    RestoreCommunicatorLens();
	ReleaseWindrowPush();
	UnregisterInputMappingContext();
	BoundInputComponent.Reset();
	Super::UnPossessed();
}

void AJTSCharacter::OnRep_Controller()
{
	UnregisterInputMappingContext();
	Super::OnRep_Controller();
	if (!IsLocallyControlled())
	{
		bLocalCommunicatorFocus = false;
		ReleaseCommunicatorCursor();
		RestoreCommunicatorLens();
	}

	ApplyCameraView();
	RegisterInputMappingContext();
}

void AJTSCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if(EndPlayReason==EEndPlayReason::Destroyed) StowCommunicatorsOnDeparture();
    ReleaseCommunicatorCursor();
    RestoreCommunicatorLens();
	ReleaseWindrowPush();
	bInteractKeyHeld = false;
	CancelBoardingHold();
	CancelItemDiscardHold();
	UnbindGameState();
	UnbindPlayerState();
	UnregisterInputMappingContext();
	if (IsValid(HealthComponent))
	{
		HealthComponent->OnDeath.RemoveDynamic(this, &AJTSCharacter::HandleHealthDeath);
	}
	if (IsValid(MeleeComponent))
	{
		MeleeComponent->OnAttackStarted.RemoveDynamic(this, &AJTSCharacter::HandleMeleeAttackStarted);
		MeleeComponent->OnAttackFinished.RemoveDynamic(this, &AJTSCharacter::HandleMeleeAttackFinished);
	}

	Super::EndPlay(EndPlayReason);
}

static const FName PoolDiveActionName(TEXT("DiveAction"));

static bool TryMovePoolLadder(AJTSCharacter& Player, float Axis, bool bInputBlocked)
{
	const auto* Controller = Player.GetController();
	auto* Movement = Cast<UJTSCharacterMovementComponent>(Player.GetCharacterMovement());
	return !bInputBlocked && !Player.IsBoarded() && Controller && !Controller->IsMoveInputIgnored()
		&& Movement && Movement->TryPoolLadderInput(Axis);
}

void AJTSCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	InitializeInput();

	if (BoundInputComponent.Get() == PlayerInputComponent)
	{
		RegisterInputMappingContext();
		return;
	}

	UEnhancedInputComponent* EnhancedInputComponent = Cast<UEnhancedInputComponent>(PlayerInputComponent);
	if (EnhancedInputComponent == nullptr)
	{
		UE_LOG(LogTemp, Error, TEXT("Jump to Space requires UEnhancedInputComponent for AJTSCharacter input."));
		return;
	}

	EnhancedInputComponent->BindAction(MoveForwardAction, ETriggerEvent::Triggered, this, &AJTSCharacter::MoveForward);
	EnhancedInputComponent->BindAction(MoveForwardAction, ETriggerEvent::Completed, this, &AJTSCharacter::ClearMoveForward);
	EnhancedInputComponent->BindAction(MoveRightAction, ETriggerEvent::Triggered, this, &AJTSCharacter::MoveRight);
	EnhancedInputComponent->BindAction(MoveRightAction, ETriggerEvent::Completed, this, &AJTSCharacter::ClearMoveRight);
	EnhancedInputComponent->BindAction(LookYawAction, ETriggerEvent::Triggered, this, &AJTSCharacter::LookYaw);
	EnhancedInputComponent->BindAction(LookPitchAction, ETriggerEvent::Triggered, this, &AJTSCharacter::LookPitch);
	EnhancedInputComponent->BindAction(JumpAction, ETriggerEvent::Started, this, &AJTSCharacter::HandleJumpStarted);
	EnhancedInputComponent->BindAction(JumpAction, ETriggerEvent::Triggered, this, &AJTSCharacter::SwimUp);
	EnhancedInputComponent->BindAction(JumpAction, ETriggerEvent::Completed, this, &ACharacter::StopJumping);
	EnhancedInputComponent->BindAction(SprintAction, ETriggerEvent::Started, this, &AJTSCharacter::StartSprint);
	EnhancedInputComponent->BindAction(SprintAction, ETriggerEvent::Completed, this, &AJTSCharacter::StopSprint);
	EnhancedInputComponent->BindAction(SprintAction, ETriggerEvent::Canceled, this, &AJTSCharacter::StopSprint);
	EnhancedInputComponent->BindAction(ClimbAction, ETriggerEvent::Started, this, &AJTSCharacter::HandleClimbStarted);
	EnhancedInputComponent->BindAction(ClimbAction, ETriggerEvent::Triggered, this, &AJTSCharacter::SwimDown);
	const auto* DiveAction = FindObjectFast<UInputAction>(this, PoolDiveActionName);
	EnhancedInputComponent->BindAction(DiveAction, ETriggerEvent::Triggered, this, &AJTSCharacter::SwimDown);
	EnhancedInputComponent->BindActionValue(JumpAction);
	EnhancedInputComponent->BindActionValue(ClimbAction);
	EnhancedInputComponent->BindActionValue(DiveAction);
	EnhancedInputComponent->BindAction(InteractAction, ETriggerEvent::Started, this, &AJTSCharacter::HandleInteractStarted);
	EnhancedInputComponent->BindAction(InteractAction, ETriggerEvent::Completed, this, &AJTSCharacter::HandleInteractReleased);
	EnhancedInputComponent->BindAction(InteractAction, ETriggerEvent::Canceled, this, &AJTSCharacter::HandleInteractReleased);
	EnhancedInputComponent->BindAction(BoardAction, ETriggerEvent::Started, this, &AJTSCharacter::HandleBoardStarted);
	EnhancedInputComponent->BindAction(BoardAction, ETriggerEvent::Triggered, this, &AJTSCharacter::HandleBoardTriggered);
	EnhancedInputComponent->BindAction(BoardAction, ETriggerEvent::Completed, this, &AJTSCharacter::HandleBoardCompleted);
	EnhancedInputComponent->BindAction(BoardAction, ETriggerEvent::Canceled, this, &AJTSCharacter::HandleBoardCanceled);
	EnhancedInputComponent->BindAction(EquipAction, ETriggerEvent::Started, this, &AJTSCharacter::HandleEquipStarted);
	EnhancedInputComponent->BindAction(ConsumeSupplyAction, ETriggerEvent::Started, this, &AJTSCharacter::HandleConsumeSupply);
	EnhancedInputComponent->BindAction(CycleStellarAction, ETriggerEvent::Started, this, &AJTSCharacter::HandleCycleStellarWeapon);
	EnhancedInputComponent->BindAction(WeaponUtilityAction, ETriggerEvent::Started, this, &AJTSCharacter::HandleWeaponUtilityStarted);
	EnhancedInputComponent->BindAction(ReturnToNormalAction, ETriggerEvent::Started, this, &AJTSCharacter::HandleReturnToNormalWeapon);
	EnhancedInputComponent->BindAction(AttackAction, ETriggerEvent::Started, this, &AJTSCharacter::HandleAttackStarted);
	EnhancedInputComponent->BindAction(AttackAction, ETriggerEvent::Completed, this, &AJTSCharacter::HandleAttackReleased);
	EnhancedInputComponent->BindAction(AttackAction, ETriggerEvent::Canceled, this, &AJTSCharacter::HandleAttackReleased);
	EnhancedInputComponent->BindAction(AimAction, ETriggerEvent::Started, this, &AJTSCharacter::HandleAimStarted);
	EnhancedInputComponent->BindAction(AimAction, ETriggerEvent::Completed, this, &AJTSCharacter::HandleAimReleased);
	EnhancedInputComponent->BindAction(AimAction, ETriggerEvent::Canceled, this, &AJTSCharacter::HandleAimReleased);
	EnhancedInputComponent->BindAction(ReloadAction, ETriggerEvent::Started, this, &AJTSCharacter::HandleReloadStarted);
	EnhancedInputComponent->BindAction(ToggleCameraAction, ETriggerEvent::Started, this, &AJTSCharacter::HandleToggleCameraStarted);
	EnhancedInputComponent->BindAction(CameraZoomAction, ETriggerEvent::Triggered, this, &AJTSCharacter::HandleCameraZoom);
	if (QuickbarSlotActions.Num() == UJTSInventoryComponent::MaximumQuickbarSlots)
	{
		EnhancedInputComponent->BindAction(QuickbarSlotActions[0], ETriggerEvent::Started, this, &AJTSCharacter::HandleQuickbarSlotOneStarted);
		EnhancedInputComponent->BindAction(QuickbarSlotActions[1], ETriggerEvent::Started, this, &AJTSCharacter::HandleQuickbarSlotTwoStarted);
		EnhancedInputComponent->BindAction(QuickbarSlotActions[2], ETriggerEvent::Started, this, &AJTSCharacter::HandleQuickbarSlotThreeStarted);
		EnhancedInputComponent->BindAction(QuickbarSlotActions[3], ETriggerEvent::Started, this, &AJTSCharacter::HandleQuickbarSlotFourStarted);
		EnhancedInputComponent->BindAction(QuickbarSlotActions[4], ETriggerEvent::Started, this, &AJTSCharacter::HandleQuickbarSlotFiveStarted);
		EnhancedInputComponent->BindAction(QuickbarSlotActions[5], ETriggerEvent::Started, this, &AJTSCharacter::HandleQuickbarSlotSixStarted);
		EnhancedInputComponent->BindAction(QuickbarSlotActions[6], ETriggerEvent::Started, this, &AJTSCharacter::HandleQuickbarSlotSevenStarted);
		EnhancedInputComponent->BindAction(QuickbarSlotActions[7], ETriggerEvent::Started, this, &AJTSCharacter::HandleQuickbarSlotEightStarted);
		EnhancedInputComponent->BindAction(QuickbarSlotActions[8], ETriggerEvent::Started, this, &AJTSCharacter::HandleQuickbarSlotNineStarted);
	}
	EnhancedInputComponent->BindAction(PreviousQuickbarPageAction, ETriggerEvent::Started, this, &AJTSCharacter::HandlePreviousQuickbarPageStarted);
	EnhancedInputComponent->BindAction(NextQuickbarPageAction, ETriggerEvent::Started, this, &AJTSCharacter::HandleNextQuickbarPageStarted);
	EnhancedInputComponent->BindActionValueLambda(PreviousQuickbarPageAction, ETriggerEvent::Triggered,
		[this](const FInputActionValue&) { TryMovePoolLadder(*this, 1.f, IsGameplayInputBlocked()); });
	EnhancedInputComponent->BindActionValueLambda(NextQuickbarPageAction, ETriggerEvent::Triggered,
		[this](const FInputActionValue&) { TryMovePoolLadder(*this, -1.f, IsGameplayInputBlocked()); });
	EnhancedInputComponent->BindAction(DiscardItemAction, ETriggerEvent::Started, this, &AJTSCharacter::HandleDiscardItemStarted);
	EnhancedInputComponent->BindAction(DiscardItemAction, ETriggerEvent::Completed, this, &AJTSCharacter::HandleDiscardItemReleased);
	EnhancedInputComponent->BindAction(DiscardItemAction, ETriggerEvent::Canceled, this, &AJTSCharacter::HandleDiscardItemReleased);

	BoundInputComponent = PlayerInputComponent;
	RegisterInputMappingContext();
}

void AJTSCharacter::InitializeInput()
{
	if (InputMappingContext != nullptr)
	{
		return;
	}

	InputMappingContext = NewObject<UInputMappingContext>(this, TEXT("JTSInputMappingContext"), RF_Transient);
	MoveForwardAction = NewObject<UInputAction>(this, TEXT("MoveForwardAction"), RF_Transient);
	MoveRightAction = NewObject<UInputAction>(this, TEXT("MoveRightAction"), RF_Transient);
	LookYawAction = NewObject<UInputAction>(this, TEXT("LookYawAction"), RF_Transient);
	LookPitchAction = NewObject<UInputAction>(this, TEXT("LookPitchAction"), RF_Transient);
	JumpAction = NewObject<UInputAction>(this, TEXT("JumpAction"), RF_Transient);
	SprintAction = NewObject<UInputAction>(this, TEXT("SprintAction"), RF_Transient);
	ClimbAction = NewObject<UInputAction>(this, TEXT("ClimbAction"), RF_Transient);
	const auto* DiveAction = NewObject<UInputAction>(this, PoolDiveActionName, RF_Transient);
	InteractAction = NewObject<UInputAction>(this, TEXT("InteractAction"), RF_Transient);
	BoardAction = NewObject<UInputAction>(this, TEXT("BoardAction"), RF_Transient);
	EquipAction = NewObject<UInputAction>(this, TEXT("EquipAction"), RF_Transient);
	ConsumeSupplyAction = NewObject<UInputAction>(this, TEXT("ConsumeSupplyAction"), RF_Transient);
	AttackAction = NewObject<UInputAction>(this, TEXT("AttackAction"), RF_Transient);
	AimAction = NewObject<UInputAction>(this, TEXT("AimAction"), RF_Transient);
	CycleStellarAction = NewObject<UInputAction>(this, TEXT("CycleStellarAction"), RF_Transient);
	WeaponUtilityAction = NewObject<UInputAction>(this, TEXT("WeaponUtilityAction"), RF_Transient);
	ReturnToNormalAction = NewObject<UInputAction>(this, TEXT("ReturnToNormalAction"), RF_Transient);
	ReloadAction = NewObject<UInputAction>(this, TEXT("ReloadAction"), RF_Transient);
	ToggleCameraAction = NewObject<UInputAction>(this, TEXT("ToggleCameraAction"), RF_Transient);
	CameraZoomAction = NewObject<UInputAction>(this, TEXT("CameraZoomAction"), RF_Transient);
	PreviousQuickbarPageAction = NewObject<UInputAction>(this, TEXT("PreviousQuickbarPageAction"), RF_Transient);
	NextQuickbarPageAction = NewObject<UInputAction>(this, TEXT("NextQuickbarPageAction"), RF_Transient);
	DiscardItemAction = NewObject<UInputAction>(this, TEXT("DiscardItemAction"), RF_Transient);
	QuickbarSlotActions.Reset();
	for (int32 SlotIndex = 0; SlotIndex < UJTSInventoryComponent::MaximumQuickbarSlots; ++SlotIndex)
	{
		QuickbarSlotActions.Add(NewObject<UInputAction>(this, *FString::Printf(TEXT("QuickbarSlot%dAction"), SlotIndex + 1), RF_Transient));
	}

	MoveForwardAction->ValueType = EInputActionValueType::Axis1D;
	MoveRightAction->ValueType = EInputActionValueType::Axis1D;
	LookYawAction->ValueType = EInputActionValueType::Axis1D;
	LookPitchAction->ValueType = EInputActionValueType::Axis1D;
	JumpAction->ValueType = EInputActionValueType::Boolean;
	SprintAction->ValueType = EInputActionValueType::Boolean;
	ClimbAction->ValueType = EInputActionValueType::Boolean;
	InteractAction->ValueType = EInputActionValueType::Boolean;
	BoardAction->ValueType = EInputActionValueType::Boolean;
	EquipAction->ValueType = EInputActionValueType::Boolean;
	ConsumeSupplyAction->ValueType = EInputActionValueType::Boolean;
	AttackAction->ValueType = EInputActionValueType::Boolean;
	AimAction->ValueType = EInputActionValueType::Boolean;
	CycleStellarAction->ValueType = EInputActionValueType::Boolean;
	WeaponUtilityAction->ValueType = EInputActionValueType::Boolean;
	ReturnToNormalAction->ValueType = EInputActionValueType::Boolean;
	ReloadAction->ValueType = EInputActionValueType::Boolean;
	ToggleCameraAction->ValueType = EInputActionValueType::Boolean;
	CameraZoomAction->ValueType = EInputActionValueType::Axis1D;
	PreviousQuickbarPageAction->ValueType = EInputActionValueType::Boolean;
	NextQuickbarPageAction->ValueType = EInputActionValueType::Boolean;
	DiscardItemAction->ValueType = EInputActionValueType::Boolean;
	for (UInputAction* const QuickbarSlotAction : QuickbarSlotActions)
	{
		QuickbarSlotAction->ValueType = EInputActionValueType::Boolean;
	}

	InputMappingContext->MapKey(MoveForwardAction, EKeys::W);
	InputMappingContext->MapKey(MoveRightAction, EKeys::D);
	InputMappingContext->MapKey(LookYawAction, EKeys::MouseX);
	InputMappingContext->MapKey(LookPitchAction, EKeys::MouseY);
	InputMappingContext->MapKey(JumpAction, EKeys::SpaceBar);
	InputMappingContext->MapKey(SprintAction, EKeys::LeftShift);
	InputMappingContext->MapKey(SprintAction, EKeys::RightShift);
	InputMappingContext->MapKey(ClimbAction, EKeys::C);
	InputMappingContext->MapKey(DiveAction, EKeys::LeftControl);
	InputMappingContext->MapKey(DiveAction, EKeys::RightControl);
	InputMappingContext->MapKey(InteractAction, EKeys::E);
	InputMappingContext->MapKey(BoardAction, EKeys::R);
	InputMappingContext->MapKey(EquipAction, EKeys::F);
	InputMappingContext->MapKey(ConsumeSupplyAction, EKeys::G);
	InputMappingContext->MapKey(AttackAction, EKeys::LeftMouseButton);
	InputMappingContext->MapKey(AimAction, EKeys::RightMouseButton);
	InputMappingContext->MapKey(CycleStellarAction, EKeys::Tab);
	InputMappingContext->MapKey(WeaponUtilityAction, EKeys::Z);
	InputMappingContext->MapKey(ReturnToNormalAction, EKeys::X);
	// Z dispatches the held weapon's utility action; T remains a secondary reload binding.
	InputMappingContext->MapKey(ReloadAction, EKeys::T);
	InputMappingContext->MapKey(ToggleCameraAction, EKeys::V);
	InputMappingContext->MapKey(CameraZoomAction, EKeys::MouseWheelAxis);
	InputMappingContext->MapKey(PreviousQuickbarPageAction, EKeys::Up);
	InputMappingContext->MapKey(NextQuickbarPageAction, EKeys::Down);
	InputMappingContext->MapKey(DiscardItemAction, EKeys::Q);
	if (QuickbarSlotActions.Num() == UJTSInventoryComponent::MaximumQuickbarSlots)
	{
		const TArray<FKey, TInlineAllocator<UJTSInventoryComponent::MaximumQuickbarSlots>> QuickbarKeys = {
			EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five,
			EKeys::Six, EKeys::Seven, EKeys::Eight, EKeys::Nine };
		for (int32 SlotIndex = 0; SlotIndex < QuickbarKeys.Num(); ++SlotIndex)
		{
			InputMappingContext->MapKey(QuickbarSlotActions[SlotIndex], QuickbarKeys[SlotIndex]);
		}
	}

	auto AddNegatedMapping = [this](UInputAction* Action, const FKey& Key)
	{
		FEnhancedActionKeyMapping& Mapping = InputMappingContext->MapKey(Action, Key);
		Mapping.Modifiers.Add(NewObject<UInputModifierNegate>(InputMappingContext));
	};

	AddNegatedMapping(MoveForwardAction, EKeys::S);
	AddNegatedMapping(MoveRightAction, EKeys::A);
    RestoreTerminalKeys();
}

void AJTSCharacter::EnsureGameplayInputMapping()
{
	InitializeInput();
	RegisterInputMappingContext();
}

void AJTSCharacter::RegisterInputMappingContext()
{
	if (InputMappingContext == nullptr)
	{
		return;
	}

	APlayerController* PlayerController = Cast<APlayerController>(GetController());
	if (PlayerController == nullptr || !PlayerController->IsLocalController())
	{
		return;
	}

	ULocalPlayer* LocalPlayer = PlayerController->GetLocalPlayer();
	if (LocalPlayer == nullptr)
	{
		return;
	}

	UEnhancedInputLocalPlayerSubsystem* InputSubsystem = LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>();
	if (InputSubsystem == nullptr || RegisteredInputSubsystem.Get() == InputSubsystem)
	{
		return;
	}

	UnregisterInputMappingContext();
	FModifyContextOptions MappingOptions;
	MappingOptions.bIgnoreAllPressedKeysUntilRelease = true;
	InputSubsystem->AddMappingContext(InputMappingContext, 0, MappingOptions);
	RegisteredInputSubsystem = InputSubsystem;

	UE_LOG(LogTemp, Log, TEXT("Jump to Space Enhanced Input mapping context registered."));
}

void AJTSCharacter::UnregisterInputMappingContext()
{
	if (UEnhancedInputLocalPlayerSubsystem* InputSubsystem = RegisteredInputSubsystem.Get())
	{
		if (InputMappingContext != nullptr)
		{
			InputSubsystem->RemoveMappingContext(InputMappingContext);
		}
	}

	RegisteredInputSubsystem.Reset();
}

void AJTSCharacter::BindGameState()
{
	AJTSGameState* const NewGameState = GetWorld() != nullptr ? GetWorld()->GetGameState<AJTSGameState>() : nullptr;
	if (BoundGameState.Get() == NewGameState)
	{
		return;
	}

	if (AJTSGameState* const PreviousGameState = BoundGameState.Get())
	{
		PreviousGameState->OnGameplayPhaseChanged.RemoveDynamic(this, &AJTSCharacter::HandleGameplayPhaseChanged);
	}

	BoundGameState = NewGameState;
	if (NewGameState != nullptr)
	{
		NewGameState->OnGameplayPhaseChanged.AddDynamic(this, &AJTSCharacter::HandleGameplayPhaseChanged);
	}
}

void AJTSCharacter::UnbindGameState()
{
	if (AJTSGameState* const GameState = BoundGameState.Get())
	{
		GameState->OnGameplayPhaseChanged.RemoveDynamic(this, &AJTSCharacter::HandleGameplayPhaseChanged);
	}
	BoundGameState.Reset();
}

void AJTSCharacter::BindPlayerState()
{
	if (StellarWeaponComponent) StellarWeaponComponent->RefreshEquipmentBinding();
	AJTSPlayerState* const NewPlayerState = GetProgressionPlayerState();
	if (BoundPlayerState.Get() == NewPlayerState)
	{
		ApplyAvatarColor();
		ApplyProgressionMovementSpeed();
		if (IsValid(StaminaComponent)) StaminaComponent->RefreshCapacity();
		ApplyProgressionSurvivability();
		if (IsValid(InventoryComponent))
		{
			InventoryComponent->RefreshCapacityFromProgression();
		}
		return;
	}

	if (AJTSPlayerState* const PreviousPlayerState = BoundPlayerState.Get())
	{
		PreviousPlayerState->OnNetworkStateChanged.RemoveDynamic(this, &AJTSCharacter::HandlePlayerStateNetworkChanged);
	}

	BoundPlayerState = NewPlayerState;
	if (NewPlayerState != nullptr)
	{
		NewPlayerState->OnNetworkStateChanged.AddDynamic(this, &AJTSCharacter::HandlePlayerStateNetworkChanged);
	}
	ApplyAvatarColor();
	ApplyProgressionMovementSpeed();
	if (IsValid(StaminaComponent)) StaminaComponent->RefreshCapacity();
	ApplyProgressionSurvivability();
	if (IsValid(InventoryComponent))
	{
		InventoryComponent->RefreshCapacityFromProgression();
	}
}

void AJTSCharacter::UnbindPlayerState()
{
	if (AJTSPlayerState* const BoundState = BoundPlayerState.Get())
	{
		BoundState->OnNetworkStateChanged.RemoveDynamic(this, &AJTSCharacter::HandlePlayerStateNetworkChanged);
	}
	BoundPlayerState.Reset();
}

void AJTSCharacter::MoveForward(const FInputActionValue& Value)
{
	if (IsBoarded() || Controller == nullptr || Controller->IsMoveInputIgnored())
	{
		return;
	}

	const float MovementValue = Value.Get<float>();
	ClimbForwardInput = MovementValue;
	const bool bInputBlocked = IsGameplayInputBlocked();
	const auto* WaterMovement = Cast<UJTSCharacterMovementComponent>(GetCharacterMovement());
	if (WaterMovement && WaterMovement->IsPoolSwimming())
	{
		if (bInputBlocked) return;

		const auto* EnhancedInput = Cast<UEnhancedInputComponent>(BoundInputComponent.Get());
		const bool bManualDepth = EnhancedInput && (EnhancedInput->GetBoundActionValue(JumpAction).Get<bool>()
			|| EnhancedInput->GetBoundActionValue(ClimbAction).Get<bool>()
			|| EnhancedInput->GetBoundActionValue(FindObjectFast<UInputAction>(this, PoolDiveActionName)).Get<bool>());
		const FVector ViewForward = IsRealPlanetGameplayActive()
			? GetPlanetCameraForward(GetActivePlanetCameraUp())
			: Controller->GetControlRotation().Vector();
		// A steep downward stroke opts out of surface treading and automatic ladder entry.
		constexpr double SurfaceDiveThreshold = .42;
		const bool bSteeringDown = FVector::DotProduct(ViewForward, -WaterMovement->GetGravityDirection())
			* FMath::Sign(MovementValue) < -SurfaceDiveThreshold;
		if (!bManualDepth && !bSteeringDown && TryMovePoolLadder(*this, MovementValue, false)) return;
		if (!bManualDepth && (bSteeringDown || WaterMovement->IsPoolDiving()))
		{
			AddMovementInput(ViewForward, MovementValue);
			return;
		}

		FVector Forward, Right;
		GetMovementInputDirections(Forward, Right);
		AddMovementInput(Forward, MovementValue);
		return;
	}
	if (TryMovePoolLadder(*this, MovementValue, bInputBlocked)) return;
	if (const auto* Turner = GetActiveWindrowTurner())
	{
		if (Turner->bRideable && !bInputBlocked) AddMovementInput(GetActorForwardVector(), MovementValue);
		else if (!Turner->bBidirectional) AddMovementInput(GetWindrowPushDirection(), FMath::Max(0.f, MovementValue));
		return;
	}
	if (!FMath::IsNearlyZero(MovementValue) && IsValid(WallClimbComponent) && WallClimbComponent->IsClimbing())
	{
		const FVector Up = GetCharacterMovement() != nullptr
			? (-GetCharacterMovement()->GetGravityDirection()).GetSafeNormal()
			: FVector::UpVector;
		WallClimbComponent->SubmitClimbIntent(Up * FMath::Sign(MovementValue));
		return;
	}
	const UCharacterMovementComponent* const Movement = GetCharacterMovement();
	const bool bAscendingJump = IsValid(Movement) && Movement->IsFalling()
		&& FVector::DotProduct(Movement->Velocity, -Movement->GetGravityDirection()) > 0.0f;
	if (MovementValue > 0.3f && bPressedJump && !bAscendingJump
		&& !bRequireForwardReleaseToAutoAttach && CanUseNormalGameplayInput() && IsValid(WallClimbComponent))
	{
		if (WallClimbComponent->TryAutoAttach()) return;
	}
	if (!FMath::IsNearlyZero(MovementValue))
	{
		FVector ForwardDirection;
		FVector RightDirection;
		GetMovementInputDirections(ForwardDirection, RightDirection);
		AddMovementInput(ForwardDirection, MovementValue);
	}
}

void AJTSCharacter::MoveRight(const FInputActionValue& Value)
{
	if (IsBoarded() || Controller == nullptr || Controller->IsMoveInputIgnored())
	{
		return;
	}

	const float MovementValue = Value.Get<float>();
	ClimbRightInput = MovementValue;
	if (const auto* Movement = Cast<UJTSCharacterMovementComponent>(GetCharacterMovement());
		Movement && Movement->IsPoolClimbing()) return;
	if (const auto* Turner = GetActiveWindrowTurner())
	{
		if (Turner->CanSteer()) AddMovementInput(GetActorRightVector(), MovementValue);
		return;
	}
	if (!FMath::IsNearlyZero(MovementValue) && IsValid(WallClimbComponent) && WallClimbComponent->IsClimbing())
	{
		const FVector Up = GetCharacterMovement() != nullptr
			? (-GetCharacterMovement()->GetGravityDirection()).GetSafeNormal()
			: FVector::UpVector;
		const FVector WallRight = FVector::CrossProduct(WallClimbComponent->GetSurfaceNormal(), Up).GetSafeNormal();
		WallClimbComponent->SubmitClimbIntent(WallRight * FMath::Sign(MovementValue));
		return;
	}
	if (!FMath::IsNearlyZero(MovementValue))
	{
		FVector ForwardDirection;
		FVector RightDirection;
		GetMovementInputDirections(ForwardDirection, RightDirection);
		AddMovementInput(RightDirection, MovementValue);
	}
}

void AJTSCharacter::ClearMoveForward(const FInputActionValue& Value)
{
	ClimbForwardInput = 0.0f;
	bRequireForwardReleaseToAutoAttach = false;
}

void AJTSCharacter::ClearMoveRight(const FInputActionValue& Value)
{
	ClimbRightInput = 0.0f;
}

void AJTSCharacter::GetMovementInputDirections(FVector& OutForward, FVector& OutRight) const
{
	OutForward = FVector::ForwardVector;
	OutRight = FVector::RightVector;
	if (IsRealPlanetGameplayActive())
	{
		const FVector LocalUp = bPlanetFrameInitialized ? LastPlanetUp : GetDesiredPlanetUp();
		OutForward = GetStablePlanetTangent(LocalUp, GetPlanetCameraForward(GetActivePlanetCameraUp()));
		OutRight = FVector::CrossProduct(LocalUp, OutForward).GetSafeNormal();
		if (OutRight.IsNearlyZero())
		{
			OutRight = GetStablePlanetTangent(LocalUp, FVector::RightVector);
		}
		return;
	}

	if (Controller == nullptr)
	{
		return;
	}

	const FRotator ControlRotation = Controller->GetControlRotation();
	const FRotator YawRotation(0.0f, ControlRotation.Yaw, 0.0f);
	OutForward = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::X);
	OutRight = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y);
}

void AJTSCharacter::LookYaw(const FInputActionValue& Value)
{
	if (Controller && Controller->IsLookInputIgnored()) return;
	if (auto* Ship = GetBoardedSpacecraft())
	{
		const float Delta = Value.Get<float>() * Ship->GetFlightLookSensitivity();
		if (auto* PC = Cast<AJTSPlayerController>(Controller))
			PC->AddFlightOrbitInput(Ship, Delta, 0.f);
		return;
	}
	const auto* LocalSubsystem=GetGameInstance()?GetGameInstance()->GetSubsystem<UJTSLocalProfileSubsystem>():nullptr;
	const float UserSensitivity=LocalSubsystem && LocalSubsystem->Profile?LocalSubsystem->Profile->Sensitivity:1.f;
	if (IsRealPlanetGameplayActive())
	{
		const FVector CameraUp = GetActivePlanetCameraUp();
		PlanetCameraTangentForward = GetStablePlanetTangent(CameraUp, PlanetCameraTangentForward);
		const float YawDeltaRadians = FMath::DegreesToRadians(Value.Get<float>() * MouseSensitivityX * UserSensitivity);
		PlanetCameraTangentForward = FQuat(CameraUp, YawDeltaRadians).RotateVector(PlanetCameraTangentForward).GetSafeNormal();
		UpdatePlanetCameraFrame(CameraUp, 0.0f, false);
		return;
	}

	if (Controller != nullptr)
	{
		AddControllerYawInput(Value.Get<float>() * MouseSensitivityX * UserSensitivity);
	}
}

void AJTSCharacter::LookPitch(const FInputActionValue& Value)
{
	if (Controller && Controller->IsLookInputIgnored()) return;
	if (auto* Ship = GetBoardedSpacecraft())
	{
		const float Delta = Value.Get<float>() * Ship->GetFlightLookSensitivity();
		if (auto* PC = Cast<AJTSPlayerController>(Controller))
			PC->AddFlightOrbitInput(Ship, 0.f, PC->IsLookYAxisInverted() ? -Delta : Delta);
		return;
	}
	const auto* LocalSubsystem=GetGameInstance()?GetGameInstance()->GetSubsystem<UJTSLocalProfileSubsystem>():nullptr;
	const float UserSensitivity=LocalSubsystem && LocalSubsystem->Profile?LocalSubsystem->Profile->Sensitivity:1.f;
	if (IsRealPlanetGameplayActive())
	{
		const AJTSPlayerController* const PlayerController = Cast<AJTSPlayerController>(GetController());
		const float PitchDirection = PlayerController != nullptr && PlayerController->IsLookYAxisInverted() ? -1.0f : 1.0f;
		// Positive local camera pitch means look up. The default mouse mapping is therefore direct;
		// inversion remains a player-controller preference rather than a hidden engine-side sign flip.
		PlanetCameraPitch += Value.Get<float>() * MouseSensitivityY * PitchDirection * UserSensitivity;
		UpdatePlanetCameraFrame(GetActivePlanetCameraUp(), 0.0f, false);
		return;
	}

	if (Controller != nullptr)
	{
		const AJTSPlayerController* const PlayerController = Cast<AJTSPlayerController>(GetController());
		const float PitchDirection = PlayerController != nullptr && PlayerController->IsLookYAxisInverted() ? -1.0f : 1.0f;
		AddControllerPitchInput(Value.Get<float>() * MouseSensitivityY * PitchDirection * UserSensitivity);
	}
}

void AJTSCharacter::StartSprint(const FInputActionValue& Value)
{
	if (Controller && Controller->IsMoveInputIgnored()) return;
	bSprintInputActive = !IsBoarded();
	if (HasAuthority()) StaminaComponent->SetSprintRequested(bSprintInputActive);
	else ServerSetSprintIntent(bSprintInputActive);
	ApplyProgressionMovementSpeed();
}

void AJTSCharacter::StopSprint(const FInputActionValue& Value)
{
	bSprintInputActive = false;
	if (HasAuthority()) StaminaComponent->SetSprintRequested(false);
	else ServerSetSprintIntent(false);
	ApplyProgressionMovementSpeed();
}

void AJTSCharacter::ServerSetSprintIntent_Implementation(bool bRequested)
{
	bSprintInputActive = bRequested && !IsBoarded() && (!IsValid(HealthComponent) || !HealthComponent->IsDead());
	if (IsValid(StaminaComponent)) StaminaComponent->SetSprintRequested(bSprintInputActive);
	ApplyProgressionMovementSpeed();
}

void AJTSCharacter::HandleJumpStarted(const FInputActionValue& Value)
{
	if (ActiveWindrowTurner || bWindrowPushPress || (Controller && Controller->IsMoveInputIgnored())) return;
	const auto* WaterMovement = Cast<UJTSCharacterMovementComponent>(GetCharacterMovement());
	if (WaterMovement && (WaterMovement->IsPoolSwimming() || WaterMovement->IsPoolClimbing())) return;
	if (IsValid(WallClimbComponent) && WallClimbComponent->IsClimbing())
	{
		if (ClimbForwardInput < -0.3f)
		{
			WallClimbComponent->SubmitClimbDrop();
			return;
		}
		const FVector Up = GetCharacterMovement() != nullptr
			? (-GetCharacterMovement()->GetGravityDirection()).GetSafeNormal() : FVector::UpVector;
		const FVector WallRight = FVector::CrossProduct(WallClimbComponent->GetSurfaceNormal(), Up).GetSafeNormal();
		const float UpInput = ClimbForwardInput > 0.3f ? ClimbForwardInput
			: (FMath::Abs(ClimbRightInput) > 0.3f ? 0.0f : 1.0f);
		const FVector LeapDirection = (Up * UpInput + WallRight * ClimbRightInput).GetSafeNormal();
		WallClimbComponent->SubmitClimbLeap(LeapDirection);
		return;
	}
	if (!IsBoarded())
	{
		const UCharacterMovementComponent* const Movement = GetCharacterMovement();
		const bool bAscendingJump = IsValid(Movement) && Movement->IsFalling()
			&& FVector::DotProduct(Movement->Velocity, -Movement->GetGravityDirection()) > 0.0f;
		if (ClimbForwardInput > 0.3f && !bAscendingJump && !bRequireForwardReleaseToAutoAttach
			&& CanUseNormalGameplayInput() && IsValid(WallClimbComponent)
			&& WallClimbComponent->TryAutoAttach())
		{
			return;
		}
		if (CanJump() && IsValid(WallClimbComponent)) WallClimbComponent->ArmJumpGrab();
		// UE 5.8 CharacterMovement applies JumpZVelocity along LocalUp when custom gravity is active.
		// Keep the standard Jump path; do not inject a World-Z LaunchCharacter impulse.
		Jump();
	}
}

void AJTSCharacter::SwimUp(const FInputActionValue& Value)
{
	const auto* Movement = Cast<UJTSCharacterMovementComponent>(GetCharacterMovement());
	if (Movement && Movement->IsPoolSwimming() && !IsGameplayInputBlocked())
		AddMovementInput(-Movement->GetGravityDirection(), 1.6f);
}

void AJTSCharacter::SwimDown(const FInputActionValue& Value)
{
	const auto* Movement = Cast<UJTSCharacterMovementComponent>(GetCharacterMovement());
	if (Movement && Movement->IsPoolSwimming() && !IsGameplayInputBlocked())
		AddMovementInput(Movement->GetGravityDirection(), 1.6f);
}

void AJTSCharacter::HandleInteractStarted(const FInputActionValue& Value)
{
	static_cast<void>(Value);
	// E is a one-press world action. Check the modal shop first so it also remains
	// the lightweight close shortcut without sharing state with the boarding hold.
	if (AJTSPlayerController* const PlayerController = Cast<AJTSPlayerController>(GetController()))
	{
		if (PlayerController->IsSpaceShopOpen())
		{
			PlayerController->CloseSpaceShop();
			return;
		}
		if (PlayerController->IsMoonShopOpen())
		{
			PlayerController->CloseMoonShop();
			return;
		}
	}

	if (IsGameplayInputBlocked(IsFirstPersonView()))
	{
		return;
	}

	if (auto* Movement = Cast<UJTSCharacterMovementComponent>(GetCharacterMovement()); Movement && Movement->CanReleasePoolLadder())
	{
		Movement->RequestPoolLadderRelease();
		return;
	}

	if (IsBoarded())
	{
		if (AJTSSpacecraftActor* const Spacecraft = BoardedSpacecraft.Get())
		{
			if (AJTSPlayerController* const PlayerController = Cast<AJTSPlayerController>(GetController()))
			{
				PlayerController->ServerRequestClaimDriverSeat(Spacecraft);
			}
		}
		return;
	}

	if (InteractionComponent != nullptr)
	{
		InteractionComponent->TryInteract();
	}
}

void AJTSCharacter::HandleInteractReleased(const FInputActionValue& Value)
{
	if (InteractionComponent) InteractionComponent->CancelInteraction();
}

void AJTSCharacter::HandleBoardStarted(const FInputActionValue& Value)
{
	static_cast<void>(Value);
	if (IsGameplayInputBlocked())
	{
		return;
	}

	bInteractKeyHeld = true;
	if (IsBoarded())
	{
		bInteractKeyHeld = false;
		if (AJTSSpacecraftActor* const Spacecraft = BoardedSpacecraft.Get())
		{
			if (AJTSPlayerController* const PlayerController = Cast<AJTSPlayerController>(GetController()))
			{
				PlayerController->ServerRequestDisembarkSpacecraft(Spacecraft);
			}
		}
		return;
	}

	BeginBoardingHold();
}

void AJTSCharacter::HandleEquipStarted(const FInputActionValue& Value)
{
	static_cast<void>(Value);
	if (IsGameplayInputBlocked() || IsBoarded())
	{
		return;
	}
	if (InteractionComponent && InteractionComponent->TrySecondaryInteract())
	{
		return;
	}
	if (IsValid(InventoryComponent) && InventoryComponent->GetActiveItemId() == EJTSItemId::WaistLamp)
	{
		InventoryComponent->RequestToggleWaistLamp();
	}
	else if (HandScanner && HandScanner->CanScan())
	{
		HandScanner->RequestScan();
	}
}

void AJTSCharacter::HandleBoardTriggered(const FInputActionValue& Value)
{
	static_cast<void>(Value);
	if (IsGameplayInputBlocked() || IsBoarded())
	{
		return;
	}

	const bool bCanBeginBoarding = (BoundGameState.IsValid() && BoundGameState->IsEarthCollectionActive())
		|| IsSpaceWorldSurfaceGameplayActive();
	if (!bCanBeginBoarding || bBoardingHoldActive)
	{
		return;
	}
	if (bInteractKeyHeld)
	{
		return;
	}

	// A startup overlap can arrive after F begins evaluating. Re-check the same
	// view-gated hold path without turning ordinary E interactions into holds.
	bInteractKeyHeld = true;
	BeginBoardingHold();
}

void AJTSCharacter::HandleBoardCompleted(const FInputActionValue& Value)
{
	static_cast<void>(Value);
	bInteractKeyHeld = false;
	CancelBoardingHold();
}

void AJTSCharacter::HandleBoardCanceled(const FInputActionValue& Value)
{
	static_cast<void>(Value);
	bInteractKeyHeld = false;
	CancelBoardingHold();
}

void AJTSCharacter::HandleAttackStarted(const FInputActionValue& Value)
{
	if (!CanUseNormalGameplayInput() || UJTSMarsPerceptionSubsystem::IsSubmerged(this)
		|| (IsValid(WallClimbComponent) && WallClimbComponent->IsClimbing()))
	{
		return;
	}

	if (ActiveWindrowTurner && ActiveWindrowTurner->bRideable)
	{
		ServerEndWindrowPush();
		return;
	}
	if (ActiveWindrowTurner || bWindrowPushPress) return;
	InteractionComponent->RefreshInteractable();
	if (InventoryComponent && InventoryComponent->GetActiveItemId()==EJTSItemId::EcoProbeSpade)
	{
		if (auto* Focus=FindComponentByClass<UJTSMarsMixFocusController>())
			Focus->UseSpade(Cast<AJTSMarsEcoStation>(InteractionComponent->GetCurrentInteractable()));
		return;
	}
	auto* Turner = Cast<AJTSWindrowTurner>(InteractionComponent->GetCurrentInteractable());
	const bool bAiming = (StellarWeaponComponent && StellarWeaponComponent->IsAiming())
		|| (RangedWeaponComponent && RangedWeaponComponent->IsAiming());
	if ((!Turner || !Turner->bWalkBehind) && !bAiming)
	{
		Turner = AJTSWindrowTurner::FindReachablePushHandle(*this);
	}
	if (Turner && Turner->bWalkBehind)
	{
		bWindrowPushPress = !Turner->bRideable;
		ServerBeginWindrowPush(Turner);
		return;
	}
	if (StellarWeaponComponent && StellarWeaponComponent->HasActiveWeapon())
	{
		StellarWeaponComponent->SetPrimary(true);
		return;
	}
	if (InventoryComponent && InventoryComponent->GetActiveItemId() == EJTSItemId::NoctisEMP)
	{
		FVector Origin, Direction;
		if (RangedWeaponComponent && RangedWeaponComponent->GetCameraRay(Origin, Direction))
			InventoryComponent->ServerThrowNoctisEMP(InventoryComponent->GetActiveItem().InstanceId, Direction);
		return;
	}
	if (IsValid(RangedWeaponComponent) && RangedWeaponComponent->HasActiveRangedWeapon())
	{
		RangedWeaponComponent->StartFire();
		return;
	}
	if (IsValid(MeleeComponent))
	{
		MeleeComponent->AttackPressed();
	}
}

void AJTSCharacter::HandleConsumeSupply(const FInputActionValue& Value)
{
	if (CanUseNormalGameplayInput()) InteractionComponent->TryConsumeSupply();
}

bool AJTSCharacter::GetViewTangentForward(FVector& OutForward) const
{
	if (IsRealPlanetGameplayActive())
	{
		const FVector LocalUp = bPlanetFrameInitialized ? LastPlanetUp : GetDesiredPlanetUp();
		OutForward = GetStablePlanetTangent(LocalUp, GetPlanetCameraForward(GetActivePlanetCameraUp()));
		return !OutForward.IsNearlyZero();
	}
	if (Controller == nullptr)
	{
		return false;
	}

	const FRotator YawRotation(0.0f, Controller->GetControlRotation().Yaw, 0.0f);
	OutForward = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::X);
	return !OutForward.IsNearlyZero();
}

float AJTSCharacter::GetViewBodyYawDeltaDegrees(const FVector& ViewForward) const
{
	const FVector BodyForward = GetActorForwardVector().GetSafeNormal();
	const FVector Desired = ViewForward.GetSafeNormal();
	if (BodyForward.IsNearlyZero() || Desired.IsNearlyZero())
	{
		return 0.0f;
	}

	const FVector Up = IsRealPlanetGameplayActive()
		? (bPlanetFrameInitialized ? LastPlanetUp : GetDesiredPlanetUp())
		: GetActorUpVector();
	const float Signed = FMath::RadiansToDegrees(FMath::Atan2(
		FVector::DotProduct(FVector::CrossProduct(BodyForward, Desired), Up),
		FVector::DotProduct(BodyForward, Desired)));
	return FRotator::NormalizeAxis(Signed);
}

bool AJTSCharacter::IsSupportedByFloor() const
{
	const UCharacterMovementComponent* const Movement = GetCharacterMovement();
	return IsValid(Movement)
		&& (Movement->IsMovingOnGround()
			|| (Movement->CurrentFloor.bBlockingHit && !Movement->CurrentFloor.bLineTrace));
}

bool AJTSCharacter::IsMovingOnFoot() const
{
	const UCharacterMovementComponent* const Movement = GetCharacterMovement();
	return IsValid(Movement) && Movement->Velocity.SizeSquared() > FMath::Square(40.0f)
		&& IsSupportedByFloor();
}

bool AJTSCharacter::GetDesiredFeetForward(FVector& OutForward) const
{
	const UCharacterMovementComponent* const Movement = GetCharacterMovement();
	if (!IsValid(Movement))
	{
		return false;
	}

	const FVector Up = IsRealPlanetGameplayActive()
		? (bPlanetFrameInitialized ? LastPlanetUp : GetDesiredPlanetUp())
		: GetActorUpVector();
	// Face the requested direction as soon as a grounded turn begins. Waiting for
	// velocity to swing around made a reversal feel delayed by braking and then by
	// a second body rotation. Remote pawns use CharacterMovement's server input.
	if (IsSupportedByFloor())
	{
		FVector MoveIntent = FVector::ZeroVector;
		if (IsLocallyControlled())
		{
			FVector InputForward;
			FVector InputRight;
			GetMovementInputDirections(InputForward, InputRight);
			MoveIntent = InputForward * ClimbForwardInput + InputRight * ClimbRightInput;
		}
		else
		{
			MoveIntent = Movement->GetCurrentAcceleration();
		}
		const FVector TangentIntent = FVector::VectorPlaneProject(MoveIntent, Up);
		if (TangentIntent.SizeSquared() > FMath::Square(0.1f))
		{
			OutForward = TangentIntent.GetSafeNormal();
			return true;
		}
	}
	const FVector TangentVelocity = FVector::VectorPlaneProject(Movement->Velocity, Up);
	if (TangentVelocity.SizeSquared() <= FMath::Square(40.0f))
	{
		return false;
	}

	OutForward = TangentVelocity.GetSafeNormal();
	return !OutForward.IsNearlyZero();
}

void AJTSCharacter::HandleClimbStarted(const FInputActionValue& Value)
{
	if (CanUseNormalGameplayInput() && IsValid(WallClimbComponent) && WallClimbComponent->IsClimbing())
	{
		if (ClimbForwardInput > 0.3f)
		{
			bRequireForwardReleaseToAutoAttach = true;
		}
		WallClimbComponent->ToggleAttach();
	}
}

void AJTSCharacter::StepBodyTowardView(const FVector& ViewForward, float DeltaSeconds, bool bUsePlanetFrame)
{
	const float YawDelta = GetViewBodyYawDeltaDegrees(ViewForward);
	const float AbsYaw = FMath::Abs(YawDelta);
	const UCharacterMovementComponent* const Movement = GetCharacterMovement();
	const bool bAirborne = bPressedJump || (IsValid(Movement) && Movement->IsFalling() && !IsSupportedByFloor());
	// Ordinary third person uses travel velocity in the air and never shuffles
	// while airborne. Aim and first person continue to follow the camera.
	const bool bHasMoveIntent = FMath::Square(ClimbForwardInput) + FMath::Square(ClimbRightInput) > 0.01f
		|| (IsValid(Movement) && Movement->GetCurrentAcceleration().SizeSquared() > FMath::Square(1.0f));
	const bool bPlayShuffle = !bAirborne && (IsMovingOnFoot() || bHasMoveIntent);
	const bool bTurnBody = bPlayShuffle || bAirborne;
	const float TargetShuffle = bPlayShuffle && AbsYaw > 6.0f
		? FMath::Clamp((AbsYaw - 6.0f) / 54.0f, 0.0f, 1.0f) : 0.0f;
	TurnShuffleAlpha = FMath::FInterpTo(TurnShuffleAlpha, TargetShuffle, DeltaSeconds, bPlayShuffle ? 10.0f : 6.0f);
	if (!bTurnBody)
	{
		TurnVelocityDegreesPerSecond = FMath::FInterpConstantTo(TurnVelocityDegreesPerSecond,
			0.0f, DeltaSeconds, BodyTurnBrakingDegreesPerSecondSquared);
		return;
	}

	// Build speed for a few frames, then brake into the target. A click remembers
	// its captured heading; moving the camera afterward does not redirect it.
	const float MaxSpeed = FMath::Max(60.0f, FootShuffleDegreesPerSecond);
	const float Acceleration = FMath::Max(100.0f, BodyTurnAccelerationDegreesPerSecondSquared);
	const float Braking = FMath::Max(100.0f, BodyTurnBrakingDegreesPerSecondSquared);
	const float DesiredSpeed = FMath::Sign(YawDelta)
		* FMath::Min(MaxSpeed, FMath::Sqrt(2.0f * Braking * AbsYaw));
	const float StartingSpeed = TurnVelocityDegreesPerSecond;
	TurnVelocityDegreesPerSecond = FMath::FInterpConstantTo(StartingSpeed, DesiredSpeed,
		DeltaSeconds, Acceleration * (StartingSpeed * DesiredSpeed < 0.0f ? 1.5f : 1.0f));
	const float TurnAmount = (StartingSpeed + TurnVelocityDegreesPerSecond) * 0.5f * DeltaSeconds;
	const float StepDegrees = FMath::Sign(YawDelta) * FMath::Clamp(
		TurnAmount * FMath::Sign(YawDelta), 0.0f, AbsYaw);
	if (AbsYaw < 0.75f)
	{
		TurnVelocityDegreesPerSecond = 0.0f;
		return;
	}
	if (FMath::IsNearlyZero(StepDegrees))
	{
		return;
	}
	TurnDirectionSign = FMath::Sign(StepDegrees);
	if (FMath::Abs(StepDegrees) >= AbsYaw - KINDA_SMALL_NUMBER)
	{
		TurnVelocityDegreesPerSecond = 0.0f;
	}

	const FVector Up = bUsePlanetFrame
		? (bPlanetFrameInitialized ? LastPlanetUp : GetDesiredPlanetUp())
		: GetActorUpVector();
	const FQuat Turn(Up, FMath::DegreesToRadians(StepDegrees));
	if (bUsePlanetFrame)
	{
		PlanetBodyForward = GetStablePlanetTangent(Up, Turn.RotateVector(PlanetBodyForward));
		SetActorRotation(FRotationMatrix::MakeFromXZ(PlanetBodyForward, Up).ToQuat());
	}
	else
	{
		SetActorRotation(Turn * GetActorQuat());
	}
}

void AJTSCharacter::UpdateFacingPresentation(float DeltaSeconds)
{
	if (!HasAuthority() && !IsLocallyControlled()) return; // Simulated proxies follow server movement rotation.
	const auto* WaterMovement = Cast<UJTSCharacterMovementComponent>(GetCharacterMovement());
	const bool bWaterTraversal = WaterMovement && (WaterMovement->IsPoolSwimming() || WaterMovement->IsPoolClimbing());
	if (bWaterTraversal || GetActiveWindrowTurner() || IsBoarded() || (IsValid(WallClimbComponent) && WallClimbComponent->IsClimbing()))
	{
		TurnShuffleAlpha = FMath::FInterpTo(TurnShuffleAlpha, 0.0f, DeltaSeconds, 8.0f);
		TurnVelocityDegreesPerSecond = 0.0f;
		return;
	}

	// Keep CharacterMovement from turning toward camera-relative input during a
	// jump. The presentation turn below follows planar velocity at a limited rate.
	bUseControllerRotationYaw = false;
	if (UCharacterMovementComponent* const Movement = GetCharacterMovement())
	{
		// Body yaw has one writer. CharacterMovement must not apply a second turn afterward.
		Movement->bOrientRotationToMovement = false;
		Movement->bUseControllerDesiredRotation = false;
	}

	if (ApplyCombatFacing(GetActorUpVector())) return;

	FVector FeetForward = FVector::ZeroVector;
	if (!GetDesiredFeetForward(FeetForward))
	{
		TurnShuffleAlpha = FMath::FInterpTo(TurnShuffleAlpha, 0.0f, DeltaSeconds, 8.0f);
		TurnVelocityDegreesPerSecond = FMath::FInterpConstantTo(TurnVelocityDegreesPerSecond,
			0.0f, DeltaSeconds, BodyTurnBrakingDegreesPerSecondSquared);
		return;
	}

	// Grounded ordinary third person follows the walk direction. In the air it
	// continues from the movement heading without a camera-driven snap.
	const bool bUsePlanetFrame = IsRealPlanetGameplayActive();
	StepBodyTowardView(FeetForward, DeltaSeconds, bUsePlanetFrame);
}

void AJTSCharacter::HandleAttackReleased(const FInputActionValue& Value)
{
	if (bWindrowPushPress || (ActiveWindrowTurner && !ActiveWindrowTurner->bRideable))
	{
		bWindrowPushPress = false;
		ServerEndWindrowPush();
		return;
	}
	if (StellarWeaponComponent) StellarWeaponComponent->SetPrimary(false);
	// Release must always be forwarded so a blocked UI or phase transition cannot leave the hold state stuck.
	if (IsValid(RangedWeaponComponent))
	{
		RangedWeaponComponent->StopFire();
	}
	if (IsValid(MeleeComponent))
	{
		MeleeComponent->AttackReleased();
	}
}

void AJTSCharacter::HandleMeleeAttackStarted(EJTSAttackType AttackType)
{
	if (!IsValid(MeleeComponent))
	{
		return;
	}
	if (AttackType != EJTSAttackType::Punch)
	{
		if (UJTSWeaponVisualComponent* Visual = FindComponentByClass<UJTSWeaponVisualComponent>())
		{
			Visual->PlayMeleeSwingPresentation();
		}
		return;
	}

	PlayUnarmedPunchPresentation(
		MeleeComponent->IsCurrentPunchLeft(),
		MeleeComponent->IsContinuingUnarmedCombo());
}

void AJTSCharacter::HandleMeleeAttackFinished(EJTSAttackType AttackType)
{
	if (AttackType == EJTSAttackType::Punch)
	{
		StopUnarmedPunchPresentation();
	}
}

void AJTSCharacter::HandleAimStarted(const FInputActionValue& Value)
{
	static_cast<void>(Value);
	if (StellarWeaponComponent && StellarWeaponComponent->HasActiveWeapon())
	{
		StellarWeaponComponent->SetSecondary(true);
		return;
	}
	if (!CanUseNormalGameplayInput() || (IsValid(WallClimbComponent) && WallClimbComponent->IsClimbing())
		|| !IsValid(RangedWeaponComponent))
	{
		return;
	}
	if (InventoryComponent && InventoryComponent->GetActiveItemId()==EJTSItemId::EcoProbeSpade)
	{
		if (auto* Focus=FindComponentByClass<UJTSMarsMixFocusController>()) Focus->SetProbing(true);
		return;
	}
	RangedWeaponComponent->StartAim();
}

void AJTSCharacter::HandleReloadStarted(const FInputActionValue& Value)
{
	static_cast<void>(Value);
	if (CanUseNormalGameplayInput() && IsValid(RangedWeaponComponent))
	{
		RangedWeaponComponent->RequestReload();
	}
}

void AJTSCharacter::HandleCycleStellarWeapon(const FInputActionValue& Value)
{
	static_cast<void>(Value);
	if (CanUseNormalGameplayInput() && StellarWeaponComponent) StellarWeaponComponent->CycleWeapon();
}

void AJTSCharacter::HandleWeaponUtilityStarted(const FInputActionValue& Value)
{
	if (!CanUseNormalGameplayInput()) return;
	if ((!StellarWeaponComponent || !StellarWeaponComponent->HasActiveWeapon())
		&& IsValid(RangedWeaponComponent) && RangedWeaponComponent->HasActiveRangedWeapon())
	{
		HandleReloadStarted(Value);
		return;
	}
	if (StellarWeaponComponent) StellarWeaponComponent->CycleWeapon();
}

void AJTSCharacter::HandleReturnToNormalWeapon(const FInputActionValue& Value)
{
	if (CanUseNormalGameplayInput() && StellarWeaponComponent) StellarWeaponComponent->ReturnToNormalWeapon();
}

void AJTSCharacter::HandleAimReleased(const FInputActionValue& Value)
{
	static_cast<void>(Value);
	if (auto* Focus=FindComponentByClass<UJTSMarsMixFocusController>()) Focus->SetProbing(false);
	if (StellarWeaponComponent) StellarWeaponComponent->SetSecondary(false);
	if (IsValid(RangedWeaponComponent))
	{
		RangedWeaponComponent->StopAim();
	}
}

void AJTSCharacter::HandleToggleCameraStarted(const FInputActionValue& Value)
{
	if (!CanUseNormalGameplayInput(false))
	{
		return;
	}

	bFirstPersonView = !bFirstPersonView;
	if (!bFirstPersonView) ReleaseCommunicatorCursor();
	if (IsCommunicatorFocused()) RequestCommunicatorFocus(true);
	ApplyCameraView();
}

void AJTSCharacter::HandleCameraZoom(const FInputActionValue& Value)
{
	if (bFirstPersonView || !CanUseNormalGameplayInput(false))
	{
		return;
	}

	// Scroll changes the third-person camera distance for every held item.
	AdjustThirdPersonCameraDistance(Value.Get<float>());
}

void AJTSCharacter::HandleQuickbarSlotOneStarted(const FInputActionValue& Value)
{
	SelectQuickbarSlotByPage(0);
}

void AJTSCharacter::HandleQuickbarSlotTwoStarted(const FInputActionValue& Value)
{
	SelectQuickbarSlotByPage(1);
}

void AJTSCharacter::HandleQuickbarSlotThreeStarted(const FInputActionValue& Value)
{
	SelectQuickbarSlotByPage(2);
}

void AJTSCharacter::HandleQuickbarSlotFourStarted(const FInputActionValue& Value)
{
	SelectQuickbarSlotByPage(3);
}

void AJTSCharacter::HandleQuickbarSlotFiveStarted(const FInputActionValue& Value)
{
	SelectQuickbarSlotByPage(4);
}

void AJTSCharacter::HandleQuickbarSlotSixStarted(const FInputActionValue& Value)
{
	SelectQuickbarSlotByPage(5);
}

void AJTSCharacter::HandleQuickbarSlotSevenStarted(const FInputActionValue& Value)
{
	SelectQuickbarSlotByPage(6);
}

void AJTSCharacter::HandleQuickbarSlotEightStarted(const FInputActionValue& Value)
{
	SelectQuickbarSlotByPage(7);
}

void AJTSCharacter::HandleQuickbarSlotNineStarted(const FInputActionValue& Value)
{
	SelectQuickbarSlotByPage(8);
}

void AJTSCharacter::HandlePreviousQuickbarPageStarted(const FInputActionValue& Value)
{
	if (TryMovePoolLadder(*this, 1.f, IsGameplayInputBlocked())) return;
	if (IsCommunicatorFocused()) RequestCommunicatorFocus(false);
	if (CanUseNormalGameplayInput() && IsValid(InventoryComponent))
	{
		InventoryComponent->SelectQuickbarPage(InventoryComponent->GetQuickbarPageIndex() - 1);
	}
}

void AJTSCharacter::HandleNextQuickbarPageStarted(const FInputActionValue& Value)
{
	if (TryMovePoolLadder(*this, -1.f, IsGameplayInputBlocked())) return;
	if (IsCommunicatorFocused()) RequestCommunicatorFocus(false);
	if (CanUseNormalGameplayInput() && IsValid(InventoryComponent))
	{
		InventoryComponent->SelectQuickbarPage(InventoryComponent->GetQuickbarPageIndex() + 1);
	}
}

void AJTSCharacter::HandleDiscardItemStarted(const FInputActionValue& Value)
{
	BeginItemDiscardHold();
}

void AJTSCharacter::HandleDiscardItemReleased(const FInputActionValue& Value)
{
	EndItemDiscardHold();
}

void AJTSCharacter::SelectQuickbarSlotByPage(int32 SlotIndexInPage)
{
	if (IsCommunicatorFocused()) RequestCommunicatorFocus(false);
	if (!CanUseNormalGameplayInput() || !IsValid(InventoryComponent)
		|| SlotIndexInPage < 0 || SlotIndexInPage >= UJTSInventoryComponent::MaximumQuickbarSlots)
	{
		return;
	}

	const int32 SlotIndex = InventoryComponent->GetQuickbarPageStart() + SlotIndexInPage;
	if (SlotIndex < InventoryComponent->GetInventoryCapacity())
	{
		if (StellarWeaponComponent) StellarWeaponComponent->ReturnToNormalWeapon();
		InventoryComponent->SelectQuickbarSlot(SlotIndex);
	}
}

void AJTSCharacter::BeginItemDiscardHold()
{
	if (!CanUseNormalGameplayInput() || !IsValid(InventoryComponent))
	{
		return;
	}

	CancelItemDiscardHold();
	UWorld* const World = GetWorld();
	if (World == nullptr)
	{
		return;
	}

	const int32 SlotIndex = InventoryComponent->GetSelectedQuickbarSlot();
	if (!InventoryComponent->CanDiscardItemAtSlot(SlotIndex)) return;

	HeldItemDiscardSlotIndex = SlotIndex;
	bItemDiscardHoldCompleted = false;
	ItemDiscardHoldStartTime = static_cast<double>(World->GetTimeSeconds());
	World->GetTimerManager().SetTimer(
		ItemDiscardHoldTimerHandle,
		this,
		&AJTSCharacter::CompleteItemDiscardHold,
		FMath::Max(0.1f, ItemDestroyHoldDuration),
		false);
}

void AJTSCharacter::EndItemDiscardHold()
{
	if (HeldItemDiscardSlotIndex == INDEX_NONE)
	{
		return;
	}

	const int32 SlotIndex = HeldItemDiscardSlotIndex;
	const bool bShouldDrop = !bItemDiscardHoldCompleted;
	CancelItemDiscardHold();
	if (!bShouldDrop || !CanUseNormalGameplayInput() || !IsValid(InventoryComponent))
	{
		return;
	}

	const FJTSItemInstance Item = InventoryComponent->GetItemAtSlot(SlotIndex);
	if (Item.IsEmpty())
	{
		return;
	}
	if (Item.StackCount > 1)
	{
		if (AJTSPlayerController* const PlayerController = Cast<AJTSPlayerController>(GetController()))
		{
			PlayerController->OpenInventoryQuantityDialog(SlotIndex, false);
		}
		return;
	}
	if (AJTSPlayerController* const PlayerController = Cast<AJTSPlayerController>(GetController()))
	{
		PlayerController->ServerRequestInventoryQuantityAction(SlotIndex, 1, false);
	}
}

void AJTSCharacter::CancelItemDiscardHold()
{
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ItemDiscardHoldTimerHandle);
	}

	HeldItemDiscardSlotIndex = INDEX_NONE;
	ItemDiscardHoldStartTime = 0.0;
	bItemDiscardHoldCompleted = false;
}

void AJTSCharacter::CompleteItemDiscardHold()
{
	if (!CanUseNormalGameplayInput() || !IsValid(InventoryComponent) || HeldItemDiscardSlotIndex == INDEX_NONE)
	{
		CancelItemDiscardHold();
		return;
	}

	const int32 SlotIndex = HeldItemDiscardSlotIndex;
	const FJTSItemInstance Item = InventoryComponent->GetItemAtSlot(SlotIndex);
	bItemDiscardHoldCompleted = true;
	if (Item.StackCount > 1)
	{
		if (AJTSPlayerController* const PlayerController = Cast<AJTSPlayerController>(GetController()))
		{
			PlayerController->OpenInventoryQuantityDialog(SlotIndex, true);
		}
	}
	else if (!Item.IsEmpty())
	{
		if (AJTSPlayerController* const PlayerController = Cast<AJTSPlayerController>(GetController()))
		{
			PlayerController->ServerRequestInventoryQuantityAction(SlotIndex, 1, true);
		}
	}

	HeldItemDiscardSlotIndex = INDEX_NONE;
	ItemDiscardHoldStartTime = 0.0;
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ItemDiscardHoldTimerHandle);
	}
}

bool AJTSCharacter::CanBeCarriedByWind() const
{
    return !bWindCarried && !IsBoarded() && !GetHealthComponent()->IsDead()
        && GetWorld()->GetTimeSeconds()>=WindImmuneUntil;
}

void AJTSCharacter::SetWindCarried(bool bCarried,float ImmunitySeconds)
{
    if (!HasAuthority()) return;
    bWindCarried=bCarried;
    if (!bCarried) WindImmuneUntil=GetWorld()->GetTimeSeconds()+ImmunitySeconds;
    OnRep_WindCarried();
    ForceNetUpdate();
}

void AJTSCharacter::OnRep_WindCarried()
{
    if (bWindCarried)
    {
        if (HasAuthority() || IsLocallyControlled())
        {
            bInteractKeyHeld=false;
            CancelBoardingHold();
            CancelItemDiscardHold();
            if (InteractionComponent) InteractionComponent->CancelInteraction();
            if (RangedWeaponComponent) RangedWeaponComponent->StopFire();
            if (StellarWeaponComponent) StellarWeaponComponent->StopChannels();
            if (MeleeComponent) MeleeComponent->StopAttack();
            if (WallClimbComponent && WallClimbComponent->IsClimbing()) WallClimbComponent->SubmitClimbDrop();
        }
        GetCharacterMovement()->StopMovementImmediately();
        GetCharacterMovement()->DisableMovement();
    }
    else if (!IsBoarded() && GetCharacterMovement()->MovementMode==MOVE_None)
        GetCharacterMovement()->SetMovementMode(MOVE_Falling);
}

bool AJTSCharacter::CanUseNormalGameplayInput(bool bIncludeCommunicator) const
{
	return !IsBoarded()
		&& ((BoundGameState.IsValid() && (BoundGameState->IsEarthCollectionActive() || BoundGameState->IsMoonExploration()))
			|| IsSpaceWorldSurfaceGameplayActive())
		&& !IsGameplayInputBlocked(bIncludeCommunicator);
}

bool AJTSCharacter::IsSpaceWorldSurfaceGameplayActive() const
{
	const AJTSSpaceWorldManager* const Manager = AJTSSpaceWorldManager::FindSpaceWorldManager(this);
	return IsValid(Manager) && Manager->IsSurfaceGameplayReady();
}

bool AJTSCharacter::IsRealPlanetGameplayActive() const
{
	const AJTSPlanetAnchor* const Planet = GameplayPlanet.Get();
	return IsValid(Planet) && IsPlanetGravityEnabled();
}

FVector AJTSCharacter::GetDesiredPlanetUp() const
{
	if (const UCharacterMovementComponent* const MovementComponent = GetCharacterMovement();
		IsValid(MovementComponent))
	{
		const FVector GravityDirection = MovementComponent->GetGravityDirection();
		if (!GravityDirection.IsNearlyZero())
		{
			return -GravityDirection.GetSafeNormal();
		}
	}

	return GetActorUpVector().GetSafeNormal();
}

FVector AJTSCharacter::GetActivePlanetCameraUp() const
{
	return bPlanetCameraFrameInitialized
		? LastPlanetCameraUp.GetSafeNormal()
		: (bPlanetFrameInitialized ? LastPlanetUp.GetSafeNormal() : GetDesiredPlanetUp());
}

FVector AJTSCharacter::SmoothRotateDirection(
	const FVector& CurrentDir,
	const FVector& TargetDir,
	float DeltaSeconds,
	float InterpSpeed,
	float MaxDegreesPerSecond)
{
	const FVector SafeCurrent = CurrentDir.GetSafeNormal();
	const FVector SafeTarget = TargetDir.GetSafeNormal();
	if (SafeCurrent.IsNearlyZero() || SafeTarget.IsNearlyZero() || DeltaSeconds <= 0.0f)
	{
		return SafeTarget.IsNearlyZero() ? SafeCurrent : SafeTarget;
	}

	const float CosAngle = FMath::Clamp(FVector::DotProduct(SafeCurrent, SafeTarget), -1.0f, 1.0f);
	const float AngleRad = FMath::Acos(CosAngle);
	if (AngleRad <= UE_KINDA_SMALL_NUMBER)
	{
		return SafeTarget;
	}

	const float Alpha = 1.0f - FMath::Exp(-FMath::Max(0.1f, InterpSpeed) * DeltaSeconds);
	const float MaxStepRad = FMath::DegreesToRadians(FMath::Max(1.0f, MaxDegreesPerSecond)) * DeltaSeconds;
	const float StepRad = FMath::Min(AngleRad * Alpha, MaxStepRad);
	const float BlendT = FMath::Clamp(StepRad / AngleRad, 0.0f, 1.0f);
	const FQuat DeltaQuat = FQuat::FindBetweenNormals(SafeCurrent, SafeTarget);
	return FQuat::Slerp(FQuat::Identity, DeltaQuat, BlendT).RotateVector(SafeCurrent).GetSafeNormal();
}

FVector AJTSCharacter::GetStablePlanetTangent(const FVector& UpVector, const FVector& PreferredDirection) const
{
	const FVector SafeUp = UpVector.GetSafeNormal();
	FVector Tangent = FVector::VectorPlaneProject(PreferredDirection, SafeUp).GetSafeNormal();
	if (!Tangent.IsNearlyZero())
	{
		return Tangent;
	}

	// This is a fallback only; normal movement and camera orientation are parallel-transported from prior frames.
	const FVector ReferenceAxis = FMath::Abs(SafeUp.Z) < 0.9f ? FVector::UpVector : FVector::ForwardVector;
	Tangent = FVector::CrossProduct(ReferenceAxis, SafeUp).GetSafeNormal();
	if (Tangent.IsNearlyZero())
	{
		Tangent = FVector::CrossProduct(FVector::RightVector, SafeUp).GetSafeNormal();
	}
	return Tangent;
}

void AJTSCharacter::UpdatePlanetGameplayFrame(float DeltaSeconds)
{
	const FVector DesiredUp = GetDesiredPlanetUp();
	if (DesiredUp.IsNearlyZero())
	{
		return;
	}

	// Keep the camera frame current before evaluating FaceCamera body yaw. Both frames still use the
	// planet-local up vector, so this does not introduce World-Z orientation into SpaceWorld.
	if (IsLocallyControlled())
	{
		UpdatePlanetCameraFrame(DesiredUp, DeltaSeconds);
	}
	if (HasAuthority() || IsLocallyControlled())
	{
		UpdatePlanetBodyOrientation(DesiredUp, DeltaSeconds);
	}

	if (bDebugPlanetSurface && IsValid(GameplayPlanet))
	{
		const FVector CharacterLocation = GetActorLocation();
		DrawDebugLine(GetWorld(), CharacterLocation, GameplayPlanet->GetPlanetCenter(), FColor::Cyan, false, -1.0f, 0, 1.0f);
		DrawDebugDirectionalArrow(GetWorld(), CharacterLocation, CharacterLocation + LastPlanetUp * 220.0f, 30.0f, FColor::Green, false, -1.0f, 0, 1.5f);
		DrawDebugString(
			GetWorld(),
			CharacterLocation + LastPlanetUp * 150.0f,
			FString::Printf(TEXT("Planet=%s  ApproxAltitude=%.1f"),
				*GameplayPlanet->GetPlanetId().ToString(),
				GameplayPlanet->GetApproximateAltitude(CharacterLocation)),
			nullptr,
			FColor::White,
			0.0f,
			true,
			1.0f);
	}
}

void AJTSCharacter::AlignBodyForAction(const FVector& Forward)
{
	AlignBodyForAction(Forward, GetActorUpVector());
}

void AJTSCharacter::AlignBodyForAction(const FVector& Forward, const FVector& Up)
{
	const FVector Heading = FVector::VectorPlaneProject(Forward, Up).GetSafeNormal();
	if (Heading.IsNearlyZero()) return;
	PlanetBodyForward = Heading;
	TurnVelocityDegreesPerSecond = 0;
	TurnShuffleAlpha = 0.0f;
	SetActorRotation(FRotationMatrix::MakeFromXZ(Heading, Up).ToQuat());
}

bool AJTSCharacter::ApplyCombatFacing(const FVector& Up)
{
	FVector Forward;
	const auto* Facing = FindComponentByClass<UJTSCombatFacingComponent>();
	if (!Facing || !Facing->GetDesiredFacing(Forward)) return false;
	AlignBodyForAction(Forward, Up);
	return true;
}

void AJTSCharacter::UpdatePlanetBodyOrientation(const FVector& DesiredUp, float DeltaSeconds)
{
	if (IsValid(WallClimbComponent) && WallClimbComponent->IsClimbing())
	{
		TurnShuffleAlpha = 0.0f;
		return;
	}
	const FVector TargetUp = DesiredUp.GetSafeNormal();
	if (!bPlanetFrameInitialized)
	{
		LastPlanetUp = TargetUp;
		PlanetBodyForward = GetStablePlanetTangent(TargetUp, GetActorForwardVector());
		bPlanetFrameInitialized = true;
	}
	else
	{
		const FVector NextBodyUp = DeltaSeconds > 0.0f
			? SmoothRotateDirection(LastPlanetUp, TargetUp, DeltaSeconds, PlanetOrientationInterpolationSpeed, 180.0f)
			: TargetUp;
		const FQuat ParallelTransport = FQuat::FindBetweenNormals(LastPlanetUp, NextBodyUp);
		PlanetBodyForward = GetStablePlanetTangent(NextBodyUp, ParallelTransport.RotateVector(PlanetBodyForward));
		LastPlanetUp = NextBodyUp;
	}

	GetCharacterMovement()->bOrientRotationToMovement = false;
	const auto* Movement = Cast<UJTSCharacterMovementComponent>(GetCharacterMovement());
	if (Movement && (Movement->IsPoolSwimming() || Movement->IsPoolClimbing()))
	{
		PlanetBodyForward = GetStablePlanetTangent(LastPlanetUp, GetActorForwardVector());
		TurnShuffleAlpha = 0.0f;
		return;
	}
	if (const auto* Turner = GetActiveWindrowTurner())
	{
		if (!Turner->CanSteer()) AlignBodyForAction(GetWindrowPushDirection(), Turner->GetTrackUp());
		return;
	}
	if (ApplyCombatFacing(LastPlanetUp)) return;
	if (PlanetBodyFacingMode == EJTSPlanetBodyFacingMode::FaceCamera
		&& (!IsCommunicatorFocused() || IsCommunicatorFocusedInFirstPerson()))
	{
		// Do not enable bUseControllerRotationYaw here: controller rotation also contains the
		// gravity-relative pitch/roll used by the absolute camera. Only the local tangent yaw belongs
		// to the character body.
		const FVector CameraDirection = !IsLocallyControlled() && Controller != nullptr
			? Controller->GetControlRotation().Vector() : PlanetCameraTangentForward;
		PlanetBodyForward = GetStablePlanetTangent(LastPlanetUp, CameraDirection);
	}
	else
	{
		FVector FeetForward = FVector::ZeroVector;
		if (GetDesiredFeetForward(FeetForward))
		{
			StepBodyTowardView(GetStablePlanetTangent(LastPlanetUp, FeetForward), DeltaSeconds, true);
		}
		else
		{
			TurnShuffleAlpha = FMath::FInterpTo(TurnShuffleAlpha, 0.0f, DeltaSeconds, 8.0f);
		}
	}

	SetActorRotation(FRotationMatrix::MakeFromXZ(PlanetBodyForward, LastPlanetUp).ToQuat());
}

void AJTSCharacter::UpdatePlanetCameraFrame(const FVector& CurrentUp, float DeltaSeconds, bool bSnapUp)
{
	const FVector SafeUp = CurrentUp.GetSafeNormal();
	if (SafeUp.IsNearlyZero() || !IsValid(CameraBoom))
	{
		return;
	}

	FVector CameraUp = SafeUp;
	if (!bPlanetCameraFrameInitialized)
	{
		PlanetCameraTangentForward = GetStablePlanetTangent(SafeUp, PlanetBodyForward);
		LastPlanetCameraUp = SafeUp;
		bPlanetCameraFrameInitialized = true;
	}
	else if (bSnapUp)
	{
		const FQuat ParallelTransport = FQuat::FindBetweenNormals(LastPlanetCameraUp, SafeUp);
		PlanetCameraTangentForward = GetStablePlanetTangent(SafeUp, ParallelTransport.RotateVector(PlanetCameraTangentForward));
		LastPlanetCameraUp = SafeUp;
	}
	else if (DeltaSeconds > 0.0f)
	{
		CameraUp = SmoothRotateDirection(
			LastPlanetCameraUp,
			SafeUp,
			DeltaSeconds,
			PlanetCameraUpInterpolationSpeed,
			PlanetCameraMaxDegreesPerSecond);
		const FQuat ParallelTransport = FQuat::FindBetweenNormals(LastPlanetCameraUp, CameraUp);
		PlanetCameraTangentForward = GetStablePlanetTangent(CameraUp, ParallelTransport.RotateVector(PlanetCameraTangentForward));
		LastPlanetCameraUp = CameraUp;
	}
	else
	{
		CameraUp = LastPlanetCameraUp.GetSafeNormal();
		if (CameraUp.IsNearlyZero())
		{
			CameraUp = SafeUp;
			LastPlanetCameraUp = SafeUp;
		}
		PlanetCameraTangentForward = GetStablePlanetTangent(CameraUp, PlanetCameraTangentForward);
	}
	UpdateWindrowSteerCameraFollow(CameraUp);

	float MinPitch, MaxPitch;
	GetCameraPitchLimits(MinPitch, MaxPitch);
	PlanetCameraPitch = FMath::Clamp(PlanetCameraPitch, MinPitch, MaxPitch);

	const FVector CameraForward = GetPlanetCameraForward(CameraUp);
	const FQuat CameraRotation = FRotationMatrix::MakeFromXZ(CameraForward, CameraUp).ToQuat();
	CameraBoom->bUsePawnControlRotation = false;
	CameraBoom->SetUsingAbsoluteRotation(true);
	CameraBoom->SetWorldRotation(CameraRotation);

	if (Controller != nullptr && IsLocallyControlled())
	{
		// Control rotation is output for camera rays and aim only; it never drives capsule/body orientation here.
		Controller->SetControlRotation(CameraRotation.Rotator());
	}

	if (bDebugPlanetCamera)
	{
		const FVector CameraOrigin = CameraPivot != nullptr ? CameraPivot->GetComponentLocation() : GetActorLocation();
		DrawDebugDirectionalArrow(GetWorld(), CameraOrigin, CameraOrigin + CameraForward * 260.0f, 32.0f, FColor::Yellow, false, -1.0f, 0, 1.5f);
		DrawDebugDirectionalArrow(GetWorld(), CameraOrigin, CameraOrigin + SafeUp * 180.0f, 28.0f, FColor::Blue, false, -1.0f, 0, 1.0f);
	}
}

FVector AJTSCharacter::GetPlanetCameraForward(const FVector& CurrentUp) const
{
	const FVector TangentForward = GetStablePlanetTangent(CurrentUp, PlanetCameraTangentForward);
	const FVector CameraRight = FVector::CrossProduct(CurrentUp, TangentForward).GetSafeNormal();
	if (CameraRight.IsNearlyZero())
	{
		return TangentForward;
	}

	// UE's local right axis rotates the forward vector downward for positive angles, hence the sign.
	return FQuat(CameraRight, FMath::DegreesToRadians(-PlanetCameraPitch)).RotateVector(TangentForward).GetSafeNormal();
}

bool AJTSCharacter::IsGameplayInputBlocked(bool bIncludeCommunicator) const
{
	const AJTSPlayerController* const PlayerController = Cast<AJTSPlayerController>(GetController());
	return (bIncludeCommunicator && IsCommunicatorFocused()) || bWindCarried || !IsValid(PlayerController)
		|| PlayerController->IsMoonShopOpen() || PlayerController->IsSpaceShopOpen() || PlayerController->IsGameMenuOpen()
		|| PlayerController->IsStellarItemDialogOpen() || PlayerController->IsInventoryArrangementMode();
}

void AJTSCharacter::GetCameraPitchLimits(float& MinPitch, float& MaxPitch) const
{
	const float PitchMin = bFirstPersonView ? FirstPersonViewPitchMin : ThirdPersonViewPitchMin;
	const float PitchMax = bFirstPersonView ? FirstPersonViewPitchMax : ThirdPersonViewPitchMax;
	MinPitch = FMath::Min(PitchMin, PitchMax);
	MaxPitch = FMath::Max(PitchMin, PitchMax);
	if (IsCommunicatorFocusedInFirstPerson())
	{
		MinPitch = -15.f;
		MaxPitch = 15.f;
	}
}

void AJTSCharacter::ApplyCameraPitchLimits()
{
	APlayerController* const PlayerController = Cast<APlayerController>(GetController());
	if (PlayerController == nullptr || PlayerController->PlayerCameraManager == nullptr)
	{
		return;
	}

	float MinPitch, MaxPitch;
	GetCameraPitchLimits(MinPitch, MaxPitch);
	PlayerController->PlayerCameraManager->ViewPitchMin = MinPitch;
	PlayerController->PlayerCameraManager->ViewPitchMax = MaxPitch;
	if (IsLocallyControlled() && IsCommunicatorFocusedInFirstPerson() && !IsRealPlanetGameplayActive())
	{
		FRotator Rotation = PlayerController->GetControlRotation();
		Rotation.Pitch = FMath::Clamp(FRotator::NormalizeAxis(Rotation.Pitch), MinPitch, MaxPitch);
		PlayerController->SetControlRotation(Rotation);
	}
}

void AJTSCharacter::InitializeThirdPersonCameraDistance()
{
	if (bThirdPersonCameraDistanceInitialized)
	{
		return;
	}

	const float MinimumArmLength = FMath::Min(ThirdPersonCameraMinArmLength, ThirdPersonCameraMaxArmLength);
	const float MaximumArmLength = FMath::Max(ThirdPersonCameraMinArmLength, ThirdPersonCameraMaxArmLength);
	CurrentThirdPersonCameraArmLength = FMath::Clamp(ThirdPersonArmLength, MinimumArmLength, MaximumArmLength);
	bThirdPersonCameraDistanceInitialized = true;
}

void AJTSCharacter::ApplyCameraView()
{
	ApplyCameraPitchLimits();

	if (CameraPivot == nullptr || CameraBoom == nullptr || FollowCamera == nullptr)
	{
		return;
	}
	InitializeThirdPersonCameraDistance();

	CameraBoom->SocketOffset = bFirstPersonView
		? FVector::ZeroVector
		: FVector(ThirdPersonShoulderOffset.X, ThirdPersonShoulderOffset.Y, 0.0f);
	CameraBoom->TargetArmLength = bFirstPersonView ? 0.0f : CurrentThirdPersonCameraArmLength;
	const bool bUseRealPlanetCamera = IsRealPlanetGameplayActive();
	CameraBoom->bUsePawnControlRotation = !bUseRealPlanetCamera;
	CameraBoom->SetUsingAbsoluteRotation(bUseRealPlanetCamera);
	CameraBoom->bDoCollisionTest = !bFirstPersonView;
	CameraBoom->bEnableCameraLag = false;
	CameraBoom->bEnableCameraRotationLag = false;
	if (bUseRealPlanetCamera)
	{
		UpdatePlanetCameraFrame(GetActivePlanetCameraUp(), 0.0f, false);
	}
	else if (UCharacterMovementComponent* const MovementComponent = GetCharacterMovement())
	{
		MovementComponent->bOrientRotationToMovement = false;
		MovementComponent->bUseControllerDesiredRotation = false;
		bUseControllerRotationYaw = false;
	}
	FollowCamera->SetFieldOfView(bFirstPersonView ? FirstPersonFOV : ThirdPersonFOV);
	UpdateFirstPersonPresentation();
	if (DebugVisual != nullptr)
	{
		DebugVisual->SetOwnerNoSee(bFirstPersonView);
	}
	VitalsVisual->RefreshVisibility();
}

void AJTSCharacter::UpdateFirstPersonPresentation()
{
	USkeletalMeshComponent* const Body = GetMesh();
	if (!CameraPivot || !CameraBoom || !Body) return;
	const bool bPushView = bFirstPersonView && IsLocallyControlled() && GetActiveWindrowTurner();
	const FVector Pivot = bPushView ? FVector(6.0, 0.0, CameraPivotHeight + 6.0)
		: FVector(0.0, 0.0, CameraPivotHeight);
	if (CameraPivot->GetRelativeLocation() != Pivot)
	{
		CameraPivot->SetRelativeLocation(Pivot);
	}

	// Show pushing hands while the player is looking down the track.
	const FVector ViewForward = CameraBoom->GetTargetRotation().Vector();
	const FVector PlanarView = FVector::VectorPlaneProject(ViewForward, GetActorUpVector()).GetSafeNormal();
	const bool bShowPushGrip = bPushView && (GetActiveWindrowTurner()->bRideable || FVector::DotProduct(PlanarView, GetActorForwardVector()) > .45);
	const bool bShowCommunicatorGrip = bFirstPersonView && IsLocallyControlled() && HasCommunicatorInHand();
	const auto* Movement = Cast<UJTSCharacterMovementComponent>(GetCharacterMovement());
	const bool bShowWaterArms = bFirstPersonView && IsLocallyControlled() && Movement
		&& (Movement->IsPoolSwimming() || Movement->IsPoolClimbing());
	const bool bHasArms = FirstPersonArms && FirstPersonArms->GetSkeletalMeshAsset();
	if (bHasArms)
	{
		const bool bShowArms = Body->IsVisible() && (bShowWaterArms || (bShowPushGrip && !bShowCommunicatorGrip));
		if (FirstPersonArms->IsVisible() != bShowArms) FirstPersonArms->SetVisibility(bShowArms);
		if (bShowArms)
		{
			// The leader may be hidden from every local view while the arms still need its hand IK.
			Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		}
	}
	// Render the communicator grip on the same opaque suit mesh that solves its hand IK.
	const bool bShowGripOnBody = !bShowWaterArms && (bShowCommunicatorGrip || (!bHasArms && bShowPushGrip));
	const bool bHideBody = bFirstPersonView && !bShowGripOnBody;
	if (Body->bOwnerNoSee != bHideBody)
	{
		Body->SetOwnerNoSee(bHideBody);
	}
	if (IsLocallyControlled())
	{
		static const FName HeadBone(TEXT("Head"));
		if (bShowGripOnBody && !Body->IsBoneHiddenByName(HeadBone))
		{
			Body->HideBoneByName(HeadBone, PBO_None);
		}
		else if (!bShowGripOnBody && Body->IsBoneHiddenByName(HeadBone))
		{
			Body->UnHideBoneByName(HeadBone);
		}
	}
}

void AJTSCharacter::UpdateWindrowSteerCameraFollow(const FVector& SafeUp)
{
	const auto* Turner = IsLocallyControlled() ? GetActiveWindrowTurner() : nullptr;
	if (!Turner || !Turner->CanSteer())
	{
		bHasWindrowSteerCameraRef = false;
		return;
	}

	const FVector CurrentForward = FVector::VectorPlaneProject(GetActorForwardVector(), SafeUp).GetSafeNormal();
	if (CurrentForward.IsNearlyZero()) return;
	if (bHasWindrowSteerCameraRef && !LastWindrowSteerForward.IsNearlyZero())
	{
		const FQuat Delta = FQuat::FindBetweenNormals(LastWindrowSteerForward, CurrentForward);
		if (IsRealPlanetGameplayActive())
		{
			PlanetCameraTangentForward = GetStablePlanetTangent(SafeUp, Delta.RotateVector(PlanetCameraTangentForward));
		}
		else if (Controller != nullptr)
		{
			const float YawDegrees = FMath::RadiansToDegrees(FMath::Atan2(
				FVector::DotProduct(FVector::CrossProduct(LastWindrowSteerForward, CurrentForward), SafeUp),
				FVector::DotProduct(LastWindrowSteerForward, CurrentForward)));
			FRotator Control = Controller->GetControlRotation();
			Control.Yaw = FRotator::NormalizeAxis(Control.Yaw + YawDegrees);
			Controller->SetControlRotation(Control);
		}
	}
	LastWindrowSteerForward = CurrentForward;
	bHasWindrowSteerCameraRef = true;
}

bool AJTSCharacter::BeginBoardingHold()
{
	const bool bCanBeginBoarding = (BoundGameState.IsValid() && BoundGameState->IsEarthCollectionActive())
		|| IsSpaceWorldSurfaceGameplayActive();
	if (bBoardingHoldActive || IsBoarded() || !bCanBeginBoarding)
	{
		return false;
	}

	AJTSSpacecraftActor* const Spacecraft = GetCurrentBoardingSpacecraft();
	UWorld* const World = GetWorld();
	if (!IsValid(Spacecraft) || World == nullptr || !Spacecraft->IsPawnInBoardingRange(this))
	{
		return false;
	}

	bBoardingHoldActive = true;
	BoardingSpacecraft = Spacecraft;
	BoardingHoldStartTime = static_cast<double>(World->GetTimeSeconds());
	World->GetTimerManager().SetTimer(
		BoardingHoldTimerHandle,
		this,
		&AJTSCharacter::CompleteBoardingHold,
		FMath::Max(0.1f, BoardingHoldDuration),
		false);
	return true;
}

void AJTSCharacter::CancelBoardingHold()
{
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(BoardingHoldTimerHandle);
	}

	bBoardingHoldActive = false;
	BoardingHoldStartTime = 0.0;
	BoardingSpacecraft = nullptr;
}

void AJTSCharacter::CompleteBoardingHold()
{
	if (!bBoardingHoldActive || !bInteractKeyHeld || IsBoarded())
	{
		CancelBoardingHold();
		return;
	}

	AJTSSpacecraftActor* const Spacecraft = BoardingSpacecraft.Get();
	const bool bCanCompleteBoarding = (BoundGameState.IsValid() && BoundGameState->IsEarthCollectionActive())
		|| IsSpaceWorldSurfaceGameplayActive();
	if (!bCanCompleteBoarding
		|| !IsValid(Spacecraft)
		|| GetCurrentBoardingSpacecraft() != Spacecraft)
	{
		CancelBoardingHold();
		return;
	}

	if (AJTSPlayerController* const PlayerController = Cast<AJTSPlayerController>(GetController()))
	{
		PlayerController->ServerRequestBoardSpacecraft(Spacecraft);
	}
	CancelBoardingHold();
	bInteractKeyHeld = false;
}

AJTSSpacecraftActor* AJTSCharacter::GetCurrentBoardingSpacecraft()
{
	if (!IsValid(InteractionComponent))
	{
		return nullptr;
	}

	InteractionComponent->RefreshInteractable();
	AActor* const CurrentInteractionTarget = InteractionComponent->GetCurrentInteractable();
	if (AJTSSpacecraftActor* const Spacecraft = Cast<AJTSSpacecraftActor>(CurrentInteractionTarget))
	{
		return Spacecraft->IsPawnInBoardingRange(this) ? Spacecraft : nullptr;
	}

	// BoardingTrigger owns the authoritative proximity state. Some Blueprint spacecraft collision
	// setups deliberately do not enter the generic all-object overlap scan, so use that known
	// candidate only after it passes the exact same camera cone and Visibility test as other targets.
	if (!IsValid(CurrentInteractionTarget))
	{
		if (AJTSSpacecraftActor* const NearbyShip = NearbySpacecraft.Get();
			IsValid(NearbyShip)
			&& NearbyShip->IsPawnInBoardingRange(this)
			&& InteractionComponent->IsInteractableInView(NearbyShip))
		{
			return NearbyShip;
		}
	}

	return nullptr;
}

bool AJTSCharacter::RestoreAfterBoarding(AJTSSpacecraftActor* Spacecraft, bool bMoveToExitPoint)
{
	FVector DisembarkLocation = GetActorLocation();
	FJTSPlanetSurfaceFrame DisembarkSurfaceFrame;
	AJTSPlanetAnchor* GroundedPlanet = nullptr;
	bool bOnRealPlanet = false;
	if (bMoveToExitPoint && !FindSafeDisembarkLocation(Spacecraft, DisembarkLocation, &DisembarkSurfaceFrame))
	{
		return false;
	}
	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);

	if (bMoveToExitPoint)
	{
		GroundedPlanet = IsValid(Spacecraft) ? Spacecraft->GetGroundedPlanet() : nullptr;
		bOnRealPlanet = IsValid(GroundedPlanet) && GroundedPlanet->HasGameplaySurface();
		FQuat DisembarkRotation = GetActorQuat();
		FVector GravityUp = FVector::UpVector;
		FVector SurfaceForward = DisembarkSurfaceFrame.Forward;
		if (bOnRealPlanet)
		{
			GravityUp = GroundedPlanet->GetRadialUpVector(DisembarkLocation).GetSafeNormal();
			SurfaceForward = GetStablePlanetTangent(GravityUp, DisembarkSurfaceFrame.Forward);
			DisembarkRotation = FRotationMatrix::MakeFromXZ(SurfaceForward, GravityUp).ToQuat();
		}
		SetActorLocationAndRotation(DisembarkLocation, DisembarkRotation, false, nullptr, ETeleportType::TeleportPhysics);

		if (bOnRealPlanet)
		{
			SetGameplayPlanet(GroundedPlanet);
			LastPlanetUp = GravityUp;
			PlanetBodyForward = SurfaceForward;
			PlanetCameraTangentForward = SurfaceForward;
			LastPlanetCameraUp = GravityUp;
			bPlanetFrameInitialized = true;
			bPlanetCameraFrameInitialized = true;
		}
	}

	BoardedSpacecraft = nullptr;
	ApplyBoardedPresentation();
	if (bOnRealPlanet && !SnapToPlanetSurface(GroundedPlanet, DisembarkLocation))
	{
		// The first candidate was already collision-validated. Keep it as a safe fallback, but do not
		// force walking when a streamed surface changed between validation and collision restoration.
		if (UCharacterMovementComponent* const MovementComponent = GetCharacterMovement())
		{
			MovementComponent->SetMovementMode(MOVE_Falling);
		}
	}
	if (NearbySpacecraft.Get() == Spacecraft)
	{
		NearbySpacecraft = nullptr;
	}
	ForceNetUpdate();
	return true;
}

bool AJTSCharacter::FindSafeDisembarkLocation(
	AJTSSpacecraftActor* Spacecraft,
	FVector& OutLocation,
	FJTSPlanetSurfaceFrame* OutSurfaceFrame) const
{
	if (!IsValid(Spacecraft) || !IsValid(GetCapsuleComponent()))
	{
		return false;
	}

	if (AJTSPlanetAnchor* const GroundedPlanet = Spacecraft->GetGroundedPlanet())
	{
		// A streamed-out or temporarily missing mesh falls through to the spacecraft-local fallback
		// in FindGroundedSpacecraftDisembarkLocation rather than trapping the player inside.
		return FindGroundedSpacecraftDisembarkLocation(Spacecraft, GroundedPlanet, OutLocation, OutSurfaceFrame);
	}

	return FindLegacySafeDisembarkLocation(Spacecraft, OutLocation);
}

void AJTSCharacter::OnRep_BoardedSpacecraft()
{
	ApplyBoardedPresentation();
}

void AJTSCharacter::OnRep_GameplayPlanet()
{
	bPlanetFrameInitialized = false;
	bPlanetCameraFrameInitialized = false;
	SetGameplayPlanet(GameplayPlanet.Get());
}

void AJTSCharacter::ApplyBoardedPresentation()
{
	const bool bNowBoarded = BoardedSpacecraft != nullptr;
	if (bNowBoarded == bBoardedPresentationApplied)
	{
		return;
	}
	bBoardedPresentationApplied = bNowBoarded;
	if (UCapsuleComponent* const Capsule = GetCapsuleComponent())
	{
		if (bNowBoarded)
		{
			PreviousCapsuleCollisionEnabled = Capsule->GetCollisionEnabled();
			Capsule->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
		else
		{
			Capsule->SetCollisionEnabled(PreviousCapsuleCollisionEnabled);
		}
	}
	if (GetMesh() != nullptr)
	{
		// Do not propagate. The gun is attached under this mesh, and propagation sets
		// its bHiddenInGame. Disembark used to restore only the character, so the gun
		// stayed hidden and the palm update stayed off until a shot showed it again.
		if (bNowBoarded) { bPreviousMeshVisible = GetMesh()->IsVisible(); GetMesh()->SetVisibility(false, false); }
		else
		{
			GetMesh()->SetVisibility(bPreviousMeshVisible, true);
			if (UJTSWeaponVisualComponent* Visual = FindComponentByClass<UJTSWeaponVisualComponent>())
			{
				Visual->RestoreAfterCharacterMeshShown();
			}
		}
	}
	if (DebugVisual != nullptr)
	{
		if (bNowBoarded) { bPreviousDebugVisualVisible = DebugVisual->IsVisible(); DebugVisual->SetVisibility(false, true); }
		else { DebugVisual->SetVisibility(bPreviousDebugVisualVisible, true); }
	}
	if (UCharacterMovementComponent* const MovementComponent = GetCharacterMovement())
	{
		if (bNowBoarded) { MovementComponent->StopMovementImmediately(); MovementComponent->DisableMovement(); }
		else { MovementComponent->SetMovementMode(MOVE_Falling); ApplyProgressionMovementSpeed(); }
	}
	UpdateFirstPersonPresentation();
	VitalsVisual->RefreshVisibility();
}

void AJTSCharacter::UpdateAimCamera(float DeltaSeconds)
{
	if (IsLocallyControlled()) UpdateFirstPersonPresentation();
	const bool bClimbing = IsValid(WallClimbComponent) && WallClimbComponent->IsClimbing();
	const bool bStellarEquipped = StellarWeaponComponent && StellarWeaponComponent->HasActiveWeapon();
	const bool bWantsAim = !bClimbing && (bStellarEquipped ? StellarWeaponComponent->IsAiming() :
		IsValid(RangedWeaponComponent) && RangedWeaponComponent->IsAiming());
	const float TargetAlpha = bWantsAim ? 1.0f : 0.0f;
	AimCameraAlpha = bClimbing ? 0.0f : FMath::FInterpTo(AimCameraAlpha, TargetAlpha,
		DeltaSeconds, FMath::Max(1.0f, AimCameraInterpSpeed));

	if (CameraBoom != nullptr)
	{
		const FVector BaseOffset = FVector(ThirdPersonShoulderOffset.X, ThirdPersonShoulderOffset.Y, 0.0f);
		const FVector AdsOffset = FVector(AimShoulderOffset.X, AimShoulderOffset.Y, 0.0f);
		CameraBoom->SocketOffset = bFirstPersonView ? FVector::ZeroVector : FMath::Lerp(BaseOffset, AdsOffset, AimCameraAlpha);
		CameraBoom->TargetArmLength = bFirstPersonView
			? 0.0f
			: FMath::Lerp(CurrentThirdPersonCameraArmLength, AimThirdPersonArmLength, AimCameraAlpha);

		const UPrimitiveComponent* const Base = Cast<UPrimitiveComponent>(GetMovementBaseObject());
		const AJTSPhysicalElevator* const Elevator = Base ? Cast<AJTSPhysicalElevator>(Base->GetOwner()) : nullptr;
		if (!bFirstPersonView && Elevator && Base == Elevator->CabinFloor && Elevator->CabinCameraArmLimit > 0.f)
		{
			CameraBoom->TargetArmLength = FMath::Min(CameraBoom->TargetArmLength, Elevator->CabinCameraArmLimit);
			CameraBoom->SocketOffset *= .45f;
		}
	}
	if (FollowCamera != nullptr)
	{
		const auto* Profile = IsLocallyControlled() && GetGameInstance() ? GetGameInstance()->GetSubsystem<UJTSLocalProfileSubsystem>() : nullptr;
        const float BaseFOV = FMath::Clamp((bFirstPersonView ? FirstPersonFOV : ThirdPersonFOV)
            + (Profile && Profile->Profile ? Profile->Profile->FOVOffset : 0.f),40.f,145.f);
		const float ActiveAimFOV = !bStellarEquipped && IsValid(RangedWeaponComponent) && RangedWeaponComponent->HasActiveRangedWeapon()
			? RangedWeaponComponent->GetActiveAimFOV() : AimFOV;
		const float FocusFOV = IsLocallyControlled() && bFirstPersonView ? CommunicatorRaise * CommunicatorFOVReduction : 0.f;
		FollowCamera->SetFieldOfView(FMath::Max(25.f, FMath::Lerp(BaseFOV, ActiveAimFOV, AimCameraAlpha) - FocusFOV));
	}
	if (UJTSWeaponVisualComponent* Visual = FindComponentByClass<UJTSWeaponVisualComponent>())
	{
		Visual->SetAimAlpha(AimCameraAlpha);
	}
}

void AJTSCharacter::PlayUnarmedPunchPresentation(bool bUseLeftPunch, bool bIsComboContinuation)
{
	UAnimSequenceBase* const SelectedAnimation = bUseLeftPunch
		? UnarmedPunchLeftAnimation.Get()
		: UnarmedPunchRightAnimation.Get();
	if (!IsValid(SelectedAnimation) || GetMesh() == nullptr)
	{
		return;
	}

	UAnimInstance* const AnimInstance = GetMesh()->GetAnimInstance();
	if (!IsValid(AnimInstance))
	{
		return;
	}

	if (const auto* Procedural = Cast<UJTSAnimInstance>(AnimInstance);
		Procedural && Procedural->HasProceduralArms())
	{
		return;
	}
	const float BlendInTime = bIsComboContinuation
		? FMath::Min(UnarmedPunchBlendInTime, 0.025f)
		: UnarmedPunchBlendInTime;
	ActiveUnarmedPunchMontage = AnimInstance->PlaySlotAnimationAsDynamicMontage(
		SelectedAnimation,
		TEXT("UpperBody"),
		BlendInTime,
		UnarmedPunchBlendOutTime,
		FMath::Max(0.1f, UnarmedPunchPlayRate));
}

void AJTSCharacter::StopUnarmedPunchPresentation()
{
	UAnimInstance* const AnimInstance = GetMesh() != nullptr ? GetMesh()->GetAnimInstance() : nullptr;
	if (!IsValid(AnimInstance))
	{
		ActiveUnarmedPunchMontage = nullptr;
		return;
	}

	if (IsValid(ActiveUnarmedPunchMontage))
	{
		AnimInstance->Montage_Stop(UnarmedPunchBlendOutTime, ActiveUnarmedPunchMontage);
	}
	ActiveUnarmedPunchMontage = nullptr;
}

void AJTSCharacter::OnRep_PlayerState()
{
	Super::OnRep_PlayerState();
	BindPlayerState();
}

void AJTSCharacter::HandlePlayerStateNetworkChanged()
{
	ApplyAvatarColor();
	ApplyProgressionMovementSpeed();
	ApplyProgressionSurvivability();
	if (IsValid(StaminaComponent)) StaminaComponent->RefreshCapacity();
	if (IsValid(InventoryComponent))
	{
		InventoryComponent->RefreshCapacityFromProgression();
	}
}

void AJTSCharacter::ApplyProgressionSurvivability()
{
	if (!HasAuthority() || !IsValid(HealthComponent)) return;
	const AJTSPlayerState* const State = GetProgressionPlayerState();
	const int32 DefenseRank = State ? State->GetAbilityRank(EJTSPlayerAbility::Defense) : 0;
	RefreshVitalsHealthCapacity(true);
	HealthComponent->SetAbilityDefense(FJTSPlayerProgressionRules::GetDefense(DefenseRank));
}

void AJTSCharacter::RefreshVitalsHealthCapacity(bool bGrantCapacityIncrease)
{
	if (!HasAuthority()) return;
	const AJTSPlayerState* const State = GetProgressionPlayerState();
	const int32 HealthRank = State ? State->GetAbilityRank(EJTSPlayerAbility::Health) : 0;
	const float PreviousMaxHealth = HealthComponent->GetMaxHealth();
	const int32 Level = State ? State->GetProgressionLevel() : 1;
	const float NewMaxHealth = (PlayerMaxHealth + FJTSPlayerProgressionRules::GetLevelHealthBonus(Level)
		+ FJTSPlayerProgressionRules::GetHealthBonus(HealthRank))
		* VitalsComponent->GetHealthCapacityMultiplier();
	HealthComponent->SetMaxHealth(NewMaxHealth, false);
	if (bGrantCapacityIncrease && NewMaxHealth > PreviousMaxHealth) HealthComponent->Heal(NewMaxHealth - PreviousMaxHealth);
}

void AJTSCharacter::UpdateDebugBodyLight()
{
#if !UE_BUILD_SHIPPING
	static TAutoConsoleVariable<int32> DebugBodyFill(TEXT("jts.Debug.BodyFill"), 0,
		TEXT("Show the development-only body fill light outside dark interiors."));
	if (!DebugBodyLight || GetNetMode() == NM_DedicatedServer) return;
	if (DebugBodyFill.GetValueOnGameThread() == 0)
	{
		if (DebugBodyLight->IsVisible()) DebugBodyLight->SetVisibility(false);
		return;
	}
	const FVector Location = GetActorLocation();
	const auto* MarsLighting = GetWorld()->GetSubsystem<UJTSMarsPerceptionSubsystem>();
	const bool bDark = PlanetGravityComponent->IsInInteriorZone()
		|| (AJTSGreenhouseLightZone::IsInsideGreenhouse(GetWorld(), Location)
			&& !AJTSGreenhouseLightZone::IsLitAt(GetWorld(), Location))
		|| (MarsLighting && MarsLighting->UsesMarsLighting(this) && !MarsLighting->IsIlluminated(Location, this));
	DebugBodyLight->SetVisibility(!bDark && !IsBoarded());
#endif
}

void AJTSCharacter::ApplyAvatarColor()
{
	const AJTSPlayerState* const State = GetPlayerState<AJTSPlayerState>();
	if (State && AvatarAppearance)
	{
		const auto* PreviousMesh = GetMesh()->GetSkeletalMeshAsset();
		AvatarAppearance->Apply(State->GetAppearance());
		if (FirstPersonArms)
		{
			const TArray<FName> Slots = FirstPersonArms->GetMaterialSlotNames();
			for (int32 Index = 0; Index < Slots.Num(); ++Index)
			{
				const int32 BodySlot = GetMesh()->GetMaterialIndex(Slots[Index]);
				if (BodySlot != INDEX_NONE) FirstPersonArms->SetMaterial(Index, GetMesh()->GetMaterial(BodySlot));
			}
		}
		if (PreviousMesh != GetMesh()->GetSkeletalMeshAsset()) VitalsVisual->RefreshAttachment();
	}
	if (State != nullptr && DebugVisual != nullptr)
	{
		const FLinearColor AvatarColor = State->GetAvatarLinearColor();
		DebugVisual->SetVectorParameterValueOnMaterials(TEXT("Color"), FVector(AvatarColor.R, AvatarColor.G, AvatarColor.B));
	}
}

void AJTSCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME_CONDITION(AJTSCharacter,bCommunicatorFocus,COND_SkipOwner);
    DOREPLIFETIME_CONDITION(AJTSCharacter, bCommunicatorFocusFirstPerson, COND_SkipOwner);
	DOREPLIFETIME(AJTSCharacter, bWindCarried);
	DOREPLIFETIME(AJTSCharacter, WindrowPushDirection);
	DOREPLIFETIME(AJTSCharacter, ActiveWindrowTurner);
	DOREPLIFETIME(AJTSCharacter, BoardedSpacecraft);
	DOREPLIFETIME(AJTSCharacter, GameplayPlanet);
	DOREPLIFETIME_CONDITION(AJTSCharacter, ReplicatedAimPitch, COND_SkipOwner);
}

bool AJTSCharacter::FindGroundedSpacecraftDisembarkLocation(
	AJTSSpacecraftActor* Spacecraft,
	AJTSPlanetAnchor* Planet,
	FVector& OutLocation,
	FJTSPlanetSurfaceFrame* OutSurfaceFrame) const
{
	if (!IsValid(Spacecraft) || !IsValid(Planet) || !IsValid(GetCapsuleComponent()))
	{
		return false;
	}

	const FTransform ShipSurfaceTransform = Spacecraft->GetActorTransform();
	const FVector SurfaceUp = ShipSurfaceTransform.GetUnitAxis(EAxis::Z).GetSafeNormal();
	FVector SurfaceForward = FVector::VectorPlaneProject(
		ShipSurfaceTransform.GetUnitAxis(EAxis::X),
		SurfaceUp).GetSafeNormal();
	if (SurfaceForward.IsNearlyZero())
	{
		SurfaceForward = Planet->ProjectDirectionToSurfaceTangent(
			Spacecraft->GetActorForwardVector(),
			Spacecraft->GetActorLocation());
	}
	if (SurfaceUp.IsNearlyZero() || SurfaceForward.IsNearlyZero())
	{
		UE_LOG(LogTemp, Warning, TEXT("Grounded spacecraft %s has an invalid local surface frame for disembark."), *Spacecraft->GetName());
		return false;
	}

	FVector SurfaceRight = FVector::CrossProduct(SurfaceUp, SurfaceForward).GetSafeNormal();
	if (SurfaceRight.IsNearlyZero())
	{
		UE_LOG(LogTemp, Warning, TEXT("Grounded spacecraft %s could not construct a local surface right vector."), *Spacecraft->GetName());
		return false;
	}
	SurfaceForward = FVector::CrossProduct(SurfaceRight, SurfaceUp).GetSafeNormal();

	const FVector ShipLocation = Spacecraft->GetActorLocation();
	FVector RequestedExitLocation = ShipLocation;
	if (USceneComponent* const ExitPoint = Spacecraft->GetExitPoint())
	{
		RequestedExitLocation = ExitPoint->GetComponentLocation();
	}

	FVector ExitDirection = FVector::VectorPlaneProject(RequestedExitLocation - ShipLocation, SurfaceUp).GetSafeNormal();
	if (ExitDirection.IsNearlyZero())
	{
		// The current ship exit point is authored on its negative local-right side.
		ExitDirection = -SurfaceRight;
	}

	const float CapsuleRadius = GetCapsuleComponent()->GetScaledCapsuleRadius();
	const float CapsuleHalfHeight = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const FVector RequestedTangentOffset = FVector::VectorPlaneProject(RequestedExitLocation - ShipLocation, SurfaceUp);
	const float RequestedDistance = FMath::Max(0.0f, FVector::DotProduct(RequestedTangentOffset, ExitDirection));
	const float StartDistance = FMath::Max(
		Spacecraft->GetExteriorHullSupportDistance(ExitDirection) + CapsuleRadius + 32.0f,
		RequestedDistance);
	const float RequestedHeight = FMath::Abs(FVector::DotProduct(RequestedExitLocation - ShipLocation, SurfaceUp));
	const float SurfaceHeightOffset = FMath::Max(
		Spacecraft->GetExteriorHullSupportDistance(SurfaceUp) + CapsuleHalfHeight + 80.0f,
		RequestedHeight + CapsuleHalfHeight + 80.0f);

	TArray<FVector> CandidateDirections;
	auto AddCandidateDirection = [&CandidateDirections](const FVector& Direction)
	{
		const FVector SafeDirection = Direction.GetSafeNormal();
		if (SafeDirection.IsNearlyZero()
			|| CandidateDirections.ContainsByPredicate([&SafeDirection](const FVector& ExistingDirection)
			{
				return FVector::DotProduct(ExistingDirection, SafeDirection) > 0.999f;
			}))
		{
			return;
		}
		CandidateDirections.Add(SafeDirection);
	};

	AddCandidateDirection(ExitDirection);
	AddCandidateDirection(SurfaceRight);
	AddCandidateDirection(-SurfaceRight);
	AddCandidateDirection(SurfaceForward);
	AddCandidateDirection(-SurfaceForward);
	AddCandidateDirection(SurfaceRight + SurfaceForward);
	AddCandidateDirection(SurfaceRight - SurfaceForward);
	AddCandidateDirection(-SurfaceRight + SurfaceForward);
	AddCandidateDirection(-SurfaceRight - SurfaceForward);

	constexpr int32 SearchDistanceRings = 3;
	constexpr float SearchDistanceStep = 140.0f;
	for (int32 DistanceRing = 0; DistanceRing < SearchDistanceRings; ++DistanceRing)
	{
		for (const FVector& CandidateDirection : CandidateDirections)
		{
			const float CandidateDistance = FMath::Max(
				StartDistance + SearchDistanceStep * static_cast<float>(DistanceRing),
				Spacecraft->GetExteriorHullSupportDistance(CandidateDirection) + CapsuleRadius + 32.0f);
			const FVector CandidateReferenceLocation = ShipLocation
				+ CandidateDirection * CandidateDistance
				+ SurfaceUp * SurfaceHeightOffset;

			FJTSPlanetSurfaceFrame CandidateSurfaceFrame;
			if (!Planet->GetSurfaceFrameAt(CandidateReferenceLocation, SurfaceForward, CandidateSurfaceFrame)
				|| CandidateSurfaceFrame.Up.IsNearlyZero())
			{
				continue;
			}

			const FVector GravityUp = Planet->GetRadialUpVector(CandidateSurfaceFrame.Location).GetSafeNormal();
			const float Alignment = FVector::DotProduct(GravityUp, CandidateSurfaceFrame.Up);
			if (Alignment < GetCharacterMovement()->GetWalkableFloorZ()) continue;
			const FQuat CapsuleRotation = FRotationMatrix::MakeFromXZ(SurfaceForward, GravityUp).ToQuat();
			const FVector CandidateLocation = CandidateSurfaceFrame.Location
				+ CandidateSurfaceFrame.Up * (GetCapsuleSupportDistanceAlongDirection(CandidateSurfaceFrame.Up, CapsuleRotation)
					+ PlanetSurfaceSnapClearance);
			if (!IsDisembarkLocationClear(CandidateLocation, CapsuleRotation)) continue;
			OutLocation = CandidateLocation;
			if (OutSurfaceFrame != nullptr)
			{
				*OutSurfaceFrame = CandidateSurfaceFrame;
			}
			return true;
		}
	}

	// Search clear space above each side if every surface candidate is obstructed.
	// Falling settles the capsule; never materialize it inside an obstacle.
	const float FallbackHeight = FMath::Max(
		CapsuleHalfHeight + PlanetSurfaceSnapClearance,
		Spacecraft->GetExteriorHullSupportDistance(SurfaceUp) + CapsuleHalfHeight + 16.0f);
	for (int32 HeightStep = 0; HeightStep < 4; ++HeightStep)
	{
		for (const FVector& Direction : CandidateDirections)
		{
			const float Distance = FMath::Max(StartDistance, Spacecraft->GetExteriorHullSupportDistance(Direction) + CapsuleRadius + 32.0f);
			const FVector Candidate = ShipLocation + Direction * Distance + SurfaceUp * (FallbackHeight + HeightStep * CapsuleHalfHeight);
			const FVector GravityUp = Planet->GetRadialUpVector(Candidate).GetSafeNormal();
			const FQuat Rotation = FRotationMatrix::MakeFromXZ(SurfaceForward, GravityUp).ToQuat();
			if (!IsDisembarkLocationClear(Candidate, Rotation)) continue;
			OutLocation = Candidate;
			if (OutSurfaceFrame != nullptr)
			{
				OutSurfaceFrame->Location = Candidate - GravityUp * CapsuleHalfHeight;
				OutSurfaceFrame->Up = GravityUp;
				OutSurfaceFrame->Forward = Rotation.GetAxisX();
				OutSurfaceFrame->Right = Rotation.GetAxisY();
				OutSurfaceFrame->Transform = FTransform(Rotation, OutSurfaceFrame->Location);
			}
			return true;
		}
	}
	return false;
}

bool AJTSCharacter::IsDisembarkLocationClear(const FVector& Location, const FQuat& Rotation) const
{
	const UWorld* const World = GetWorld();
	const UCapsuleComponent* const Capsule = GetCapsuleComponent();
	if (World == nullptr || Capsule == nullptr) return false;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(JTSDisembarkPlacement), false, this);
	return !World->OverlapBlockingTestByChannel(Location, Rotation, Capsule->GetCollisionObjectType(),
		Capsule->GetCollisionShape(), Params, FCollisionResponseParams(Capsule->GetCollisionResponseToChannels()));
}

bool AJTSCharacter::FindLegacySafeDisembarkLocation(AJTSSpacecraftActor* Spacecraft, FVector& OutLocation) const
{
	if (!IsValid(Spacecraft) || !IsValid(GetCapsuleComponent()))
	{
		return false;
	}

	UWorld* const World = GetWorld();
	if (World == nullptr)
	{
		return false;
	}

	FVector RequestedExitLocation = Spacecraft->GetActorLocation();
	if (USceneComponent* const ExitPoint = Spacecraft->GetExitPoint())
	{
		RequestedExitLocation = ExitPoint->GetComponentLocation();
	}

	const FVector ShipCenter = Spacecraft->GetActorLocation();

	FVector ExitDirection = RequestedExitLocation - ShipCenter;
	ExitDirection.Z = 0.0f;
	ExitDirection = ExitDirection.GetSafeNormal();
	if (ExitDirection.IsNearlyZero())
	{
		ExitDirection = Spacecraft->GetActorForwardVector();
		ExitDirection.Z = 0.0f;
		ExitDirection = ExitDirection.GetSafeNormal();
	}
	if (ExitDirection.IsNearlyZero())
	{
		ExitDirection = FVector(1.0f, 0.0f, 0.0f);
	}

	const float CapsuleRadius = GetCapsuleComponent()->GetScaledCapsuleRadius();
	const float CapsuleHalfHeight = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const float MinimumOutsideDistance = Spacecraft->GetExteriorHullSupportDistance(ExitDirection) + CapsuleRadius + 16.0f;
	const FVector RequestedHorizontalOffset = RequestedExitLocation - ShipCenter;
	const float RequestedDistance = FMath::Max(
		0.0f,
		FVector::DotProduct(FVector(RequestedHorizontalOffset.X, RequestedHorizontalOffset.Y, 0.0f), ExitDirection));
	const float StartDistance = FMath::Max(MinimumOutsideDistance, RequestedDistance);

	FCollisionQueryParams GroundTraceParams(SCENE_QUERY_STAT(JTSBoardingExitGroundTrace), false, this);
	GroundTraceParams.AddIgnoredActor(this);
	GroundTraceParams.AddIgnoredActor(Spacecraft);

	FVector FallbackLocation = ShipCenter + ExitDirection * StartDistance
		+ FVector(0.0f, 0.0f, FMath::Max(CapsuleHalfHeight + 4.0f, RequestedExitLocation.Z - ShipCenter.Z));
	constexpr int32 MaxExitSearchAttempts = 16;
	constexpr float ExitSearchStep = 75.0f;
	for (int32 AttemptIndex = 0; AttemptIndex < MaxExitSearchAttempts; ++AttemptIndex)
	{
		const float CandidateDistance = StartDistance + (ExitSearchStep * static_cast<float>(AttemptIndex));
		const FVector CandidateHorizontal = ShipCenter + ExitDirection * CandidateDistance;
		FallbackLocation = CandidateHorizontal
			+ FVector(0.0f, 0.0f, FMath::Max(CapsuleHalfHeight + 4.0f, RequestedExitLocation.Z - ShipCenter.Z));
		const FVector TraceStart = CandidateHorizontal + FVector(0.0f, 0.0f, 1000.0f);
		const FVector TraceEnd = CandidateHorizontal - FVector(0.0f, 0.0f, 2000.0f);

		FHitResult GroundHit;
		if (!World->LineTraceSingleByChannel(GroundHit, TraceStart, TraceEnd, ECC_Visibility, GroundTraceParams)
			|| !GroundHit.bBlockingHit)
		{
			continue;
		}

		const FVector CandidateLocation = FVector(
			CandidateHorizontal.X,
			CandidateHorizontal.Y,
			GroundHit.ImpactPoint.Z + CapsuleHalfHeight + 4.0f);
		if (!IsDisembarkLocationClear(CandidateLocation, FQuat::Identity)) continue;
		OutLocation = CandidateLocation;
		return true;
	}

	// No terrain collision (for example, a streaming gap) is still not a reason to keep the player
	// inside. Spawn beside the exit at the spacecraft's local height and let normal falling resolve it.
	OutLocation = FallbackLocation;
	return IsDisembarkLocationClear(OutLocation, FQuat::Identity);
}

void AJTSCharacter::HandleGameplayPhaseChanged(EJTSGameplayPhase NewGameplayPhase)
{
	// Boarding is deliberately available through the same hold-R affordance on Earth and
	// on a ready planetary surface. Do not cancel a just-started hold merely because the
	// replicated SpaceWorld phase arrived a frame after the player did.
	const bool bBoardingSupportedInCurrentWorld = NewGameplayPhase == EJTSGameplayPhase::EarthCollection
		|| IsSpaceWorldSurfaceGameplayActive();
	if (!bBoardingSupportedInCurrentWorld)
	{
		bInteractKeyHeld = false;
		CancelBoardingHold();
	}

	if (NewGameplayPhase != EJTSGameplayPhase::MoonExploration)
	{
		if (AJTSPlayerController* const PlayerController = Cast<AJTSPlayerController>(GetController()))
		{
			PlayerController->CloseMoonShop();
		}
	}
}

void AJTSCharacter::HandleHealthDeath(AController* InstigatorController, AActor* DamageCauser)
{
	if (HasAuthority() && bCommunicatorFocus) ServerFocusCommunicator_Implementation(false, false, CommunicatorFocusRequest);
	SetLocalCommunicatorFocus(false);
	ReleaseCommunicatorCursor();
	ReleaseWindrowPush();
	static_cast<void>(InstigatorController);
	static_cast<void>(DamageCauser);

	if (HasAuthority())
	{
		VitalsComponent->SetNauseaSeverity(0);
		if (InventoryComponent) InventoryComponent->DropDeathItems();
		if (AJTSPlayerState* const State = GetPlayerState<AJTSPlayerState>())
		{
			State->SetExpeditionStatus(EJTSPlayerExpeditionStatus::Dead);
		}
	}

	if (UWorld* const World = GetWorld())
	{
		if (AJTSSpaceWorldGameMode* const SpaceWorldGameMode = World->GetAuthGameMode<AJTSSpaceWorldGameMode>())
		{
			SpaceWorldGameMode->HandlePlayerCharacterDeath(this);
		}
	}
}
