#include "space/World/JTSNoctisComponent.h"
#include "space/World/JTSNoctisInteraction.h"
#include "space/World/JTSNoctisAdds.h"
#include "space/World/JTSNestBossEncounter.h"
#include "space/World/Facility/JTSInteriorZone.h"
#include "space/Characters/JTSPlanetBoss.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Core/JTSGameState.h"
#include "space/Systems/JTSExpeditionSubsystem.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/Level.h"
#include "Engine/PrimaryAssetLabel.h"
#include "Engine/World.h"
#include "space/World/JTSNoctisRig.h"
#include "Sound/SoundBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "EngineUtils.h"
#include "space/Planets/Mars/JTSMineSettlement.h"

UJTSNoctisComponent::UJTSNoctisComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.bStartWithTickEnabled = false;
    PrimaryComponentTick.TickGroup = TG_PostPhysics;
    SetIsReplicatedByDefault(true);
}

AJTSNestBossEncounter* UJTSNoctisComponent::Room() const
{
    return CastChecked<AJTSNestBossEncounter>(GetOwner());
}

double UJTSNoctisComponent::Now() const
{
    const auto* State = GetWorld()->GetGameState();
    return State ? State->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
}

FTransform UJTSNoctisComponent::ArenaFrame() const
{
    return FTransform(GetOwner()->GetActorQuat(), GetOwner()->GetActorLocation());
}

AActor* UJTSNoctisComponent::Fixture(FName Id) const
{
    return Fixtures.FindRef(Id).Get();
}

AActor* UJTSNoctisComponent::Anvil(int32 Index) const
{
    return Fixture(Index ? TEXT("West") : TEXT("East"));
}

bool UJTSNoctisComponent::Bind()
{
    // Resolve authored role tags once on each peer. Editor labels are stripped in cooked builds.
    FString Path;
    for (const FName& Tag : GetOwner()->Tags)
    {
        FString Key = Tag.ToString();
        if (Key.RemoveFromStart(TEXT("N.Load="))) { Path = Key; break; }
    }
    if (Path.IsEmpty()) return false;
    auto* Label = Cast<UPrimaryAssetLabel>(FSoftObjectPath(Path).TryLoad());
    if (!ensure(Label && Label->ExplicitAssets.Num() == 27 && Label->ExplicitBlueprints.Num() == 6)) return false;
    // Runtime label order: eight room materials, tool steel, adult / young /
    // mantis rigs, then spatial cues in NoctisPose::ESound order.
    for (const auto& Asset : Label->ExplicitAssets)
    {
        UObject* Resource = Asset.LoadSynchronous();
        if (auto* Mat = Cast<UMaterialInterface>(Resource)) Palette.Add(Mat);
        else if (auto* Skin = Cast<USkeletalMesh>(Resource)) Skins.Add(Skin);
        else if (auto* Cue = Cast<USoundBase>(Resource)) Foley.Add(Cue);
    }
    if (!ensure(Palette.Num()==9 && Skins.Num()==3 && Foley.Num()==15)) return false;
    Performance=MakeShared<FNoctisPerformance>();
    if (GetOwner()->HasAuthority())
        for (const auto& Asset : Label->ExplicitBlueprints)
        {
            auto* Type = Asset.LoadSynchronous();
            if (!ensure(Type && Type->IsChildOf(AActor::StaticClass()))) return false;
            Recipes.Add(Type);
        }
    for (AActor* Prop : GetOwner()->GetLevel()->Actors)
    {
        if (!IsValid(Prop)) continue;
        for (const FName& Tag : Prop->Tags)
        {
            FString Key = Tag.ToString();
            if (!Key.RemoveFromStart(TEXT("N.Bind."))) continue;
            const FName Role(*Key);
            if (!ensure(!Fixtures.Contains(Role))) return false;
            Fixtures.Add(Role, Prop);
            Rest.Add(Role, Prop->GetActorTransform().GetRelativeTransform(ArenaFrame()));
        }
    }
    return ensure(Fixtures.Num() == 38);
}

void UJTSNoctisComponent::BeginPlay()
{
    Super::BeginPlay();
    bConfigured = Bind();
    if (!bConfigured) return;
    AJTSNoctisInteraction::Install(this);
    auto Dynamic = [this](FName Id, FName Slot) -> UMaterialInstanceDynamic*
    {
        AActor* Prop = Fixture(Id);
        auto* Part = Prop ? Cast<UStaticMeshComponent>(Prop->GetRootComponent()) : nullptr;
        return Part ? Part->CreateDynamicMaterialInstance(Part->GetMaterialIndex(Slot)) : nullptr;
    };
    Rail = Dynamic(TEXT("Rail"), TEXT("NM2_Arc"));
    Water = Dynamic(TEXT("Water"), TEXT("NM2_Water"));
    GetWorld()->GetTimerManager().SetTimer(RefreshTimer, this, &ThisClass::Refresh, .1f, true, .01f);
}

void UJTSNoctisComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    GetWorld()->GetTimerManager().ClearTimer(RefreshTimer);
    Super::EndPlay(Reason);
}

TArray<APawn*> UJTSNoctisComponent::Living() const
{
    TArray<APawn*> Players;
    const auto* Zone = Room()->TriggerRoom.Get();
    if (!IsValid(Zone)) return Players;
    for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
    {
        APawn* Pawn = It->Get() ? It->Get()->GetPawn() : nullptr;
        if (UJTSBossCombatComponent::IsLivingParticipant(Pawn) && Zone->Contains(Pawn->GetActorLocation()))
            Players.Add(Pawn);
    }
    return Players;
}

void UJTSNoctisComponent::Start()
{
    if (!bConfigured || !GetOwner()->HasAuthority()) return;
    const auto& Data = GetWorld()->GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>()->GetSnapshot();
    bDry = Data.Noctis.bNoctisDrainValveTurned;
    bFurnaceReady = Data.Noctis.bNoctisChainLeftBroken && Data.Noctis.bNoctisChainRightBroken;
    bNorthSealed = Data.Mine.Plants.IsValidIndex(3)
        ? Data.Mine.Plants[3].Held() || Data.Mine.Plants[3].Restart > 0 : Data.Noctis.bNorthSealed;
    int32 Players = 0;
    for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
        if (It->Get() && It->Get()->GetPawn()) ++Players;
    TArray<AActor*> Air, Ground;
    for (int32 I = 1; I <= 4; ++I)
    {
        Air.Add(Fixture(FName(*FString::Printf(TEXT("Air%d"), I))));
        Ground.Add(Fixture(FName(*FString::Printf(TEXT("Ground%d"), I))));
    }
    StartBattle(Players);
    Room()->Adds->Start(Players, bNorthSealed, Recipes, Fixture(TEXT("North")), Air, Ground);
    ActionChanged();
}

void UJTSNoctisComponent::ClearAdds()
{
    Room()->Adds->Stop();
}

void UJTSNoctisComponent::Stop(bool bVictory)
{
    ClearAdds();
    bDropped = bVictory && Committed();
    Action = ENocAction::Idle;
    ++ActionId;
    ActionChanged();
    GetOwner()->ForceNetUpdate();
    if (bVictory)
    {
        auto* Expedition = GetWorld()->GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>();
        for (TActorIterator<AJTSMineSettlement> It(GetWorld()); It; ++It)
            if (It->FinalBoss == Room()->EncounterId) It->StopFoundryWaves();
        Expedition->RequestSave();
    }
    Refresh();
}

bool UJTSNoctisComponent::CanThrow() const
{
    return bConfigured && Action != ENocAction::Idle && Action != ENocAction::Wake && !Committed()
        && IsValid(Room()->ActiveBoss);
}

void UJTSNoctisComponent::Detonate(APawn* Sender, FVector Landing)
{
    if (!GetOwner()->HasAuthority() || !CanThrow() || !Room()->TriggerRoom->Contains(Landing)) return;
    Pulse(Landing);
    if (ArenaFrame().InverseTransformPosition(Landing).SizeSquared2D() <= 800.*800.) EMPHit(Sender);
    else Room()->Adds->EMP(Landing);
}

void UJTSNoctisComponent::Slide(FName Role, FVector Offset)
{
    auto* Part = Fixture(Role);
    if (!Part) return;
    const FVector Point = ArenaFrame().TransformPosition(Rest.FindChecked(Role).GetLocation() + Offset);
    if (!Part->GetActorLocation().Equals(Point, .01))
        Part->SetActorLocation(Point, false, nullptr, ETeleportType::TeleportPhysics);
}

void UJTSNoctisComponent::Paint(FName Role, FName Slot, int32 Index)
{
    auto* Prop = Fixture(Role);
    auto* Part = Prop ? Cast<UStaticMeshComponent>(Prop->GetRootComponent()) : nullptr;
    if (Part && Part->GetMaterialByName(Slot) != Palette[Index].Get())
        Part->SetMaterialByName(Slot, Palette[Index]);
}

void UJTSNoctisComponent::Refresh()
{
    const auto* State = GetWorld()->GetGameState<AJTSGameState>();
    if (!State) return;
    if (GetOwner()->HasAuthority())
    {
        bool bFound = false;
        for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
        {
            APawn* Pawn = It->Get() ? It->Get()->GetPawn() : nullptr;
            if (!UJTSBossCombatComponent::IsLivingParticipant(Pawn)) continue;
            const auto* Bag = Pawn->FindComponentByClass<UJTSInventoryComponent>();
            if (Bag && Bag->GetItemCount(EJTSItemId::NoctisEMP) > 0) { bFound = true; break; }
        }
        bHasEMP = bFound;
    }
    const auto& N = State->Noctis;
    const bool bIdle = Action == ENocAction::Idle;
    const bool bDrained = bIdle ? N.bNoctisDrainValveTurned : bDry;
    const int32 Chains = int32(N.bNoctisChainLeftBroken) | (int32(N.bNoctisChainRightBroken) << 1);
    const bool bWon = State->DefeatedEncounterIds.Contains(Room()->EncounterId);
    const bool bSigned = State->HasImportantItem(FJTSMineProgress::LogisticsChip());
    const FName Slot(TEXT("NM2_State"));
    Paint(TEXT("Plate1"), Slot, bHasEMP ? 3 : 1);
    Paint(TEXT("Plate2"), Slot, N.bNoctisDrainValveTurned ? 3 : 1);
    Paint(TEXT("Plate3"), Slot, Chains == 3 ? 3 : Chains ? 2 : 1);
    Paint(TEXT("Plate4"), Slot, N.bNorthSealed ? 3 : 1);
    Paint(TEXT("Terminal"), Slot, bWon && !bSigned ? 3 : 1);
    Paint(TEXT("Line"), Slot, N.bNorthSealed ? 4 : 5);
    Paint(TEXT("Line"), TEXT("NM2_White"), N.bNorthSealed ? 3 : 6);
    Paint(TEXT("Valve"), TEXT("NM2_Beacon"), N.bNoctisDrainValveTurned ? 3 : 4);
    if (auto* Pool = Fixture(TEXT("Water"))) Pool->SetActorHiddenInGame(bDrained);
    if (Rail) Rail->SetScalarParameterValue(TEXT("Rest"), bDrained ? .02f : 1.95f);
    if (auto* Wheel = Fixture(TEXT("Wheel")))
    {
        const float Next = N.bNoctisDrainValveTurned ? FMath::Min(135.f, WheelAngle + 18.f) : 0.f;
        if (Next != WheelAngle)
        {
            WheelAngle = Next;
            Wheel->SetActorRotation(ArenaFrame().GetRotation() * Rest.FindChecked(TEXT("Wheel")).GetRotation()
                * FQuat(FVector::RightVector, FMath::DegreesToRadians(WheelAngle)));
        }
    }
    for (int32 I = 0; I < 2; ++I)
        if (auto* Chain = Fixture(I ? TEXT("Right") : TEXT("Left")))
        {
            const bool bBroken = !!(Chains & (1 << I));
            if (bBroken && PreviousChains >= 0 && !(PreviousChains & (1 << I))) Burst(Chain->GetActorLocation(), 1);
            Chain->SetActorHiddenInGame(bBroken);
            Chain->SetActorEnableCollision(!bBroken);
        }
    PreviousChains = Chains;
    const auto* Adds = Room()->Adds.Get();
    const bool bFlash = Adds->bNorthWarning && FMath::Fmod(Now(), .4) < .22;
    Paint(TEXT("Alarm"), TEXT("NM2_Beacon"), bFlash ? 4 : 1);
    Paint(TEXT("Alarm"), TEXT("NM2_Signal"), Adds->bNorthWarning ? 1 : ((bIdle ? N.bNorthSealed : bNorthSealed) ? 3 : 7));
    Slide(TEXT("Gate"), FVector(0,0, Adds->bNorthOpen ? 540 : 0));
}

void UJTSNoctisComponent::ActionChanged()
{
    if (!bConfigured) return;
    if (Action == ENocAction::Idle)
    {
        Sparks.Reset();
        Slide(TEXT("Gate"), FVector::ZeroVector);
        if (Rail) Rail->SetScalarParameterValue(TEXT("Discharge"), 0);
        if (Water) Water->SetVectorParameterValue(TEXT("PoolTint"), FLinearColor(.025f,.106f,.134f));
    }
    SetComponentTickEnabled(true);
}

void UJTSNoctisComponent::TickComponent(float Dt, ELevelTick Type, FActorComponentTickFunction* Tick)
{
    Super::TickComponent(Dt, Type, Tick);
    if (!bConfigured) return;
    if (GetOwner()->HasAuthority() && Action != ENocAction::Idle)
    {
        StepBattle();
        using M = ENocAction;
        if (Action != M::Idle && !Committed())
        {
            const bool bPause = (Action == M::Flood && ActionEnd - Now() <= 2.8) ||
                Action == M::Current || Action == M::Wave || Action == M::Double || Action == M::Second;
            Room()->Adds->Step(Dt, Phase, bPause, Living());
        }
    }
    const double Clock = Now();
    PoseMachine(Clock);
    if (GetNetMode()!=NM_DedicatedServer) PoseAnimals(Clock);
    Draw(Clock);
    if (Action == ENocAction::Idle && Sparks.IsEmpty() && Performance->Animals.IsEmpty()) SetComponentTickEnabled(false);
}

void UJTSNoctisComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UJTSNoctisComponent, Action);
    DOREPLIFETIME(UJTSNoctisComponent, Phase);
    DOREPLIFETIME(UJTSNoctisComponent, ActionId);
    DOREPLIFETIME(UJTSNoctisComponent, ActionStart);
    DOREPLIFETIME(UJTSNoctisComponent, ActionEnd);
    DOREPLIFETIME(UJTSNoctisComponent, TrackTime);
    DOREPLIFETIME(UJTSNoctisComponent, SweepStart);
    DOREPLIFETIME(UJTSNoctisComponent, Focus);
    DOREPLIFETIME(UJTSNoctisComponent, bDry);
    DOREPLIFETIME(UJTSNoctisComponent, bFurnaceReady);
    DOREPLIFETIME(UJTSNoctisComponent, bNorthSealed);
    DOREPLIFETIME(UJTSNoctisComponent, bHasEMP);
    DOREPLIFETIME(UJTSNoctisComponent, bDropped);
}
