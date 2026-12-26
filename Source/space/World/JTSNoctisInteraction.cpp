#include "space/World/JTSNoctisInteraction.h"

#include "Components/BoxComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Controller.h"
#include "Net/UnrealNetwork.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Core/JTSGameState.h"
#include "space/Player/JTSCharacter.h"
#include "space/Systems/JTSExpeditionSubsystem.h"
#include "space/World/JTSNestBossEncounter.h"
#include "space/World/JTSNoctisComponent.h"

namespace
{
    FName NoctisBombKey(int32 Index) { return FName(*FString::Printf(TEXT("EMP%02d"), Index+1)); }

    UJTSExpeditionSubsystem* ExpeditionForTarget(AActor* Target)
    {
        auto* GI = Target->GetGameInstance();
        return GI ? GI->GetSubsystem<UJTSExpeditionSubsystem>() : nullptr;
    }

    bool LiveNoctisOperator(APawn* Pawn)
    {
        const auto* Player = Cast<AJTSCharacter>(Pawn);
        return IsValid(Player) && Player->IsPlayerControlled() && !Player->IsBoarded() &&
            !Player->IsWindCarried() && !Player->GetHealthComponent()->IsDead();
    }

    UBoxComponent* MakeNoctisTargetBox(AActor& Parent)
    {
        auto* Box = Parent.CreateDefaultSubobject<UBoxComponent>(TEXT("Target"));
        Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        Box->SetCollisionObjectType(ECC_WorldDynamic);
        Box->SetCollisionResponseToAllChannels(ECR_Ignore);
        Box->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);
        Box->SetCollisionResponseToChannel(ECC_Pawn,ECR_Overlap);
        Box->SetGenerateOverlapEvents(false);
        Parent.SetRootComponent(Box);
        return Box;
    }
}

AJTSNoctisInteraction::AJTSNoctisInteraction()
{
    bReplicates = true;
    TargetBox = MakeNoctisTargetBox(*this);
}

void AJTSNoctisInteraction::SizeTarget()
{
    TargetBox->SetBoxExtent(Extent);
}

void AJTSNoctisInteraction::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AJTSNoctisInteraction, Extent);
    DOREPLIFETIME(AJTSNoctisInteraction, PickupIndex);
    DOREPLIFETIME(AJTSNoctisInteraction, Encounter);
    DOREPLIFETIME(AJTSNoctisInteraction, bValve);
}

void AJTSNoctisInteraction::RefreshPickups(AJTSGameState* State)
{
    if (!State) return;
    const int32 Mask = State->Noctis.PickedMask;
    for (TActorIterator<AJTSNestBossEncounter> It(State->GetWorld()); It; ++It)
    {
        auto* Arena = It->FindComponentByClass<UJTSNoctisComponent>();
        if (!Arena || !Arena->IsConfigured()) continue;
        for (int32 Index = 0; Index < 10; ++Index)
            if (auto* Mesh = Arena->Fixture(NoctisBombKey(Index)))
            {
                const bool bTaken = (Mask & (1 << Index)) != 0;
                Mesh->SetActorHiddenInGame(bTaken);
                Mesh->SetActorEnableCollision(!bTaken);
            }
    }
}

void AJTSNoctisInteraction::Install(UJTSNoctisComponent* Arena)
{
    auto* Room = Cast<AJTSNestBossEncounter>(Arena->GetOwner());
    if (!Room || !Arena->IsConfigured()) return;
    auto* World = Room->GetWorld();
    RefreshPickups(World->GetGameState<AJTSGameState>());
    if (!Room->HasAuthority()) return;
    auto* Expedition = ExpeditionForTarget(Room);
    if (!Expedition) return;
    const auto& Snapshot = Expedition->GetSnapshot();
    const auto& Progress = Snapshot.Noctis;
    FActorSpawnParameters Params;
    Params.Owner = Room;
    Params.OverrideLevel = Room->GetLevel();
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

    auto AddUse = [&](FName Key, int32 Index, bool bWheel)
    {
        auto* Mesh = Arena->Fixture(Key);
        if (!Mesh) return;
        const FBox Local = Mesh->CalculateComponentsBoundingBoxInLocalSpace(true);
        if (!Local.IsValid) return;
        const FTransform Pose(Mesh->GetActorQuat(), Mesh->GetActorTransform().TransformPosition(Local.GetCenter()));
        auto* Target = World->SpawnActor<AJTSNoctisInteraction>(AJTSNoctisInteraction::StaticClass(), Pose, Params);
        if (!Target) return;
        Target->PickupIndex = Index;
        Target->bValve = bWheel;
        Target->Encounter = Room->EncounterId;
        Target->Extent = Local.GetExtent() * Mesh->GetActorScale3D().GetAbs() + FVector(2);
        Target->SizeTarget();
    };

    for (int32 Index = 0; Index < 10; ++Index)
        if (!(Progress.PickedMask & (1 << Index))) AddUse(NoctisBombKey(Index), Index, false);
    if (!Progress.bNoctisDrainValveTurned) AddUse(TEXT("Wheel"), INDEX_NONE, true);
    if (!Snapshot.ImportantItemIds.Contains(FJTSMineProgress::LogisticsChip())) AddUse(TEXT("Terminal"), INDEX_NONE, false);

    for (bool bLeft : {true, false})
    {
        if (bLeft ? Progress.bNoctisChainLeftBroken : Progress.bNoctisChainRightBroken) continue;
        auto* Fixture = Arena->Fixture(bLeft ? TEXT("Left") : TEXT("Right"));
        if (!Fixture) continue;
        if (auto* Chain = World->SpawnActor<AJTSNoctisChainTarget>(
            AJTSNoctisChainTarget::StaticClass(), Fixture->GetActorTransform(), Params))
            Chain->bLeft = bLeft;
    }
}

bool AJTSNoctisInteraction::CanInteract_Implementation(APawn* Pawn) const
{
    auto* State = GetWorld()->GetGameState<AJTSGameState>();
    if (!State || !LiveNoctisOperator(Pawn)) return false;
    if (PickupIndex != INDEX_NONE) return !(State->Noctis.PickedMask & (1 << PickupIndex));
    if (bValve) return !State->Noctis.bNoctisDrainValveTurned;
    return State->DefeatedEncounterIds.Contains(Encounter) && !State->HasImportantItem(FJTSMineProgress::LogisticsChip());
}

FText AJTSNoctisInteraction::GetInteractionPrompt_Implementation(APawn* Pawn) const
{
    if (PickupIndex != INDEX_NONE) return NSLOCTEXT("JTS","NoctisTake","N1 拾取 EMP 爆弹");
    if (bValve) return NSLOCTEXT("JTS","NoctisDrain","N2 占领后旋转手轮排水");
    return NSLOCTEXT("JTS","NoctisChip","N 签收物流芯片 · AUTH-N1");
}

void AJTSNoctisInteraction::Interact_Implementation(APawn* Pawn)
{
    if (!HasAuthority() || !CanInteract_Implementation(Pawn)) return;
    auto* Expedition = ExpeditionForTarget(this);
    if (!Expedition) return;
    auto& Data = Expedition->GetMutableSnapshot();
    if (PickupIndex != INDEX_NONE)
    {
        const int32 Bit = 1 << PickupIndex;
        auto* Bag = Pawn->FindComponentByClass<UJTSInventoryComponent>();
        if ((Data.Noctis.PickedMask & Bit) || !Bag || !Bag->TryAddItemById(EJTSItemId::NoctisEMP,1)) return;
        Data.Noctis.PickedMask |= Bit;
    }
    else if (bValve)
    {
        if (Data.Noctis.bNoctisDrainValveTurned || !Data.Mine.Plants.IsValidIndex(1) || !Data.Mine.Plants[1].Held()) return;
        Data.Noctis.bNoctisDrainValveTurned = true;
    }
    else
    {
        if (Data.DefeatedEncounterIds.Contains(Encounter) && Expedition->RecordImportantItem(FJTSMineProgress::LogisticsChip()))
            Destroy();
        return;
    }
    Expedition->SyncProgression();
    Expedition->RequestSave();
    Destroy();
}

AJTSNoctisChainTarget::AJTSNoctisChainTarget()
{
    bReplicates = true;
    MakeNoctisTargetBox(*this)->InitBoxExtent(FVector(42,42,46));
    // Both melee and ranged acquisition require a health component.
    CreateDefaultSubobject<UJTSHealthComponent>(TEXT("Health"));
}

float AJTSNoctisChainTarget::TakeDamage(float Damage, const FDamageEvent&, AController* InstigatorController, AActor*)
{
    if (!HasAuthority() || !(Damage > 0) || !InstigatorController || !LiveNoctisOperator(InstigatorController->GetPawn())) return 0;
    auto* Expedition = ExpeditionForTarget(this);
    if (!Expedition) return 0;
    auto& Data = Expedition->GetMutableSnapshot();
    if (!Data.Mine.Plants.IsValidIndex(2) || !Data.Mine.Plants[2].Held()) return 0;
    bool& Broken = bLeft ? Data.Noctis.bNoctisChainLeftBroken : Data.Noctis.bNoctisChainRightBroken;
    if (Broken) return 0;
    Broken = true;
    Expedition->SyncProgression();
    Expedition->RequestSave();
    Destroy();
    return Damage;
}
