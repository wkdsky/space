#include "space/Components/JTSCharacterVitalsComponent.h"

#include "Engine/World.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Player/JTSCharacter.h"
#include "space/Items/JTSBiologicalYield.h"

UJTSCharacterVitalsComponent::UJTSCharacterVitalsComponent()
{
	SetIsReplicatedByDefault(true);
}

void UJTSCharacterVitalsComponent::BeginPlay()
{
	Super::BeginPlay();
	if (auto* Character = Cast<AJTSCharacter>(GetOwner()); Character && Character->HasAuthority())
	{
		Character->GetHealthComponent()->OnDamaged.AddDynamic(this, &ThisClass::HandleDamage);
		LastUpdateTime = GetWorld()->GetTimeSeconds();
		GetWorld()->GetTimerManager().SetTimer(VitalsTimer, this, &ThisClass::UpdateVitals, 0.25f, true);
	}
}

void UJTSCharacterVitalsComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (auto* Character = Cast<AJTSCharacter>(GetOwner()))
	{
		if (auto* Health = Character->GetHealthComponent(); IsValid(Health))
			Health->OnDamaged.RemoveDynamic(this, &ThisClass::HandleDamage);
	}
	if (UWorld* World = GetWorld(); World && VitalsTimer.IsValid())
		World->GetTimerManager().ClearTimer(VitalsTimer);
	Super::EndPlay(Reason);
}

void UJTSCharacterVitalsComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UJTSCharacterVitalsComponent, Satiety);
	DOREPLIFETIME(UJTSCharacterVitalsComponent, Hydration);
	DOREPLIFETIME_CONDITION(UJTSCharacterVitalsComponent, NauseaSeverity, COND_OwnerOnly);
}

float UJTSCharacterVitalsComponent::GetHealthCapacityMultiplier() const
{
	const float SatietyCapacity = !IsHungry() ? 1.f : (Satiety >= 30.f ? .8f : .5f);
	return SatietyCapacity * (1.f - GetNauseaPenalty());
}

float UJTSCharacterVitalsComponent::GetNauseaPenalty() const
{
	return NauseaSeverity == 0 ? 0.f : (NauseaSeverity == 1 ? .15f : .20f);
}

void UJTSCharacterVitalsComponent::SetNauseaSeverity(uint8 Severity)
{
	auto* Character = Cast<AJTSCharacter>(GetOwner());
	if (!Character || !Character->HasAuthority()) return;
	Severity = FMath::Min<uint8>(Severity, 2);
	if (NauseaSeverity == Severity) return;
	NauseaSeverity = Severity;
	Character->RefreshVitalsHealthCapacity();
	Character->ForceNetUpdate();
	OnRep_Vitals();
}

bool UJTSCharacterVitalsComponent::CanConsumeSupply(EJTSItemId ItemId) const
{
	const auto* Character = Cast<AJTSCharacter>(GetOwner());
	return Character && !Character->IsBoarded() && !Character->IsWindCarried()
		&& !Character->GetHealthComponent()->IsDead()
		&& ((ItemId == EJTSItemId::Food && (Satiety < 100.f || NauseaSeverity > 0))
			|| (ItemId == EJTSItemId::Water && (Hydration < 100.f || NauseaSeverity > 0))
			|| (ItemId == EJTSItemId::MoonAntCorpse && (Satiety < 100.f || Hydration < 100.f)));
}

bool UJTSCharacterVitalsComponent::TryConsumeSupply(EJTSItemId ItemId, EJTSCreatureLifeStage Stage)
{
	if (!GetOwner()->HasAuthority() || !CanConsumeSupply(ItemId)) return false;
	if (ItemId == EJTSItemId::MoonAntCorpse)
	{
		const auto Yield = FJTSBiologicalYield::ForCorpse(Stage);
		RestoreVitals(Satiety + .5f * Yield.Food * FJTSBiologicalYield::SatietyPerFood,
			Hydration + .5f * Yield.Water * FJTSBiologicalYield::HydrationPerWater);
		SetNauseaSeverity(NauseaSeverity + 1);
		return true;
	}
	SetNauseaSeverity(0);
	RestoreVitals(Satiety + (ItemId == EJTSItemId::Food ? FJTSBiologicalYield::SatietyPerFood : 0.f),
		Hydration + (ItemId == EJTSItemId::Water ? FJTSBiologicalYield::HydrationPerWater : 0.f));
	return true;
}

bool UJTSCharacterVitalsComponent::TryConsumeHeldSupply()
{
	auto* Character = Cast<AJTSCharacter>(GetOwner());
	if (!Character || !Character->HasAuthority()) return false;
	auto* Inventory = Character->GetInventoryComponent();
	const FJTSItemInstance Item = Inventory->GetActiveItem();
	return CanConsumeSupply(Item.ItemId) && Inventory->TryConsumeActiveItem(Item.ItemId, 1)
		&& TryConsumeSupply(Item.ItemId, Item.CreatureLifeStage);
}

void UJTSCharacterVitalsComponent::RestoreVitals(float SavedSatiety, float SavedHydration)
{
	auto* Character = Cast<AJTSCharacter>(GetOwner());
	if (!Character || !Character->HasAuthority()
		|| !FMath::IsFinite(SavedSatiety) || !FMath::IsFinite(SavedHydration)) return;

	const float PreviousCapacity = GetHealthCapacityMultiplier();
	const float NewSatiety = FMath::Clamp(SavedSatiety, 0.0f, 100.0f);
	const float NewHydration = FMath::Clamp(SavedHydration, 0.0f, 100.0f);
	if (Satiety == NewSatiety && Hydration == NewHydration) return;
	const bool bWasHungry = IsHungry();
	Satiety = NewSatiety;
	Hydration = NewHydration;
	if (!bWasHungry && IsHungry()) NauseaSeverity = 0;
	if (PreviousCapacity != GetHealthCapacityMultiplier()) Character->RefreshVitalsHealthCapacity();
	OnRep_Vitals();
}

void UJTSCharacterVitalsComponent::Refill()
{
	RestoreVitals(100.0f, 100.0f);
}

void UJTSCharacterVitalsComponent::OnRep_Vitals()
{
	OnVitalsChanged.Broadcast(Satiety, Hydration);
}

void UJTSCharacterVitalsComponent::HandleDamage(float, float MaxHealth, float Damage, AActor*)
{
	LastDamageTime = GetWorld()->GetTimeSeconds();
	if (MaxHealth > 0.f && GetOwner()->GetNetOwningPlayer())
	{
		ClientPlayDamagePulse(Damage / MaxHealth);
	}
}

void UJTSCharacterVitalsComponent::ClientPlayDamagePulse_Implementation(float FractionLost)
{
	LocalHitStartStrength = GetLocalDamagePulse();
	LocalHitStart = GetWorld()->GetTimeSeconds();
	const float HitStrength = FMath::Lerp(.36f, 1.f, FMath::Clamp(FractionLost / .35f, 0.f, 1.f));
	LocalHitPeak = FMath::Min(1.f, HitStrength + LocalHitStartStrength * .65f);
}

float UJTSCharacterVitalsComponent::GetLocalDamagePulse() const
{
	constexpr float AttackTime = .075f;
	constexpr float ReleaseEnd = .67f;
	const float Age = GetWorld()->GetTimeSeconds() - LocalHitStart;
	if (Age < AttackTime)
	{
		return FMath::Lerp(LocalHitStartStrength, LocalHitPeak, FMath::SmoothStep(0.f, AttackTime, Age));
	}
	return LocalHitPeak * (1.f - FMath::SmoothStep(AttackTime, ReleaseEnd, Age));
}

void UJTSCharacterVitalsComponent::UpdateVitals()
{
	auto* Character = CastChecked<AJTSCharacter>(GetOwner());
	auto* Health = Character->GetHealthComponent();
	const double Now = GetWorld()->GetTimeSeconds();
	const double PreviousUpdate = LastUpdateTime;
	LastUpdateTime = Now;
	if (Health->IsDead()) return;

	if (!Character->IsBoarded())
	{
		const float Elapsed = Now - PreviousUpdate;
		const bool bSprinting = Character->IsActivelySprinting();
		RestoreVitals(Satiety - Elapsed * SatietyDrainPerSecond * (bSprinting ? SprintSatietyMultiplier : 1.0f),
			Hydration - Elapsed * HydrationDrainPerSecond * (bSprinting ? SprintHydrationMultiplier : 1.0f));

		// Wait for a whole serving's deficit so passive drain cannot spend a stack in seconds.
		auto* Inventory = Character->GetInventoryComponent();
		const auto TopUp = [&](EJTSItemId Supply, float Value, float Serving)
		{
			if (100.f - Value < Serving || !Inventory || !CanConsumeSupply(Supply)) return;
			// A timer crossing the threshold by a fraction of a point still costs one unit.
			const int32 Needed = FMath::CeilToInt((100.f - Value - .1f) / Serving);
			const int32 Count = FMath::Min(Inventory->GetItemCount(Supply), Needed);
			if (Count <= 0 || !Inventory->TryRemoveItem(Supply, Count)) return;
			SetNauseaSeverity(0);
			const float Restored = Count == Needed ? 100.f : Value + Count * Serving;
			RestoreVitals(Supply == EJTSItemId::Food ? Restored : Satiety, Supply == EJTSItemId::Water ? Restored : Hydration);
		};
		TopUp(EJTSItemId::Food, Satiety, FJTSBiologicalYield::SatietyPerFood);
		TopUp(EJTSItemId::Water, Hydration, FJTSBiologicalYield::HydrationPerWater);
	}
	if (!IsThirsty() && Health->GetHealth() < Health->GetMaxHealth())
	{
		const float EligibleTime = FMath::Max(0.0, Now - FMath::Max(PreviousUpdate, LastDamageTime + OutOfCombatRegenDelay));
		Health->Heal(EligibleTime * MaxRegenPerSecond * Hydration / 100.0f);
	}
}
