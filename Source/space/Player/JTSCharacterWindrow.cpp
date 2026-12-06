#include "space/Player/JTSCharacter.h"

#include "Components/CapsuleComponent.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Components/JTSMeleeComponent.h"
#include "space/Components/JTSRangedWeaponComponent.h"
#include "space/Components/JTSStellarWeaponComponent.h"
#include "space/Components/JTSWallClimbComponent.h"
#include "space/Planets/Mars/JTSMarsB4Devices.h"
#include "space/Player/JTSCharacterMovementComponent.h"
#include "space/Systems/JTSMarsPerceptionSubsystem.h"

bool AJTSCharacter::CanOperateWindrowTurner() const
{
    const auto* Movement = Cast<UJTSCharacterMovementComponent>(GetCharacterMovement());
    return IsValid(Controller) && UJTSMarsPerceptionSubsystem::IsActivePlayer(this)
        && !Controller->IsMoveInputIgnored() && !WallClimbComponent->IsClimbing() && !IsGameplayInputBlocked()
        && Movement && (Movement->IsMovingOnGround() || Movement->IsWindrowPushing());
}

void AJTSCharacter::ServerBeginWindrowPush_Implementation(AJTSWindrowTurner* Turner)
{
    if (IsValid(Turner) && !ActiveWindrowTurner && CanUseNormalGameplayInput())
        Turner->TryGrab(*this);
}

void AJTSCharacter::ServerEndWindrowPush_Implementation()
{
    ReleaseWindrowPush();
}

void AJTSCharacter::ReleaseWindrowPush()
{
    if (HasAuthority() && IsValid(ActiveWindrowTurner))
        ActiveWindrowTurner->Release(*this);
}

void AJTSCharacter::SetActiveWindrowTurner(AJTSWindrowTurner* Turner, const FVector& Direction)
{
    check(HasAuthority());
    auto* Previous = ActiveWindrowTurner.Get();
    WindrowPushDirection = Direction;
    ActiveWindrowTurner = Turner;
    OnRep_ActiveWindrowTurner(Previous);

    auto* Movement = CastChecked<UJTSCharacterMovementComponent>(GetCharacterMovement());
    if (Turner)
    {
        StopJumping();
        MeleeComponent->StopAttack();
        RangedWeaponComponent->CancelForClimb();
        StellarWeaponComponent->SetPrimary(false);
        StellarWeaponComponent->SetSecondary(false);
        Movement->StopMovementImmediately();
        Movement->SetMovementMode(MOVE_Custom, UJTSCharacterMovementComponent::WindrowPushMode);
    }
    else if (Movement->IsWindrowPushing())
    {
        Movement->StopMovementImmediately();
        Movement->SetMovementMode(MOVE_Walking);
    }
    ForceNetUpdate();
}

void AJTSCharacter::OnRep_ActiveWindrowTurner(AJTSWindrowTurner* Previous)
{
    bHasWindrowSteerCameraRef = false;
    if (IsValid(Previous))
    {
        GetCapsuleComponent()->IgnoreActorWhenMoving(Previous, false);
        Previous->SetOperatorCollision(*this, false);
        Previous->ResetWheelPresentation();
    }
    if (IsValid(ActiveWindrowTurner))
    {
        GetCapsuleComponent()->IgnoreActorWhenMoving(ActiveWindrowTurner, true);
        ActiveWindrowTurner->SetOperatorCollision(*this, true);
        ActiveWindrowTurner->ResetWheelPresentation();
    }
}
