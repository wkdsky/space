#include "space/Planets/Mars/JTSHubStatusPillar.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "space/Core/JTSGameState.h"

AJTSHubStatusPillar::AJTSHubStatusPillar()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
    Body=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
    Body->SetupAttachment(GetRootComponent());
    Body->SetCollisionProfileName(TEXT("BlockAll"));

    auto AddLamps=[this](TArray<TObjectPtr<UStaticMeshComponent>>& Lamps, const TCHAR* Prefix, int32 Count)
    {
        for (int32 Index=0; Index<Count; ++Index)
        {
            auto* Lamp=CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("%s%d"),Prefix,Index+1));
            Lamp->SetupAttachment(GetRootComponent());
            Lamp->SetCollisionProfileName(TEXT("NoCollision"));
            Lamps.Add(Lamp);
        }
    };
    AddLamps(WingLamps,TEXT("WingLamp"),4);
    AddLamps(PermitLamps,TEXT("PermitLamp"),3);
}

void AJTSHubStatusPillar::BeginPlay()
{
    Super::BeginPlay();
    BindGameState();
    if (!BoundState.IsValid())
        GetWorldTimerManager().SetTimer(BindTimer,this,&ThisClass::BindGameState,.25f,true);
}

void AJTSHubStatusPillar::BindGameState()
{
    auto* State=GetWorld()->GetGameState<AJTSGameState>();
    if (!State) return;
    BoundState=State;
    State->OnExpeditionStateChanged.AddUniqueDynamic(this,&ThisClass::Refresh);
    GetWorldTimerManager().ClearTimer(BindTimer);
    Refresh();
}

void AJTSHubStatusPillar::Refresh()
{
    const auto* State=BoundState.Get();
    if (!State) return;
    for (int32 Index=0; Index<WingLamps.Num(); ++Index)
    {
        UMaterialInterface* Material=IdleMaterial;
        if (WingFlags.IsValidIndex(Index))
        {
            const auto& Flags=WingFlags[Index];
            if (State->FacilityFlagIds.Contains(Flags.RestartedFlag)) Material=ReadyMaterial;
            else if (State->FacilityFlagIds.Contains(Flags.RestartingFlag)) Material=RestartingMaterial;
            else if (State->FacilityFlagIds.Contains(Flags.PreheatedFlag)) Material=PreheatedMaterial;
        }
        if (Material) WingLamps[Index]->SetMaterial(0,Material);
    }
    TSet<FName> Earned;
    for (FName Id:CredentialIds)
        if (State->HasImportantItem(Id)) Earned.Add(Id);
    for (int32 Index=0; Index<PermitLamps.Num(); ++Index)
        if (auto* Material=Index<Earned.Num()?ReadyMaterial.Get():MissingPermitMaterial.Get())
            PermitLamps[Index]->SetMaterial(0,Material);
}

void AJTSHubStatusPillar::EndPlay(EEndPlayReason::Type Reason)
{
    if (auto* State=BoundState.Get()) State->OnExpeditionStateChanged.RemoveDynamic(this,&ThisClass::Refresh);
    if (auto* World=GetWorld()) World->GetTimerManager().ClearTimer(BindTimer);
    Super::EndPlay(Reason);
}
