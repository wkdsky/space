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

void UJTSCharacterVitalsComponent::HandleDamage(float, float, float, AActor*)
{
	LastDamageTime = GetWorld()->GetTimeSeconds();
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
	}
	if (!IsThirsty() && Health->GetHealth() < Health->GetMaxHealth())
	{
		const float EligibleTime = FMath::Max(0.0, Now - FMath::Max(PreviousUpdate, LastDamageTime + OutOfCombatRegenDelay));
		Health->Heal(EligibleTime * MaxRegenPerSecond * Hydration / 100.0f);
	}
}
