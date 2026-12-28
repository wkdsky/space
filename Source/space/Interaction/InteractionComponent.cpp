// Copyright Epic Games, Inc. All Rights Reserved.

#include "space/Interaction/InteractionComponent.h"
#include "space/Planets/Mars/JTSMineSettlement.h"
#include "space/Planets/Mars/EcoBase/JTSMarsEcoStation.h"
#include "space/Planets/Mars/EcoBase/JTSMarsMixFocusController.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Camera/PlayerCameraManager.h"
#include "space/Player/JTSCharacter.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Components/JTSCharacterVitalsComponent.h"
#include "GameFramework/PlayerController.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "space/Interaction/IInteractable.h"
#include "space/Items/JTSResourcePickupActor.h"
#include "space/Items/JTSWorldPickupActor.h"
#include "space/Ships/JTSSpacecraftActor.h"
#include "space/Ships/JTSShipDockActor.h"
#include "space/Items/JTSPortableCredentialDock.h"
#include "space/World/Facility/JTSAutomaticAccessDoor.h"
#include "space/Planets/Mars/JTSMarsB3Devices.h"
#include "space/Planets/Mars/JTSB3Heating.h"
#include "space/Planets/Mars/JTSMarsB4Devices.h"
#include "space/World/Facility/JTSControlTerminal.h"
#include "space/Planets/Mars/JTSBMControlIsland.h"
#include "space/Planets/Mars/JTSB2StorageRack.h"
#include "space/Planets/Mars/JTSB3Heating.h"
#include "space/Planets/Mars/JTSBMRecycler.h"
#include "space/Planets/Mars/JTSBMIntakeHopper.h"
#include "space/Planets/Mars/JTSWormInfestation.h"
#include "space/World/JTSPlanetEcologyHabitat.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/Systems/JTSWorldPickupRegistrySubsystem.h"
#include "TimerManager.h"

UInteractionComponent::UInteractionComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UInteractionComponent::BeginPlay()
{
	Super::BeginPlay();

	if (Cast<APawn>(GetOwner()) == nullptr)
	{
		UE_LOG(LogTemp, Warning, TEXT("InteractionComponent on '%s' requires a pawn owner."), *GetNameSafe(GetOwner()));
		return;
	}

	RefreshInteractable();

	if (UWorld* World = GetWorld(); World != nullptr && DetectionInterval > 0.0f)
	{
		World->GetTimerManager().SetTimer(
			DetectionTimerHandle,
			this,
			&UInteractionComponent::RefreshInteractable,
			DetectionInterval,
			true);
	}
}

void UInteractionComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ClearServerInteractionHold();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(DetectionTimerHandle);
	}

	CurrentInteractable = nullptr;

	Super::EndPlay(EndPlayReason);
}

void UInteractionComponent::RefreshInteractable()
{
	SetCurrentInteractable(FindBestInteractable(Cast<APawn>(GetOwner())));
	if (HeldTarget.IsValid() && (HeldTarget.Get() != CurrentInteractable || !IsInteractableInView(HeldTarget.Get())))
		CancelInteraction();
}

bool UInteractionComponent::TryInteract()
{
	APawn* const InteractingPawn = Cast<APawn>(GetOwner());
	// E can be pressed between timer passes. Refresh here so interaction always uses the direction
	// the player is looking at when the input is actually committed.
	RefreshInteractable();
	AActor* const Target = GetCurrentInteractable();
	if (!IsValidInteractable(Target, InteractingPawn) || !IInteractable::Execute_CanExecuteInteraction(Target, InteractingPawn))
	{
		return false;
	}
	if ((Target->IsA<AJTSPoolLadder>() || Target->IsA<AJTSB3HeatingValve>()) && Target != DisplayedPromptTarget.Get())
	{
		return false;
	}
	if (IInteractable::Execute_GetInteractionHoldDuration(Target, InteractingPawn) > 0)
	{
		if (HeldTarget.Get() == Target) return true;
		CancelInteraction();
		HeldTarget = Target;
		HoldStartTime = GetWorld()->GetTimeSeconds();
		ServerBeginInteractionHold(Target);
		return true;
	}

	if (auto* Port = Cast<AJTSMarsEcoStation>(Target))
	{
		auto* Focus = InteractingPawn->FindComponentByClass<UJTSMarsMixFocusController>();
		auto* Inventory = InteractingPawn->FindComponentByClass<UJTSInventoryComponent>();
		if (!Focus || !Inventory) return false;
		if (Port->Kind == EJTSEcoPort::Tube) Focus->ServerBeginTube(Port);
		else Focus->ServerUseEco(Port,Inventory->GetActiveItem().InstanceId,Port->Revision());
		return true;
	}

	if (GetOwner() != nullptr && GetOwner()->HasAuthority())
	{
		if (!CanServerInteractWith(InteractingPawn, Target))
		{
			return false;
		}
		IInteractable::Execute_Interact(Target, InteractingPawn);
	}
	else
	{
        if (const auto* Socket=Cast<AJTSPortableCredentialDock>(Target))
        {
            auto* Inventory=InteractingPawn->FindComponentByClass<UJTSInventoryComponent>();
            if(!Inventory) return false;
            ServerUseCredentialSocket(Target,Socket->bAvailable,Inventory->GetActiveItem().InstanceId);
            return true;
        }
		const auto* Button = Cast<AJTSBMPanelButton>(Target);
		if (Button && Button->ChoiceIndex >= 0) ServerTryBMUpgrade(Target, Button->GetOfferLevel());
		else if (const auto* Shop = Cast<AJTSB3ModuleButton>(Target)) ServerTryBMUpgrade(Target, Shop->SeenProduct());
		else ServerTryInteract(Target);
	}
	return true;
}

bool UInteractionComponent::TrySecondaryInteract()
{
	RefreshInteractable();
	APawn* Pawn = Cast<APawn>(GetOwner());
	AActor* Target = GetCurrentInteractable();
	const auto* Interactable = Cast<IInteractable>(Target);
	if (!Interactable || !Interactable->CanExecuteSecondaryInteraction(Pawn)) return false;
	ServerTrySecondaryInteract(Target);
	return true;
}

void UInteractionComponent::ServerTrySecondaryInteract_Implementation(AActor* Target)
{
	APawn* Pawn = Cast<APawn>(GetOwner());
	const auto* Character = Cast<AJTSCharacter>(Pawn);
	auto* Interactable = Cast<IInteractable>(Target);
	if (!Character || Character->IsWindCarried() || !Interactable || FindBestInteractable(Pawn) != Target
		|| !Interactable->CanExecuteSecondaryInteraction(Pawn)) return;
	const FVector Eye = Pawn->GetPawnViewLocation();
	if (!HasInteractionLineOfSight(Pawn, Target, Eye, GetInteractionTargetWorldLocation(Target, Eye))) return;
	Interactable->ExecuteSecondaryInteraction(Pawn);
}

void UInteractionComponent::ServerUseCredentialSocket_Implementation(AActor* Target,bool ExpectedOccupied,FGuid ExpectedItem)
{
    auto* Pawn=Cast<APawn>(GetOwner());
    auto* Socket=Cast<AJTSPortableCredentialDock>(Target);
    auto* Inventory=Pawn?Pawn->FindComponentByClass<UJTSInventoryComponent>():nullptr;
    if(!Socket || !Inventory || Socket->bAvailable!=ExpectedOccupied || (!ExpectedOccupied && Inventory->GetActiveItem().InstanceId!=ExpectedItem)) return;
    if(CanServerInteractWith(Pawn,Socket)) Socket->Interact_Implementation(Pawn);
}
void UInteractionComponent::ServerTryInteract_Implementation(AActor* Target)
{
	APawn* const InteractingPawn = Cast<APawn>(GetOwner());
    if (Cast<AJTSPortableCredentialDock>(Target) || Cast<AJTSB3ModuleButton>(Target)) return;
	if (const auto* Button = Cast<AJTSBMPanelButton>(Target); Button && Button->ChoiceIndex >= 0) return;
	if (CanServerInteractWith(InteractingPawn, Target)
		&& IInteractable::Execute_GetInteractionHoldDuration(Target, InteractingPawn) <= 0)
	{
		IInteractable::Execute_Interact(Target, InteractingPawn);
	}
}

void UInteractionComponent::ServerTryBMUpgrade_Implementation(AActor* Target, int32 SeenOfferLevel)
{
	APawn* const Pawn = Cast<APawn>(GetOwner());
	if (auto* Button = Cast<AJTSBMPanelButton>(Target); Button && Button->ChoiceIndex >= 0 && CanServerInteractWith(Pawn, Button))
		Button->Press(Pawn, SeenOfferLevel);
	else if (auto* Shop = Cast<AJTSB3ModuleButton>(Target); Shop && CanServerInteractWith(Pawn, Shop))
		Shop->Press(Pawn, SeenOfferLevel);
}

void UInteractionComponent::TryConsumeSupply()
{
	RefreshInteractable();
	ServerTryConsumeSupply(GetCurrentInteractable());
}

void UInteractionComponent::ServerTryConsumeSupply_Implementation(AActor* Target)
{
	auto* Character = Cast<AJTSCharacter>(GetOwner());
	if (!Character || !Character->CanUseCombatInput()) return;
	if (CanServerInteractWith(Character, Target))
	{
		if (auto* Pickup = Cast<AJTSWorldPickupActor>(Target); Pickup && Pickup->TryConsumeSupply(Character)) return;
		if (auto* Resource = Cast<AJTSResourcePickupActor>(Target); Resource && Resource->TryConsumeSupply(Character)) return;
	}
	Character->GetVitalsComponent()->TryConsumeHeldSupply();
}

void UInteractionComponent::CancelInteraction()
{
	HeldTarget.Reset();
	HoldStartTime = 0;
	ServerCancelInteractionHold();
}

float UInteractionComponent::GetInteractionHoldProgress() const
{
	APawn* Pawn = Cast<APawn>(GetOwner());
	if (IsValidInteractable(CurrentInteractable, Pawn) && IInteractable::Execute_UsesSharedInteractionProgress(CurrentInteractable))
		return IInteractable::Execute_GetSharedInteractionProgress(CurrentInteractable);
	if (!HeldTarget.IsValid() || !GetWorld() || !IsValidInteractable(HeldTarget.Get(), Pawn)) return 0;
	const float Duration = IInteractable::Execute_GetInteractionHoldDuration(HeldTarget.Get(), Pawn);
	return Duration > 0 ? FMath::Clamp(float((GetWorld()->GetTimeSeconds() - HoldStartTime) / Duration), 0.0f, 1.0f) : 0;
}

void UInteractionComponent::ClearServerInteractionHold()
{
	if (ServerHeldTarget.IsValid() && ServerHeldTarget->GetClass()->ImplementsInterface(UInteractable::StaticClass()))
		IInteractable::Execute_SetInteractionHeld(ServerHeldTarget.Get(), Cast<APawn>(GetOwner()), false);
	if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(ServerHoldTimerHandle);
	ServerHeldTarget.Reset();
	ServerHoldStartTime = 0;
}

void UInteractionComponent::ServerCancelInteractionHold_Implementation() { ClearServerInteractionHold(); }

void UInteractionComponent::InterruptAuthoritativeHold()
{
	if (!GetOwner()->HasAuthority() || !ServerHeldTarget.IsValid()) return;
	ClearServerInteractionHold();
	ClientInterruptHold();
}

void UInteractionComponent::ClientInterruptHold_Implementation()
{
	HeldTarget.Reset();
	HoldStartTime = 0;
}

void UInteractionComponent::ServerBeginInteractionHold_Implementation(AActor* Target)
{
	ClearServerInteractionHold();
	APawn* Pawn = Cast<APawn>(GetOwner());
	if (!CanServerInteractWith(Pawn, Target) || IInteractable::Execute_GetInteractionHoldDuration(Target, Pawn) <= 0) return;
	ServerHeldTarget = Target;
	ServerHoldStartTime = GetWorld()->GetTimeSeconds();
	IInteractable::Execute_SetInteractionHeld(Target, Pawn, true);
	GetWorld()->GetTimerManager().SetTimer(ServerHoldTimerHandle, this, &ThisClass::UpdateServerInteractionHold, 0.05f, true);
}

void UInteractionComponent::UpdateServerInteractionHold()
{
	APawn* Pawn = Cast<APawn>(GetOwner());
	AActor* Target = ServerHeldTarget.Get();
	if (!CanServerInteractWith(Pawn, Target)) { ClearServerInteractionHold(); return; }
	const float Duration = IInteractable::Execute_GetInteractionHoldDuration(Target, Pawn);
	if (Duration <= 0) { ClearServerInteractionHold(); return; }
	if (IInteractable::Execute_UsesSharedInteractionProgress(Target)) return;
	if (GetWorld()->GetTimeSeconds() - ServerHoldStartTime >= Duration)
	{
		if (Target->IsA<AJTSPoolLadder>() || Target->IsA<AJTSMarsEcoStation>())
		{
			IInteractable::Execute_Interact(Target, Pawn);
			ClearServerInteractionHold();
			return;
		}
		ClearServerInteractionHold();
		IInteractable::Execute_Interact(Target, Pawn);
	}
}

AActor* UInteractionComponent::GetCurrentInteractable() const
{
	return CurrentInteractable.Get();
}

FText UInteractionComponent::GetCurrentInteractionPrompt() const
{
	APawn* const InteractingPawn = Cast<APawn>(GetOwner());
	AActor* const Target = GetCurrentInteractable();
	if (!IsValidInteractable(Target, InteractingPawn))
	{
		return FText::GetEmpty();
	}

	const FText Prompt = IInteractable::Execute_GetInteractionPrompt(Target, InteractingPawn);
	return HeldTarget.Get() == Target ? FText::Format(FText::FromString(TEXT("{0}  {1}%")), Prompt,
		FText::AsNumber(FMath::FloorToInt(GetInteractionHoldProgress() * 100))) : Prompt;
}

bool UInteractionComponent::IsInteractableInView(AActor* Candidate) const
{
	APawn* const InteractingPawn = Cast<APawn>(GetOwner());
	if (!IsValidInteractable(Candidate, InteractingPawn))
	{
		return false;
	}

	FVector ViewLocation;
	FVector ViewForward;
	if (!TryGetInteractionView(InteractingPawn, ViewLocation, ViewForward))
	{
		return false;
	}

	float ViewAlignment = 0.0f;
	float PawnDistanceSquared = 0.0f;
	return IsInteractionTargetVisible(
		InteractingPawn,
		Candidate,
		ViewLocation,
		ViewForward,
		InteractionViewHalfAngleDegrees,
		ViewAlignment,
		PawnDistanceSquared);
}

AActor* UInteractionComponent::FindBestInteractable(APawn* InteractingPawn)
{
	bLookingAtCredentialRack = false;
	UWorld* const World = GetWorld();
	if (!IsValid(InteractingPawn) || World == nullptr || InteractionRadius <= 0.0f)
	{
		return nullptr;
	}

	FVector ViewLocation;
	FVector ViewForward;
	if (!TryGetInteractionView(InteractingPawn, ViewLocation, ViewForward))
	{
		return nullptr;
	}

	TArray<FOverlapResult> OverlapResults;
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(InteractionDetection), false, InteractingPawn);
	const FCollisionShape DetectionShape = FCollisionShape::MakeSphere(InteractionRadius);
	World->OverlapMultiByObjectType(
		OverlapResults,
		InteractingPawn->GetActorLocation(),
		FQuat::Identity,
		FCollisionObjectQueryParams(FCollisionObjectQueryParams::AllObjects),
		DetectionShape,
		QueryParams);

	// One candidate set is important: no interactable type is allowed to win just
	// because it was discovered by a more specialized detector.
	TSet<AActor*> CandidateActors;
	for (const FOverlapResult& OverlapResult : OverlapResults)
	{
		if (AActor* const Candidate = OverlapResult.GetActor())
		{
			CandidateActors.Add(Candidate);
		}
	}
	if (AActor* const PreviousTarget = CurrentInteractable.Get())
	{
		CandidateActors.Add(PreviousTarget);
	}
	if (UJTSWorldPickupRegistrySubsystem* const PickupRegistry = World->GetSubsystem<UJTSWorldPickupRegistrySubsystem>())
	{
		TArray<AJTSWorldPickupActor*> RegisteredPickups;
		PickupRegistry->GetRegisteredPickups(RegisteredPickups);
		for (AJTSWorldPickupActor* const Pickup : RegisteredPickups)
		{
			CandidateActors.Add(Pickup);
		}
	}

	FCollisionQueryParams AimQueryParams(SCENE_QUERY_STAT(InteractionAim), false, InteractingPawn);
	for (AActor* Candidate : CandidateActors)
	{
		if (AJTSSpacecraftActor* Ship = Cast<AJTSSpacecraftActor>(Candidate)) AimQueryParams.AddIgnoredComponent(Ship->GetFlightCollisionComponent());
		if (const auto* Socket = Cast<AJTSPortableCredentialDock>(Candidate))
			if (const auto* Dock = Cast<AJTSShipDockActor>(Socket->GetOwner()))
				if (const auto* Ship = Dock->GetSpacecraft()) AimQueryParams.AddIgnoredComponent(Ship->GetFlightCollisionComponent());
	}
	const FVector AimEnd = ViewLocation + ViewForward * FMath::Max(InteractionRadius, InteractionAimTraceDistance);
	FHitResult AimHit;
	const bool bHasAimHit = World->LineTraceSingleByChannel(
		AimHit,
		ViewLocation,
		AimEnd,
		ECC_Visibility,
		AimQueryParams);
	if (bHasAimHit && IsValid(AimHit.GetActor()))
	{
		CandidateActors.Add(AimHit.GetActor());
	}

	AActor* BestTarget = nullptr;
	bool bBestTargetIsAimHit = false;
	float BestViewAlignment = -1.0f;
	float BestDistanceSquared = TNumericLimits<float>::Max();
	AActor* BestScreen = nullptr;
	float BestScreenAlignment = -1.f;
	AJTSPortableCredentialDock* BestSocket = nullptr;
	bool bBestSocketDirect = false;
	double BestSocketAngle = TNumericLimits<double>::Max();
	const FVector VisibleAimEnd = bHasAimHit ? AimHit.ImpactPoint : AimEnd;
	for (AActor* const Candidate : CandidateActors)
	{
		if (!IsValidInteractable(Candidate, InteractingPawn))
		{
			continue;
		}

		float ViewAlignment = 0.0f;
		float DistanceSquared = 0.0f;
		if (!IsInteractionTargetVisible(
			InteractingPawn,
			Candidate,
			ViewLocation,
			ViewForward,
			InteractionViewHalfAngleDegrees,
			ViewAlignment,
			DistanceSquared))
		{
			continue;
		}

		const bool bCandidateIsAimHit = bHasAimHit && AimHit.GetActor() == Candidate;
		if (auto* Socket = Cast<AJTSPortableCredentialDock>(Candidate))
		{
			constexpr double EdgeTolerance = 4.0;
			const bool bDirect = Socket->IntersectsAim(ViewLocation, VisibleAimEnd, 0.0);
			const bool bOnEdge = !bDirect && Socket->IntersectsAim(ViewLocation, VisibleAimEnd, EdgeTolerance);
			bLookingAtCredentialRack |= bDirect || bOnEdge || ViewAlignment >= FMath::Cos(FMath::DegreesToRadians(12.0));
			if (!bDirect && !bOnEdge) continue;

			// Compare screen-space angle within each hit class. A tiny bias in gaps keeps the highlight steady.
			double Angle = FMath::Acos(FMath::Clamp(static_cast<double>(ViewAlignment), -1.0, 1.0));
			if (bOnEdge && Socket == CurrentInteractable.Get()) Angle -= FMath::DegreesToRadians(0.25);
			if (!BestSocket || (bDirect && !bBestSocketDirect) || (bDirect == bBestSocketDirect && Angle < BestSocketAngle))
			{
				BestSocket = Socket;
				bBestSocketDirect = bDirect;
				BestSocketAngle = Angle;
			}
			continue;
		}
		if (Candidate->IsA<AJTSShipDockActor>() && ViewAlignment > BestScreenAlignment)
		{
			BestScreen = Candidate;
			BestScreenAlignment = ViewAlignment;
		}
		// Priority is explicit and shared by every interaction: an actual camera ray hit,
		// then camera alignment, then physical proximity for near-equal view directions.
		const bool bBetterAimHit = bCandidateIsAimHit && !bBestTargetIsAimHit;
		const bool bSameAimHitClass = bCandidateIsAimHit == bBestTargetIsAimHit;
		const float AlignmentTolerance = FMath::Max(0.0f, InteractionAlignmentTieTolerance);
		const bool bBetterAlignment = bSameAimHitClass && ViewAlignment > BestViewAlignment + AlignmentTolerance;
		const bool bEquivalentAlignment = bSameAimHitClass
			&& FMath::Abs(ViewAlignment - BestViewAlignment) <= AlignmentTolerance;
		if (bBetterAimHit || bBetterAlignment || (bEquivalentAlignment && DistanceSquared < BestDistanceSquared))
		{
			bBestTargetIsAimHit = bCandidateIsAimHit;
			BestViewAlignment = ViewAlignment;
			BestDistanceSquared = DistanceSquared;
			BestTarget = Candidate;
		}
	}

	if (BestSocket && (bBestSocketDirect || !bBestTargetIsAimHit || (BestTarget && BestTarget->IsA<AJTSSpacecraftActor>())))
		return BestSocket;

	// A nearby usable console owns E; the hull remains a fallback target for hold-R boarding.
	return BestScreen && BestTarget && BestTarget->IsA<AJTSSpacecraftActor>() ? BestScreen : BestTarget;
}

bool UInteractionComponent::IsValidInteractable(AActor* Candidate, APawn* InteractingPawn) const
{
	return IsValid(Candidate)
		&& Candidate != GetOwner()
		&& IsValid(InteractingPawn)
		&& Candidate->GetClass()->ImplementsInterface(UInteractable::StaticClass())
		&& IInteractable::Execute_CanInteract(Candidate, InteractingPawn);
}

bool UInteractionComponent::TryGetInteractionView(
	APawn* InteractingPawn,
	FVector& OutViewLocation,
	FVector& OutViewForward) const
{
	if (!IsValid(InteractingPawn))
	{
		return false;
	}

	OutViewLocation = InteractingPawn->GetActorLocation();
	OutViewForward = InteractingPawn->GetActorForwardVector().GetSafeNormal();
	if (const APlayerController* const PlayerController = Cast<APlayerController>(InteractingPawn->GetController()))
	{
		if (const APlayerCameraManager* const CameraManager = PlayerController->PlayerCameraManager)
		{
			OutViewLocation = CameraManager->GetCameraLocation();
			OutViewForward = CameraManager->GetCameraRotation().Vector().GetSafeNormal();
		}
	}

	return !OutViewForward.IsNearlyZero();
}

bool UInteractionComponent::IsInteractionTargetVisible(
	APawn* InteractingPawn,
	AActor* Candidate,
	const FVector& ViewLocation,
	const FVector& ViewForward,
	float ViewHalfAngleDegrees,
	float& OutViewAlignment,
	float& OutPawnDistanceSquared) const
{
	OutViewAlignment = -1.0f;
	OutPawnDistanceSquared = TNumericLimits<float>::Max();
	if (!IsValid(InteractingPawn) || !IsValid(Candidate))
	{
		return false;
	}

	const FVector TargetLocation = GetInteractionTargetWorldLocation(Candidate, ViewLocation);
	OutPawnDistanceSquared = FVector::DistSquared(InteractingPawn->GetActorLocation(), TargetLocation);
	const AJTSSpacecraftActor* const Spacecraft = Cast<AJTSSpacecraftActor>(Candidate);
	const bool bUsesBoardingProximity = IsValid(Spacecraft)
		&& Spacecraft->IsPawnInBoardingRange(InteractingPawn);
	// The spacecraft first proves its own mesh-sized boarding/workshop proximity. Do not then
	// reject that same candidate against the generic 360 cm pickup/resource radius; camera cone and
	// Visibility LOS still run below for every candidate.
	if (!bUsesBoardingProximity && OutPawnDistanceSquared > FMath::Square(InteractionRadius))
	{
		return false;
	}

	const FVector ToTarget = TargetLocation - ViewLocation;
	const float ViewDistance = ToTarget.Size();
	if (ViewDistance <= KINDA_SMALL_NUMBER)
	{
		OutViewAlignment = 1.0f;
		return true;
	}

	OutViewAlignment = FVector::DotProduct(ViewForward, ToTarget / ViewDistance);
	const float ClampedHalfAngle = FMath::Clamp(ViewHalfAngleDegrees, 1.0f, 89.0f);
	const float MinimumAlignment = FMath::Cos(FMath::DegreesToRadians(ClampedHalfAngle));
	if (OutViewAlignment < MinimumAlignment)
	{
		return false;
	}

	return HasInteractionLineOfSight(InteractingPawn, Candidate, ViewLocation, TargetLocation);
}

bool UInteractionComponent::HasInteractionLineOfSight(
	APawn* InteractingPawn,
	AActor* Candidate,
	const FVector& ViewLocation,
	const FVector& TargetLocation) const
{
	if (!bRequireInteractionLineOfSight)
	{
		return true;
	}

	UWorld* const World = GetWorld();
	if (World == nullptr)
	{
		return false;
	}

	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(InteractionLineOfSight), false, InteractingPawn);
	QueryParams.AddIgnoredActor(InteractingPawn);
	// Ship-mounted interactables share the dock's exclusion of the non-physical flight envelope.
	const AJTSShipDockActor* Screen = Cast<AJTSShipDockActor>(Candidate);
	if (!Screen && Candidate) Screen = Cast<AJTSShipDockActor>(Candidate->GetOwner());
	if (Screen)
		if (const AJTSSpacecraftActor* Ship = Screen->GetSpacecraft()) QueryParams.AddIgnoredComponent(Ship->GetFlightCollisionComponent());
	FHitResult VisibilityHit;
	if (!World->LineTraceSingleByChannel(
		VisibilityHit,
		ViewLocation,
		TargetLocation,
		ECC_Visibility,
		QueryParams)
		|| !VisibilityHit.bBlockingHit)
	{
		return true;
	}

	if (VisibilityHit.GetActor() == Candidate)
	{
		return true;
	}

	// Some small pickup meshes intentionally have no Visibility collision. Treat a hit at the
	// requested target point as visible, while still rejecting geometry that blocks the ray earlier.
	constexpr float TargetPointTolerance = 18.0f;
	return FVector::DistSquared(VisibilityHit.ImpactPoint, TargetLocation) <= FMath::Square(TargetPointTolerance);
}

bool UInteractionComponent::CanServerInteractWith(APawn* InteractingPawn, AActor* Candidate) const
{
    if (const auto* Player=Cast<AJTSCharacter>(InteractingPawn); Player && Player->IsWindCarried()) return false;
	if (!IsValid(InteractingPawn)
		|| !IsValid(Candidate)
		|| !Candidate->GetClass()->ImplementsInterface(UInteractable::StaticClass())
		|| !IInteractable::Execute_CanInteract(Candidate, InteractingPawn)
		|| !IInteractable::Execute_CanExecuteInteraction(Candidate, InteractingPawn))
	{
		return false;
	}
	// The server deliberately validates against its own authoritative pawn eye
	// position, never a client-provided camera transform.
	const FVector Start = InteractingPawn->GetPawnViewLocation();
	const FVector TargetLocation = GetInteractionTargetWorldLocation(Candidate, Start);
	const AJTSSpacecraftActor* const Spacecraft = Cast<AJTSSpacecraftActor>(Candidate);
	if (Spacecraft != nullptr)
	{
		return Spacecraft->IsPawnInBoardingRange(InteractingPawn);
	}
	const float ServerRadius = FMath::Max(0.0f, InteractionRadius) + 50.0f;
	if (FVector::DistSquared(InteractingPawn->GetActorLocation(), TargetLocation) > FMath::Square(ServerRadius))
	{
		return false;
	}
	if (!bRequireInteractionLineOfSight)
	{
		return true;
	}
	return HasInteractionLineOfSight(InteractingPawn, Candidate, Start, TargetLocation);
}

FVector UInteractionComponent::GetInteractionTargetWorldLocation(const AActor* Candidate, const FVector& ReferenceLocation) const
{
	// The interpolated skeletal body can trail the authoritative interaction collider.
	if (const auto* Station = Cast<AJTSMineStation>(Candidate))
		return Station->InteractionPoint(Cast<APawn>(GetOwner()));
	if (const auto* Hopper = Cast<AJTSBMIntakeHopper>(Candidate)) return Hopper->GetInteractionPromptAnchor_Implementation();
	if (const auto* Recycler = Cast<AJTSBMRecycler>(Candidate)) return Recycler->GetInteractionPromptAnchor_Implementation();
	if (const auto* Clinger = Cast<AJTSWormInfestation>(Candidate)) return Clinger->GetInteractionPromptAnchor_Implementation();
	if (const AJTSShipDockActor* Dock = Cast<AJTSShipDockActor>(Candidate)) return Dock->GetInteractionWorldLocation(ReferenceLocation);
	if (const auto* Door = Cast<AJTSAutomaticAccessDoor>(Candidate)) return Door->GetInteractionTargetWorldLocation();
	if (const auto* Device = Cast<AJTSPortableCredentialDock>(Candidate)) return Device->GetInteractionTargetWorldLocation();
	if (const auto* Terminal = Cast<AJTSControlTerminal>(Candidate); Terminal && Terminal->bAggregationTerminal)
		return Terminal->GetCommunicatorDockLocation();
	if (const auto* Ladder = Cast<AJTSPoolLadder>(Candidate))
		return Ladder->GetInteractionWorldLocation(ReferenceLocation, Cast<AJTSCharacter>(GetOwner()));
	if (const auto* Valve = Cast<AJTSB3HeatingValve>(Candidate)) return Valve->GetInteractionPromptAnchor_Implementation();
	if (const auto* Bridge = Cast<AJTSB3Bridge>(Candidate)) return Bridge->GetInteractionWorldLocation(ReferenceLocation);
	if (const auto* Rack = Cast<AJTSB2StorageRack>(Candidate)) return Rack->GetHandleLocation(ReferenceLocation);
	if (const auto* Turner = Cast<AJTSWindrowTurner>(Candidate)) return Turner->GetHandleAnchor(Cast<APawn>(GetOwner()));
	if (const auto* FuelCell = Cast<AJTSBioFuelCell>(Candidate)) return IInteractable::Execute_GetInteractionPromptAnchor(FuelCell);
	if (!IsValid(Candidate))
	{
		return FVector::ZeroVector;
	}

	if (const AJTSSpacecraftActor* const Spacecraft = Cast<AJTSSpacecraftActor>(Candidate))
	{
		const APawn* const InteractingPawn = Cast<APawn>(GetOwner());
		return Spacecraft->GetBoardingInteractionTargetWorldLocation(
			!ReferenceLocation.IsNearlyZero()
				? ReferenceLocation
				: IsValid(InteractingPawn) ? InteractingPawn->GetActorLocation() : Candidate->GetActorLocation());
	}

	if (const AJTSWorldPickupActor* const WorldPickup = Cast<AJTSWorldPickupActor>(Candidate))
	{
		return WorldPickup->GetInteractionTargetWorldLocation();
	}

	if (const AJTSResourcePickupActor* const ResourcePickup = Cast<AJTSResourcePickupActor>(Candidate))
	{
		return ResourcePickup->GetInteractionAnchorWorldLocation();
	}
	if (const AJTSPlanetEcologyHabitat* Habitat = Cast<AJTSPlanetEcologyHabitat>(Candidate))
		return Habitat->GetInteractionAnchorWorldLocation();
	if (const auto* Creature = Cast<AJTSPlanetSurfaceCreature>(Candidate)) return Creature->GetCorpseInteractionLocation();

	if (const auto* Port=Cast<AJTSMarsEcoStation>(Candidate))
		return Port->InteractionPoint(Cast<APawn>(GetOwner()));
	const FBox CandidateBounds = Candidate->GetComponentsBoundingBox(true);
	return CandidateBounds.IsValid ? CandidateBounds.GetCenter() : Candidate->GetActorLocation();
}

void UInteractionComponent::SetCurrentInteractable(AActor* NewTarget)
{
	if (CurrentInteractable == NewTarget)
	{
		return;
	}

	AActor* const PreviousTarget = CurrentInteractable.Get();
    if(const auto* Pawn=Cast<APawn>(GetOwner()); Pawn && Pawn->IsLocallyControlled())
    {
        if(auto* Socket=Cast<AJTSPortableCredentialDock>(PreviousTarget)) Socket->SetSocketFocus(false);
        if(auto* Socket=Cast<AJTSPortableCredentialDock>(NewTarget)) Socket->SetSocketFocus(true);
    }
	CurrentInteractable = NewTarget;
	OnInteractionTargetChanged.Broadcast(PreviousTarget, NewTarget);
}
