#include "space/Components/JTSCharacterVitalsComponent.h"

#include "Engine/World.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Player/JTSCharacter.h"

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
}

float UJTSCharacterVitalsComponent::GetHealthCapacityMultiplier() const
{
	if (Satiety >= 60.0f) return 1.0f;
	if (Satiety >= 30.0f) return 0.8f;
	return 0.5f;
}

bool UJTSCharacterVitalsComponent::CanConsumeSupply(EJTSItemId ItemId) const
{
	const auto* Character = Cast<AJTSCharacter>(GetOwner());
	return Character && !Character->IsBoarded() && !Character->IsWindCarried()
		&& !Character->GetHealthComponent()->IsDead()
		&& ((ItemId == EJTSItemId::Food && Satiety < 100.0f)
			|| (ItemId == EJTSItemId::Water && Hydration < 100.0f));
}

bool UJTSCharacterVitalsComponent::TryConsumeSupply(EJTSItemId ItemId)
{
	if (!GetOwner()->HasAuthority() || !CanConsumeSupply(ItemId)) return false;
	RestoreVitals(Satiety + (ItemId == EJTSItemId::Food ? 35.0f : 0.0f),
		Hydration + (ItemId == EJTSItemId::Water ? 40.0f : 0.0f));
	return true;
}

bool UJTSCharacterVitalsComponent::TryConsumeHeldSupply()
{
	auto* Character = Cast<AJTSCharacter>(GetOwner());
	if (!Character || !Character->HasAuthority()) return false;
	auto* Inventory = Character->GetInventoryComponent();
	const EJTSItemId HeldItem = Inventory->GetActiveItemId();
	return CanConsumeSupply(HeldItem) && Inventory->TryConsumeActiveItem(HeldItem, 1) && TryConsumeSupply(HeldItem);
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
	Satiety = NewSatiety;
	Hydration = NewHydration;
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
	if (Hydration >= 25.0f && Health->GetHealth() < Health->GetMaxHealth())
	{
		const float EligibleTime = FMath::Max(0.0, Now - FMath::Max(PreviousUpdate, LastDamageTime + OutOfCombatRegenDelay));
		Health->Heal(EligibleTime * MaxRegenPerSecond * Hydration / 100.0f);
	}
}
