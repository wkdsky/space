// Copyright Epic Games, Inc. All Rights Reserved.

#include "space/Components/JTSExperienceRewardComponent.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"

#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "GameFramework/GameStateBase.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Components/JTSMarsRobotMotionComponent.h"
#include "space/Player/JTSPlayerState.h"

UJTSExperienceRewardComponent::UJTSExperienceRewardComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UJTSExperienceRewardComponent::BeginPlay()
{
	Super::BeginPlay();
	AActor* Owner = GetOwner();
	if (!IsValid(Owner) || !Owner->HasAuthority() || Owner->FindComponentByClass<UJTSExperienceRewardComponent>() != this) return;
	if (auto* Health = Owner->FindComponentByClass<UJTSHealthComponent>())
	{
		BoundHealthComponent = Health;
		Health->OnDeath.AddDynamic(this, &ThisClass::HandleOwnerDeath);
	}
}

void UJTSExperienceRewardComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (auto* Health = BoundHealthComponent.Get())
		Health->OnDeath.RemoveDynamic(this, &ThisClass::HandleOwnerDeath);
	BoundHealthComponent.Reset();
	Super::EndPlay(Reason);
}

static bool IsExpeditionParticipant(const AJTSPlayerState* Player)
{
	if (!IsValid(Player) || Player->IsOnlyASpectator() || Player->IsInactive()) return false;
	switch (Player->GetExpeditionStatus())
	{
	case EJTSPlayerExpeditionStatus::Active:
	case EJTSPlayerExpeditionStatus::Boarded:
	case EJTSPlayerExpeditionStatus::Dead:
		return true;
	default:
		return false;
	}
}

AJTSPlayerState* UJTSExperienceRewardComponent::ResolvePlayer(AController* Controller, AActor* Causer)
{
	if (const auto* Wild = Cast<AJTSPlanetSurfaceCreature>(Causer); !Controller && Wild && Wild->MoonTactics()) return nullptr;
	// Account for direct melee, delayed projectiles and deployables owned by a pawn.
	if (!Controller && IsValid(Causer))
	{
		if (const auto* Pawn = Cast<APawn>(Causer)) Controller = Pawn->GetController();
		if (!Controller) Controller = Causer->GetInstigatorController();
		if (!Controller)
			if (const auto* OwnerPawn = Cast<APawn>(Causer->GetOwner())) Controller = OwnerPawn->GetController();
	}
	return IsValid(Controller) ? Controller->GetPlayerState<AJTSPlayerState>() : nullptr;
}

int32 UJTSExperienceRewardComponent::GetReward() const
{
	if (const auto* Robot = GetOwner()->FindComponentByClass<UJTSMarsRobotMotionComponent>())
	{
		if (Robot->IsFleetUnit()) return 0;
		switch (Robot->GetTier())
		{
		case EJTSRobotTier::Heavy: return 26;
		case EJTSRobotTier::Medium: return 16;
		default: return 10;
		}
	}
	if (ExperienceReward > 0) return ExperienceReward;
	if (bBossReward) return FJTSPlayerProgressionRules::GetExperienceRequiredForNextLevel(1);
	const auto* Health = BoundHealthComponent.Get();
	return Health ? FMath::Clamp(FMath::RoundToInt(Health->GetMaxHealth() / 8.f), 1, 32) : 1;
}

void UJTSExperienceRewardComponent::HandleOwnerDeath(AController* Controller, AActor* DamageCauser)
{
	if (bRewardGranted || !GetOwner() || !GetOwner()->HasAuthority()) return;
	AJTSPlayerState* Killer = ResolvePlayer(Controller, DamageCauser);
	if (!IsExpeditionParticipant(Killer)) return;
	bRewardGranted = true;
	const int32 Reward = GetReward();
	if (Reward <= 0) return;

	// One expedition shares credit, including the crew serving the ship and waiting to respawn.
	Killer->GrantExperience(Reward);
	if (const auto* State = GetWorld()->GetGameState())
		for (APlayerState* Raw : State->PlayerArray)
		{
			auto* Peer = Cast<AJTSPlayerState>(Raw);
			if (Peer != Killer && IsExpeditionParticipant(Peer)) Peer->GrantExperience(Reward);
		}
}
