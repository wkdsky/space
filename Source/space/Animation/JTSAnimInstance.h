// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Animation/AnimInstance.h"
#include "ReferenceSkeleton.h"

#include "JTSAnimInstance.generated.h"

class AJTSCharacter;

/**
 * Supplies character-facing animation data to Animation Blueprints without coupling gameplay to a Blueprint graph.
 */
UCLASS()
class SPACE_API UJTSAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	/** Pitch in degrees for the AnimGraph's upper-body aim adjustment. */
	UFUNCTION(BlueprintPure, Category = "Aim", meta = (BlueprintThreadSafe))
	float GetAimPitch() const;

	UFUNCTION(BlueprintPure, Category = "Aim", meta = (BlueprintThreadSafe))
	float GetAimYaw() const;

	UFUNCTION(BlueprintPure, Category = "Aim", meta = (BlueprintThreadSafe))
	bool IsWeaponAiming() const;

	UFUNCTION(BlueprintPure, Category = "Aim", meta = (BlueprintThreadSafe))
	bool HasRangedWeapon() const;

	UFUNCTION(BlueprintPure, Category = "Equipment", meta = (BlueprintThreadSafe))
	bool HasHeldItem() const;

	bool IsClimbPoseActive() const { return ClimbBlendAlpha > 0.02f; }
	bool IsWaterPoseActive() const { return WaterPoseAlpha > 0.02f; }
	bool HasProceduralArms() const;

	UPROPERTY(BlueprintReadOnly, Category="Windrow Push") bool bIsPushingWindrowTurner = false;
	UPROPERTY(BlueprintReadOnly, Category="Windrow Push") float PushSpeedRatio = 0.f;
	UPROPERTY(BlueprintReadOnly, Category="Windrow Push") FTransform LeftHandIKTarget;
	UPROPERTY(BlueprintReadOnly, Category="Windrow Push") FTransform RightHandIKTarget;
	UPROPERTY(BlueprintReadOnly, Category="Windrow Push") float HandIKAlpha = 0.f;
	UPROPERTY(BlueprintReadOnly, Category="Windrow Push") float PushForwardLeanAngle = 0.f;

protected:
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;
	virtual void NativePostEvaluateAnimation() override;
	void ApplyFacingPose();
	bool ApplyWaterPose(TArray<FTransform>& Pose, USkeletalMeshComponent& Mesh, const FReferenceSkeleton& Skeleton,
		const FVector& Forward, const FVector& Right, const FVector& Up,
		TFunctionRef<void(FName, FName, FName, const FVector&, const FVector&, double)> PlaceLimb,
		TFunctionRef<void(FName, const FVector&, const FQuat&)> RotateBranch);
	void ApplyStiffUnarmedArms(
		TArray<FTransform>& Pose,
		USkeletalMeshComponent* Mesh,
		const FReferenceSkeleton* Skeleton,
		const FVector& PoseUp,
		const FVector& PoseForward,
		const FVector& PoseRight);
	void BlendArmTransitions(TArray<FTransform>& Pose, const FReferenceSkeleton& Skeleton,
		USkeletalMeshComponent& Mesh, bool bClimbing);

	UPROPERTY(BlueprintReadOnly, Category = "Ground Pose")
	float LocomotionSpeed = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Ground Pose")
	float LocomotionDirection = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Ground Pose")
	float LocomotionPlayRate = 1.0f;

	/** Updated from AJTSCharacter once per animation update. */
	UPROPERTY(BlueprintReadOnly, Category = "Aim", meta = (AllowPrivateAccess = "true"))
	float AimPitch = 0.0f;

	/** Camera-relative horizontal aim angle for a Blueprint upper-body pose. */
	UPROPERTY(BlueprintReadOnly, Category = "Aim", meta = (AllowPrivateAccess = "true"))
	float AimYaw = 0.0f;

	/**
	 * 0 while standing inside the front cone, 1 while the feet are shuffling to catch a large turn.
	 * The AnimGraph uses this to lift and cycle the legs without a dedicated shuffle clip.
	 */
	UPROPERTY(BlueprintReadOnly, Category = "Aim", meta = (AllowPrivateAccess = "true"))
	float TurnShuffleAlpha = 0.0f;

	/** Smoothed torso yaw. Stays inside the front cone while the feet catch a larger turn. */
	UPROPERTY(BlueprintReadOnly, Category = "Aim", meta = (AllowPrivateAccess = "true"))
	float UpperBodyYaw = 0.0f;

	/** Alternating lift used by the shuffle pose, in degrees. */
	UPROPERTY(BlueprintReadOnly, Category = "Aim", meta = (AllowPrivateAccess = "true"))
	float ShuffleLeftLift = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Aim", meta = (AllowPrivateAccess = "true"))
	float ShuffleRightLift = 0.0f;

	float ShufflePhase = 0.0f;

	/** A small visual bank during a moving pivot; collision and movement stay upright. */
	float TurnLeanDegrees = 0.0f;
	FVector PreviousFacingForward = FVector::ForwardVector;
	bool bHasPreviousFacing = false;
	FVector VisualBodyForward = FVector::ZeroVector;
	FVector PreviousBodyLocation = FVector::ZeroVector;
	float VisualBodyYaw = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Aim", meta = (AllowPrivateAccess = "true"))
	bool bWeaponAiming = false;

	/** The existing bool blend selects its stable gun-pointing upper-body pose when true. */
	UPROPERTY(BlueprintReadOnly, Category = "Equipment", meta = (AllowPrivateAccess = "true"))
	bool bHasRangedWeapon = false;

	/** Compatibility flag consumed by the existing AnimGraph; true for any active Holdable item. */
	UPROPERTY(BlueprintReadOnly, Category = "Equipment", meta = (AllowPrivateAccess = "true"))
	bool bHasHeldItem = false;

	bool bActiveRangedWeapon = false;
	bool bStellarScepterHeld = false;
	float StellarCastAlpha = 0.0f;
	/** Asset-specific scepter poses; pitch is measured above the character's local forward. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stellar|Pose") float StellarCarryUpperArmDegrees = -60.0f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stellar|Pose") float StellarCarryForearmDegrees = -5.0f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stellar|Pose") float StellarCastUpperArmDegrees = 85.0f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stellar|Pose") float StellarCastForearmDegrees = 85.0f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Stellar|Pose", meta=(ClampMin="1")) float StellarPoseBlendSpeed = 14.0f;

	/** Held item that uses the present-arms pose (knife, axe, pickaxe). */
	bool bMeleeHeld = false;

	/** Both hands carry a ranged pistol. */
	bool bTwoHandHeld = false;
	bool bCorpseHeld = false;

	/** Normalized wall step phase, shared by hand and foothold reaches. */
	float ClimbStepAlpha = 0.0f;

	/** The side reaching for the next grip. */
	bool bClimbLeadLeft = false;
	bool bClimbLeaping = false;
	bool bClimbMantling = false;

	/** Local presentation only: the capsule and camera never inherit this weight shift. */
	float ClimbBlendAlpha = 0.0f;
	float ClimbSagCm = 0.0f;
	float ClimbSagVelocity = 0.0f;
	float ClimbSwayCm = 0.0f;
	float ClimbSwayVelocity = 0.0f;
	float PreviousClimbStepAlpha = 0.0f;
	float LastClimbStepStartTime = -1.0f;
	bool bWasClimbing = false;
	FVector LastClimbSurfaceNormal = FVector::ForwardVector;
	FVector LastClimbStepDirection = FVector::UpVector;
	/** World-space contact anchors keep planted wrists and ankles still as the capsule travels. */
	FVector ClimbHandContactsWorld[2] = {};
	FVector ClimbFootContactsWorld[2] = {};
	FVector ClimbHandStepStartWorld[2] = {};
	FVector ClimbFootStepStartWorld[2] = {};
	FVector ClimbHandStepEndWorld[2] = {};
	FVector ClimbFootStepEndWorld[2] = {};
	FVector ClimbPreviousStepTargetWorld = FVector::ZeroVector;
	float ClimbContactStepStartTime = -1.0f;
	bool bClimbContactsValid = false;

	/** Hip-to-foothold spacing for this skeleton. A low foothold lets the legs press into the wall. */
	UPROPERTY(EditDefaultsOnly, Category = "Climb|Style", meta = (ClampMin = "60.0", ClampMax = "95.0"))
	float ClimbFootDropCm = 79.0f;

	/** A moving foot may release a hold, but must not tuck up against the pelvis. */
	UPROPERTY(EditDefaultsOnly, Category = "Climb|Style", meta = (ClampMin = "55.0", ClampMax = "90.0"))
	float ClimbMovingFootMinDropCm = 67.0f;

	/** Knee bends toward the wall, with room for the knee to stay outside its collision surface. */
	UPROPERTY(EditDefaultsOnly, Category = "Climb|Style", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ClimbKneeWallwardWeight = 0.35f;

	/** Small lateral knee separation avoids driving both knees through the same wall patch. */
	UPROPERTY(EditDefaultsOnly, Category = "Climb|Style", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ClimbKneeSideWeight = 0.50f;

	float AirPoseAlpha = 0.0f;
	float AirTime = 0.0f;
	float FallPose = 0.0f;
	float VerticalSpeed = 0.0f;
	float LandingTime = 1.0f;
	float LandingStrength = 0.0f;
	bool bWasAirborne = false;
	bool bLeftJumpLead = false;

	float MeleeChopDegrees = 0.0f;
	float MeleeChopStartDegrees = 0.0f;
	uint32 LastMeleeSwingSequence = 0;

	/** State machine that owns the ground locomotion asset player, selected by the Animation Blueprint. */
	UPROPERTY(EditDefaultsOnly, Category = "Ground Pose")
	FName GroundPoseMachine;

	/** Ground state that owns the walk/run blend space player. */
	UPROPERTY(EditDefaultsOnly, Category = "Ground Pose")
	FName GroundPoseState;

	/** 0-1 through one left-right cycle, read from the Animation Blueprint's ground player. */
	float GaitPhase = 0.0f;

	/** 0 idle, 1 walk, 2 run. Ground speed selects the run silhouette. */
	float GaitBlend = 0.0f;
	float PoseDeltaSeconds = 0.0f;
	float WaterPoseAlpha = 0.f;
	float SwimPhase = 0.f;
	float SwimStroke = 0.f;
	float DivePoseAlpha = 0.f;
	float SwimPitch = 0.f;
	TArray<FTransform> LastWaterPose;
	float ShoulderAimAlpha = 0.0f;
	enum class EArmPose : uint8 { Empty, Melee, Mining, Gun, Dual, AimGun, AimDual, Scepter, CarryOneHand, CarryTwoHands, Communicator, CommunicatorFocus };
	EArmPose LastArmPose = EArmPose::Empty;
	float ArmTransitionTime = 0.12f;
	TWeakObjectPtr<USkeletalMesh> ArmPoseMesh;
	TArray<FTransform> PreviousArmPose;
	TArray<FTransform> OutgoingArmPose;

	/** Lift both fists through chained unarmed punches. */
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Style", meta = (ClampMin = "0", ClampMax = "30"))
	float PunchComboArmLiftDegrees = 10.0f;

};
