#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/GameInstance.h"
#include "Engine/TriggerBox.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/WorldSettings.h"
#include "Materials/Material.h"
#include "space/Characters/JTSPlanetBoss.h"
#include "space/Components/JTSBossPhaseComponent.h"
#include "space/Components/JTSFacilityConditionComponent.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Core/JTSGameState.h"
#include "space/Interaction/InteractionComponent.h"
#include "space/Items/JTSExpeditionKeyPickup.h"
#include "space/Items/JTSItemDefinitionLibrary.h"
#include "space/Items/JTSPortableCredentialDock.h"
#include "space/Items/JTSWorldPickupActor.h"
#include "space/Player/JTSCharacter.h"
#include "space/Systems/JTSExpeditionSubsystem.h"
#include "space/World/Facility/JTSControlTerminal.h"
#include "space/World/Facility/JTSFacilityController.h"
#include "space/Planets/Mars/JTSHubStatusPillar.h"
#include "space/World/JTSPlanetAnchor.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMarsV2CoreMechanics, "JTS.Mars.V2CoreMechanics",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSMarsV2CoreMechanics::RunTest(const FString&)
{
    auto* Game=NewObject<UGameInstance>(GEngine);
    Game->InitializeStandalone();
    auto* World=Game->GetWorld();
    FURL URL;
    URL.AddOption(TEXT("game=/Script/space.JTSGameplayGameModeBase"));
    TestTrue(TEXT("Uses the gameplay GameMode for key pickup"),World->SetGameMode(URL));
    World->InitializeActorsForPlay(URL);
    auto* State=World->GetGameState<AJTSGameState>();
    if (!State)
    {
        State=World->SpawnActor<AJTSGameState>();
        World->SetGameState(State);
    }
    auto* Expedition=Game->GetSubsystem<UJTSExpeditionSubsystem>();

    const FVector Site(8000,9000,10000);
    auto* Player=World->SpawnActor<AJTSCharacter>(Site+FVector(0,-125,0),FRotator::ZeroRotator);
    auto* Partner=World->SpawnActor<AJTSCharacter>(Site+FVector(0,125,0),FRotator::ZeroRotator);
    auto* Inventory=Player->GetInventoryComponent();
    auto* Interaction=Player->FindComponentByClass<UInteractionComponent>();
    auto* PartnerInteraction=Partner->FindComponentByClass<UInteractionComponent>();
    auto* Facility=World->SpawnActor<AJTSFacilityController>(Site,FRotator::ZeroRotator);
    Facility->RequiredHeldItem=EJTSItemId::CombinerCoreModule;
    Facility->CompletedFlag=TEXT("SectorCompleted");
    Facility->SyncingFlag=TEXT("SectorSyncing");
    Facility->SyncingSeconds=10.f;
    Facility->LockedPrompt=FText::FromString(TEXT("待检修"));
    Facility->HeldItemActionPrompt=FText::FromString(TEXT("[E] 更换核心组件"));
    {
        FJTSFacilityRequirement UnreadDiagnosis;
        UnreadDiagnosis.Id=TEXT("UnreadDiagnosisFlag");
        Facility->Conditions->Requirements.Add(UnreadDiagnosis);
    }
    auto* Cable=World->SpawnActor<AActor>();
    Facility->PoweredActors.Add(Cable);

    auto* Terminal=World->SpawnActor<AJTSControlTerminal>(Site,FRotator::ZeroRotator);
    Terminal->PreheatedFlag=TEXT("WingPreheated");
    Terminal->RestartingFlag=TEXT("WingRestarting");
    Terminal->RestartedFlag=TEXT("WingRestarted");
    Terminal->CredentialId=TEXT("WingBadge");
    Terminal->TrackingLabel=FText::FromString(TEXT("B1"));
    Terminal->ReadSeconds=8.f;
    auto* Dock=World->SpawnActor<AJTSPortableCredentialDock>();
    const FName AccessPermit(TEXT("StationPermit"));
    Dock->ScannablePermitIds={AccessPermit,Terminal->CredentialId};

    auto* Pillar=World->SpawnActor<AJTSHubStatusPillar>();
    Pillar->WingFlags={{Terminal->PreheatedFlag,Terminal->RestartingFlag,Terminal->RestartedFlag}};
    Pillar->CredentialIds={Terminal->CredentialId,AccessPermit};
    Pillar->IdleMaterial=NewObject<UMaterial>(Pillar);
    Pillar->PreheatedMaterial=NewObject<UMaterial>(Pillar);
    Pillar->RestartingMaterial=NewObject<UMaterial>(Pillar);
    Pillar->ReadyMaterial=NewObject<UMaterial>(Pillar);
    Pillar->MissingPermitMaterial=NewObject<UMaterial>(Pillar);
    Terminal->PausedMaterial=NewObject<UMaterial>(Terminal);
    Terminal->ReadyMaterial=Pillar->ReadyMaterial;

    auto* Boss=World->SpawnActor<AJTSPlanetBoss>(Site,FRotator::ZeroRotator);
    auto* Planet=World->SpawnActor<AJTSPlanetAnchor>(Site-FVector(0,0,10000),FRotator::ZeroRotator);
    auto* Phase=Boss->FindComponentByClass<UJTSBossPhaseComponent>();
    Phase->bCooperativeFlip=true;
    Phase->PhaseIndex=0;
    auto* Recovery=World->SpawnActor<ATriggerBox>(Site+FVector(2000,0,0),FRotator::ZeroRotator);
    Recovery->Tags.Add(TEXT("RecoverDroppedCommunicator"));
    Recovery->GetCollisionComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);

    const uint64 PreviousFrame=GFrameCounter;
    World->BeginPlay();
    World->GetWorldSettings()->NotifyBeginPlay();
    Player->GetCharacterMovement()->SetComponentTickEnabled(false);
    Partner->GetCharacterMovement()->SetComponentTickEnabled(false);
    auto Advance=[&](float Seconds)
    {
        for (int32 Step=0; Step<FMath::RoundToInt(Seconds*20); ++Step)
        {
            ++GFrameCounter;
            World->Tick(LEVELTICK_All,.05f);
        }
    };

    TestFalse(TEXT("Empty-handed player stays locked before diagnosis"),Facility->CanExecuteInteraction_Implementation(Player));
    TestEqual(TEXT("Empty-handed prompt shows locked status"),Facility->GetInteractionPrompt_Implementation(Player).ToString(),FString(TEXT("待检修")));
    Inventory->RestoreItems({UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::CombinerCoreModule)},0);
    TestFalse(TEXT("A held core cannot bypass diagnosis"),Facility->CanExecuteInteraction_Implementation(Player));
    Expedition->SetFacilityFlag(TEXT("UnreadDiagnosisFlag"));
    TestTrue(TEXT("Diagnosed box accepts the held core"),Facility->CanExecuteInteraction_Implementation(Player));
    TestEqual(TEXT("Holding the combiner core shows the replace action prompt"),Facility->GetInteractionPrompt_Implementation(Player).ToString(),FString(TEXT("[E] 更换核心组件")));
    Facility->Interact_Implementation(Player);
    TestTrue(TEXT("Component consumed once and replacement precedes pulse"),Facility->IsReplacingCore() && !Facility->bActive
        && Inventory->GetItemCount(EJTSItemId::CombinerCoreModule)==0 && !State->FacilityFlagIds.Contains(Facility->SyncingFlag));
    Advance(1.f);
    TestTrue(TEXT("Cable remains dark during replacement"),Cable->IsHidden() && Facility->IsReplacingCore());
    Advance(.65f);
    TestTrue(TEXT("A missing or cleared colony permits safe self-test"),State->FacilityFlagIds.Contains(Facility->SyncingFlag)
        && Facility->GetSyncingRemaining()>9.f && !Facility->bActive && Cable->IsHidden());
    Advance(10.1f);
    TestTrue(TEXT("Pulse completion clears syncing and powers the cable"),Facility->bActive && !Cable->IsHidden()
        && State->FacilityFlagIds.Contains(Facility->CompletedFlag) && !State->FacilityFlagIds.Contains(Facility->SyncingFlag));

    TestTrue(TEXT("Pillar starts amber with red permits"),Pillar->WingLamps[0]->GetMaterial(0)==Pillar->IdleMaterial
        && Pillar->PermitLamps[0]->GetMaterial(0)==Pillar->MissingPermitMaterial);
    Interaction->ServerTryInteract(Terminal);
    TestFalse(TEXT("A tap cannot preheat"),State->FacilityFlagIds.Contains(Terminal->PreheatedFlag));
    Interaction->ServerBeginInteractionHold(Terminal);
    Advance(4.7f);
    TestFalse(TEXT("Short hold cannot preheat"),State->FacilityFlagIds.Contains(Terminal->PreheatedFlag));
    Advance(.45f);
    TestTrue(TEXT("Five second hold preheats and cuts read time by 25 percent"),State->FacilityFlagIds.Contains(Terminal->PreheatedFlag)
        && Terminal->GetReadDuration()==6.f && Pillar->WingLamps[0]->GetMaterial(0)==Pillar->PreheatedMaterial);

    auto Device=UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::PortableCommunicator);
    Device=Dock->GetDockedItem();
    Dock->DockedItem.Clear();
    Dock->Refresh();
    Inventory->RestoreItems({Device},0);
    Advance(.35f);
    const auto Carried=State->GetCredentialTracking();
    TestTrue(TEXT("Team state tracks the carrier, position and name"),Carried.Location==EJTSCredentialLocation::Carried
        && Carried.Position.Equals(Player->GetActorLocation()) && Carried.Label==NSLOCTEXT("JTS","CommsCrew","队员").ToString());
    Interaction->ServerTryInteract(Terminal);
    Advance(.35f);
    TestTrue(TEXT("Inserting locks the original item and tracks the terminal"),Terminal->IsSlotLocked()
        && Terminal->GetDockedItem().InstanceId==Device.InstanceId && State->GetCredentialTracking().Location==EJTSCredentialLocation::Terminal
        && State->GetCredentialTracking().Label==TEXT("B1") && Pillar->WingLamps[0]->GetMaterial(0)==Pillar->RestartingMaterial);
    TestTrue(TEXT("Read prompt explains the lock"),Terminal->GetInteractionPrompt_Implementation(Player).ToString().Contains(TEXT("槽位已锁定")));
    Interaction->ServerTryInteract(Terminal);
    TestTrue(TEXT("Repeated E cannot remove a locked device"),Inventory->GetItemCount(Device.ItemId)==0);
    Terminal->TakeDamage(10.f,FDamageEvent(),nullptr,nullptr);
    const float BeforePause=Terminal->ElapsedSeconds;
    Advance(1.f);
    TestTrue(TEXT("Damage pauses without losing progress and updates all three screens"),
        Terminal->ElapsedSeconds==BeforePause && Terminal->GetInteractionPrompt_Implementation(Player).ToString().Contains(TEXT("干扰暂停"))
        && Terminal->LeftScreen->GetMaterial(0)==Terminal->PausedMaterial && Terminal->ScreenMesh->GetMaterial(0)==Terminal->PausedMaterial
        && Terminal->RightScreen->GetMaterial(0)==Terminal->PausedMaterial);
    Advance(8.f);
    TestTrue(TEXT("Completing unlocks and grants a physical and team badge"),!Terminal->IsSlotLocked()
        && Terminal->GetDockedItem().CredentialIds.Contains(Terminal->CredentialId) && State->HasImportantItem(Terminal->CredentialId)
        && Pillar->WingLamps[0]->GetMaterial(0)==Pillar->ReadyMaterial && Pillar->PermitLamps[0]->GetMaterial(0)==Pillar->ReadyMaterial
        && Pillar->PermitLamps[1]->GetMaterial(0)==Pillar->MissingPermitMaterial);
    PartnerInteraction->ServerTryInteract(Terminal);
    TestTrue(TEXT("Any teammate can take the unlocked device"),Partner->GetInventoryComponent()->GetItemCount(Device.ItemId)==1);

    Expedition->RecordImportantItem(AccessPermit);
    Advance(.35f);
    TestEqual(TEXT("Empty sockets use an immediate return"),Dock->GetInteractionHoldDuration_Implementation(Player),0.f);
    TestTrue(TEXT("Taking a device leaves its issued instance with the carrier"),
        !Dock->bAvailable && Partner->GetInventoryComponent()->GetItemCount(Device.ItemId)==1);

    auto* Pickup=World->SpawnActor<AJTSWorldPickupActor>(Site+FVector(500,0,0),FRotator::ZeroRotator);
    FJTSItemInstance Released;
    TestTrue(TEXT("Dropping transfers the same instance"),Partner->GetInventoryComponent()->TryExtractItemAtSlot(
        Partner->GetInventoryComponent()->GetSelectedQuickbarSlot(),Device.InstanceId,Released));
    Pickup->InitializeItemInstance(Released);
    Advance(.65f);
    TestTrue(TEXT("A reachable drop stays in the world and is tracked"),IsValid(Pickup) && !Dock->bAvailable
        && State->GetCredentialTracking().Location==EJTSCredentialLocation::Dropped);
    Pickup->SetActorLocation(Recovery->GetActorLocation());
    Advance(.65f);
    TestTrue(TEXT("An unreachable drop returns to the dock within three seconds"),!IsValid(Pickup) && Dock->bAvailable
        && State->GetCredentialTracking().Location==EJTSCredentialLocation::OnShip);

    // A spawned boss does not wake until it is attached to an encounter planet.
    Boss->Combat->Initialize(Planet,nullptr);
    Boss->Combat->HoldStagger(6.f);
    Interaction->ServerBeginInteractionHold(Boss);
    Advance(2.65f);
    TestEqual(TEXT("Solo flip requires sustained interaction"),Phase->FlippedUntil,0.);
    Advance(.25f);
    TestTrue(TEXT("Solo flip exposes the boss for six seconds"),FMath::IsNearlyEqual(Phase->FlippedUntil-World->GetTimeSeconds(),6.,.2));
    Advance(6.1f);
    Boss->Combat->HoldStagger(6.f);
    Interaction->ServerBeginInteractionHold(Boss);
    Advance(.4f);
    PartnerInteraction->ServerBeginInteractionHold(Boss);
    TestTrue(TEXT("Two players within one second instantly flip for eight seconds"),
        FMath::IsNearlyEqual(Phase->FlippedUntil-World->GetTimeSeconds(),8.,.02));

    if (const auto CollarClass=LoadClass<AJTSExpeditionKeyPickup>(nullptr,
        TEXT("/Game/Space/Planets/MarsSystem/Mars/Blueprints/Chapter/BP_Key_Mars_TrackingCollar.BP_Key_Mars_TrackingCollar_C")))
    {
        auto* Collar=World->SpawnActor<AJTSExpeditionKeyPickup>(CollarClass,Site,FRotator::ZeroRotator);
        TestTrue(TEXT("The current collar Blueprint grants progression silently"), Collar->PickupNotice.IsEmpty());
        Collar->Interact_Implementation(Player);
        TestTrue(TEXT("Picking up the collar grants the shared key and lights up Noctis"),
            (!IsValid(Collar) || !Collar->CanInteract_Implementation(Player))
            && State->HasImportantItem(TEXT("Mars_TrackingCollar"))
            && State->LoadedCoordinateIds.Contains(TEXT("Mars_Noctis")));
    }
    else AddError(TEXT("Cannot load BP_Key_Mars_TrackingCollar"));

    World->EndPlay(EEndPlayReason::Quit);
    Game->Shutdown();
    World->DestroyWorld(false);
    GEngine->DestroyWorldContext(World);
    GFrameCounter=PreviousFrame;
    return true;
}

#endif
