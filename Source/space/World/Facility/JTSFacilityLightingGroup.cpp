#include "space/World/Facility/JTSFacilityLightingGroup.h"

#include "Components/LightComponent.h"
#include "Engine/Light.h"
#include "Engine/World.h"
#include "space/Components/JTSFacilityConditionComponent.h"
#include "space/Core/JTSGameState.h"

AJTSFacilityLightingGroup::AJTSFacilityLightingGroup()
{
    PrimaryActorTick.bCanEverTick = false;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
    Conditions = CreateDefaultSubobject<UJTSFacilityConditionComponent>(TEXT("Conditions"));
}

void AJTSFacilityLightingGroup::BeginPlay()
{
    Super::BeginPlay();
    GetWorld()->GameStateSetEvent.AddUObject(this, &ThisClass::BindGameState);
    BindGameState(GetWorld()->GetGameState());
}

void AJTSFacilityLightingGroup::EndPlay(EEndPlayReason::Type Reason)
{
    GetWorld()->GameStateSetEvent.RemoveAll(this);
    if (auto* State = GameState.Get()) State->OnExpeditionStateChanged.RemoveAll(this);
    Super::EndPlay(Reason);
}

void AJTSFacilityLightingGroup::BindGameState(AGameStateBase* NewState)
{
    if (auto* State = GameState.Get()) State->OnExpeditionStateChanged.RemoveAll(this);
    GameState = Cast<AJTSGameState>(NewState);
    if (auto* State = GameState.Get()) State->OnExpeditionStateChanged.AddUniqueDynamic(this, &ThisClass::RefreshLights);
    RefreshLights();
}

void AJTSFacilityLightingGroup::RefreshLights()
{
    const bool bPowered = Conditions->IsSatisfied();
    for (const auto& Light : Lights)
    {
        if (IsValid(Light)) Light->GetLightComponent()->SetVisibility(bPowered);
    }
}
