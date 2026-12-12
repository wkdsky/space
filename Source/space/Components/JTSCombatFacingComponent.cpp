#include "JTSCombatFacingComponent.h"
#include "JTSHealthComponent.h"
#include "JTSMeleeComponent.h"
#include "JTSRangedWeaponComponent.h"
#include "JTSStellarWeaponComponent.h"
#include "JTSWallClimbComponent.h"
#include "space/Player/JTSCharacter.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"

namespace
{
	constexpr double PresentationHoldSeconds = 0.16;
	constexpr double PresentationReleaseSeconds = 0.06;
}

UJTSCombatFacingComponent::UJTSCombatFacingComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UJTSCombatFacingComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UJTSCombatFacingComponent, SwingForward);
}

bool UJTSCombatFacingComponent::CanFaceForCombat() const
{
	const auto* Character = Cast<AJTSCharacter>(GetOwner());
	if (!Character || Character->IsBoarded()) return false;
	const auto* Health = Character->GetHealthComponent();
	const auto* Climb = Character->FindComponentByClass<UJTSWallClimbComponent>();
	return (!Health || !Health->IsDead()) && (!Climb || !Climb->IsClimbing());
}

bool UJTSCombatFacingComponent::GetViewForward(FVector& Forward, bool bAlignToCrosshair) const
{
	FVector Origin, Direction;
	const auto* View = GetOwner()->FindComponentByClass<UJTSRangedWeaponComponent>();
	if (!View || !View->GetCameraRay(Origin, Direction)) return false;
	const FVector Up = GetOwner()->GetActorUpVector();
	Forward = FVector::VectorPlaneProject(Direction, Up).GetSafeNormal();
	FVector Target;
	const auto* Stellar = GetOwner()->FindComponentByClass<UJTSStellarWeaponComponent>();
	if (bAlignToCrosshair && !Forward.IsNearlyZero() && !(Stellar && Stellar->HasActiveWeapon())
		&& View->GetCameraAimPoint(Target))
	{
		const FVector ToTarget = FVector::VectorPlaneProject(Target - GetOwner()->GetActorLocation(), Up);
		const double ForwardDistance = FVector::DotProduct(ToTarget, Forward);
		// Keep the lateral shoulder correction even when the ray hits cover beside the pawn.
		const double SafeDistance = FMath::Max(120.0, ForwardDistance);
		const FVector Lateral = (ToTarget - Forward * ForwardDistance).GetClampedToMaxSize(SafeDistance);
		Forward = (Forward * SafeDistance + Lateral).GetSafeNormal();
	}
	// Looking straight down/up must not invent a world-Z heading or reverse the feet.
	if (Forward.IsNearlyZero()) Forward = GetOwner()->GetActorForwardVector();
	return true;
}

bool UJTSCombatFacingComponent::UsesViewFacing() const
{
	if (!CanFaceForCombat()) return false;
	const auto* Character = Cast<AJTSCharacter>(GetOwner());
	const auto* Gun = GetOwner()->FindComponentByClass<UJTSRangedWeaponComponent>();
	const auto* Stellar = GetOwner()->FindComponentByClass<UJTSStellarWeaponComponent>();
	return Character->IsFirstPersonView() || Character->IsCommunicatorFocusedInFirstPerson()
		|| (Gun && (Gun->IsAiming() || (Gun->HasActiveRangedWeapon() && Gun->IsFiring())))
		|| (Stellar && Stellar->HasActiveWeapon() && (Stellar->IsAiming() || Stellar->IsCasting()));
}

bool UJTSCombatFacingComponent::GetDesiredFacing(FVector& Forward) const
{
	if (!CanFaceForCombat()) return false;
	const auto* Melee = GetOwner()->FindComponentByClass<UJTSMeleeComponent>();
	// A swing owns its heading until recovery. Backward/sideways movement cannot retarget it.
	if ((Melee && Melee->IsAttacking()) || HasPredictedSwing())
	{
		Forward = FVector::VectorPlaneProject(GetSwingForward(), GetOwner()->GetActorUpVector()).GetSafeNormal();
		return !Forward.IsNearlyZero();
	}
	return UsesViewFacing() && GetViewForward(Forward, true);
}

bool UJTSCombatFacingComponent::HasPredictedSwing() const
{
	return GetWorld() && GetWorld()->GetTimeSeconds() < PredictedSwingUntil;
}

FVector UJTSCombatFacingComponent::GetSwingForward() const
{
	return HasPredictedSwing() ? PredictedSwingForward : FVector(SwingForward);
}

void UJTSCombatFacingComponent::PrepareAttack()
{
	FVector Forward;
	if (CanFaceForCombat() && GetViewForward(Forward, true))
	{
		CastChecked<AJTSCharacter>(GetOwner())->AlignBodyForAction(Forward);
		HoldPresentationFacing();
	}
}

void UJTSCombatFacingComponent::PredictMeleeSwing(float Duration)
{
	FVector Forward;
	// BeginMeleeSwing locks the server's camera heading on the same tangent plane.
	// Shoulder parallax targets the muzzle ray, so keep it out of the melee sweep frame.
	if (!CanFaceForCombat() || !CastChecked<APawn>(GetOwner())->IsLocallyControlled()
		|| HasPredictedSwing() || !GetViewForward(Forward, false)) return;
	PredictedSwingForward = Forward;
	PredictedSwingUntil = GetWorld()->GetTimeSeconds() + Duration;
	CastChecked<AJTSCharacter>(GetOwner())->AlignBodyForAction(Forward);
}

void UJTSCombatFacingComponent::BeginMeleeSwing(const FVector& Forward)
{
	if (!CanFaceForCombat()) return;
	const FVector Heading = FVector::VectorPlaneProject(Forward, GetOwner()->GetActorUpVector()).GetSafeNormal();
	if (Heading.IsNearlyZero()) return;
	SwingForward = Heading;
	CastChecked<AJTSCharacter>(GetOwner())->AlignBodyForAction(Heading);
}

void UJTSCombatFacingComponent::ConfirmMeleeSwing(const FVector& Forward, bool bContinuing)
{
	if (GetOwner()->HasAuthority()) return;
	SwingForward = Forward;
	if (bContinuing) PredictedSwingUntil = -1.0;
}

void UJTSCombatFacingComponent::ReleaseMeleeSwing()
{
	PredictedSwingUntil = -1.0;
	HoldPresentationFacing();
}

void UJTSCombatFacingComponent::HoldPresentationFacing()
{
	if (!GetWorld()) return;
	PresentationForward = GetOwner()->GetActorForwardVector();
	PresentationFacingUntil = GetWorld()->GetTimeSeconds() + PresentationHoldSeconds;
}

bool UJTSCombatFacingComponent::GetPresentationFacing(FVector& Forward) const
{
	if (!CanFaceForCombat() || !GetWorld()) return false;
	const auto* Pawn = CastChecked<APawn>(GetOwner());
	if ((Pawn->HasAuthority() || Pawn->IsLocallyControlled()) && GetDesiredFacing(Forward)) return true;
	const double Remaining = PresentationFacingUntil - GetWorld()->GetTimeSeconds();
	if (Remaining <= 0.0) return false;
	const FVector Up = Pawn->GetActorUpVector();
	const FVector Body = Pawn->GetActorForwardVector();
	const FVector Held = FVector::VectorPlaneProject(PresentationForward, Up).GetSafeNormal();
	if (Held.IsNearlyZero()) return false;
	const double Angle = FMath::Atan2(FVector::DotProduct(FVector::CrossProduct(Body, Held), Up),
		FVector::DotProduct(Body, Held));
	const double Weight = FMath::SmoothStep(0.0, PresentationReleaseSeconds, Remaining);
	Forward = FQuat(Up, Angle * Weight).RotateVector(Body);
	return true;
}
