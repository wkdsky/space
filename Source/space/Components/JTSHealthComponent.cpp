#include "space/Components/JTSHealthComponent.h"
#include "space/Planets/Moon/JTSMoonTactics.h"
#include "space/Components/JTSExperienceRewardComponent.h"
#include "space/Player/JTSPlayerState.h"
#include "space/Interaction/JTSMeleeTarget.h"
#include "space/Components/JTSStellarSupportComponent.h"
#include "space/Components/JTSStellarTargetComponent.h"
#include "space/Player/JTSCharacter.h"
#include "space/Player/JTSPlayerController.h"

#include "GameFramework/Actor.h"
#include "GameFramework/DamageType.h"
#include "Net/UnrealNetwork.h"

UJTSHealthComponent::UJTSHealthComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

float UJTSHealthComponent::GetHealth() const
{
	return CurrentHealth;
}

float UJTSHealthComponent::GetMaxHealth() const
{
	return MaxHealth;
}

float UJTSHealthComponent::GetHealthNormalized() const
{
	return MaxHealth > KINDA_SMALL_NUMBER
		? FMath::Clamp(CurrentHealth / MaxHealth, 0.0f, 1.0f)
		: 0.0f;
}

bool UJTSHealthComponent::IsDead() const
{
	return bIsDead || CurrentHealth <= 0.0f;
}

void UJTSHealthComponent::SetInvulnerable(bool bEnabled)
{
	if (!CanModifyHealth()) return;
	bInvulnerable = bEnabled;
	if (AActor* const Owner = GetOwner()) Owner->ForceNetUpdate();
}

float UJTSHealthComponent::ApplyDamage(float Damage, AController* InstigatorController, AActor* DamageCauser, bool bBypassArmor)
{
	return ApplyDamageInternal(Damage, InstigatorController, DamageCauser, bBypassArmor, false);
}

float UJTSHealthComponent::ApplyUnblockableDamage(float Damage, AActor* DamageCauser)
{
	return ApplyDamageInternal(Damage, nullptr, DamageCauser, true, true);
}

float UJTSHealthComponent::ApplyDamageInternal(float Damage, AController* InstigatorController, AActor* DamageCauser,
	bool bBypassArmor, bool bUnblockable)
{
	if (!CanModifyHealth() || bInvulnerable || IsDead() || !FMath::IsFinite(Damage) || Damage <= 0.0f)
	{
		return 0.0f;
	}
	// An explicit target prerequisite also protects direct ability/execution damage, which can
	// enter the health component without going through AActor::TakeDamage.
	if (GetOwner() && GetOwner()->Implements<UJTSMeleeTarget>() && (IJTSMeleeTarget::Execute_BlocksAttackInitiation(GetOwner(),Cast<APawn>(DamageCauser))
		|| IJTSMeleeTarget::Execute_BlocksDamage(GetOwner(),Cast<APawn>(DamageCauser)))) return 0.f;

	const auto* Attacker = Cast<AJTSPlayerController>(InstigatorController);
	const auto* WildSource = Cast<AJTSPlanetSurfaceCreature>(DamageCauser);
	if (!Attacker && !InstigatorController && DamageCauser && !(WildSource && WildSource->MoonTactics()))
	{
		const auto* Pawn = Cast<APawn>(DamageCauser);
		Attacker = Cast<AJTSPlayerController>(Pawn ? Pawn->GetController() : DamageCauser->GetInstigatorController());
	}
	// Resolve the attacker's server-owned toggle here so melee, guns and abilities agree.
	// Player characters are excluded even while unpossessed (boarding/respawn).
	const bool bOneHitKill = Attacker && Attacker->IsDebugOneHitKillEnabled()
		&& GetOwner() && !GetOwner()->IsA<AJTSCharacter>();
	const auto* Status = GetOwner() ? GetOwner()->FindComponentByClass<UJTSStellarTargetComponent>() : nullptr;
	if (bOneHitKill)
	{
		Damage = CurrentHealth;
	}
	else
	{
		if (!bBypassArmor)
		{
			if (const auto* Creature = Cast<AJTSPlanetSurfaceCreature>(GetOwner()); Creature && Creature->MoonTactics())
				Damage *= Creature->MoonTactics()->Armor(DamageCauser, InstigatorController);
			// Only player attacks against creatures benefit. Mining, friendly fire,
			// environmental damage and scripted executions keep their own values.
			if (GetOwner() && GetOwner()->FindComponentByClass<UJTSExperienceRewardComponent>())
				if (const auto* Player = UJTSExperienceRewardComponent::ResolvePlayer(InstigatorController, DamageCauser))
					Damage *= 1.f + FJTSPlayerProgressionRules::GetAttackBonus(Player->GetProgressionLevel());
			Damage *= 1.f - FMath::Clamp(ArmorDamageReduction
				- (Status ? Status->GetArmorReduction() : 0.f), 0.f, .8f);
			// Proportional defense also applies to sub-one damage and rapid volleys.
			Damage *= 1.f - AbilityDefense;
		}
		if (!bUnblockable)
			if (auto* Support = GetOwner() ? GetOwner()->FindComponentByClass<UJTSStellarSupportComponent>() : nullptr)
				Damage = Support->AbsorbDamage(Damage, DamageCauser);
	}
	if (FinalDamageFilter.IsBound())
	{
		Damage = FinalDamageFilter.Execute(Damage);
		if (!FMath::IsFinite(Damage) || Damage <= 0.f) return 0.f;
	}
	const float PreviousHealth = CurrentHealth;
	CurrentHealth = FMath::Clamp(CurrentHealth - Damage, 0.0f, MaxHealth);
	const float AppliedDamage = PreviousHealth - CurrentHealth;
	if (AppliedDamage <= KINDA_SMALL_NUMBER)
	{
		return 0.0f;
	}

	const bool bReachedZero = CurrentHealth <= 0.0f;
	if (bReachedZero)
	{
		bIsDead = true;
	}

	BroadcastHealthChanged();
	OnDamaged.Broadcast(CurrentHealth, MaxHealth, AppliedDamage, DamageCauser);

	if (bReachedZero)
	{
		BroadcastDeathOnce(InstigatorController, DamageCauser);
	}

	return AppliedDamage;
}

float UJTSHealthComponent::Heal(float Amount)
{
	if (!CanModifyHealth() || IsDead() || !FMath::IsFinite(Amount) || Amount <= 0.0f)
	{
		return 0.0f;
	}

	const float PreviousHealth = CurrentHealth;
	CurrentHealth = FMath::Clamp(CurrentHealth + Amount, 0.0f, MaxHealth);
	const float HealedAmount = CurrentHealth - PreviousHealth;
	if (HealedAmount > KINDA_SMALL_NUMBER)
	{
		BroadcastHealthChanged();
	}

	return HealedAmount;
}

void UJTSHealthComponent::SetMaxHealth(float NewMaxHealth, bool bFillHealth)
{
	if (!CanModifyHealth() || !FMath::IsFinite(NewMaxHealth))
	{
		return;
	}

	const float PreviousMaxHealth = MaxHealth;
	const float PreviousHealth = CurrentHealth;
	MaxHealth = FMath::Max(0.0f, NewMaxHealth);
	if (bFillHealth && !bIsDead)
	{
		CurrentHealth = MaxHealth;
	}
	else
	{
		CurrentHealth = FMath::Clamp(CurrentHealth, 0.0f, MaxHealth);
	}

	if (CurrentHealth <= 0.0f)
	{
		bIsDead = true;
	}

	if (!FMath::IsNearlyEqual(PreviousMaxHealth, MaxHealth) || !FMath::IsNearlyEqual(PreviousHealth, CurrentHealth))
	{
		BroadcastHealthChanged();
	}
}

void UJTSHealthComponent::SetAbilityDefense(float Defense)
{
	if (CanModifyHealth() && FMath::IsFinite(Defense))
	{
		AbilityDefense = FMath::Clamp(Defense, 0.0f, FJTSPlayerProgressionRules::GetDefense(FJTSPlayerProgressionRules::MaximumAbilityRank));
	}
}

void UJTSHealthComponent::RestoreAuthoritativeHealth(float NewHealth)
{
	if (!CanModifyHealth() || !FMath::IsFinite(NewHealth))
	{
		return;
	}

	CurrentHealth = FMath::Clamp(NewHealth, 0.0f, MaxHealth);
	bIsDead = CurrentHealth <= 0.0f;
	bDeathBroadcasted = bIsDead;
	BroadcastHealthChanged();
}

void UJTSHealthComponent::BeginPlay()
{
	Super::BeginPlay();

	if (AActor* const Owner = GetOwner())
	{
		if (Owner->HasAuthority())
		{
			MaxHealth = FMath::Max(0.0f, MaxHealth);
			CurrentHealth = FMath::Clamp(CurrentHealth, 0.0f, MaxHealth);
			bIsDead = CurrentHealth <= 0.0f;
		}

		Owner->OnTakeAnyDamage.AddDynamic(this, &UJTSHealthComponent::HandleOwnerTakeAnyDamage);
	}
}

void UJTSHealthComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (AActor* const Owner = GetOwner())
	{
		Owner->OnTakeAnyDamage.RemoveDynamic(this, &UJTSHealthComponent::HandleOwnerTakeAnyDamage);
	}

	Super::EndPlay(EndPlayReason);
}

void UJTSHealthComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(UJTSHealthComponent, MaxHealth);
	DOREPLIFETIME(UJTSHealthComponent, CurrentHealth);
	DOREPLIFETIME(UJTSHealthComponent, bIsDead);
	DOREPLIFETIME(UJTSHealthComponent, bInvulnerable);
}

void UJTSHealthComponent::HandleOwnerTakeAnyDamage(
	AActor* DamagedActor,
	float Damage,
	const UDamageType* DamageType,
	AController* InstigatedBy,
	AActor* DamageCauser)
{
	(void)DamageType;

	if (DamagedActor == GetOwner())
	{
		ApplyDamage(Damage, InstigatedBy, DamageCauser);
	}
}

void UJTSHealthComponent::OnRep_MaxHealth()
{
	BroadcastHealthChanged();
}

void UJTSHealthComponent::OnRep_CurrentHealth()
{
	BroadcastHealthChanged();
	if (CurrentHealth <= 0.0f)
	{
		BroadcastDeathOnce(nullptr, nullptr);
	}
}

void UJTSHealthComponent::OnRep_IsDead()
{
	BroadcastHealthChanged();
	if (bIsDead)
	{
		BroadcastDeathOnce(nullptr, nullptr);
	}
}

bool UJTSHealthComponent::CanModifyHealth() const
{
	const AActor* const Owner = GetOwner();
	return Owner == nullptr || Owner->HasAuthority();
}

void UJTSHealthComponent::BroadcastHealthChanged()
{
	OnHealthChanged.Broadcast(CurrentHealth, MaxHealth);
}

void UJTSHealthComponent::BroadcastDeathOnce(AController* InstigatorController, AActor* DamageCauser)
{
	if (bDeathBroadcasted)
	{
		return;
	}

	bDeathBroadcasted = true;
	OnDeath.Broadcast(InstigatorController, DamageCauser);
}
