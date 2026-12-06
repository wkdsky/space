#include "space/Components/JTSCharacterVitalsVisualComponent.h"

#include "Components/SkeletalMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "space/Components/JTSCharacterVitalsComponent.h"
#include "space/Player/JTSCharacter.h"

void UJTSCharacterVitalsVisualComponent::BeginPlay()
{
	Super::BeginPlay();
	if (GetNetMode() == NM_DedicatedServer) return;
	auto* Character = CastChecked<AJTSCharacter>(GetOwner());
	Character->GetVitalsComponent()->OnVitalsChanged.AddUObject(this, &ThisClass::ApplyFill);
	RefreshAttachment();
}

void UJTSCharacterVitalsVisualComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	CastChecked<AJTSCharacter>(GetOwner())->GetVitalsComponent()->OnVitalsChanged.RemoveAll(this);
	Super::EndPlay(Reason);
}

void UJTSCharacterVitalsVisualComponent::RefreshAttachment()
{
    if (GetNetMode() == NM_DedicatedServer) return;
    auto* Mesh = CastChecked<AJTSCharacter>(GetOwner())->GetMesh();
    const int32 Slot = Mesh->GetMaterialIndex(TEXT("M_JTS_RigBars"));
    RigBars = Slot != INDEX_NONE ? Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(Slot)) : nullptr;
    if (!RigBars && Slot != INDEX_NONE) RigBars = Mesh->CreateDynamicMaterialInstance(Slot);
    RefreshVisibility();
}

void UJTSCharacterVitalsVisualComponent::RefreshVisibility()
{
    const auto* Vitals = CastChecked<AJTSCharacter>(GetOwner())->GetVitalsComponent();
    ApplyFill(Vitals->GetSatiety(), Vitals->GetHydration());
}

void UJTSCharacterVitalsVisualComponent::ApplyFill(float Satiety, float Hydration)
{
    if (!RigBars) return;
    RigBars->SetScalarParameterValue(TEXT("HungerRatio"), FMath::Clamp(Satiety / 100.f, 0.f, 1.f));
    RigBars->SetScalarParameterValue(TEXT("HydrationRatio"), FMath::Clamp(Hydration / 100.f, 0.f, 1.f));
}
