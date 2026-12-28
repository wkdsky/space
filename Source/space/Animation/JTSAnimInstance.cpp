// Copyright Epic Games, Inc. All Rights Reserved.

#include "space/Animation/JTSAnimInstance.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkeletalMeshSocket.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshSocket.h"

#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Components/JTSMeleeComponent.h"
#include "space/Components/JTSMiningStrikeComponent.h"
#include "JTSMiningPose.h"
#include "space/Planets/Mars/EcoBase/JTSMarsMixFocusController.h"
#include "space/Components/JTSRangedWeaponComponent.h"
#include "space/Components/JTSStellarWeaponComponent.h"
#include "space/Components/JTSWallClimbComponent.h"
#include "space/Components/JTSWeaponVisualComponent.h"
#include "space/Items/JTSItemDefinition.h"
#include "space/Items/JTSItemDefinitionLibrary.h"
#include "space/Player/JTSCharacter.h"
#include "space/Planets/Mars/JTSMarsB4Devices.h"
#include "space/Player/JTSPlayerState.h"

float UJTSAnimInstance::GetAimPitch() const
{
	return AimPitch;
}

float UJTSAnimInstance::GetAimYaw() const
{
	return AimYaw;
}

bool UJTSAnimInstance::IsWeaponAiming() const
{
	return bWeaponAiming;
}

bool UJTSAnimInstance::HasRangedWeapon() const
{
	return bActiveRangedWeapon;
}

bool UJTSAnimInstance::HasHeldItem() const
{
	return bHasHeldItem;
}

bool UJTSAnimInstance::HasProceduralArms() const
{
	const USkeletalMeshComponent* Mesh = GetSkelMeshComponent();
	return Mesh && Mesh->GetBoneIndex(TEXT("UpperArm_R")) != INDEX_NONE
		&& Mesh->GetBoneIndex(TEXT("UpperArm_L")) != INDEX_NONE
		&& Mesh->GetBoneIndex(TEXT("LowerArm_R")) != INDEX_NONE
		&& Mesh->GetBoneIndex(TEXT("LowerArm_L")) != INDEX_NONE
		&& Mesh->GetBoneIndex(TEXT("Wrist_R")) != INDEX_NONE
		&& Mesh->GetBoneIndex(TEXT("Wrist_L")) != INDEX_NONE;
}

void UJTSAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	PoseDeltaSeconds = DeltaSeconds;

	const AJTSCharacter* const Character = Cast<AJTSCharacter>(TryGetPawnOwner());
	const auto* Turner = Character ? Character->GetActiveWindrowTurner() : nullptr;
	bIsPushingWindrowTurner = IsValid(Turner);
	if (bIsPushingWindrowTurner)
	{
		Turner->GetGripTransforms(LeftHandIKTarget, RightHandIKTarget);
		const double Speed = FVector::DotProduct(Character->GetVelocity(), Turner->GetPushDirection());
		PushSpeedRatio = FMath::Clamp(FMath::Abs(Speed) / FMath::Max(1.f, Turner->GetEffectiveTravelSpeed()), 0., 1.);
	}
	else PushSpeedRatio = 0.f;
	HandIKAlpha = FMath::FInterpConstantTo(HandIKAlpha, bIsPushingWindrowTurner ? 1.f : 0.f, DeltaSeconds,
		bIsPushingWindrowTurner ? 8.f : 1.f / .22f);
	PushForwardLeanAngle = FMath::FInterpConstantTo(PushForwardLeanAngle,
		bIsPushingWindrowTurner ? (Turner->bRideable ? 5.f : FMath::Lerp(10.f, 19.f, PushSpeedRatio)) : 0.f, DeltaSeconds, 19.f / .22f);

	AimYaw = 0.0f;
	TurnShuffleAlpha = 0.0f;
	bWeaponAiming = false;
	bHasRangedWeapon = false;
	bHasHeldItem = false;
	bActiveRangedWeapon = false;
	bStellarScepterHeld = false;
	bool bStellarCasting = false;
	bMeleeHeld = false;
	bTwoHandHeld = false;
	bCorpseHeld = false;
	if (IsValid(Character))
	{
		if (const UJTSInventoryComponent* const Inventory = Character->FindComponentByClass<UJTSInventoryComponent>())
		{
			const EJTSItemId ActiveId = Inventory->GetActiveItemId();
			const UJTSItemDefinition* const Definition = UJTSItemDefinitionLibrary::GetItemDefinition(this, ActiveId);
			bHasHeldItem = IsValid(Definition) && Definition->IsHoldable() && !Inventory->GetActiveItem().IsEmpty();
			const bool bGun = bHasHeldItem && Definition->IsRangedWeapon();
			bTwoHandHeld = bHasHeldItem && Definition->HeldPresentation.bDualWield;
			bMeleeHeld = bHasHeldItem && !bGun && !bTwoHandHeld;
			bCorpseHeld = bHasHeldItem && ActiveId == EJTSItemId::MoonAntCorpse;
		}
		if (const UJTSRangedWeaponComponent* const Ranged = Character->FindComponentByClass<UJTSRangedWeaponComponent>())
		{
			bActiveRangedWeapon = Ranged->HasActiveRangedWeapon();
			bWeaponAiming = Ranged->IsAiming() && bActiveRangedWeapon;
		}
		if (const UJTSStellarWeaponComponent* const Stellar = Character->FindComponentByClass<UJTSStellarWeaponComponent>();
			IsValid(Stellar) && Stellar->HasActiveWeapon())
		{
			const auto* Definition = Stellar->GetEquippedWeaponDefinition();
			const bool bStellarMelee = Definition && Definition->bMeleePresentation;
			bStellarScepterHeld = Definition && Definition->bUprightScepter;
			bStellarCasting = Stellar->IsCasting();
			bHasHeldItem = true;
			bActiveRangedWeapon = !bStellarMelee;
			bWeaponAiming = !bStellarMelee && Stellar->IsAiming();
			bTwoHandHeld = false;
			bMeleeHeld = bStellarMelee;
			bCorpseHeld = false;
		}
		bMeleeHeld = bMeleeHeld && !bActiveRangedWeapon;

		const UCharacterMovementComponent* const Movement = Character->GetCharacterMovement();
		const UJTSWallClimbComponent* const GroundClimb = Character->FindComponentByClass<UJTSWallClimbComponent>();
		const bool bGroundClimbing = IsValid(GroundClimb) && GroundClimb->IsClimbing();
		const FVector GroundUp = Character->GetActorUpVector();
		const FVector GroundVelocity = IsValid(Movement) ? Movement->Velocity : FVector::ZeroVector;
		const float PreviousVerticalSpeed = VerticalSpeed;
		VerticalSpeed = FVector::DotProduct(GroundVelocity, GroundUp);
		const bool bOnFoot = !bGroundClimbing && !Character->IsBoarded();
		const bool bAirborne = bOnFoot && IsValid(Movement) && Movement->IsFalling();
		if (bAirborne && !bWasAirborne)
		{
			bLeftJumpLead = GaitPhase >= 0.5f;
		}
		if (bOnFoot && !bAirborne && bWasAirborne && (PreviousVerticalSpeed < -30.0f || AirTime > 0.12f))
		{
			LandingTime = 0.0f;
			LandingStrength = FMath::GetMappedRangeValueClamped(
				FVector2D(-180.0f, -800.0f), FVector2D(0.78f, 1.0f), PreviousVerticalSpeed);
		}
		bWasAirborne = bAirborne;
		AirTime = bAirborne ? AirTime + DeltaSeconds : 0.0f;
		LandingTime = bOnFoot && !bAirborne ? LandingTime + DeltaSeconds : 1.0f;
		AirPoseAlpha = bOnFoot ? FMath::FInterpConstantTo(AirPoseAlpha, bAirborne ? 1.0f : 0.0f,
			DeltaSeconds, bAirborne ? 13.0f : 20.0f) : 0.0f;
		FallPose = bAirborne ? FMath::SmoothStep(45.0f, 310.0f, -VerticalSpeed) : 1.0f;

		if (bGroundClimbing || ClimbBlendAlpha > 0.02f)
		{
			// The selected slot stays intact, but the animation graph must see empty hands.
			bHasHeldItem = false;
			bActiveRangedWeapon = false;
			bWeaponAiming = false;
			bMeleeHeld = false;
			bTwoHandHeld = false;
			bStellarScepterHeld = false;
			bCorpseHeld = false;
			bStellarCasting = false;
		}
		const AJTSPlayerState* const GroundState = Character->GetPlayerState<AJTSPlayerState>();
		const bool bGroundDead = IsValid(GroundState)
			&& GroundState->GetExpeditionStatus() == EJTSPlayerExpeditionStatus::Dead;
		const bool bGroundEligible = !bAirborne && !bGroundClimbing && ClimbBlendAlpha <= 0.02f
			&& !Character->IsBoarded() && !bGroundDead && !(bIsPushingWindrowTurner && Turner->bRideable);
		const FVector GroundPlanar = FVector::VectorPlaneProject(GroundVelocity, GroundUp);
		const float GroundSpeed = GroundPlanar.Size();
		const FVector CurrentFacing = FVector::VectorPlaneProject(
			Character->GetActorForwardVector(), GroundUp).GetSafeNormal();
		float TurnRate = 0.0f;
		if (bHasPreviousFacing && DeltaSeconds > KINDA_SMALL_NUMBER && !CurrentFacing.IsNearlyZero())
		{
			const FVector PreviousFacing = FVector::VectorPlaneProject(
				PreviousFacingForward, GroundUp).GetSafeNormal();
			const float TurnDegrees = FMath::RadiansToDegrees(FMath::Atan2(
				FVector::DotProduct(FVector::CrossProduct(PreviousFacing, CurrentFacing), GroundUp),
				FVector::DotProduct(PreviousFacing, CurrentFacing)));
			if (FMath::Abs(TurnDegrees) < 45.0f) TurnRate = TurnDegrees / DeltaSeconds;
		}
		PreviousFacingForward = CurrentFacing;
		bHasPreviousFacing = !CurrentFacing.IsNearlyZero();
		const float TargetLean = bGroundEligible && GroundSpeed > 60.0f
			? -FMath::Clamp(TurnRate / 520.0f, -1.0f, 1.0f) * 7.0f : 0.0f;
		TurnLeanDegrees = FMath::FInterpTo(TurnLeanDegrees, TargetLean, DeltaSeconds, 11.0f);
		const float WalkLimit = Character->GetWalkSpeedLimit();
		const float SprintLimit = Character->GetSprintSpeedLimit();
		const float TargetRun = FMath::SmoothStep(WalkLimit * 0.90f, SprintLimit, GroundSpeed);
		const float TravelWeight = FMath::SmoothStep(12.0f, 125.0f, GroundSpeed);
		const float TargetGait = bGroundEligible ? (bIsPushingWindrowTurner
			? FMath::SmoothStep(4.f, 45.f, GroundSpeed) : TravelWeight * (1.f + TargetRun)) : 0.f;
		GaitBlend = FMath::FInterpTo(GaitBlend, TargetGait, DeltaSeconds, TargetGait > GaitBlend ? 16.0f : 12.0f);
		LocomotionSpeed = bGroundEligible ? GroundSpeed : 0.0f;
		const float TargetRate = FMath::GetMappedRangeValueClamped(FVector2D(200.0f, 800.0f),
			FVector2D(0.86f, 1.88f), GroundSpeed) + FMath::Max(0.0f, GroundSpeed - 800.0f) / 900.0f;
		LocomotionPlayRate = FMath::FInterpTo(LocomotionPlayRate,
			bIsPushingWindrowTurner ? FMath::Clamp(GroundSpeed / 200.f, .12f, 1.6f)
			: FMath::Lerp(1.0f, TargetRate, TravelWeight), DeltaSeconds, 16.0f);

		const UJTSMeleeComponent* const Melee = Character->FindComponentByClass<UJTSMeleeComponent>();
		const auto* Mining = Character->FindComponentByClass<UJTSMiningStrikeComponent>();
		if (bMeleeHeld && Melee && Melee->IsAttacking() && !(Mining && Mining->IsDirectedToolEquipped()))
		{
			const uint32 Sequence = Melee->GetHeldWeaponSwingSequence();
			if (LastMeleeSwingSequence != Sequence)
			{
				MeleeChopStartDegrees = MeleeChopDegrees;
				LastMeleeSwingSequence = Sequence;
			}
			const float Elapsed = Melee->GetHeldWeaponSwingElapsed();
			const float Contact = Melee->GetHeldWeaponHitTime();
			const float RaisedAt = Contact * 0.62f;
			const float Recovery = FMath::Max(Contact + 0.01f, Melee->GetHeldWeaponSwingDuration());
			const float FollowThrough = FMath::Min(Recovery, Melee->GetHeldWeaponChainTime());
			if (Elapsed < RaisedAt)
			{
				MeleeChopDegrees = FMath::Lerp(MeleeChopStartDegrees, 72.0f, FMath::SmoothStep(0.0f, RaisedAt, Elapsed));
			}
			else if (Elapsed < Contact)
			{
				MeleeChopDegrees = FMath::Lerp(72.0f, -82.0f, FMath::SmoothStep(RaisedAt, Contact, Elapsed));
			}
			else
			{
				const float SettleAt = FMath::Max(Contact + 0.01f, FMath::Lerp(FollowThrough, Recovery, 0.62f));
				MeleeChopDegrees = FMath::Lerp(-82.0f, 0.0f, FMath::SmoothStep(Contact, SettleAt, Elapsed));
			}
		}
		else
		{
			MeleeChopDegrees = FMath::FInterpTo(MeleeChopDegrees, 0.0f, DeltaSeconds, 17.0f);
		}

		const UJTSWallClimbComponent* const Climb = Character->FindComponentByClass<UJTSWallClimbComponent>();
		const bool bClimbing = IsValid(Climb) && Climb->IsClimbing();
		bClimbMantling = bClimbing && Climb->IsMantling();
		const float PoseDelta = FMath::Clamp(DeltaSeconds, 0.0f, 0.05f);
		const float MantleStandAlpha = bClimbMantling
			? FMath::SmoothStep(0.43f, 0.95f, Climb->GetStepAlpha()) : 0.0f;
		ClimbBlendAlpha = bClimbMantling
			? FMath::Min(ClimbBlendAlpha, 1.0f - MantleStandAlpha)
			: FMath::FInterpConstantTo(ClimbBlendAlpha, bClimbing ? 1.0f : 0.0f,
				PoseDelta, bClimbing ? 7.0f : 6.0f);
		if (bClimbing)
		{
			ClimbStepAlpha = Climb->GetStepAlpha();
			bClimbLeadLeft = Climb->IsLeadHandLeft();
			bClimbLeaping = Climb->IsLeaping();
			LastClimbSurfaceNormal = Climb->GetSurfaceNormal();
			LastClimbStepDirection = Climb->GetStepDirection();
			if (!bWasClimbing)
			{
				// The first grab arrests the fall; the body then sags under the arms.
				ClimbSagCm = 0.0f;
				ClimbSagVelocity = 85.0f;
				ClimbSwayCm = 0.0f;
				ClimbSwayVelocity = 0.0f;
			}
			const float StepStartTime = Climb->GetStepStartWorldTime();
			const float SideIntent = FVector::DotProduct(Climb->GetStepDirection(), Character->GetActorRightVector());
			const float SupportSideSign = FMath::Abs(SideIntent) > 0.2f
				? -FMath::Sign(SideIntent) : (bClimbLeadLeft ? 1.0f : -1.0f);
			if (StepStartTime >= 0.0f && StepStartTime != LastClimbStepStartTime)
			{
				// Load the hand and foot that stay planted before the searching side leaves.
				ClimbSwayVelocity += SupportSideSign * (bClimbLeaping ? 62.0f : 42.0f);
				LastClimbStepStartTime = StepStartTime;
				PreviousClimbStepAlpha = 0.0f;
			}
			const bool bDescending = !bClimbLeaping
				&& FVector::DotProduct(Climb->GetStepDirection(), Character->GetActorUpVector()) < -0.5f;
			const EJTSClimbMotion Motion = bClimbLeaping ? EJTSClimbMotion::Leap
				: bDescending ? EJTSClimbMotion::Descend : EJTSClimbMotion::Step;
			const FJTSClimbMotionSample Phase = FJTSClimbMotionSample::Evaluate(ClimbStepAlpha, Motion);
			if (!bClimbMantling && PreviousClimbStepAlpha < 0.78f && ClimbStepAlpha >= 0.78f)
			{
				// Fingers catch first; the shoulders then absorb the hanging weight.
				ClimbSagVelocity += bClimbLeaping ? 100.0f : bDescending ? 72.0f : 48.0f;
				ClimbSwayVelocity -= SupportSideSign * (bClimbLeaping ? 80.0f : 52.0f);
			}
			PreviousClimbStepAlpha = ClimbStepAlpha;
			const float Steepness = FMath::Clamp(1.0f - FVector::DotProduct(
				Climb->GetSurfaceNormal(), Character->GetActorUpVector()) / 0.77f, 0.0f, 1.0f);
			const float DesiredSag = bClimbMantling
				? FMath::Lerp(3.0f + Steepness * 11.0f, 0.0f,
					FMath::SmoothStep(0.20f, 0.80f, ClimbStepAlpha))
				: 3.0f + Steepness * 11.0f
					+ Phase.Load * (bClimbLeaping ? 11.0f : bDescending ? -3.0f : 5.0f);
			const float SagAcceleration = (DesiredSag - ClimbSagCm) * FMath::Square(19.0f)
				- ClimbSagVelocity * 2.0f * 0.72f * 19.0f;
			ClimbSagVelocity += SagAcceleration * PoseDelta;
			ClimbSagCm = FMath::Clamp(ClimbSagCm + ClimbSagVelocity * PoseDelta, -3.0f, 25.0f);
			const float SwayAcceleration = -ClimbSwayCm * FMath::Square(13.0f)
				- ClimbSwayVelocity * 2.0f * 0.42f * 13.0f;
			ClimbSwayVelocity += SwayAcceleration * PoseDelta;
			ClimbSwayCm = FMath::Clamp(ClimbSwayCm + ClimbSwayVelocity * PoseDelta, -8.0f, 8.0f);
			AirPoseAlpha = 0.0f;
			GaitBlend = 0.0f;
		}
		else
		{
			ClimbStepAlpha = 0.0f;
			bClimbLeaping = false;
			bClimbMantling = false;
			LastClimbStepStartTime = -1.0f;
			PreviousClimbStepAlpha = 0.0f;
			bClimbContactsValid = false;
			ClimbContactStepStartTime = -1.0f;
		}
		bWasClimbing = bClimbing;
		const bool bClimbPoseActive = bClimbing || ClimbBlendAlpha > 0.02f;
		// Free look never twists the torso or head away from wall handholds.
		{
			const float HeadPitchTarget = bClimbPoseActive ? 0.0f
				: FMath::Clamp(Character->GetAimPitch(), -55.0f, 55.0f);
			AimPitch = bClimbPoseActive ? 0.0f : FMath::FInterpTo(AimPitch, HeadPitchTarget, DeltaSeconds, 14.0f);
		}
		// The authoritative capsule may snap onto a new shot heading. Only the
		// lower body catches up visually. Transport the previous heading on the current tangent plane.
		FVector PreviousVisual = FVector::VectorPlaneProject(VisualBodyForward, GroundUp).GetSafeNormal();
		const FVector Location = Character->GetActorLocation();
		if (PreviousVisual.IsNearlyZero() || bClimbPoseActive || !bOnFoot
			|| FVector::DistSquared(Location, PreviousBodyLocation) > FMath::Square(450.0f))
		{
			PreviousVisual = CurrentFacing;
		}
		PreviousBodyLocation = Location;
		float VisualError = FMath::RadiansToDegrees(FMath::Atan2(
			FVector::DotProduct(FVector::CrossProduct(CurrentFacing, PreviousVisual), GroundUp),
			FVector::DotProduct(CurrentFacing, PreviousVisual)));
		if (FMath::IsNearlyEqual(FMath::Abs(VisualError), 180.0f, 0.01f)) VisualError = 180.0f;
		VisualBodyYaw = FMath::FInterpConstantTo(VisualError, 0.0f, DeltaSeconds, 1650.0f);
		VisualBodyForward = FQuat(GroundUp, FMath::DegreesToRadians(VisualBodyYaw)).RotateVector(CurrentFacing);
		if (LocomotionSpeed > 12.0f)
		{
			const FVector Travel = GroundPlanar / GroundSpeed;
			const float TravelAngle = FMath::RadiansToDegrees(FMath::Atan2(
				FVector::DotProduct(FVector::CrossProduct(VisualBodyForward, Travel), GroundUp),
				FVector::DotProduct(VisualBodyForward, Travel)));
			const float DirectionError = FMath::FindDeltaAngleDegrees(LocomotionDirection, TravelAngle);
			LocomotionDirection = FRotator::NormalizeAxis(LocomotionDirection
				+ DirectionError * FMath::Clamp(DeltaSeconds * 23.0f, 0.0f, 1.0f));
		}
		AimYaw = bClimbPoseActive ? 0.0f : Character->GetPresentationAimYaw();
		UpperBodyYaw = FMath::FInterpTo(UpperBodyYaw,
			FMath::Clamp(FMath::FindDeltaAngleDegrees(VisualBodyYaw, AimYaw), -85.0f, 85.0f), DeltaSeconds, 26.0f);
		TurnShuffleAlpha = bClimbPoseActive || bAirborne ? 0.0f : FMath::Max(Character->GetTurnShuffleAlpha(),
			FMath::SmoothStep(12.0f, 95.0f, FMath::Abs(VisualBodyYaw)));

		// Small alternating weight transfers accompany the capsule turn.
		ShufflePhase += DeltaSeconds * (TurnShuffleAlpha > 0.05f ? 17.0f : 0.0f);
		const float Step = FMath::Max(0.0f, FMath::Sin(ShufflePhase));
		const float Other = FMath::Max(0.0f, FMath::Sin(ShufflePhase + PI));
		ShuffleLeftLift = 13.0f * TurnShuffleAlpha * Step;
		ShuffleRightLift = 13.0f * TurnShuffleAlpha * Other;
	}
	StellarCastAlpha = FMath::FInterpTo(StellarCastAlpha, bStellarCasting ? 1.0f : 0.0f,
		DeltaSeconds, FMath::Max(1.0f, StellarPoseBlendSpeed));
	bHasRangedWeapon = bActiveRangedWeapon;
	ShoulderAimAlpha = bActiveRangedWeapon
		? FMath::FInterpConstantTo(ShoulderAimAlpha, bWeaponAiming ? 1.f : 0.f, DeltaSeconds, 6.f) : 0.f;
}

void UJTSAnimInstance::NativePostEvaluateAnimation()
{
	Super::NativePostEvaluateAnimation();
	if (!GroundPoseMachine.IsNone() && !GroundPoseState.IsNone())
	{
		const int32 PlayerIndex = GetInstanceAssetPlayerIndex(GroundPoseMachine, GroundPoseState);
		if (PlayerIndex != INDEX_NONE)
		{
			// The feet, pelvis and arm swing share the same authored cycle.
			GaitPhase = FMath::Frac(GetInstanceAssetPlayerTimeFraction(PlayerIndex));
		}
	}
	ApplyFacingPose();
}

void UJTSAnimInstance::ApplyFacingPose()
{
	USkeletalMeshComponent* const Mesh = GetSkelMeshComponent();
	// Empty, melee, and gun each replace the clip arms every frame. Skipping the gun
	// while the view is still left the idle clip's hanging arms in place.
	if (!IsValid(Mesh))
	{
		return;
	}

	const USkeletalMesh* const SkeletalMesh = Mesh->GetSkeletalMeshAsset();
	const FReferenceSkeleton* const Skeleton = SkeletalMesh != nullptr ? &SkeletalMesh->GetRefSkeleton() : nullptr;
	TArray<FTransform>& Pose = Mesh->GetEditableComponentSpaceTransforms();
	if (Skeleton == nullptr || Mesh->GetOwner() == nullptr || Pose.Num() == 0)
	{
		return;
	}

	const FQuat ComponentRotation = Mesh->GetComponentQuat();

	// Rotates only the named bone. The previous subtree rewrite moved every descendant's location
	// and left the renderer on the unedited buffer, so the arms never matched the intended pose.
	auto TurnBone = [&](const FName BoneName, const FVector& Axis, float Degrees)
	{
		if (FMath::IsNearlyZero(Degrees))
		{
			return;
		}
		const int32 BoneIndex = Mesh->GetBoneIndex(BoneName);
		if (!Pose.IsValidIndex(BoneIndex))
		{
			return;
		}
		if (Axis.IsNearlyZero())
		{
			return;
		}
		Pose[BoneIndex].SetRotation(FQuat(Axis, FMath::DegreesToRadians(Degrees)) * Pose[BoneIndex].GetRotation());
		Pose[BoneIndex].NormalizeRotation();
	};

	// Swings a bone so the segment to its child lies along Aim, and carries the subtree.
	// A fixed angle on the clip rotation misses because these bones do not share one axis.
	auto AimSegment = [&](const FName BoneName, const FName ChildName, const FVector& Aim, double Precision = 0.999)
	{
		const int32 BoneIndex = Mesh->GetBoneIndex(BoneName);
		const int32 ChildIndex = Mesh->GetBoneIndex(ChildName);
		if (Skeleton == nullptr || !Pose.IsValidIndex(BoneIndex) || !Pose.IsValidIndex(ChildIndex))
		{
			return;
		}
		const FVector AimDir = Aim.GetSafeNormal();
		const FVector Origin = Pose[BoneIndex].GetLocation();
		const FVector Dir = (Pose[ChildIndex].GetLocation() - Origin).GetSafeNormal();
		if (Dir.IsNearlyZero() || AimDir.IsNearlyZero() || FVector::DotProduct(Dir, AimDir) > Precision)
		{
			return;
		}
		const FQuat Delta = FQuat::FindBetweenNormals(Dir, AimDir);
		for (int32 Index = 0; Index < Pose.Num(); ++Index)
		{
			int32 Walk = Index;
			bool bUnder = false;
			while (Walk >= 0)
			{
				if (Walk == BoneIndex)
				{
					bUnder = true;
					break;
				}
				Walk = Skeleton->GetParentIndex(Walk);
			}
			if (!bUnder)
			{
				continue;
			}
			Pose[Index].SetLocation(Origin + Delta.RotateVector(Pose[Index].GetLocation() - Origin));
			Pose[Index].SetRotation(Delta * Pose[Index].GetRotation());
			Pose[Index].NormalizeRotation();
		}
	};

	const FVector ActorForward = ComponentRotation.UnrotateVector(Mesh->GetOwner()->GetActorForwardVector());
	const FVector ActorUp = ComponentRotation.UnrotateVector(Mesh->GetOwner()->GetActorUpVector());
	const FVector ActorRight = ComponentRotation.UnrotateVector(Mesh->GetOwner()->GetActorRightVector());
	auto IsUnder = [&](int32 Bone, int32 Branch)
	{
		if (Branch == INDEX_NONE) return false;
		while (Bone != INDEX_NONE && Bone != Branch) Bone = Skeleton->GetParentIndex(Bone);
		return Bone == Branch;
	};
	auto RotateBranch = [&](FName Name, const FVector& Pivot, const FQuat& Rotation)
	{
		const int32 Branch = Mesh->GetBoneIndex(Name);
		for (int32 Bone = Branch; Bone >= 0 && Bone < Pose.Num(); ++Bone)
		{
			if (!IsUnder(Bone, Branch)) continue;
			Pose[Bone].SetLocation(Pivot + Rotation.RotateVector(Pose[Bone].GetLocation() - Pivot));
			Pose[Bone].SetRotation((Rotation * Pose[Bone].GetRotation()).GetNormalized());
		}
	};
	auto PlaceLimb = [&](const FName RootName, const FName MidName, const FName EndName,
		const FVector& Target, const FVector& BendPole, double Precision = .999)
	{
		const int32 Root = Mesh->GetBoneIndex(RootName);
		const int32 Mid = Mesh->GetBoneIndex(MidName);
		const int32 End = Mesh->GetBoneIndex(EndName);
		if (!Pose.IsValidIndex(Root) || !Pose.IsValidIndex(Mid) || !Pose.IsValidIndex(End)) return;
		const FVector Origin = Pose[Root].GetLocation();
		const float Upper = FVector::Distance(Origin, Pose[Mid].GetLocation());
		const float Lower = FVector::Distance(Pose[Mid].GetLocation(), Pose[End].GetLocation());
		if (Upper < 1.0f || Lower < 1.0f) return;
		const FVector Goal = Target - Origin;
		const FVector Along = Goal.GetSafeNormal();
		if (Along.IsNearlyZero()) return;
		const float Distance = FMath::Clamp(Goal.Size(), FMath::Abs(Upper - Lower) + 0.5f, Upper + Lower - 0.5f);
		const float JointAlong = (Upper * Upper - Lower * Lower + Distance * Distance) / (2.0f * Distance);
		const float JointOut = FMath::Sqrt(FMath::Max(0.0f, Upper * Upper - JointAlong * JointAlong));
		FVector Pole = FVector::VectorPlaneProject(BendPole, Along).GetSafeNormal();
		if (Pole.IsNearlyZero()) Pole = FVector::CrossProduct(Along, ActorRight).GetSafeNormal();
		const FVector Elbow = Origin + Along * JointAlong + Pole * JointOut;
		AimSegment(RootName, MidName, Elbow - Origin, Precision);
		AimSegment(MidName, EndName, Origin + Along * Distance - Pose[Mid].GetLocation(), Precision);
	};

	const USkeletalMeshSocket* RightPalm = Mesh->GetSocketByName(TEXT("GripSocket_R"));
	const USkeletalMeshSocket* LeftPalm = Mesh->GetSocketByName(TEXT("GripSocket_L"));
	const bool bPalmRig = LeftPalm && RightPalm;
	if (ApplyWaterPose(Pose, *Mesh, *Skeleton, ActorForward, ActorRight, ActorUp, PlaceLimb, RotateBranch)) return;
	const bool bWallPose = ClimbBlendAlpha > 0.02f || bWasClimbing;
	auto TuckFoot = [&](FName Hip, FName Knee, FName Foot, FName OppositeHip, float Side)
	{
		const int32 H = Mesh->GetBoneIndex(Hip), K = Mesh->GetBoneIndex(Knee);
		const int32 F = Mesh->GetBoneIndex(Foot), Other = Mesh->GetBoneIndex(OppositeHip);
		if (!Pose.IsValidIndex(H) || !Pose.IsValidIndex(K) || !Pose.IsValidIndex(F) || !Pose.IsValidIndex(Other)) return;
		const FVector Rest = Pose[F].GetLocation();
		const FQuat Sole = Pose[F].GetRotation();
		const FVector Center = (Pose[H].GetLocation() + Pose[Other].GetLocation()) * .5;
		const double Length = FVector::Distance(Pose[H].GetLocation(), Pose[K].GetLocation())
			+ FVector::Distance(Pose[K].GetLocation(), Rest);
		// Lift the heels behind the hips while keeping the knees forward and the boots apart.
		const FVector Goal = Center + Length * (ActorRight * (Side * .085) - ActorForward * .105 - ActorUp * .28);
		const float Extend = FMath::SmoothStep(310.f, 680.f, -VerticalSpeed);
		const float Weight = AirPoseAlpha * (1.f - .85f * Extend);
		PlaceLimb(Hip, Knee, Foot, FMath::Lerp(Rest, Goal, Weight), ActorForward, .99999);
		const FQuat Ankle = Pose[F].GetRotation();
		RotateBranch(Foot, Pose[F].GetLocation(), FQuat::Slerp(FQuat::Identity, Sole * Ankle.Inverse(), Weight));
	};
	const auto* Driver = Cast<AJTSCharacter>(Mesh->GetOwner());
	const auto* Vehicle = Driver ? Driver->GetActiveWindrowTurner() : nullptr;
	const bool bDriving = Vehicle && Vehicle->bRideable;
	const auto SeatDriver = [&]()
	{
		// The walk-behind clip drops the hips and bends the torso over the bar. Anchor the
		// pelvis to the driver capsule and straighten the trunk before solving the four limbs.
		const FName PelvisName = bPalmRig ? TEXT("pelvis") : TEXT("Hips");
		const int32 Hips = Mesh->GetBoneIndex(PelvisName);
		const int32 Head = Mesh->GetBoneIndex(TEXT("Head"));
		if (Pose.IsValidIndex(Hips) && Pose.IsValidIndex(Head))
		{
			const FVector HipOrigin = Pose[Hips].GetLocation();
			const FVector Spine = (Pose[Head].GetLocation() - HipOrigin).GetSafeNormal();
			if (!Spine.IsNearlyZero())
				RotateBranch(PelvisName, HipOrigin, FQuat::FindBetweenNormals(Spine, ActorUp));
			const FVector Offset = Mesh->GetComponentTransform().InverseTransformPosition(Driver->GetActorLocation()) - HipOrigin;
			for (int32 Bone = Hips; Bone < Pose.Num(); ++Bone)
				if (IsUnder(Bone, Hips)) Pose[Bone].AddToTranslation(Offset);
			// Level the helmet independently of the tilt inherited from the old pushing clip.
			if (bPalmRig)
			{
				FQuat Neutral = FQuat::Identity;
				for (int32 Bone = Head; Bone != INDEX_NONE; Bone = Skeleton->GetParentIndex(Bone))
					Neutral = Skeleton->GetRefBonePose()[Bone].GetRotation() * Neutral;
				RotateBranch(TEXT("Head"), Pose[Head].GetLocation(), Neutral * Pose[Head].GetRotation().Inverse());
			}
		}
		for (bool Left : {true, false})
		{
			const FName Hip = bPalmRig ? (Left ? TEXT("thigh_l") : TEXT("thigh_r")) : (Left ? TEXT("UpperLeg_L") : TEXT("UpperLeg_R"));
			const FName Knee = bPalmRig ? (Left ? TEXT("calf_l") : TEXT("calf_r")) : (Left ? TEXT("LowerLeg_L") : TEXT("LowerLeg_R"));
			const FName Foot = bPalmRig ? (Left ? TEXT("foot_l") : TEXT("foot_r")) : (Left ? TEXT("LowerLeg_L_end") : TEXT("LowerLeg_R_end"));
			const int32 H = Mesh->GetBoneIndex(Hip), K = Mesh->GetBoneIndex(Knee), F = Mesh->GetBoneIndex(Foot);
			if (!Pose.IsValidIndex(H) || !Pose.IsValidIndex(K) || !Pose.IsValidIndex(F)) continue;
			const FVector Start = Pose[F].GetLocation();
			const FQuat Sole = Pose[F].GetRotation();
			const double Leg = FVector::Dist(Pose[H].GetLocation(), Pose[K].GetLocation()) + FVector::Dist(Pose[K].GetLocation(), Start);
			const FVector Pedal = Pose[H].GetLocation() + Leg * (.56 * ActorForward - .49 * ActorUp + (Left ? -.06 : .06) * ActorRight);
			PlaceLimb(Hip, Knee, Foot, Pedal, ActorForward + ActorUp, .9999999);
			RotateBranch(Foot, Pose[F].GetLocation(), Sole * Pose[F].GetRotation().Inverse());
			if (!bPalmRig)
			{
				const int32 Shoe = Mesh->GetBoneIndex(Left ? TEXT("Foot_L") : TEXT("Foot_R"));
				for (int32 I = Shoe; I >= 0 && I < Pose.Num(); ++I)
					if (IsUnder(I, Shoe) && !IsUnder(I, F)) Pose[I].AddToTranslation(Pose[F].GetLocation() - Start);
			}
		}
	};
	if (bPalmRig && !bWallPose)
	{
		if (bDriving) SeatDriver();
		else if (AirPoseAlpha > .01f)
		{
			TuckFoot(TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l"), TEXT("thigh_r"), -1.f);
			TuckFoot(TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r"), TEXT("thigh_l"), 1.f);
		}
		auto PlacePalm = [&](bool bLeft, const USkeletalMeshSocket& Socket, const FVector& Center, FQuat HandRotation)
		{
			const FName Hand = Socket.BoneName;
			const int32 Joint = Mesh->GetBoneIndex(Hand);
			if (!Pose.IsValidIndex(Joint)) return;
			const FVector Wrist = Center - HandRotation.RotateVector(Socket.RelativeLocation * Pose[Joint].GetScale3D());
			PlaceLimb(bLeft ? TEXT("upperarm_l") : TEXT("upperarm_r"), bLeft ? TEXT("lowerarm_l") : TEXT("lowerarm_r"),
				Hand, Wrist, -ActorUp + ActorRight * (bLeft ? -.65f : .65f), .9999999);
			RotateBranch(Hand, Pose[Joint].GetLocation(), HandRotation * Pose[Joint].GetRotation().Inverse());
		};
		if (HandIKAlpha <= UE_KINDA_SMALL_NUMBER)
		{
            const auto* Player = Cast<AJTSCharacter>(Mesh->GetOwner());
            FTransform TabletGrip;
            if (Player && Player->GetCommunicatorPalmTarget(TabletGrip))
            {
                const FTransform& MeshFrame = Mesh->GetComponentTransform();
                const FTransform Carry = TabletGrip.GetRelativeTransform(MeshFrame);
                const FQuat CarryRotation = Carry.GetRotation() * RightPalm->RelativeRotation.Quaternion().Inverse();
                const float Raise = Player->GetCommunicatorRaise();
                if (Raise <= UE_KINDA_SMALL_NUMBER)
                {
                    PlacePalm(false, *RightPalm, Carry.GetLocation(), CarryRotation);
                    return;
                }

                const auto HoldEdge = [&](bool bLeft, const USkeletalMeshSocket& Socket)
                {
                    FTransform Grip;
                    if (!Player->GetRaisedCommunicatorGrip(bLeft, Grip)) return;
                    const int32 Hand = Mesh->GetBoneIndex(Socket.BoneName);
                    if (!Pose.IsValidIndex(Hand)) return;
                    const TCHAR* Side = bLeft ? TEXT("_l") : TEXT("_r");
                    const auto BoneName = [Side](const TCHAR* Digit, const TCHAR* Joint)
                    {
                        return FName(*(FString(Digit) + Joint + Side));
                    };
                    const FTransform Frame = Grip.GetRelativeTransform(MeshFrame);
                    const FVector Front = Frame.GetUnitAxis(EAxis::X);
                    const FVector Up = Frame.GetUnitAxis(EAxis::Z);
                    const FVector Inward = Frame.GetUnitAxis(EAxis::Y) * (bLeft ? -1.f : 1.f);
                    const FVector Fingers = (-Front * .55 + Inward * .75 + Up * .12).GetSafeNormal();
                    const FVector Rest = bLeft ? Pose[Hand].TransformPosition(Socket.RelativeLocation) : Carry.GetLocation();
                    const FQuat RestRotation = bLeft ? Pose[Hand].GetRotation() : CarryRotation;
                    FQuat GripRotation = RestRotation;
                    const int32 Middle = Mesh->GetBoneIndex(BoneName(TEXT("middle"), TEXT("_01")));
                    const int32 Index = Mesh->GetBoneIndex(BoneName(TEXT("index"), TEXT("_01")));
                    const int32 Pinky = Mesh->GetBoneIndex(BoneName(TEXT("pinky"), TEXT("_01")));
                    if (Pose.IsValidIndex(Middle) && Pose.IsValidIndex(Index) && Pose.IsValidIndex(Pinky))
                    {
                        const FVector Knuckles = Pose[Middle].GetLocation() - Pose[Hand].GetLocation();
                        const FVector ThumbSide = Pose[Index].GetLocation() - Pose[Pinky].GetLocation();
                        const FQuat HandFrame = FRotationMatrix::MakeFromXY(Knuckles, ThumbSide).ToQuat();
                        const FQuat GripFrame = FRotationMatrix::MakeFromXY(Fingers, Up + Front * .25).ToQuat();
                        GripRotation = GripFrame * HandFrame.Inverse() * Pose[Hand].GetRotation();
                    }
                    PlacePalm(bLeft, Socket, FMath::Lerp(Rest, Frame.GetLocation(), Raise),
                        FQuat::Slerp(RestRotation, GripRotation, Raise));

                    const auto Bend = [&](const TCHAR* Digit, const TCHAR* From, const TCHAR* To, const FVector& Direction)
                    {
                        const FName Root = BoneName(Digit, From);
                        const FName Tip = BoneName(Digit, To);
                        const int32 RootIndex = Mesh->GetBoneIndex(Root);
                        const int32 TipIndex = Mesh->GetBoneIndex(Tip);
                        if (!Pose.IsValidIndex(RootIndex) || !Pose.IsValidIndex(TipIndex)) return;
                        const FVector RestDirection = (Pose[TipIndex].GetLocation() - Pose[RootIndex].GetLocation()).GetSafeNormal();
                        AimSegment(Root, Tip, FMath::Lerp(RestDirection, Direction.GetSafeNormal(), Raise));
                    };
                    // Wrap the four fingers behind the grip rail. The thumb rests along the outer bezel.
                    for (const TCHAR* Digit : {TEXT("index"), TEXT("middle"), TEXT("ring"), TEXT("pinky")})
                    {
                        Bend(Digit, TEXT("_01"), TEXT("_02"), Inward - Front * .13 + Up * .16);
                        Bend(Digit, TEXT("_02"), TEXT("_03"), Inward + Front * .35 + Up * .06);
                        Bend(Digit, TEXT("_03"), TEXT("_04_leaf"), Inward * .75 + Front * .65);
                    }
                    Bend(TEXT("thumb"), TEXT("_01"), TEXT("_02"), Inward * .83 - Front * .47 + Up * .30);
                    Bend(TEXT("thumb"), TEXT("_02"), TEXT("_03"), Inward * .78 + Front * .08 + Up * .62);
                    Bend(TEXT("thumb"), TEXT("_03"), TEXT("_04_leaf"), Up + Inward * .25 - Front * .10);
                };
                HoldEdge(false, *RightPalm);
                HoldEdge(true, *LeftPalm);
                TurnBone(TEXT("head"), ActorRight, Raise * 10.f);
                return;
            }
			if (Player && !bDriving)
			{
				const auto* Items=Player->FindComponentByClass<UJTSInventoryComponent>();
				auto* Spade=Player->FindComponentByClass<UJTSMarsMixFocusController>();
				if (Items && Items->GetActiveItemId()==EJTSItemId::EcoProbeSpade && Spade)
				{
					FVector Center;
					FQuat Palm;
					float Load;
					Spade->SolveSpadeGrip(Center,Palm,Load);
					const FTransform& Frame=Mesh->GetComponentTransform();
					const float Assist=Spade->GetSpadeSupport();
					const FVector Axis=Frame.InverseTransformVectorNoScale(Palm.GetAxisZ());
					const FVector RearGoal=Frame.InverseTransformPosition(Center);
					const FVector FrontGoal=RearGoal-Axis*21.;
					const FVector Toward=Frame.InverseTransformVectorNoScale(Center-Player->GetActorLocation())-Axis*86.;
					const double Turn=FMath::Atan2(Toward|ActorRight,Toward|ActorForward);
					const FQuat Swivel(ActorUp,Assist*FMath::Clamp(Turn,-1.45,1.45));
					const FVector Facing=Swivel.RotateVector(ActorForward);
					const FVector Across=Swivel.RotateVector(ActorRight);
					const int32 SpineBase=Mesh->GetBoneIndex(TEXT("spine_01"));
					if (Assist>0 && Pose.IsValidIndex(SpineBase))
						RotateBranch(TEXT("spine_01"),Pose[SpineBase].GetLocation(),Swivel);
					for (const FName Joint : {FName(TEXT("spine_01")),FName(TEXT("spine_02")),FName(TEXT("spine_03"))})
					{
						const int32 Index=Mesh->GetBoneIndex(Joint);
						if (!Pose.IsValidIndex(Index)) continue;
						const double Weight=Joint==TEXT("spine_01")?.62:.19;
						const FQuat Bend(Across,FMath::DegreesToRadians(Load*43.*Weight));
						const FQuat Roll(Facing,FMath::DegreesToRadians(Load*(Assist*27.-18.)*Weight));
						RotateBranch(Joint,Pose[Index].GetLocation(),Bend*Roll);
					}
					const int32 Neck=Mesh->GetBoneIndex(TEXT("neck_01"));
					if (Pose.IsValidIndex(Neck))
						RotateBranch(TEXT("neck_01"),Pose[Neck].GetLocation(),
							FQuat(Facing,FMath::DegreesToRadians(Load*(15.-Assist*23.)))*FQuat(Across,FMath::DegreesToRadians(-Load*27.)));
					const FQuat Wrist=Frame.InverseTransformRotation(Palm)*RightPalm->RelativeRotation.Quaternion().Inverse();
					const FQuat Brace=FRotationMatrix::MakeFromZY(-Axis,-Facing-ActorUp*.4).ToQuat()
						* LeftPalm->RelativeRotation.Quaternion().Inverse();
					// Fit both wrists within reach by bending the knees. Preserve the animated feet.
					const int32 Hip=Mesh->GetBoneIndex(TEXT("pelvis"));
					const int32 Shoulder=Mesh->GetBoneIndex(TEXT("upperarm_l"));
					const int32 Glove=Mesh->GetBoneIndex(LeftPalm->BoneName);
					const int32 LFoot=Mesh->GetBoneIndex(TEXT("foot_l")), RFoot=Mesh->GetBoneIndex(TEXT("foot_r"));
					if (Assist>0.f && Pose.IsValidIndex(Hip) && Pose.IsValidIndex(Shoulder) &&
						Pose.IsValidIndex(Glove) && Pose.IsValidIndex(LFoot) && Pose.IsValidIndex(RFoot))
					{
						const FTransform LPlant=Pose[LFoot], RPlant=Pose[RFoot];
						const FVector Goal=FrontGoal-Brace.RotateVector(LeftPalm->RelativeLocation*Pose[Glove].GetScale3D());
						const FVector Gap=Goal-Pose[Shoulder].GetLocation();
						const FVector Planar=FVector::VectorPlaneProject(Gap,ActorUp);
						const FVector Reach=(Planar-Planar.GetClampedToMaxSize(30.)).GetClampedToMaxSize(19.);
						const double Down=FMath::Clamp(-(Gap|ActorUp)-FMath::Sqrt(FMath::Max(0.,51.*51.-(Planar-Reach).SizeSquared())),0.,49.);
						const FVector Shift=(Reach-ActorUp*Down)*Assist;
						for (int32 Bone=Hip;Bone<Pose.Num();++Bone)
							if (IsUnder(Bone,Hip)) Pose[Bone].AddToTranslation(Shift);
						PlaceLimb(TEXT("thigh_l"),TEXT("calf_l"),TEXT("foot_l"),LPlant.GetLocation(),ActorForward-ActorRight*.38);
						PlaceLimb(TEXT("thigh_r"),TEXT("calf_r"),TEXT("foot_r"),RPlant.GetLocation(),ActorForward+ActorRight*.38);
						RotateBranch(TEXT("foot_l"),Pose[LFoot].GetLocation(),LPlant.GetRotation()*Pose[LFoot].GetRotation().Inverse());
						RotateBranch(TEXT("foot_r"),Pose[RFoot].GetLocation(),RPlant.GetRotation()*Pose[RFoot].GetRotation().Inverse());
					}
					PlacePalm(false,*RightPalm,RearGoal,Wrist);
					if (Assist>0.f && LeftPalm)
					{
						const int32 Rear=Mesh->GetBoneIndex(RightPalm->BoneName);
						const int32 Front=Mesh->GetBoneIndex(LeftPalm->BoneName);
						if (Pose.IsValidIndex(Rear) && Pose.IsValidIndex(Front))
						{
							const FVector Held=(RightPalm->GetSocketLocalTransform()*Pose[Rear]).GetLocation();
							const FVector Rest=(LeftPalm->GetSocketLocalTransform()*Pose[Front]).GetLocation();
							PlacePalm(true,*LeftPalm,FMath::Lerp(Rest,Held-Axis*21.,Assist),
								FQuat::Slerp(Pose[Front].GetRotation(),Brace,Assist));
						}
					}
					return;
				}
			}
			if (Player && bActiveRangedWeapon)
			{
				const auto* Inventory = Player->FindComponentByClass<UJTSInventoryComponent>();
				const auto* Stellar = Player->FindComponentByClass<UJTSStellarWeaponComponent>();
				const auto* Item = Inventory && !(Stellar && Stellar->HasActiveWeapon())
					? UJTSItemDefinitionLibrary::GetItemDefinition(this, Inventory->GetActiveItemId()) : nullptr;
				const UStaticMesh* Gun = Item ? Item->HeldPresentation.Mesh.Get() : nullptr;
				const auto* Stock = Gun ? Gun->FindSocket(TEXT("ShoulderStock")) : nullptr;
				const auto* Support = Gun ? Gun->FindSocket(TEXT("SupportGrip")) : nullptr;
				const int32 Shoulder = Mesh->GetBoneIndex(TEXT("upperarm_r"));
				const int32 TriggerHand = Mesh->GetBoneIndex(RightPalm->BoneName);
				const int32 SupportHand = Mesh->GetBoneIndex(LeftPalm->BoneName);
				if (Stock && Support && Pose.IsValidIndex(Shoulder) && Pose.IsValidIndex(TriggerHand) && Pose.IsValidIndex(SupportHand))
				{
					const auto& Held = Item->HeldPresentation;
					const FTransform Palm = RightPalm->GetSocketLocalTransform() * Pose[TriggerHand];
					const FQuat Grip = Held.GripTransform.GetRotation();
					const FQuat ClipGun = Palm.GetRotation() * Grip.Inverse();
					const FQuat GunRotation = ClipGun * FRotator(-6.f * (1.f - ShoulderAimAlpha), 0, 0).Quaternion();
					const FQuat LeftRotation = GunRotation * ClipGun.Inverse() * Pose[SupportHand].GetRotation();
					const FVector GripLocation = Held.GripTransform.GetLocation();
					const auto ContactOffset = [&](const UStaticMeshSocket& Socket)
					{
						return GunRotation.RotateVector(Socket.RelativeLocation * Held.MeshScale - GripLocation)
							/ Mesh->GetComponentScale();
					};
					// Keep the relaxed clip's elbow bend. When the arms rise, seat the stock at the animated shoulder.
					const FVector Rest = Palm.GetLocation() - ClipGun.GetAxisX() * 5.f - ClipGun.GetAxisY() * 6.f;
					const FVector ShoulderContact = Pose[Shoulder].GetLocation() + ActorForward * 2.f;
					const FVector Trigger = FMath::Lerp(Rest, ShoulderContact - ContactOffset(*Stock), ShoulderAimAlpha);
					PlacePalm(false, *RightPalm, Trigger, GunRotation * Grip * RightPalm->RelativeRotation.Quaternion().Inverse());
					const FVector ActualGrip = (RightPalm->GetSocketLocalTransform() * Pose[TriggerHand]).GetLocation();
					// Lead with the support shoulder in low carry so the forearm can reach under the handguard.
					const int32 Clavicle = Mesh->GetBoneIndex(TEXT("clavicle_l"));
					if (Pose.IsValidIndex(Clavicle) && ShoulderAimAlpha < 1.f)
						RotateBranch(TEXT("clavicle_l"), Pose[Clavicle].GetLocation(),
							FQuat(ActorUp, FMath::DegreesToRadians(24.f * (1.f - ShoulderAimAlpha))));
					PlacePalm(true, *LeftPalm, ActualGrip + ContactOffset(*Support), LeftRotation);
					return;
				}
			}
			const auto* Mining = Mesh->GetOwner()->FindComponentByClass<UJTSMiningStrikeComponent>();
			FVector Grip, Tip;
			FQuat Rotation;
			float Load;
			if (Mining && Mining->IsPresentingSwing() && Mining->GetGripPose(Grip, Rotation, Tip, Load))
			{
				const FTransform& Frame = Mesh->GetComponentTransform();
				const FQuat HandRotation = Frame.InverseTransformRotation(Rotation) * RightPalm->RelativeRotation.Quaternion().Inverse();
				PlacePalm(false, *RightPalm, Frame.InverseTransformPosition(Grip), HandRotation);
			}
			return;
		}
		const TArray<FTransform> AuthoredPose = Pose;
		const FQuat Lean(ActorRight, FMath::DegreesToRadians(PushForwardLeanAngle / 3.f));
		for (FName Spine : {FName(TEXT("spine_01")), FName(TEXT("spine_02")), FName(TEXT("spine_03"))})
		{
			const int32 Joint = Mesh->GetBoneIndex(Spine);
			if (Pose.IsValidIndex(Joint)) RotateBranch(Spine, Pose[Joint].GetLocation(), Lean);
		}
		auto FitHandle = [&](bool bLeft, const USkeletalMeshSocket& Socket, const FTransform& WorldHandle)
		{
			const int32 Joint = Mesh->GetBoneIndex(Socket.BoneName);
			if (!Pose.IsValidIndex(Joint)) return;
			const FTransform Handle = WorldHandle.GetRelativeTransform(Mesh->GetComponentTransform());
			const FQuat PalmRotation = Pose[Joint].GetRotation() * Socket.RelativeRotation.Quaternion();
			const FVector PalmAxis = PalmRotation.GetAxisZ();
			const FVector Shaft = Handle.GetUnitAxis(EAxis::X);
			const FVector AlignedShaft = FVector::DotProduct(Shaft, PalmAxis) < 0. ? -Shaft : Shaft;
			const FQuat Rotation = FQuat::FindBetweenNormals(PalmAxis, AlignedShaft) * Pose[Joint].GetRotation();
			PlacePalm(bLeft, Socket, Handle.GetLocation(), Rotation);
		};
		FitHandle(true, *LeftPalm, LeftHandIKTarget);
		FitHandle(false, *RightPalm, RightHandIKTarget);
		if (HandIKAlpha < 1.f)
			for (int32 Bone = 0; Bone < Pose.Num(); ++Bone)
				Pose[Bone].BlendWith(AuthoredPose[Bone], 1.f - HandIKAlpha);
		return;
	}
	const int32 BodyBone = Mesh->GetBoneIndex(TEXT("Body"));
	const bool bSupportedRig = Pose.IsValidIndex(BodyBone) && HasProceduralArms();
	const float FeetYaw = bSupportedRig && !bWallPose && !FMath::IsNearlyZero(VisualBodyYaw, 0.25f)
		? VisualBodyYaw : 0.0f;
	float ChestYaw = FeetYaw;
	float HeadYaw = FeetYaw;
	if (FeetYaw != 0.0f)
	{
		const FVector Pivot = Pose[BodyBone].GetLocation();
		const FQuat Feet(ActorUp, FMath::DegreesToRadians(FeetYaw));
		for (FName Bone : {FName(TEXT("Body")), FName(TEXT("Foot_L")), FName(TEXT("Foot_R")),
			FName(TEXT("PT_L")), FName(TEXT("PT_R"))})
		{
			RotateBranch(Bone, Pivot, Feet);
		}
	}
	if (bSupportedRig && !bWallPose)
	{
		for (const auto& Joint : {TPair<FName, float>(TEXT("Abdomen"), 0.28f), {TEXT("Torso"), 0.22f},
			{TEXT("Chest"), 0.31f}, {TEXT("Neck"), 0.19f}})
		{
			const int32 Index = Mesh->GetBoneIndex(Joint.Key);
			if (Pose.IsValidIndex(Index))
			{
				const float JointYaw = UpperBodyYaw * Joint.Value;
				RotateBranch(Joint.Key, Pose[Index].GetLocation(),
					FQuat(ActorUp, FMath::DegreesToRadians(JointYaw)));
				HeadYaw += JointYaw;
				if (Joint.Key != TEXT("Neck")) ChestYaw += JointYaw;
			}
		}
	}
	// Component-space bone locations are not actor-aligned on this mesh: the clip
	// stores the body along component +Y. Actor axes have to be expressed in that
	// same frame before a hinge or an aim direction will move the drawn limb.
	// Casual_2's spine is Hips -> Abdomen -> Torso -> Chest. Pelvis and Spine_03
	// are not on this skeleton, so the body axis comes from Hips to Chest.
	const int32 SpineBone = Mesh->GetBoneIndex(TEXT("Chest"));
	const int32 PelvisBone = Mesh->GetBoneIndex(TEXT("Hips"));
	const FQuat ChestTurn(ActorUp, FMath::DegreesToRadians(ChestYaw));
	const FVector ChestForward = ChestTurn.RotateVector(ActorForward);
	FVector PoseUp = ActorUp;
	FVector PoseForward = ChestForward;
	FVector PoseRight = ChestTurn.RotateVector(ActorRight);
	if (Pose.IsValidIndex(SpineBone) && Pose.IsValidIndex(PelvisBone))
	{
		const FVector Spine = (Pose[SpineBone].GetLocation() - Pose[PelvisBone].GetLocation()).GetSafeNormal();
		if (!Spine.IsNearlyZero() && FVector::DotProduct(Spine, ActorUp) > 0.2f)
		{
			PoseUp = Spine;
			const FVector SpineRight = FVector::CrossProduct(Spine, ChestForward).GetSafeNormal();
			if (!SpineRight.IsNearlyZero())
			{
				PoseRight = SpineRight;
				PoseForward = FVector::CrossProduct(PoseRight, PoseUp).GetSafeNormal();
			}
		}
	}

	// Folds the fingers of one hand around a grip. The idle clip leaves them open, so a
	// held item was floating in an open palm. Curl is applied around the palm normal, which
	// is the same side for both hands because the finger bones mirror across the body.
	float GripAmount = 1.0f;
	auto CloseGrip = [&](const bool bRightHand)
	{
		const TCHAR* const Suffix = bRightHand ? TEXT("_R") : TEXT("_L");
		const int32 WristIndex = Mesh->GetBoneIndex(*FString::Printf(TEXT("Wrist%s"), Suffix));
		const int32 IndexRoot = Mesh->GetBoneIndex(*FString::Printf(TEXT("Index1%s"), Suffix));
		const int32 MiddleRoot = Mesh->GetBoneIndex(*FString::Printf(TEXT("Middle1%s"), Suffix));
		if (!Pose.IsValidIndex(WristIndex) || !Pose.IsValidIndex(IndexRoot) || !Pose.IsValidIndex(MiddleRoot))
		{
			return;
		}

		const FVector KnuckleSpan = Pose[MiddleRoot].GetLocation() - Pose[IndexRoot].GetLocation();
		const FVector FingerOut = Pose[IndexRoot].GetLocation() - Pose[WristIndex].GetLocation();
		FVector PalmNormal = FVector::CrossProduct(KnuckleSpan, FingerOut).GetSafeNormal();
		if (PalmNormal.IsNearlyZero())
		{
			return;
		}
		// The knuckle span points from index toward pinky. Crossing it with the finger
		// direction points out of the back of this hand, so the opposite closes the fist.
		if (FVector::DotProduct(PalmNormal, PoseUp) < 0.0f)
		{
			PalmNormal *= -1.0f;
		}
		PalmNormal *= -1.0f;

		auto CurlChain = [&](const TCHAR* BonePrefix, const float RootDegrees, const float JointDegrees)
		{
			const FQuat RootCurl(PalmNormal, FMath::DegreesToRadians(RootDegrees * GripAmount));
			const FQuat JointCurl(PalmNormal, FMath::DegreesToRadians(JointDegrees * GripAmount));
			for (int32 Joint = 1; Joint <= 3; ++Joint)
			{
				const int32 BoneIndex = Mesh->GetBoneIndex(*FString::Printf(TEXT("%s%d%s"), BonePrefix, Joint, Suffix));
				if (!Pose.IsValidIndex(BoneIndex))
				{
					continue;
				}
				const FQuat Curl = Joint == 1 ? RootCurl : JointCurl;
				const FVector Origin = Pose[BoneIndex].GetLocation();
				for (int32 Index = 0; Index < Pose.Num(); ++Index)
				{
					int32 Walk = Index;
					bool bUnder = false;
					while (Walk >= 0)
					{
						if (Walk == BoneIndex)
						{
							bUnder = true;
							break;
						}
						Walk = Skeleton->GetParentIndex(Walk);
					}
					if (!bUnder)
					{
						continue;
					}
					Pose[Index].SetLocation(Origin + Curl.RotateVector(Pose[Index].GetLocation() - Origin));
					Pose[Index].SetRotation(Curl * Pose[Index].GetRotation());
					Pose[Index].NormalizeRotation();
				}
			}
		};

		CurlChain(TEXT("Index"), 68.0f, 42.0f);
		CurlChain(TEXT("Middle"), 72.0f, 44.0f);
		CurlChain(TEXT("Ring"), 70.0f, 42.0f);
		CurlChain(TEXT("Pinky"), 64.0f, 38.0f);
		CurlChain(TEXT("Thumb"), 38.0f, 28.0f);
	};

	const AJTSCharacter* GunCharacter = Cast<AJTSCharacter>(Mesh->GetOwner());
	const UJTSRangedWeaponComponent* Gun = GunCharacter ? GunCharacter->FindComponentByClass<UJTSRangedWeaponComponent>() : nullptr;
	const UJTSWeaponVisualComponent* HeldVisual = GunCharacter ? GunCharacter->FindComponentByClass<UJTSWeaponVisualComponent>() : nullptr;
	FVector CameraTarget = FVector::ZeroVector;
	const bool bHasGunTarget = bActiveRangedWeapon && IsValid(Gun) && Gun->GetCameraAimPoint(CameraTarget);
	auto AimGunArm = [&](bool bRightHand, const FVector& Fallback)
	{
		const FName Upper = bRightHand ? TEXT("UpperArm_R") : TEXT("UpperArm_L");
		const FName Lower = bRightHand ? TEXT("LowerArm_R") : TEXT("LowerArm_L");
		const FName Wrist = bRightHand ? TEXT("Wrist_R") : TEXT("Wrist_L");
		const FName Index = bRightHand ? TEXT("Index1_R") : TEXT("Index1_L");
		FVector Reach = Fallback;
		const int32 ShoulderIndex = Mesh->GetBoneIndex(Upper);
		const int32 ElbowIndex = Mesh->GetBoneIndex(Lower);
		const int32 WristIndex = Mesh->GetBoneIndex(Wrist);
		const int32 FingerIndex = Mesh->GetBoneIndex(Index);
		if (!Pose.IsValidIndex(ShoulderIndex) || !Pose.IsValidIndex(ElbowIndex)
			|| !Pose.IsValidIndex(WristIndex) || !Pose.IsValidIndex(FingerIndex)) return;
		const FVector MuzzleOffset = IsValid(HeldVisual) ? HeldVisual->GetMuzzleOffsetFromHand() : FVector::ZeroVector;
		const FVector Shoulder = Pose[ShoulderIndex].GetLocation();
		const float ArmReach = FVector::Distance(Shoulder, Pose[ElbowIndex].GetLocation())
			+ FVector::Distance(Pose[ElbowIndex].GetLocation(), Pose[WristIndex].GetLocation())
			+ 1.35f * FVector::Distance(Pose[WristIndex].GetLocation(), Pose[FingerIndex].GetLocation())
			+ MuzzleOffset.Size();
		const FVector RawTarget = Mesh->GetComponentTransform().InverseTransformPosition(CameraTarget);
		const float ForwardDistance = FVector::DotProduct(RawTarget - Shoulder, ActorForward);
		const FVector Target = RawTarget + ActorForward * FMath::Max(0.0f, ArmReach + 8.0f - ForwardDistance);
		const auto KeepForward = [&](const FVector& Direction)
		{
			const float Yaw = FMath::Atan2(FVector::DotProduct(Direction, ActorRight),
				FVector::DotProduct(Direction, ActorForward));
			const float Knee = FMath::DegreesToRadians(42.0f);
			const float Band = FMath::DegreesToRadians(24.0f);
			const float Excess = FMath::Max(0.0f, FMath::Abs(Yaw) - Knee);
			const float SafeYaw = FMath::Sign(Yaw) * (FMath::Min(Knee, FMath::Abs(Yaw)) + Band * Excess / (Band + Excess));
			const float Pitch = FMath::Asin(FMath::Clamp(FVector::DotProduct(Direction, ActorUp), -1.0, 1.0));
			const FQuat Turn(ActorUp, SafeYaw);
			return Turn.RotateVector(ActorForward) * FMath::Cos(Pitch) + ActorUp * FMath::Sin(Pitch);
		};
		if (bHasGunTarget)
			Reach = KeepForward((Target - Shoulder).GetSafeNormal());
		else
			Reach = KeepForward(Fallback);
		for (int32 Iteration = 0; Iteration < 7; ++Iteration)
		{
			const float Side = bRightHand ? 1.0f : -1.0f;
			AimSegment(Upper, Lower, (Reach * 0.85f - ActorUp * 0.40f + ActorRight * Side * 0.06f).GetSafeNormal(), 0.9999999);
			AimSegment(Lower, Wrist, Reach, 0.9999999);
			if (!bHasGunTarget) break;
			const FVector Palm = Pose[WristIndex].GetLocation() + (Pose[FingerIndex].GetLocation() - Pose[WristIndex].GetLocation()) * 1.35f;
			const FQuat PalmRotation = FRotationMatrix::MakeFromXZ(Reach, ActorUp).ToQuat();
			const FVector Muzzle = Palm + PalmRotation.RotateVector(MuzzleOffset);
			const FVector Desired = KeepForward((Target - Muzzle).GetSafeNormal());
			if (FVector::DotProduct(Desired, Reach) > 0.9999999f) break;
			Reach = FMath::Lerp(Reach, Desired, 0.82f).GetSafeNormal();
		}
	};

	const float AimYawFromChest = FMath::FindDeltaAngleDegrees(ChestYaw, FMath::Clamp(AimYaw, -48.0f, 48.0f));
	TurnBone(TEXT("Abdomen"), PoseForward, TurnLeanDegrees * 0.65f);
	TurnBone(TEXT("Chest"), PoseForward, TurnLeanDegrees * 0.35f);
	const FVector HeadForward = FQuat(ActorUp, FMath::DegreesToRadians(HeadYaw)).RotateVector(ActorForward);
	const FVector HeadRight = FVector::CrossProduct(PoseUp, HeadForward).GetSafeNormal();
	const AJTSCharacter* const PoseCharacter = Cast<AJTSCharacter>(Mesh->GetOwner());
	const float ReadAlpha = PoseCharacter ? PoseCharacter->GetCommunicatorRaise() : 0.f;
	TurnBone(TEXT("Head"), HeadRight, FMath::Lerp(-AimPitch * .85f, 15.f, ReadAlpha));
	const UJTSWallClimbComponent* const Climb = PoseCharacter != nullptr
		? PoseCharacter->FindComponentByClass<UJTSWallClimbComponent>()
		: nullptr;
	if (IsValid(Climb) && (Climb->IsClimbing() || ClimbBlendAlpha > 0.02f))
	{
		// Keep a copy for the short grab/release blend. The capsule remains authoritative;
		// only the bones show weight, reach and the follow-through after leaving the wall.
		const TArray<FTransform> UnclimbedPose = Pose;
		const FVector WallNormal = ComponentRotation.UnrotateVector(
			Climb->IsClimbing() ? Climb->GetSurfaceNormal() : LastClimbSurfaceNormal).GetSafeNormal();
		const FVector WallForward = FVector::VectorPlaneProject(-WallNormal, PoseUp).GetSafeNormal();
		const FVector WallRight = FVector::CrossProduct(PoseUp, WallForward).GetSafeNormal();
		const FVector Step = ComponentRotation.UnrotateVector(
			Climb->IsClimbing() ? Climb->GetStepDirection() : LastClimbStepDirection).GetSafeNormal();
		const float Alpha = FMath::Clamp(ClimbStepAlpha, 0.0f, 1.0f);
		const bool bLeap = bClimbLeaping;
		const bool bDescending = !bLeap && FVector::DotProduct(Step, PoseUp) < -0.5f;
		const EJTSClimbMotion Motion = bLeap ? EJTSClimbMotion::Leap
			: bDescending ? EJTSClimbMotion::Descend : EJTSClimbMotion::Step;
		const FJTSClimbMotionSample Phase = FJTSClimbMotionSample::Evaluate(Alpha, Motion);
		const FVector Front = WallForward.IsNearlyZero() ? PoseForward : WallForward;
		const FVector Side = WallRight.IsNearlyZero() ? PoseRight : WallRight;
		const float Steepness = FMath::Clamp(1.0f - FVector::DotProduct(WallNormal, PoseUp) / 0.77f,
			0.0f, 1.0f);

		// Casual_2's foot bones are root siblings, so save their offsets from
		// the ankles before shifting the hips and solving the legs.
		struct FClimbShoeRest
		{
			int32 Ankle;
			int32 Foot;
			FVector AnklePosition;
			FVector FootOffset;
		};
		FClimbShoeRest Shoes[2];
		for (int32 Index = 0; Index < 2; ++Index)
		{
			const TCHAR* Suffix = Index == 0 ? TEXT("_L") : TEXT("_R");
			FClimbShoeRest& Shoe = Shoes[Index];
			Shoe.Ankle = Mesh->GetBoneIndex(*FString::Printf(TEXT("LowerLeg%s_end"), Suffix));
			Shoe.Foot = Mesh->GetBoneIndex(*FString::Printf(TEXT("Foot%s"), Suffix));
			Shoe.AnklePosition = Pose.IsValidIndex(Shoe.Ankle) ? Pose[Shoe.Ankle].GetLocation() : FVector::ZeroVector;
			Shoe.FootOffset = Pose.IsValidIndex(Shoe.Foot) ? Pose[Shoe.Foot].GetLocation() - Shoe.AnklePosition : FVector::ZeroVector;
		}
		// Both rigs use the same wall contacts and gait timing.
		const FName ArmRoots[] = { TEXT("upperarm_l"), TEXT("upperarm_r") };
		const FName Forearms[] = { TEXT("lowerarm_l"), TEXT("lowerarm_r") };
		const FName Wrists[] = { bPalmRig ? TEXT("hand_l") : TEXT("Wrist_L"), bPalmRig ? TEXT("hand_r") : TEXT("Wrist_R") };
		const FName Hips[] = { bPalmRig ? TEXT("thigh_l") : TEXT("UpperLeg_L"), bPalmRig ? TEXT("thigh_r") : TEXT("UpperLeg_R") };
		const FName Knees[] = { bPalmRig ? TEXT("calf_l") : TEXT("LowerLeg_L"), bPalmRig ? TEXT("calf_r") : TEXT("LowerLeg_R") };
		const FName Ankles[] = { bPalmRig ? TEXT("foot_l") : TEXT("LowerLeg_L_end"), bPalmRig ? TEXT("foot_r") : TEXT("LowerLeg_R_end") };
		FVector BaseShoulders[2];
		FVector BaseHips[2];
		for (int32 Index = 0; Index < 2; ++Index)
		{
			const int32 Shoulder = Mesh->GetBoneIndex(ArmRoots[Index]);
			const int32 Hip = Mesh->GetBoneIndex(Hips[Index]);
			BaseShoulders[Index] = Pose.IsValidIndex(Shoulder) ? Pose[Shoulder].GetLocation() : FVector::ZeroVector;
			BaseHips[Index] = Pose.IsValidIndex(Hip) ? Pose[Hip].GetLocation() : FVector::ZeroVector;
		}
		// Casual_2 parents Hips and both UpperLeg bones to Body. Shift that
		// common branch so pelvis skin and thighs cannot tear apart at the crotch.
		const int32 Body = Mesh->GetBoneIndex(bPalmRig ? TEXT("pelvis") : TEXT("Body"));
		if (Pose.IsValidIndex(Body))
		{
			const FVector BodyOffset = Front * (9.0f - Steepness * 2.0f - (bLeap ? 4.0f * Phase.Load : 0.0f))
				- PoseUp * (3.0f + ClimbSagCm + (bLeap ? 6.0f * Phase.Load + 3.0f * Phase.Catch : 0.0f)
					+ (bDescending ? 5.0f * Phase.Travel : 0.0f))
				+ PoseUp * (bClimbMantling ? 14.0f * FMath::SmoothStep(0.25f, 0.70f, Alpha) : 0.0f)
				+ Side * ClimbSwayCm;
			for (int32 Bone = 0; Bone < Pose.Num(); ++Bone)
			{
				int32 Parent = Bone;
				while (Parent >= 0 && Parent != Body) Parent = Skeleton->GetParentIndex(Parent);
				if (Parent == Body) Pose[Bone].AddToTranslation(BodyOffset);
			}
			// The chest stays nearer the hold while the pelvis hangs outward beneath it.
			AimSegment(bPalmRig ? TEXT("spine_01") : TEXT("Abdomen"), bPalmRig ? TEXT("spine_02") : TEXT("Torso"), PoseUp + Front * (0.10f + 0.12f * Steepness));
		}

		auto SeatShoeBranch = [&](const int32 Root, const FVector& NewRoot)
		{
			if (!Pose.IsValidIndex(Root)) return;
			const FVector Translation = NewRoot - Pose[Root].GetLocation();
			for (int32 Bone = 0; Bone < Pose.Num(); ++Bone)
			{
				int32 Parent = Bone;
				while (Parent >= 0 && Parent != Root) Parent = Skeleton->GetParentIndex(Parent);
				if (Parent != Root) continue;
				Pose[Bone].AddToTranslation(Translation);
			}
		};
		const auto HasPoseBone = [&](const FName BoneName)
		{
			return Pose.IsValidIndex(Mesh->GetBoneIndex(BoneName));
		};
		const bool bAnchoredClimb = Climb->IsClimbing() && !bClimbMantling
			&& HasPoseBone(ArmRoots[0]) && HasPoseBone(ArmRoots[1])
			&& HasPoseBone(Wrists[0]) && HasPoseBone(Wrists[1])
			&& HasPoseBone(Hips[0]) && HasPoseBone(Hips[1])
			&& HasPoseBone(Ankles[0]) && HasPoseBone(Ankles[1]);
		const FTransform MeshToWorld = Mesh->GetComponentTransform();
		const FVector ContactNormal = Climb->GetSurfaceNormal().GetSafeNormal();
		auto SampleContact = [&](const FVector& DesiredWorld, const float Clearance)
		{
			FVector SurfacePoint;
			FVector SurfaceNormal;
			return Climb->FindPoseContact(DesiredWorld, SurfacePoint, SurfaceNormal)
				? SurfacePoint + SurfaceNormal * Clearance : DesiredWorld;
		};
		if (bAnchoredClimb && !bClimbContactsValid)
		{
			for (int32 Index = 0; Index < 2; ++Index)
			{
				const float Sign = Index == 0 ? -1.0f : 1.0f;
				const int32 Shoulder = Mesh->GetBoneIndex(ArmRoots[Index]);
				const int32 Hip = Mesh->GetBoneIndex(Hips[Index]);
				const FVector HandRest = Pose[Shoulder].GetLocation() + Front * 25.0f
					+ PoseUp * (17.0f - Sign * 3.0f) + Side * (Sign * 5.0f);
				const FVector FootRest = Pose[Hip].GetLocation() + Front * 24.0f
					- PoseUp * (ClimbFootDropCm - Sign * 3.0f) + Side * (Sign * 6.0f);
				ClimbHandContactsWorld[Index] = SampleContact(MeshToWorld.TransformPosition(HandRest), 6.0f);
				ClimbFootContactsWorld[Index] = SampleContact(MeshToWorld.TransformPosition(FootRest), 9.0f);
			}
			bClimbContactsValid = true;
		}
		if (bAnchoredClimb)
		{
			auto FinishPreviousStep = [&]()
			{
				const bool bReached = FVector::DistSquared(PoseCharacter->GetActorLocation(),
					ClimbPreviousStepTargetWorld) < FMath::Square(28.0f);
				for (int32 Index = 0; Index < 2; ++Index)
				{
					ClimbHandContactsWorld[Index] = bReached ? ClimbHandStepEndWorld[Index] : ClimbHandStepStartWorld[Index];
					ClimbFootContactsWorld[Index] = bReached ? ClimbFootStepEndWorld[Index] : ClimbFootStepStartWorld[Index];
				}
			};
			const float StepTime = Climb->GetStepStartWorldTime();
			if (StepTime < 0.0f && ClimbContactStepStartTime >= 0.0f)
			{
				FinishPreviousStep();
				ClimbContactStepStartTime = -1.0f;
			}
			else if (StepTime >= 0.0f && StepTime != ClimbContactStepStartTime)
			{
				if (ClimbContactStepStartTime >= 0.0f) FinishPreviousStep();
				const FVector Displacement = Climb->GetStepTarget() - Climb->GetStepStart();
				for (int32 Index = 0; Index < 2; ++Index)
				{
					ClimbHandStepStartWorld[Index] = ClimbHandContactsWorld[Index];
					ClimbFootStepStartWorld[Index] = ClimbFootContactsWorld[Index];
					ClimbHandStepEndWorld[Index] = SampleContact(ClimbHandContactsWorld[Index] + Displacement, 6.0f);
					ClimbFootStepEndWorld[Index] = SampleContact(ClimbFootContactsWorld[Index] + Displacement, 9.0f);
				}
				ClimbPreviousStepTargetWorld = Climb->GetStepTarget();
				ClimbContactStepStartTime = StepTime;
			}
		}
		float HandGrip[2] = { 1.0f, 1.0f };

		for (int32 Index = 0; Index < 2; ++Index)
		{
			const bool bLeft = Index == 0;
			const float Sign = bLeft ? -1.0f : 1.0f;
			const bool bLead = bLeft == bClimbLeadLeft;
			const int32 Shoulder = Mesh->GetBoneIndex(ArmRoots[Index]);
			const int32 Hip = Mesh->GetBoneIndex(Hips[Index]);
			if (!Pose.IsValidIndex(Shoulder) || !Pose.IsValidIndex(Hip)) continue;
			FVector HandTarget;
			FVector FootTarget;
			if (bAnchoredClimb)
			{
				const bool bActiveStep = ClimbContactStepStartTime >= 0.0f;
				const float HandBegin = bLeap ? (bLead ? 0.16f : 0.29f)
					: bLead ? (bDescending ? 0.22f : 0.10f) : 0.42f;
				const float HandEnd = bLeap ? (bLead ? 0.68f : 0.84f)
					: bLead ? (bDescending ? 0.65f : 0.47f) : 0.84f;
				const bool bFootLeads = bDescending ? bLead : !bLead;
				const float FootBegin = bLeap ? (bFootLeads ? 0.08f : 0.18f)
					: bFootLeads ? 0.04f : 0.38f;
				const float FootEnd = bLeap ? (bFootLeads ? 0.85f : 0.93f)
					: bFootLeads ? (bDescending ? 0.37f : 0.32f) : 0.82f;
				const float HandSwing = bActiveStep ? FMath::SmoothStep(HandBegin, HandEnd, Alpha) : 0.0f;
				const float FootSwing = bActiveStep ? FMath::SmoothStep(FootBegin, FootEnd, Alpha) : 0.0f;
				const FVector HandWorld = bActiveStep
					? FMath::Lerp(ClimbHandStepStartWorld[Index], ClimbHandStepEndWorld[Index], HandSwing)
						+ ContactNormal * (bLeap ? 11.0f : 7.0f) * FMath::Sin(PI * HandSwing)
					: ClimbHandContactsWorld[Index];
				const FVector FootWorld = bActiveStep
					? FMath::Lerp(ClimbFootStepStartWorld[Index], ClimbFootStepEndWorld[Index], FootSwing)
						+ ContactNormal * (bLeap ? 12.0f : 6.0f) * FMath::Sin(PI * FootSwing)
						+ PoseCharacter->GetActorUpVector() * (bDescending ? 2.0f : 5.0f) * FMath::Sin(PI * FootSwing)
					: ClimbFootContactsWorld[Index];
				HandTarget = MeshToWorld.InverseTransformPosition(HandWorld);
				FootTarget = MeshToWorld.InverseTransformPosition(FootWorld);
				if (bActiveStep && FootSwing > KINDA_SMALL_NUMBER)
				{
					// Once a foot leaves its hold, keep it below the pelvis as the body pulls up.
					// Otherwise the knee folds into the torso during a fast leap.
					const float FootDrop = FVector::DotProduct(Pose[Hip].GetLocation() - FootTarget, PoseUp);
					FootTarget -= PoseUp * FMath::Max(0.0f, ClimbMovingFootMinDropCm - FootDrop);
				}
				HandGrip[Index] = 1.0f - 0.72f * FMath::Sin(PI * HandSwing);
			}
			else
			{
				// Mantle and release use a short procedural transition toward the floor pose.
				HandTarget = BaseShoulders[Index] + Front * 27.0f
					+ PoseUp * (18.0f + (bLeft ? 3.0f : -3.0f))
					+ Side * (Sign * 7.0f) + Step * (bLead ? 18.0f : -5.0f) * Phase.Reach;
				FootTarget = BaseHips[Index] + Front * 24.0f
					- PoseUp * (ClimbFootDropCm - (bClimbMantling ? 20.0f * FMath::SmoothStep(0.24f, 0.68f, Alpha) : 0.0f))
					+ Side * (Sign * 8.0f);
				HandGrip[Index] = 1.0f - 0.5f * Phase.Reach;
			}
			PlaceLimb(ArmRoots[Index], Forearms[Index], Wrists[Index], HandTarget,
				-PoseUp * 0.50f + Side * (Sign * 0.82f) + WallNormal * 0.16f);
			PlaceLimb(Hips[Index], Knees[Index], Ankles[Index], FootTarget,
				-WallNormal * ClimbKneeWallwardWeight + Side * (Sign * ClimbKneeSideWeight) - PoseUp * 0.12f);
			const FClimbShoeRest& Shoe = Shoes[Index];
			if (Pose.IsValidIndex(Shoe.Ankle))
			{
				const FVector AnkleNow = Pose[Shoe.Ankle].GetLocation();
				// Casual_2 shoes are root siblings. Carry their position with the ankle,
				// but not the shin's IK rotation: that turns a planted shoe on its edge.
				SeatShoeBranch(Shoe.Foot, AnkleNow + Shoe.FootOffset);
			}
		}
		// Planted fingers hold. Each searching hand opens only while it moves.
		GripAmount = HandGrip[1];
		CloseGrip(true);
		GripAmount = HandGrip[0];
		CloseGrip(false);
		GripAmount = 1.0f;
		for (int32 Bone = 0; Bone < Pose.Num(); ++Bone)
		{
			const FTransform ClimbTransform = Pose[Bone];
			Pose[Bone].Blend(UnclimbedPose[Bone], ClimbTransform, ClimbBlendAlpha);
		}
	}
	else if (PoseCharacter && PoseCharacter->HasCommunicatorInHand())
    {
        auto Hold=[&](bool Left)
        {
            const FName Upper=Left?TEXT("UpperArm_L"):TEXT("UpperArm_R");
            const FName Lower=Left?TEXT("LowerArm_L"):TEXT("LowerArm_R");
            const FName Wrist=Left?TEXT("Wrist_L"):TEXT("Wrist_R");
            const FVector Hand=Mesh->GetComponentTransform().InverseTransformPosition(PoseCharacter->CommunicatorGrip(Left));
            const int32 WristIndex=Mesh->GetBoneIndex(Wrist);
            if(!Pose.IsValidIndex(WristIndex)) return;
            const FVector Goal=Left?FMath::Lerp(Pose[WristIndex].GetLocation(),Hand,PoseCharacter->GetCommunicatorRaise()):Hand;
            PlaceLimb(Upper,Lower,Wrist,Goal,ActorRight*(Left?-1.f:1.f)-PoseUp);
            FTransform Grip;
            if (PoseCharacter->GetCommunicatorRaise() > UE_KINDA_SMALL_NUMBER && PoseCharacter->GetRaisedCommunicatorGrip(Left, Grip))
            {
                const FVector Direction = -Grip.GetUnitAxis(EAxis::X) + Grip.GetUnitAxis(EAxis::Y) * (Left ? -.55 : .55);
                AimSegment(Wrist, Left ? TEXT("Index1_L") : TEXT("Index1_R"),
                    Mesh->GetComponentTransform().InverseTransformVectorNoScale(Direction));
            }
            else AimSegment(Wrist, Left ? TEXT("Index1_L") : TEXT("Index1_R"), PoseForward + PoseUp * .4f);
            CloseGrip(!Left);
        };
        Hold(false);
        if(PoseCharacter->GetCommunicatorRaise()>.05f) Hold(true);
    }
    else if (bCorpseHeld && HeldVisual && HeldVisual->IsCorpseCarryVisible())
	{
		const bool bCradle = HeldVisual->IsTwoHandCorpseCarry();
		const FVector Front = PoseForward;
		const FVector Side = FVector::CrossProduct(PoseUp,Front).GetSafeNormal();
		const int32 Chest = Mesh->GetBoneIndex(TEXT("Chest"));
		if (Pose.IsValidIndex(Chest))
		{
			const FVector Center = Pose[Chest].GetLocation()+Front*(bCradle?34.f:30.f)-PoseUp*(bCradle?23.f:29.f);
			const float Separation = bCradle ? FMath::Clamp(float(HeldVisual->GetCarriedCorpseSize().GetMax())*.24f,12.f,26.f) : 22.f;
			auto CarryArm = [&](bool bRight)
			{
				const FName Upper=bRight?TEXT("UpperArm_R"):TEXT("UpperArm_L");
				const FName Lower=bRight?TEXT("LowerArm_R"):TEXT("LowerArm_L");
				const FName Wrist=bRight?TEXT("Wrist_R"):TEXT("Wrist_L");
				const FName Finger=bRight?TEXT("Index1_R"):TEXT("Index1_L");
				const int32 A=Mesh->GetBoneIndex(Upper), B=Mesh->GetBoneIndex(Lower), C=Mesh->GetBoneIndex(Wrist), D=Mesh->GetBoneIndex(Finger);
				if (!Pose.IsValidIndex(A)||!Pose.IsValidIndex(B)||!Pose.IsValidIndex(C)||!Pose.IsValidIndex(D)) return;
				const FVector Fingers = bCradle ? Front : (Front-PoseUp*.2f).GetSafeNormal();
				const FVector Goal = Center+Side*(bRight?Separation:-Separation)-Fingers*FVector::Distance(Pose[C].GetLocation(),Pose[D].GetLocation())*1.35f;
				const FVector Shoulder=Pose[A].GetLocation();
				const float L1=FVector::Distance(Shoulder,Pose[B].GetLocation()), L2=FVector::Distance(Pose[B].GetLocation(),Pose[C].GetLocation());
				const FVector Along=(Goal-Shoulder).GetSafeNormal();
				const float Reach=FMath::Clamp(float((Goal-Shoulder).Size()),FMath::Abs(L1-L2)+.1f,L1+L2-.1f);
				const float Axial=(L1*L1-L2*L2+Reach*Reach)/(2*Reach);
				const FVector Pole=FVector::VectorPlaneProject(Side*(bRight?1.f:-1.f)-PoseUp*.7f,Along).GetSafeNormal();
				const FVector Elbow=Shoulder+Along*Axial+Pole*FMath::Sqrt(FMath::Max(0.f,L1*L1-Axial*Axial));
				AimSegment(Upper,Lower,Elbow-Shoulder);
				AimSegment(Lower,Wrist,Shoulder+Along*Reach-Pose[B].GetLocation());
				AimSegment(Wrist,Finger,Fingers);
				CloseGrip(bRight);
			};
			CarryArm(true);
			if (bCradle) CarryArm(false);
			else
			{
				// Hang the free arm along the gravity frame. Chest lean should not move it
				// into the support position, and a small rear angle clears the hip.
				AimSegment(TEXT("UpperArm_L"), TEXT("LowerArm_L"), -ActorUp - ActorRight * .13f - ActorForward * .14f);
				AimSegment(TEXT("LowerArm_L"), TEXT("Wrist_L"), -ActorUp - ActorForward * .18f);
			}
		}
	}
	else if (bTwoHandHeld)
	{
		// Each pistol follows its own forearm and remains separated at the shoulders.
		const AJTSCharacter* OwnerCharacter = Cast<AJTSCharacter>(Mesh->GetOwner());
		const float Pitch = IsValid(OwnerCharacter) ? OwnerCharacter->GetAimPitch() : 0.0f;
		const FVector Aim = FQuat(PoseUp, FMath::DegreesToRadians(AimYawFromChest)).RotateVector(
			FQuat(PoseRight, FMath::DegreesToRadians(-Pitch)).RotateVector(PoseForward));
		const FVector RightAim = (Aim + PoseRight * 0.10f).GetSafeNormal();
		const FVector LeftAim = (Aim - PoseRight * 0.10f).GetSafeNormal();
		AimGunArm(false, LeftAim);
		AimGunArm(true, RightAim);
		CloseGrip(true);
		CloseGrip(false);
	}
	else if (bStellarScepterHeld)
	{
		// Raise the arm and bend the elbow to present the orb above the shoulder.
		// Weapon presentation separately keeps the shaft on local gravity up, including on planets.
		const FVector Forward = PoseForward;
		const FVector Right = PoseRight;
		const float UpperPitch = FMath::Lerp(StellarCarryUpperArmDegrees, StellarCastUpperArmDegrees, StellarCastAlpha);
		const float ForePitch = FMath::Lerp(StellarCarryForearmDegrees, StellarCastForearmDegrees, StellarCastAlpha);
		AimSegment(TEXT("UpperArm_R"), TEXT("LowerArm_R"), FQuat(Right, FMath::DegreesToRadians(-UpperPitch)).RotateVector(Forward));
		AimSegment(TEXT("LowerArm_R"), TEXT("Wrist_R"), FQuat(Right, FMath::DegreesToRadians(-ForePitch)).RotateVector(Forward));
		AimSegment(TEXT("UpperArm_L"), TEXT("LowerArm_L"), -PoseUp);
		AimSegment(TEXT("LowerArm_L"), TEXT("Wrist_L"), -PoseUp);
		CloseGrip(true);
	}
	else if (bActiveRangedWeapon)
	{
		// The gun stays glued in the right hand. Pitch and the same limited yaw swing
		// that whole arm together, so the barrel never leaves the forearm.
		const AJTSCharacter* const OwnerCharacter = Cast<AJTSCharacter>(Mesh->GetOwner());
		const float PitchDegrees = OwnerCharacter != nullptr ? OwnerCharacter->GetAimPitch() : 0.0f;
		const FVector Pitched = FQuat(PoseRight, FMath::DegreesToRadians(-PitchDegrees)).RotateVector(PoseForward);
		const FVector Reach = FQuat(PoseUp, FMath::DegreesToRadians(AimYawFromChest)).RotateVector(Pitched);
		AimGunArm(true, Reach);
		AimSegment(TEXT("UpperArm_L"), TEXT("LowerArm_L"), -PoseUp);
		AimSegment(TEXT("LowerArm_L"), TEXT("Wrist_L"), -PoseUp);
		CloseGrip(true);
	}
	else if (bMeleeHeld)
	{
		const auto* Mining=Mesh->GetOwner()->FindComponentByClass<UJTSMiningStrikeComponent>();
		if (!JTSMiningPose::Apply(Mining,Mesh,Pose,AimSegment,CloseGrip))
		{
			const FVector FoldR = (PoseForward * 0.90f - PoseRight * 0.28f).GetSafeNormal();
			const FVector ForeAim = FQuat(PoseRight, FMath::DegreesToRadians(-MeleeChopDegrees)).RotateVector(FoldR);
			const float ShoulderLift = FMath::Clamp(MeleeChopDegrees / 72.0f, 0.0f, 1.0f);
			const FVector UpperAim = (-PoseUp + FoldR * (0.52f + 0.20f * ShoulderLift)).GetSafeNormal();

			const float FollowThrough = FMath::Clamp(-MeleeChopDegrees / 82.0f, 0.0f, 1.0f);
			const float CounterSwing = 0.11f * FMath::Clamp(GaitBlend, 0.0f, 1.0f) * FMath::Cos(TWO_PI * GaitPhase);
			const FVector LeftUpper = (-PoseUp - PoseRight * (0.31f + 0.32f * ShoulderLift + 0.13f * FollowThrough)
				+ PoseForward * (0.10f + CounterSwing - 0.23f * ShoulderLift + 0.22f * FollowThrough)).GetSafeNormal();
			const FVector LeftElbowAxis = FVector::CrossProduct(LeftUpper, PoseForward).GetSafeNormal();
			const FVector LeftFore = FQuat(LeftElbowAxis, FMath::DegreesToRadians(
				21.0f + 16.0f * ShoulderLift + 7.0f * FollowThrough)).RotateVector(LeftUpper);
			AimSegment(TEXT("UpperArm_L"), TEXT("LowerArm_L"), LeftUpper);
			AimSegment(TEXT("LowerArm_L"), TEXT("Wrist_L"), LeftFore);
			AimSegment(TEXT("UpperArm_R"), TEXT("LowerArm_R"), UpperAim);
			AimSegment(TEXT("LowerArm_R"), TEXT("Wrist_R"), ForeAim);
			CloseGrip(true);
		}
	}
	else
	{
		ApplyStiffUnarmedArms(Pose, Mesh, Skeleton, PoseUp, PoseForward, PoseRight);
	}
	if (!bWallPose && bSupportedRig)
	{
		const float Run = FMath::Clamp(GaitBlend - 1.0f, 0.0f, 1.0f);
		const float Land = LandingStrength * FMath::SmoothStep(0.0f, 0.055f, LandingTime)
			* (1.0f - FMath::SmoothStep(0.055f, 0.18f, LandingTime));
		const float Bounce = Run * (0.7f + 1.5f * FMath::Square(FMath::Sin(TWO_PI * GaitPhase)));
		const float Drop = Bounce + 10.8f * Land;
		const FVector Forward = FQuat(ActorUp, FMath::DegreesToRadians(VisualBodyYaw)).RotateVector(ActorForward);
		const FVector Right = FVector::CrossProduct(ActorUp, Forward).GetSafeNormal();
		struct FLeg
		{
			FName Upper, Shin, Ankle, Foot, Toe;
		};
		const FLeg Legs[] = {
			{TEXT("UpperLeg_L"), TEXT("LowerLeg_L"), TEXT("LowerLeg_L_end"), TEXT("Foot_L"), TEXT("PT_L")},
			{TEXT("UpperLeg_R"), TEXT("LowerLeg_R"), TEXT("LowerLeg_R_end"), TEXT("Foot_R"), TEXT("PT_R")}
		};
		FTransform RestAnkles[2];
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const int32 Ankle = Mesh->GetBoneIndex(Legs[Side].Ankle);
			RestAnkles[Side] = Pose.IsValidIndex(Ankle) ? Pose[Ankle] : FTransform::Identity;
		}
		if (Drop > 0.01f)
		{
			const FVector BodyOffset = Forward * (3.5f * Land) - ActorUp * Drop;
			for (int32 Bone = BodyBone; Bone < Pose.Num(); ++Bone)
			{
				if (IsUnder(Bone, BodyBone)) Pose[Bone].AddToTranslation(BodyOffset);
			}
			TurnBone(TEXT("Hips"), Right, 8.0f * Land);
		}
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const FLeg& Leg = Legs[Side];
			const int32 Hip = Mesh->GetBoneIndex(Leg.Upper);
			const int32 Knee = Mesh->GetBoneIndex(Leg.Shin);
			const int32 Ankle = Mesh->GetBoneIndex(Leg.Ankle);
			if (!Pose.IsValidIndex(Hip) || !Pose.IsValidIndex(Knee) || !Pose.IsValidIndex(Ankle)) continue;
			const FTransform& Rest = RestAnkles[Side];
			const float SideSign = Side == 0 ? -1.0f : 1.0f;
			// At touchdown the ankles stay on the floor while the hips absorb the impact.
			if (AirPoseAlpha > 0.01f && LandingTime >= 0.18f)
			{
				TuckFoot(Leg.Upper, Leg.Shin, Leg.Ankle, Legs[1-Side].Upper, SideSign);
			}
			else if (Drop > 0.01f || TurnShuffleAlpha > 0.02f || Run > 0.01f)
			{
				const FVector Origin = Pose[Hip].GetLocation();
				const float ThighLength = FVector::Distance(Origin, Pose[Knee].GetLocation());
				const float ShinLength = FVector::Distance(Pose[Knee].GetLocation(), Pose[Ankle].GetLocation());
				const float Shuffle = (Side == 0 ? ShuffleLeftLift : ShuffleRightLift)
					* 0.38f * (1.0f - FMath::Min(GaitBlend * 0.72f, 1.0f));
				const float Step = FMath::Max(0.0f, FMath::Sin(TWO_PI * GaitPhase + (Side == 0 ? 0.0f : PI))) * Run;
				const FVector Target = Rest.GetLocation() + ActorUp * (Shuffle + 1.8f * Step) + Right * (SideSign * 2.5f * Step);
				const FVector Axis = (Target - Origin).GetSafeNormal();
				if (!Axis.IsNearlyZero() && ThighLength > 1.0f && ShinLength > 1.0f)
				{
					const float Reach = FMath::Clamp(FVector::Distance(Origin, Target),
						FMath::Abs(ThighLength - ShinLength) + 0.01f, ThighLength + ShinLength - 0.01f);
					const float Along = (FMath::Square(ThighLength) - FMath::Square(ShinLength) + FMath::Square(Reach)) / (2.0f * Reach);
					const FVector AuthoredBend = FVector::VectorPlaneProject(Pose[Knee].GetLocation() - Origin, Axis).GetSafeNormal();
					const FVector PreferredBend = FVector::VectorPlaneProject(Forward + Right * SideSign * 0.12f, Axis).GetSafeNormal();
					const FVector Bend = (AuthoredBend + PreferredBend * (0.12f + Land)).GetSafeNormal();
					const FVector KneeTarget = Origin + Axis * Along + Bend * FMath::Sqrt(FMath::Max(0.0f, FMath::Square(ThighLength) - FMath::Square(Along)));
					AimSegment(Leg.Upper, Leg.Shin, KneeTarget - Origin);
					AimSegment(Leg.Shin, Leg.Ankle, Origin + Axis * Reach - Pose[Knee].GetLocation());
				}
			}
			// The two shoe roots are siblings of the leg, so move both complete branches with the ankle.
			const FVector AnkleDelta = Pose[Ankle].GetLocation() - Rest.GetLocation();
			Pose[Ankle].SetRotation(FQuat::Slerp(Rest.GetRotation(), Pose[Ankle].GetRotation(), 0.32f * AirPoseAlpha));
			const FQuat AnkleRotation = (Pose[Ankle].GetRotation() * Rest.GetRotation().Inverse()).GetNormalized();
			for (FName Shoe : {Leg.Foot, Leg.Toe})
			{
				const int32 Branch = Mesh->GetBoneIndex(Shoe);
				RotateBranch(Shoe, Rest.GetLocation(), AnkleRotation);
				for (int32 Bone = Branch; Bone >= 0 && Bone < Pose.Num(); ++Bone)
				{
					if (IsUnder(Bone, Branch)) Pose[Bone].AddToTranslation(AnkleDelta);
				}
			}
		}
	}
	BlendArmTransitions(Pose, *Skeleton, *Mesh, bWallPose);
	if (!bWallPose && HandIKAlpha > UE_KINDA_SMALL_NUMBER)
	{
		if (bDriving) SeatDriver();
		const int32 Abdomen = Mesh->GetBoneIndex(TEXT("Abdomen"));
		if (Pose.IsValidIndex(Abdomen))
		{
			const FVector Pivot = Pose[Abdomen].GetLocation();
			RotateBranch(TEXT("Abdomen"), Pivot, FQuat(ActorRight, FMath::DegreesToRadians(PushForwardLeanAngle)));
		}
		const TArray<FTransform> BasePose = Pose;
		const FTransform MeshToWorld = Mesh->GetComponentTransform();
		const FTransform* Handles[] = {&LeftHandIKTarget, &RightHandIKTarget};
		const FName Shoulders[] = {TEXT("UpperArm_L"), TEXT("UpperArm_R")};
		const FName Elbows[] = {TEXT("LowerArm_L"), TEXT("LowerArm_R")};
		const FName Wrists[] = {TEXT("Wrist_L"), TEXT("Wrist_R")};
		const FName Knuckles[] = {TEXT("Middle1_L"), TEXT("Middle1_R")};
		for (int32 Index = 0; Index < 2; ++Index)
		{
			const float Side = Index == 0 ? -1.f : 1.f;
			const FTransform& Handle = *Handles[Index];
			const FVector Forward = MeshToWorld.InverseTransformVectorNoScale(Handle.GetUnitAxis(EAxis::X));
			const FVector Up = MeshToWorld.InverseTransformVectorNoScale(Handle.GetUnitAxis(EAxis::Z));
			const FVector Center = MeshToWorld.InverseTransformPosition(Handle.GetLocation());
			PlaceLimb(Shoulders[Index], Elbows[Index], Wrists[Index], Center - Forward * 8. + Up * 3.,
				-Up + ActorRight * (Side * .65f));
			AimSegment(Wrists[Index], Knuckles[Index], Forward - Up * .20);
			CloseGrip(Index == 1);
			const int32 Shoulder = Mesh->GetBoneIndex(Shoulders[Index]);
			for (int32 Bone = Shoulder; Bone >= 0 && Bone < Pose.Num(); ++Bone)
				if (IsUnder(Bone, Shoulder))
				{
					const FTransform GripPose = Pose[Bone];
					Pose[Bone].Blend(BasePose[Bone], GripPose, HandIKAlpha);
				}
		}
	}

	// Rebuild component space so a rotated shoulder carries the forearm and hand with it.
	// Do not call ApplyEditedComponentSpaceTransforms here. In the editor it flips the double
	// buffer and, because it clears bHasValidBoneTransform first, copies the unedited pose
	// back over this write. The following FinalizeBoneTransform publishes the edited buffer.
	if (Skeleton != nullptr)
	{
		TArray<FTransform> LocalPose;
		LocalPose.SetNum(Pose.Num());
		for (int32 BoneIndex = 0; BoneIndex < Pose.Num(); ++BoneIndex)
		{
			const int32 ParentIndex = Skeleton->GetParentIndex(BoneIndex);
			if (ParentIndex < 0 || !Pose.IsValidIndex(ParentIndex))
			{
				LocalPose[BoneIndex] = Pose[BoneIndex];
				continue;
			}
			LocalPose[BoneIndex] = Pose[BoneIndex].GetRelativeTransform(Pose[ParentIndex]);
		}
		for (int32 BoneIndex = 0; BoneIndex < Pose.Num(); ++BoneIndex)
		{
			const int32 ParentIndex = Skeleton->GetParentIndex(BoneIndex);
			if (ParentIndex < 0 || !Pose.IsValidIndex(ParentIndex))
			{
				Pose[BoneIndex] = LocalPose[BoneIndex];
				continue;
			}
			Pose[BoneIndex] = LocalPose[BoneIndex] * Pose[ParentIndex];
		}
	}

}

void UJTSAnimInstance::BlendArmTransitions(TArray<FTransform>& Pose, const FReferenceSkeleton& Skeleton,
	USkeletalMeshComponent& Mesh, bool bClimbing)
{
	if (bClimbing || !HasProceduralArms())
	{
		PreviousArmPose.Reset();
		return;
	}
	const auto* Mining = Mesh.GetOwner()->FindComponentByClass<UJTSMiningStrikeComponent>();
	const auto* Gun = Mesh.GetOwner()->FindComponentByClass<UJTSRangedWeaponComponent>();
	const auto* Visual = Mesh.GetOwner()->FindComponentByClass<UJTSWeaponVisualComponent>();
	EArmPose ArmPose = EArmPose::Empty;
	const bool bCarryingCorpse = bCorpseHeld && Visual && Visual->IsCorpseCarryVisible();
	const auto* PoseCharacter = Cast<AJTSCharacter>(Mesh.GetOwner());
	if (bCarryingCorpse) ArmPose = Visual->IsTwoHandCorpseCarry() ? EArmPose::CarryTwoHands : EArmPose::CarryOneHand;
	else if (PoseCharacter && PoseCharacter->HasCommunicatorInHand())
		ArmPose = PoseCharacter->IsCommunicatorFocused() ? EArmPose::CommunicatorFocus : EArmPose::Communicator;
	else if (bStellarScepterHeld) ArmPose = EArmPose::Scepter;
	else if (bTwoHandHeld) ArmPose = bWeaponAiming ? EArmPose::AimDual : EArmPose::Dual;
	else if (bActiveRangedWeapon) ArmPose = bWeaponAiming ? EArmPose::AimGun : EArmPose::Gun;
	else if (bMeleeHeld) ArmPose = Mining && Mining->IsDirectedToolEquipped() ? EArmPose::Mining : EArmPose::Melee;

	const USkeletalMesh* Asset = Mesh.GetSkeletalMeshAsset();
	constexpr float BlendDuration = 0.12f;
	if (ArmPoseMesh.Get() != Asset || PreviousArmPose.Num() != Pose.Num())
	{
		ArmPoseMesh = Mesh.GetSkeletalMeshAsset();
		PreviousArmPose.SetNum(Pose.Num());
		ArmTransitionTime = BlendDuration;
	}
	else if (LastArmPose != ArmPose)
	{
		OutgoingArmPose = PreviousArmPose;
		ArmTransitionTime = 0.0f;
	}
	LastArmPose = ArmPose;
	ArmTransitionTime = bCarryingCorpse && PoseDeltaSeconds <= 0.0f
		? BlendDuration : ArmTransitionTime + PoseDeltaSeconds;
	const float Alpha = FMath::SmoothStep(0.0f, BlendDuration, ArmTransitionTime);
	const int32 Left = Mesh.GetBoneIndex(TEXT("Shoulder_L"));
	const int32 Right = Mesh.GetBoneIndex(TEXT("Shoulder_R"));
	TArray<FTransform, TInlineAllocator<128>> LocalPose;
	LocalPose.SetNum(Pose.Num());
	for (int32 Bone = 0; Bone < Pose.Num(); ++Bone)
	{
		const int32 Parent = Skeleton.GetParentIndex(Bone);
		if (Pose.IsValidIndex(Parent))
		{
			LocalPose[Bone] = Pose[Bone].GetRelativeTransform(Pose[Parent]);
		}
	}
	for (int32 Bone = 0; Bone < Pose.Num(); ++Bone)
	{
		int32 Branch = Bone;
		while (Branch != INDEX_NONE && Branch != Left && Branch != Right)
			Branch = Skeleton.GetParentIndex(Branch);
		if (Branch == INDEX_NONE) continue;
		const bool bPrecisionHand = bActiveRangedWeapon && (Branch == Right || bTwoHandHeld)
			&& (bWeaponAiming || PoseDeltaSeconds <= 0.0f || (Gun && Gun->IsFiring()));
		FTransform Blended = LocalPose[Bone];
		if (!bPrecisionHand && Alpha < 1.0f && OutgoingArmPose.IsValidIndex(Bone))
		{
			Blended.Blend(OutgoingArmPose[Bone], LocalPose[Bone], Alpha);
		}
		Pose[Bone] = Blended * Pose[Skeleton.GetParentIndex(Bone)];
		PreviousArmPose[Bone] = Blended;
	}
}

namespace
{
	float StiffSmooth(const float Value)
	{
		const float Clamped = FMath::Clamp(Value, 0.0f, 1.0f);
		return Clamped * Clamped * (3.0f - 2.0f * Clamped);
	}

	void StiffAimSegment(
		TArray<FTransform>& Pose,
		const USkeletalMeshComponent* Mesh,
		const FReferenceSkeleton* Skeleton,
		const FName BoneName,
		const FName ChildName,
		const FVector& Aim)
	{
		const int32 BoneIndex = Mesh->GetBoneIndex(BoneName);
		const int32 ChildIndex = Mesh->GetBoneIndex(ChildName);
		if (Skeleton == nullptr || !Pose.IsValidIndex(BoneIndex) || !Pose.IsValidIndex(ChildIndex))
		{
			return;
		}
		const FVector AimDir = Aim.GetSafeNormal();
		const FVector Origin = Pose[BoneIndex].GetLocation();
		const FVector Dir = (Pose[ChildIndex].GetLocation() - Origin).GetSafeNormal();
		if (Dir.IsNearlyZero() || AimDir.IsNearlyZero() || FVector::DotProduct(Dir, AimDir) > 0.999f)
		{
			return;
		}
		const FQuat Delta = FQuat::FindBetweenNormals(Dir, AimDir);
		for (int32 Index = 0; Index < Pose.Num(); ++Index)
		{
			int32 Walk = Index;
			bool bUnder = false;
			while (Walk >= 0)
			{
				if (Walk == BoneIndex)
				{
					bUnder = true;
					break;
				}
				Walk = Skeleton->GetParentIndex(Walk);
			}
			if (!bUnder)
			{
				continue;
			}
			Pose[Index].SetLocation(Origin + Delta.RotateVector(Pose[Index].GetLocation() - Origin));
			Pose[Index].SetRotation(Delta * Pose[Index].GetRotation());
			Pose[Index].NormalizeRotation();
		}
	}

	void StiffCurlFingers(
		TArray<FTransform>& Pose,
		const USkeletalMeshComponent* Mesh,
		const FReferenceSkeleton* Skeleton,
		const bool bRightHand,
		const float Amount)
	{
		if (Skeleton == nullptr || Amount <= 0.01f)
		{
			return;
		}
		const TCHAR* const Suffix = bRightHand ? TEXT("_R") : TEXT("_L");
		const int32 IndexKnuckle = Mesh->GetBoneIndex(*FString::Printf(TEXT("Index2%s"), Suffix));
		const int32 MiddleRoot = Mesh->GetBoneIndex(*FString::Printf(TEXT("Middle1%s"), Suffix));
		const int32 MiddleKnuckle = Mesh->GetBoneIndex(*FString::Printf(TEXT("Middle2%s"), Suffix));
		const int32 PinkyKnuckle = Mesh->GetBoneIndex(*FString::Printf(TEXT("Pinky2%s"), Suffix));
		const int32 ThumbKnuckle = Mesh->GetBoneIndex(*FString::Printf(TEXT("Thumb2%s"), Suffix));
		if (!Pose.IsValidIndex(IndexKnuckle) || !Pose.IsValidIndex(MiddleRoot)
			|| !Pose.IsValidIndex(MiddleKnuckle) || !Pose.IsValidIndex(PinkyKnuckle)
			|| !Pose.IsValidIndex(ThumbKnuckle))
		{
			return;
		}
		// All four first finger bones share one position on this mesh. The actual
		// knuckle spread starts at bone 2, so use that spread to find the palm.
		const FVector KnuckleSpan = Pose[IndexKnuckle].GetLocation() - Pose[PinkyKnuckle].GetLocation();
		const FVector FingerOut = Pose[MiddleKnuckle].GetLocation() - Pose[MiddleRoot].GetLocation();
		FVector PalmInside = FVector::CrossProduct(KnuckleSpan, FingerOut).GetSafeNormal();
		if (PalmInside.IsNearlyZero())
		{
			return;
		}
		if (FVector::DotProduct(PalmInside, Pose[ThumbKnuckle].GetLocation() - Pose[MiddleKnuckle].GetLocation()) < 0.0f)
		{
			PalmInside *= -1.0f;
		}

		auto RotateBranch = [&](const int32 BoneIndex, const FVector& Axis, const float Degrees)
		{
			if (!Pose.IsValidIndex(BoneIndex) || Axis.IsNearlyZero())
			{
				return;
			}
			const FQuat Curl(Axis, FMath::DegreesToRadians(Degrees * Amount));
			const FVector Origin = Pose[BoneIndex].GetLocation();
			for (int32 Index = 0; Index < Pose.Num(); ++Index)
			{
				int32 Walk = Index;
				while (Walk >= 0 && Walk != BoneIndex)
				{
					Walk = Skeleton->GetParentIndex(Walk);
				}
				if (Walk != BoneIndex)
				{
					continue;
				}
				Pose[Index].SetLocation(Origin + Curl.RotateVector(Pose[Index].GetLocation() - Origin));
				Pose[Index].SetRotation(Curl * Pose[Index].GetRotation());
				Pose[Index].NormalizeRotation();
			}
		};
		auto CurlFinger = [&](const TCHAR* Prefix, const float KnuckleDegrees, const float TipDegrees)
		{
			const int32 Root = Mesh->GetBoneIndex(*FString::Printf(TEXT("%s1%s"), Prefix, Suffix));
			const int32 Knuckle = Mesh->GetBoneIndex(*FString::Printf(TEXT("%s2%s"), Prefix, Suffix));
			const int32 Middle = Mesh->GetBoneIndex(*FString::Printf(TEXT("%s3%s"), Prefix, Suffix));
			if (!Pose.IsValidIndex(Root) || !Pose.IsValidIndex(Knuckle) || !Pose.IsValidIndex(Middle))
			{
				return;
			}
			const FVector FingerOutward = (Pose[Knuckle].GetLocation() - Pose[Root].GetLocation()).GetSafeNormal();
			const FVector CurlAxis = FVector::CrossProduct(FingerOutward, PalmInside).GetSafeNormal();
			RotateBranch(Root, CurlAxis, 8.0f);
			RotateBranch(Knuckle, CurlAxis, KnuckleDegrees);
			RotateBranch(Middle, CurlAxis, TipDegrees);
		};
		CurlFinger(TEXT("Index"), 80.0f, 65.0f);
		CurlFinger(TEXT("Middle"), 82.0f, 67.0f);
		CurlFinger(TEXT("Ring"), 80.0f, 65.0f);
		CurlFinger(TEXT("Pinky"), 76.0f, 62.0f);

		const int32 ThumbRoot = Mesh->GetBoneIndex(*FString::Printf(TEXT("Thumb1%s"), Suffix));
		const int32 ThumbTip = Mesh->GetBoneIndex(*FString::Printf(TEXT("Thumb3%s"), Suffix));
		if (Pose.IsValidIndex(ThumbRoot) && Pose.IsValidIndex(ThumbTip))
		{
			const FVector ThumbOut = (Pose[ThumbKnuckle].GetLocation() - Pose[ThumbRoot].GetLocation()).GetSafeNormal();
			const FVector TowardPalm = (Pose[MiddleKnuckle].GetLocation() - Pose[ThumbRoot].GetLocation()).GetSafeNormal();
			RotateBranch(ThumbRoot, FVector::CrossProduct(ThumbOut, TowardPalm).GetSafeNormal(), 25.0f);
			const FVector ThumbEnd = (Pose[ThumbTip].GetLocation() - Pose[ThumbKnuckle].GetLocation()).GetSafeNormal();
			const FVector TowardFingers = (Pose[MiddleKnuckle].GetLocation() - Pose[ThumbKnuckle].GetLocation()).GetSafeNormal();
			RotateBranch(ThumbKnuckle, FVector::CrossProduct(ThumbEnd, TowardFingers).GetSafeNormal(), 45.0f);
		}
	}
}

void UJTSAnimInstance::ApplyStiffUnarmedArms(
	TArray<FTransform>& Pose,
	USkeletalMeshComponent* Mesh,
	const FReferenceSkeleton* Skeleton,
	const FVector& PoseUp,
	const FVector& PoseForward,
	const FVector& PoseRight)
{
	const AJTSCharacter* const Character = Cast<AJTSCharacter>(Mesh->GetOwner());
	const UJTSMeleeComponent* const Melee = IsValid(Character)
		? Character->FindComponentByClass<UJTSMeleeComponent>()
		: nullptr;
	const bool bPunching = IsValid(Melee) && Melee->IsPunchVisualActive();
	const float PunchElapsed = bPunching ? Melee->GetPunchVisualElapsed() : 0.0f;
	const bool bPunchLeft = bPunching && Melee->IsCurrentPunchLeft();
	const bool bPunchCombo = bPunching && Melee->IsContinuingUnarmedCombo();
	const float PunchHitDelay = bPunching ? Melee->GetUnarmedPunchHitDelay() : 0.11f;
	const float PunchChainDelay = bPunching ? Melee->GetUnarmedPunchChainDelay() : 0.18f;
	const float PunchRecoveryDelay = bPunching ? Melee->GetUnarmedPunchRecoveryDelay() : 0.35f;
	// A follow-up starts while the first fist is still returning. Reconstruct
	// the outgoing hand at the chain boundary so its wrist and shoulder stay
	// continuous when the component starts the next legal attack segment.
	const float GuardTime = FMath::Min(0.035f, PunchHitDelay * 0.32f);
	const float ContactHoldEnd = FMath::Min(PunchChainDelay, PunchHitDelay + 0.018f);
	const float RetractEnd = FMath::Max(ContactHoldEnd + 0.01f,
		FMath::Min(PunchRecoveryDelay - 0.10f, PunchChainDelay + 0.075f));
	const float PreviousAtChain = 1.0f - StiffSmooth(FMath::Clamp(
		(PunchChainDelay - ContactHoldEnd) / (RetractEnd - ContactHoldEnd), 0.0f, 1.0f));
	const float PreviousExtend = bPunchCombo
		? PreviousAtChain * (1.0f - StiffSmooth(FMath::Clamp(PunchElapsed / 0.10f, 0.0f, 1.0f)))
		: 0.0f;
	const float GuardRise = bPunchCombo ? 1.0f
		: bPunching ? FMath::Clamp(PunchElapsed / GuardTime, 0.0f, 1.0f) : 0.0f;
	const float StrikeStart = bPunchCombo ? 0.0f : GuardTime;
	const float Strike = bPunching
		? FMath::Clamp((PunchElapsed - StrikeStart) / FMath::Max(0.01f, PunchHitDelay - StrikeStart), 0.0f, 1.0f)
		: 0.0f;
	const float StrikeStartExtend = bPunchCombo ? -0.12f * PreviousAtChain : -0.16f;
	const float PunchExtend = !bPunching ? 0.0f
		: !bPunchCombo && PunchElapsed < GuardTime ? -0.16f * GuardRise
		: PunchElapsed < PunchHitDelay ? FMath::Lerp(StrikeStartExtend, 1.0f, FMath::Pow(Strike, 1.45f))
		: PunchElapsed < ContactHoldEnd ? 1.0f
		: 1.0f - StiffSmooth(FMath::Clamp(
			(PunchElapsed - ContactHoldEnd) / (RetractEnd - ContactHoldEnd), 0.0f, 1.0f));
	const float FadeStart = FMath::Max(PunchChainDelay, PunchRecoveryDelay - 0.10f);
	const float PunchFade = bPunching && PunchElapsed > FadeStart
		? 1.0f - StiffSmooth(FMath::Clamp((PunchElapsed - FadeStart) / (PunchRecoveryDelay - FadeStart), 0.0f, 1.0f))
		: 1.0f;
	const float PunchEnter = bPunchCombo ? 1.0f : StiffSmooth(GuardRise);
	const float PunchCover = bPunching ? PunchFade * PunchEnter : 0.0f;
	const float PunchDrive = FMath::Clamp(PunchExtend, 0.0f, 1.0f) * PunchCover;
	const float PreviousDrive = PreviousExtend * PunchCover;
	const float TorsoDrive = PunchDrive - PreviousDrive;
	const float PunchCoil = bPunchCombo ? 0.0f : GuardRise * (1.0f - Strike) * PunchCover;
	const FQuat PunchAim(PoseRight, FMath::DegreesToRadians(-FMath::Clamp(IsValid(Character) ? Character->GetAimPitch() : 0.0f, -55.0f, 55.0f)));
	const FVector PunchForward = PunchAim.RotateVector(PoseForward);
	const FVector PunchUp = PunchAim.RotateVector(PoseUp);
	const float Run = FMath::Clamp(GaitBlend - 1.0f, 0.0f, 1.0f);
	const float Walk = FMath::Clamp(GaitBlend, 0.0f, 1.0f) * (1.0f - Run);
	// The source Run clip starts on the opposite support leg from Walk.
	const float Phase = GaitPhase * TWO_PI + PI * Run;

	auto PlaceArm = [&](const bool bRight)
	{
		const float Side = bRight ? 1.0f : -1.0f;
		const float AirBrace = AirPoseAlpha * FMath::Lerp(0.4f, 1.0f, FallPose);
		const float FallingBrace = AirPoseAlpha * FallPose;
		const bool bLeadingArm = bRight == bLeftJumpLead;
		const float Spread = FMath::Lerp(16.0f, 23.0f, Run) + 13.0f * AirBrace
			+ FallingBrace * (bLeadingArm ? 13.0f : 17.0f);
		const float Drive = FMath::Lerp(10.0f * Walk, 15.0f, Run) * FMath::Cos(Phase) * Side;
		const float ShoulderPitch = Drive + AirBrace * 14.0f + FallingBrace * (bLeadingArm ? 12.0f : -8.0f);
		const FQuat Abduct(PoseForward, FMath::DegreesToRadians(Side * Spread));
		const FQuat ShoulderSwing(PoseRight, FMath::DegreesToRadians(-ShoulderPitch));
		const FVector Upper = ShoulderSwing.RotateVector(Abduct.RotateVector(-PoseUp));
		const FVector BendAxis = FVector::CrossProduct(Upper, PoseForward).GetSafeNormal();
		const float Elbow = FMath::Lerp(18.0f, 92.0f, Run) + 9.0f * AirBrace + 13.0f * FallingBrace;
		const FVector Fore = FQuat(BendAxis, FMath::DegreesToRadians(Elbow)).RotateVector(Upper);
		const FString Suffix = bRight ? TEXT("_R") : TEXT("_L");
		StiffAimSegment(Pose, Mesh, Skeleton, *FString::Printf(TEXT("UpperArm%s"), *Suffix), *FString::Printf(TEXT("LowerArm%s"), *Suffix), Upper);
		StiffAimSegment(Pose, Mesh, Skeleton, *FString::Printf(TEXT("LowerArm%s"), *Suffix), *FString::Printf(TEXT("Wrist%s"), *Suffix), Fore.GetSafeNormal());
	};

	PlaceArm(false);
	PlaceArm(true);
	StiffCurlFingers(Pose, Mesh, Skeleton, false, Run * 0.45f);
	StiffCurlFingers(Pose, Mesh, Skeleton, true, Run * 0.45f);

	if (PunchCover > 0.01f)
	{
		// The strike starts in the waist and shoulder, while the opposite arm
		// stays near the face. Rotate only the upper body so planted feet and the
		// walking cadence keep their existing motion.
		auto RotateTorsoBranch = [&](const FName BoneName, const FVector& Axis, const float Degrees)
		{
			const int32 BoneIndex = Mesh->GetBoneIndex(BoneName);
			if (!Pose.IsValidIndex(BoneIndex) || Axis.IsNearlyZero() || FMath::IsNearlyZero(Degrees))
			{
				return;
			}
			const FVector Origin = Pose[BoneIndex].GetLocation();
			const FQuat Rotation(Axis, FMath::DegreesToRadians(Degrees));
			for (int32 Index = 0; Index < Pose.Num(); ++Index)
			{
				int32 Parent = Index;
				while (Parent >= 0 && Parent != BoneIndex)
				{
					Parent = Skeleton->GetParentIndex(Parent);
				}
				if (Parent != BoneIndex)
				{
					continue;
				}
				Pose[Index].SetLocation(Origin + Rotation.RotateVector(Pose[Index].GetLocation() - Origin));
				Pose[Index].SetRotation(Rotation * Pose[Index].GetRotation());
				Pose[Index].NormalizeRotation();
			}
		};
		const float LeadSign = bPunchLeft ? 1.0f : -1.0f;
		RotateTorsoBranch(TEXT("Abdomen"), PoseRight,
			FMath::Max(PunchDrive, PreviousDrive) * 6.0f - PunchCoil * 1.5f);
		RotateTorsoBranch(TEXT("Abdomen"), PoseUp,
			LeadSign * (TorsoDrive * 6.0f - PunchCoil * 2.0f));
		RotateTorsoBranch(TEXT("Chest"), PoseUp,
			LeadSign * (TorsoDrive * 11.0f - PunchCoil * 3.0f));

		// Shoulder_L/R are real clavicle parents on Casual_2. Bring the lead
		// shoulder forward with the trunk instead of asking a fully extended
		// elbow to create reach it cannot anatomically provide. The branch
		// translation keeps the upper arm and wrist lengths unchanged.
		auto ProtractShoulder = [&](const bool bRight)
		{
			const FName ShoulderName = bRight ? TEXT("Shoulder_R") : TEXT("Shoulder_L");
			const int32 ShoulderIndex = Mesh->GetBoneIndex(ShoulderName);
			const int32 UpperIndex = Mesh->GetBoneIndex(bRight ? TEXT("UpperArm_R") : TEXT("UpperArm_L"));
			const int32 LowerIndex = Mesh->GetBoneIndex(bRight ? TEXT("LowerArm_R") : TEXT("LowerArm_L"));
			const int32 WristIndex = Mesh->GetBoneIndex(bRight ? TEXT("Wrist_R") : TEXT("Wrist_L"));
			if (!Pose.IsValidIndex(ShoulderIndex) || !Pose.IsValidIndex(UpperIndex)
				|| !Pose.IsValidIndex(LowerIndex) || !Pose.IsValidIndex(WristIndex))
			{
				return;
			}
			const float ArmScale = (FVector::Distance(Pose[UpperIndex].GetLocation(), Pose[LowerIndex].GetLocation())
				+ FVector::Distance(Pose[LowerIndex].GetLocation(), Pose[WristIndex].GetLocation())) / 41.0f;
			const bool bLeadShoulder = bRight != bPunchLeft;
			const float LeadAmount = bLeadShoulder
				? 5.0f * PunchDrive - 1.5f * PunchCoil : 5.0f * PreviousDrive;
			const FVector Delta = PoseForward * (LeadAmount * ArmScale);
			for (int32 Index = 0; Index < Pose.Num(); ++Index)
			{
				int32 Parent = Index;
				while (Parent >= 0 && Parent != ShoulderIndex)
				{
					Parent = Skeleton->GetParentIndex(Parent);
				}
				if (Parent == ShoulderIndex)
				{
					Pose[Index].AddToTranslation(Delta);
				}
			}
		};
		ProtractShoulder(false);
		ProtractShoulder(true);

		auto PunchArm = [&](const bool bRight, const float Extend)
		{
			const FString Suffix = bRight ? TEXT("_R") : TEXT("_L");
			const int32 UpperIndex = Mesh->GetBoneIndex(*FString::Printf(TEXT("UpperArm%s"), *Suffix));
			const int32 LowerIndex = Mesh->GetBoneIndex(*FString::Printf(TEXT("LowerArm%s"), *Suffix));
			const int32 WristIndex = Mesh->GetBoneIndex(*FString::Printf(TEXT("Wrist%s"), *Suffix));
			if (!Pose.IsValidIndex(UpperIndex) || !Pose.IsValidIndex(LowerIndex) || !Pose.IsValidIndex(WristIndex))
			{
				return;
			}
			const FVector Shoulder = Pose[UpperIndex].GetLocation();
			const FVector RestElbow = Pose[LowerIndex].GetLocation();
			const FVector RestWrist = Pose[WristIndex].GetLocation();
			const float UpperLength = FVector::Distance(Shoulder, RestElbow);
			const float ForeLength = FVector::Distance(RestElbow, RestWrist);
			if (UpperLength < 1.0f || ForeLength < 1.0f)
			{
				return;
			}
			const FVector Side = bRight ? PoseRight : -PoseRight;
			const float ArmScale = (UpperLength + ForeLength) / 41.0f;
			// The guarded fist remains in front of the shoulder. A combo moves the
			// previous fist back along this line while the other one extends.
			const FVector GuardOffset = PunchForward * (FMath::Lerp(22.0f, 39.0f, Extend) * ArmScale)
				+ Side * (4.0f * ArmScale) - PunchUp * (8.0f * ArmScale);
			// Raise both fists together during a chain. Ease in across the first
			// part of the next strike so the previous punch does not pop upward.
			const float ComboLift = bPunchCombo
				? PunchComboArmLiftDegrees * StiffSmooth(FMath::Clamp(PunchElapsed / 0.08f, 0.0f, 1.0f))
				: 0.0f;
			const FQuat ComboLiftRotation(PoseRight, FMath::DegreesToRadians(-ComboLift));
			const FVector GuardToPunch = Shoulder + ComboLiftRotation.RotateVector(GuardOffset);
			const FVector BlendedWrist = FMath::Lerp(RestWrist, GuardToPunch, PunchCover);
			const FVector WristOffset = BlendedWrist - Shoulder;
			const float WristDistance = FMath::Clamp(WristOffset.Size(),
				FMath::Abs(UpperLength - ForeLength) + 0.5f, UpperLength + ForeLength - 0.5f);
			const FVector WristDirection = WristOffset.GetSafeNormal();
			if (WristDirection.IsNearlyZero())
			{
				return;
			}
			const FVector WristTarget = Shoulder + WristDirection * WristDistance;
			FVector ElbowPole = (Side - WristDirection * FVector::DotProduct(Side, WristDirection)).GetSafeNormal();
			if (ElbowPole.IsNearlyZero())
			{
				ElbowPole = (-PoseUp - WristDirection * FVector::DotProduct(-PoseUp, WristDirection)).GetSafeNormal();
			}
			const float Along = (UpperLength * UpperLength + WristDistance * WristDistance - ForeLength * ForeLength)
				/ (2.0f * WristDistance);
			const float Outward = FMath::Sqrt(FMath::Max(0.0f, UpperLength * UpperLength - Along * Along));
			const FVector ElbowTarget = Shoulder + WristDirection * Along + ElbowPole * Outward;
			StiffAimSegment(Pose, Mesh, Skeleton, *FString::Printf(TEXT("UpperArm%s"), *Suffix),
				*FString::Printf(TEXT("LowerArm%s"), *Suffix), ElbowTarget - Shoulder);
			StiffAimSegment(Pose, Mesh, Skeleton, *FString::Printf(TEXT("LowerArm%s"), *Suffix),
				*FString::Printf(TEXT("Wrist%s"), *Suffix), WristTarget - ElbowTarget);
		};
		// The last fist is still coming home while this one is already leaving.
		// On the first strike the opposite fist only counters the shoulder turn.
		const float CounterExtend = bPunchCombo ? PreviousExtend : -0.12f * PunchDrive;
		const float LeftExtend = bPunchLeft ? PunchExtend : CounterExtend;
		const float RightExtend = bPunchLeft ? CounterExtend : PunchExtend;
		PunchArm(false, LeftExtend);
		PunchArm(true, RightExtend);
	}

	const float Grip = FMath::Lerp(0.45f, 1.0f, PunchCover);
	StiffCurlFingers(Pose, Mesh, Skeleton, false, Grip);
	StiffCurlFingers(Pose, Mesh, Skeleton, true, Grip);
}
