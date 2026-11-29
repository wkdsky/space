#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Engine/DamageEvents.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/WorldSettings.h"
#include "space/Components/JTSFacilityConditionComponent.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Core/JTSGameState.h"
#include "space/Items/JTSItemDefinitionLibrary.h"
#include "space/Items/JTSPortableCredentialDock.h"
#include "space/Items/JTSWorldPickupActor.h"
#include "space/Player/JTSCharacter.h"
#include "space/Player/JTSPlayerState.h"
#include "space/Systems/JTSExpeditionSubsystem.h"
#include "space/World/Facility/JTSAutomaticAccessDoor.h"
#include "space/World/Facility/JTSControlTerminal.h"
#include "space/World/Facility/JTSInteriorTransit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMarsUndergroundFlow, "JTS.Mars.Underground.ControlTerminalAndGates",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSMarsUndergroundFlow::RunTest(const FString&)
{
    auto* GI = NewObject<UGameInstance>(GEngine);
    GI->InitializeStandalone();
    auto* World = GI->GetWorld();
    auto* Expedition = GI->GetSubsystem<UJTSExpeditionSubsystem>();
    World->InitializeActorsForPlay(FURL());
    auto* State = World->SpawnActor<AJTSGameState>();
    World->SetGameState(State);
    const FVector Station(8000, 9000, 10000);
    auto* Terminal = World->SpawnActor<AJTSControlTerminal>(Station, FRotator::ZeroRotator);
    const TArray<FName> Badges = {TEXT("Mars_Badge_B1"), TEXT("Mars_Badge_B2"), TEXT("Mars_Badge_B3"), TEXT("Mars_Badge_B4")};
    Terminal->CredentialId = Badges[0];
    Terminal->RestartingFlag = TEXT("Starting");
    Terminal->RestartedFlag = TEXT("Started");
    Terminal->ReadSeconds = 8;
    Terminal->DamagePauseSeconds = 2;
    FJTSFacilityRequirement Power;
    Power.Source = EJTSFacilityFact::Flag;
    Power.Id = TEXT("Mars_Power");
    Terminal->Conditions->Requirements.Add(Power);
    auto* Dock = World->SpawnActor<AJTSPortableCredentialDock>();
    Dock->ScannablePermitIds = Badges;
    Dock->ScannablePermitIds.Add(TEXT("MarsEcologyAccess"));
    auto* Member = World->SpawnActor<AJTSCharacter>(Station + FVector(120,0,90), FRotator::ZeroRotator);
    auto* Inventory = Member->FindComponentByClass<UJTSInventoryComponent>();
    const auto Device = UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::PortableCommunicator);
    const FVector Nearby = Member->GetActorLocation();
    auto* Gate = World->SpawnActor<AJTSAutomaticAccessDoor>(Station, FRotator::ZeroRotator);
    Gate->bRequireManualActivation = true;
    Gate->bSingleSidedReader = true;
    Gate->RequiredHeldItem = Device.ItemId;
    Gate->RequiredCredentialIds = Badges;
    Gate->RequiredCredentialCount = 4;
    Gate->UnlockedFlag = TEXT("Mars_SeedVault_Open");
    Gate->SwipeSeconds = .1f;
    auto* Lab = World->SpawnActor<AJTSAutomaticAccessDoor>(Station + FVector(4000, 0, 0), FRotator::ZeroRotator);
    Lab->RequiredCarriedItem = Device.ItemId;
    Lab->UnlockedFlag = TEXT("Lab_Presence_Latched");
    Lab->Conditions->Requirements.Add(Power);
    const uint64 PreviousFrame = GFrameCounter;
    World->BeginPlay();
    World->GetWorldSettings()->NotifyBeginPlay();
    Member->GetCharacterMovement()->SetComponentTickEnabled(false);
    auto Advance = [&](float Seconds)
    {
        for (int32 Step = 0; Step < FMath::RoundToInt(Seconds * 20); ++Step)
        {
            ++GFrameCounter;
            World->Tick(LEVELTICK_All, .05f);
        }
    };

    Inventory->RestoreItems({Device}, 0);
    Terminal->Interact_Implementation(Member);
    TestEqual(TEXT("No power keeps device in hand"), Inventory->GetActiveItem().InstanceId, Device.InstanceId);
    Expedition->SetFacilityFlag(Power.Id);
    Inventory->RestoreItems({}, 0);
    TestFalse(TEXT("Empty hand cannot insert"), Terminal->CanExecuteInteraction_Implementation(Member));
    Inventory->RestoreItems({Device}, 0);
    Terminal->Interact_Implementation(Member);
    TestTrue(TEXT("Insertion transfers exact item and publishes start"), Terminal->GetDockedItem().InstanceId == Device.InstanceId
        && Inventory->GetItemCount(Device.ItemId) == 0 && State->FacilityFlagIds.Contains(Terminal->RestartingFlag));
    Member->SetActorLocation(Nearby + FVector(2000,0,0));
    Advance(1.3f);
    TestTrue(TEXT("Unattended read advances and prevents ship reissue"), Terminal->ElapsedSeconds >= 1.f && !Dock->bAvailable);
    Terminal->TakeDamage(10, FDamageEvent(), nullptr, nullptr);
    const float BeforeHit = Terminal->ElapsedSeconds;
    Advance(1.2f);
    TestEqual(TEXT("Damage freezes accumulated time"), Terminal->ElapsedSeconds, BeforeHit);
    Advance(1.5f);
    TestTrue(TEXT("Damage pause expires automatically"), Terminal->ElapsedSeconds > BeforeHit);
    Terminal->SetExternalSpeedMultiplier(-1);
    const float BeforePause = Terminal->ElapsedSeconds;
    Advance(.8f);
    TestEqual(TEXT("External pause freezes read"), Terminal->ElapsedSeconds, BeforePause);
    Member->SetActorLocation(Nearby);
    Terminal->Interact_Implementation(Member);
    TestTrue(TEXT("Early retrieval leaves the original item locked"), Terminal->GetDockedItem().InstanceId == Device.InstanceId
        && State->FacilityFlagIds.Contains(Terminal->RestartingFlag));
    Advance(.5f);
    TestEqual(TEXT("Paused cradle retains progress"), Terminal->ElapsedSeconds, BeforePause);
    Terminal->SetExternalSpeedMultiplier(4);
    Advance(.7f);
    TestTrue(TEXT("External rate multiplies resumed read"), Terminal->ElapsedSeconds >= BeforePause + 1.5f);
    Advance(2.f);
    TestTrue(TEXT("Completion commits physical and shared credential"), Terminal->GetDockedItem().CredentialIds.Contains(Badges[0])
        && State->HasImportantItem(Badges[0]) && State->FacilityFlagIds.Contains(Terminal->RestartedFlag)
        && !State->FacilityFlagIds.Contains(Terminal->RestartingFlag));
    Terminal->Interact_Implementation(Member);
    auto Retrieved = Inventory->GetActiveItem();
    TestTrue(TEXT("Completed communicator returns intact"), Retrieved.InstanceId == Device.InstanceId && Retrieved.CredentialIds.Contains(Badges[0]));

    Retrieved.CredentialIds = {Badges[0], Badges[0], Badges[3]};
    Inventory->RestoreItems({Retrieved}, 0);
    Gate->Interact_Implementation(Member);
    Advance(.3f);
    TestTrue(TEXT("Two distinct badges are denied"), !Gate->bOpen && Gate->ReaderState == EJTSAccessReaderState::Denied);
    Advance(1.6f);
    Retrieved.CredentialIds.Add(Badges[2]);
    Inventory->RestoreItems({Retrieved}, 0);
    Gate->Interact_Implementation(Member);
    Advance(.3f);
    TestTrue(TEXT("Three distinct badges are denied and cannot latch the vault"), !Gate->bOpen
        && Gate->ReaderState == EJTSAccessReaderState::Denied && !State->FacilityFlagIds.Contains(Gate->UnlockedFlag));
    Advance(1.6f);
    Retrieved.CredentialIds.Add(Badges[1]);
    Inventory->RestoreItems({Retrieved}, 0);
    Member->SetActorLocation(Station - FVector(120,0,0));
    TestFalse(TEXT("Back side cannot swipe"), Gate->CanExecuteInteraction_Implementation(Member));
    const auto OtherItem = UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::WaistLamp);
    Member->SetActorLocation(Nearby);
    Inventory->RestoreItems({OtherItem, Retrieved}, 0);
    TestFalse(TEXT("A carried communicator in an unselected slot cannot swipe"), Gate->CanExecuteInteraction_Implementation(Member));
    Inventory->RestoreItems({Retrieved}, 0);
    Gate->Interact_Implementation(Member);
    Advance(.3f);
    TestTrue(TEXT("Four distinct badges on the held communicator latch the vault"), Gate->bOpen
        && State->FacilityFlagIds.Contains(Gate->UnlockedFlag));

    const FVector LabApproach = Lab->GetActorLocation() + FVector(220, 0, 130);
    Inventory->RestoreItems({}, 0);
    Member->SetActorLocation(LabApproach);
    Advance(.3f);
    TestFalse(TEXT("The lab rejects initial device-free presence"), Lab->bOpen);
    Inventory->RestoreItems({Device}, 0);
    Advance(.3f);
    TestTrue(TEXT("First qualifying presence latches the lab into the expedition snapshot"),
        Lab->bOpen && Expedition->GetSnapshot().FacilityFlagIds.Contains(Lab->UnlockedFlag)
        && State->FacilityFlagIds.Contains(Lab->UnlockedFlag));
    Member->SetActorLocation(Nearby);
    Inventory->RestoreItems({}, 0);
    Advance(2.f);
    TestFalse(TEXT("The latched lab closes when the threshold clears"), Lab->bOpen);
    Member->SetActorLocation(LabApproach);
    Advance(.3f);
    TestTrue(TEXT("The lab reopens without a communicator"), Lab->bOpen);
    Member->SetActorLocation(Nearby);
    Inventory->RestoreItems({Retrieved}, 0);

    auto* Locker = World->SpawnActor<AJTSPlayerState>();
    FJTSShipLockerSlot Slot;
    Slot.StandardItem = Retrieved;
    Locker->RestoreShipLockerSlots({Slot});
    Inventory->RestoreItems({}, 0);
    Advance(1.2f);
    TestFalse(TEXT("Locker prevents replacement"), Dock->bAvailable);
    Locker->RestoreShipLockerSlots({});
    Expedition->RecordImportantItem(TEXT("MarsEcologyAccess"));
    auto* Pickup = World->SpawnActor<AJTSWorldPickupActor>();
    Pickup->InitializeItemInstance(Retrieved);
    Advance(1.2f);
    TestFalse(TEXT("Reachable dropped device prevents replacement"), Dock->bAvailable);
    Pickup->MarkCommunicatorUnreachable();
    Advance(1.2f);
    TestTrue(TEXT("Lost device reissued with all earned permits"), Dock->bAvailable && Dock->GetDockedItem().CredentialIds.Contains(Badges[0])
        && Dock->GetDockedItem().CredentialIds.Contains(TEXT("MarsEcologyAccess")));
    const FTransform TimeoutPickupPose(FRotator::ZeroRotator, Station);
    Pickup = World->SpawnActorDeferred<AJTSWorldPickupActor>(AJTSWorldPickupActor::StaticClass(), TimeoutPickupPose);
    Pickup->CommunicatorRecoverySeconds = 2.f;
    Pickup->InitializeItemInstance(Retrieved);
    Pickup->FinishSpawning(TimeoutPickupPose);
    TestTrue(TEXT("Communicator starts its configured lifespan"), Pickup->GetLifeSpan() > 0.f);
    Advance(1.2f);
    TestFalse(TEXT("Timeout grace period respects live device"), Dock->bAvailable);
    Advance(2.f);
    TestFalse(TEXT("Expired communicator pickup is destroyed"), IsValid(Pickup));
    TestTrue(TEXT("Expired pickup frees the issuer"), Dock->bAvailable);

    auto* Inside = World->SpawnActor<AJTSInteriorTransit>(Station, FRotator::ZeroRotator);
    auto* Outside = World->SpawnActor<AJTSInteriorTransit>(Station + FVector(3000,0,0), FRotator::ZeroRotator);
    Inside->InsideUnlockFlag = Outside->InsideUnlockFlag = TEXT("Mars_B4_WormHole_Open");
    Inside->bInsideEndpoint = true;
    Inside->Destination = Outside;
    Outside->Destination = Inside;
    Member->SetActorLocation(Outside->GetActorLocation());
    Outside->Interact_Implementation(Member);
    Advance(.5f);
    TestFalse(TEXT("Outside cannot open shortcut"), State->FacilityFlagIds.Contains(Inside->InsideUnlockFlag));
    Member->SetActorLocation(Nearby);
    Inside->Interact_Implementation(Member);
    Advance(.5f);
    TestTrue(TEXT("Successful inside transit opens surface endpoint"), State->FacilityFlagIds.Contains(Inside->InsideUnlockFlag)
        && Outside->CanExecuteInteraction_Implementation(Member));
    Outside->Interact_Implementation(Member);
    Advance(.5f);
    TestTrue(TEXT("Return transit reaches B4"), Member->GetActorLocation().Equals(Inside->GetActorLocation(), 100.f));
    World->EndPlay(EEndPlayReason::Quit);
    GI->Shutdown();
    World->DestroyWorld(false);
    GEngine->DestroyWorldContext(World);
    GFrameCounter = PreviousFrame;
    return true;
}
#endif
