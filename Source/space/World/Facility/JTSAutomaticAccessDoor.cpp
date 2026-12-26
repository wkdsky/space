#include "space/World/Facility/JTSAutomaticAccessDoor.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "space/Components/JTSFacilityConditionComponent.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Player/JTSCharacter.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Core/JTSGameState.h"
#include "space/Systems/JTSExpeditionSubsystem.h"
#include "space/World/JTSPlanetAnchor.h"
#include "space/World/JTSSurfacePlacementBounds.h"
#include "Engine/GameInstance.h"

AJTSAutomaticAccessDoor::AJTSAutomaticAccessDoor()
{
    bReplicates=true;
    PrimaryActorTick.bCanEverTick=false;
    SceneRoot=CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
    SetRootComponent(SceneRoot);
    Frame=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Frame"));
    LeftLeaf=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LeftLeaf"));
    RightLeaf=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RightLeaf"));
    Reader=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Reader"));
    StatusLight=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("StatusLight"));
    for (auto* Mesh : {Frame.Get(),LeftLeaf.Get(),RightLeaf.Get(),Reader.Get(),StatusLight.Get()})
    {
        Mesh->SetupAttachment(SceneRoot);
        Mesh->SetCollisionProfileName(TEXT("BlockAll"));
    }
    StatusLight->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    ReverseStatusLight=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ReverseStatusLight"));
    ReverseStatusLight->SetupAttachment(SceneRoot);
    ReverseStatusLight->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    ExteriorSeal=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ExteriorSeal"));
    ExteriorSeal->SetupAttachment(SceneRoot);
    ExteriorSeal->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    LeftLeaf->SetRelativeLocation(FVector(0,-70,0));
    RightLeaf->SetRelativeLocation(FVector(0,70,0));
    Conditions=CreateDefaultSubobject<UJTSFacilityConditionComponent>(TEXT("Conditions"));
    LockedPrompt=NSLOCTEXT("JTS","AccessDoorLocked","未识别到有效通行许可");
    AuthorizedPrompt=NSLOCTEXT("JTS","AccessDoorGranted","通行许可核验通过 · 靠近自动开门");
    MissingCredentialPrompt=NSLOCTEXT("JTS","AccessDoorMissingPermit","没有许可");
    DisplayName=NSLOCTEXT("JTS","AccessDoorLabel","门");
}

void AJTSAutomaticAccessDoor::InitializePresentation()
{
    if (bPresentationReady) return;
    LeftClosed=LeftLeaf->GetRelativeLocation();
    RightClosed=RightLeaf->GetRelativeLocation();
    IntactSealTransform=ExteriorSeal->GetRelativeTransform();
    bPresentationReady=true;
}

void AJTSAutomaticAccessDoor::PostInitializeComponents()
{
    Super::PostInitializeComponents();
    if (GetWorld()->IsGameWorld()) InitializePresentation();
}

void AJTSAutomaticAccessDoor::BeginPlay()
{
    Super::BeginPlay();
    InitializePresentation();
    OnRep_DoorState();
    if (HasAuthority())
    {
        // Door collision and reader state must reach clients independently of the planet center.
        if (GetOwner() == GetAttachParentActor() && IsValid(Cast<AJTSPlanetAnchor>(GetOwner()))) bAlwaysRelevant = true;
        if (bPlayerTogglesDoor) return;
        Refresh();
        GetWorldTimerManager().SetTimer(PresenceTimer,this,&ThisClass::Refresh,.1f,true);
    }
}

void AJTSAutomaticAccessDoor::SetEncounterLocked(bool bLocked)
{
    if (!bPlayerTogglesDoor || bEncounterLocked == bLocked) return;
    bEncounterLocked = bLocked;
    if (!HasAuthority()) return;
    bOpen = !bLocked;
    OnRep_DoorState();
    ForceNetUpdate();
}

void AJTSAutomaticAccessDoor::Refresh()
{
    const auto* State=GetWorld()->GetGameState<AJTSGameState>();
    const bool Latched=!UnlockedFlag.IsNone() && State && State->FacilityFlagIds.Contains(UnlockedFlag);
    const bool bPowered = Conditions->IsSatisfied();
    const bool bLatchByPresence = !bRequireManualActivation && !UnlockedFlag.IsNone()
        && RequiredCarriedItem != EJTSItemId::None;
    bool bHasAccess = Latched;
    bool Nearby = false, Occupied = false, CarrierNearby = false, EgressRequested = false;
    for (TActorIterator<AJTSCharacter> It(GetWorld());It;++It)
    {
        if (It->IsBoarded()) continue;
        const FVector Local=GetActorTransform().InverseTransformPosition(It->GetActorLocation())-DetectionCenter;
        if (FBox(-SafetyHalfExtents,SafetyHalfExtents).IsInsideOrOn(Local)) Occupied=true;
        if (!It->GetHealthComponent()->IsDead() && FBox(-ActivationHalfExtents,ActivationHalfExtents).IsInsideOrOn(Local))
        {
            Nearby = true;
            EgressRequested |= bAllowLockedEgress && Local.X < 0.f;
            CarrierNearby |= !bHasAccess && HasCarriedAccess(*It);
        }
    }
    if (bPowered && bLatchByPresence && !bHasAccess && CarrierNearby)
    {
        if (auto* Expedition = GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>())
        {
            Expedition->SetFacilityFlag(UnlockedFlag);
            bHasAccess = true;
        }
    }
    const bool Authorized = bPowered && (!bRequireManualActivation || bHasAccess)
        && (RequiredCarriedItem == EJTSItemId::None || bHasAccess || CarrierNearby);
    const double Now=GetWorld()->GetTimeSeconds();
    const bool bQualifyingPresence = Nearby && (bHasAccess || RequiredCarriedItem == EJTSItemId::None || CarrierNearby);
    const bool bOpenRequested = (Authorized && bQualifyingPresence) || EgressRequested;
    if (bOpenRequested || (bOpen && Occupied)) LastPresenceTime=Now;
    // The safety volume holds an already open door; it never authorizes a closed door.
    const bool ProtectPassage=bOpen || (RequiredCarriedItem!=EJTSItemId::None && OpenFraction>.4f && Occupied);
    if (!bOpenRequested) RequestSince = -1.;
    else if (RequestSince < 0.) RequestSince = Now;
    const bool Open=(bOpenRequested && Now - RequestSince >= OpeningDelay) || (ProtectPassage && (Occupied || Now-LastPresenceTime<FMath::Max(0.f,CloseDelay)));
    const bool bUpdateSeal = SealTearSeconds > 0.f && Latched != (SealTearStartTime != 0.);
    if (bUpdateSeal) SealTearStartTime = Latched ? -1. : 0.;
    if (bAuthorized!=Authorized || bOpen!=Open || bUpdateSeal)
    {
        bAuthorized=Authorized;
        bOpen=Open;
        OnRep_DoorState();
        ForceNetUpdate();
    }
}

void AJTSAutomaticAccessDoor::OnRep_DoorState()
{
    // Initial network state can arrive before a client's BeginPlay.
    InitializePresentation();
    UpdateSealPresentation();
    OnRep_ReaderState();
    if (!FMath::IsNearlyEqual(OpenFraction,bOpen?1.f:0.f) && !GetWorldTimerManager().IsTimerActive(SlideTimer))
    {
        LastSlideTime=GetWorld()->GetTimeSeconds();
        GetWorldTimerManager().SetTimer(SlideTimer,this,&ThisClass::AdvanceSlide,.03f,true);
    }
}

double AJTSAutomaticAccessDoor::GetSealClock() const
{
    const auto* State = GetWorld()->GetGameState<AJTSGameState>();
    return State ? State->GetSynchronizedServerTimeSeconds() : GetWorld()->GetTimeSeconds();
}

void AJTSAutomaticAccessDoor::UpdateSealPresentation()
{
    if (SealTearSeconds <= 0.f)
    {
        ExteriorSeal->SetVisibility(!bAuthorized && !bOpen);
        return;
    }
    if (GetNetMode() == NM_DedicatedServer) return;

    if (SealTearStartTime == 0.)
    {
        GetWorldTimerManager().ClearTimer(SealTimer);
        ExteriorSeal->SetRelativeTransform(IntactSealTransform);
        ExteriorSeal->SetVisibility(true);
        return;
    }
    const double Age = GetSealClock() - SealTearStartTime;
    if (SealTearStartTime < 0. || Age >= SealTearSeconds)
    {
        GetWorldTimerManager().ClearTimer(SealTimer);
        ExteriorSeal->SetVisibility(false);
        return;
    }
    const float Phase = FMath::Clamp(float(Age / SealTearSeconds), 0.f, 1.f);
    const float Peel = FMath::SmoothStep(0.f, 1.f, Phase);
    ExteriorSeal->SetVisibility(true);
    ExteriorSeal->SetRelativeLocationAndRotation(
        IntactSealTransform.GetLocation() + SealTearOffset * Peel,
        FQuat::Slerp(FQuat::Identity, SealTearRotation.Quaternion(), Peel) * IntactSealTransform.GetRotation());
    if (!GetWorldTimerManager().IsTimerActive(SealTimer))
        GetWorldTimerManager().SetTimer(SealTimer, this, &ThisClass::UpdateSealPresentation, 1.f / 60.f, true);
}

void AJTSAutomaticAccessDoor::AdvanceSlide()
{
    const double Now=GetWorld()->GetTimeSeconds();
    const float DeltaSeconds=FMath::Max(0.,Now-LastSlideTime);
    LastSlideTime=Now;
    const float Target=bOpen?1.f:0.f;
    OpenFraction=FMath::FInterpConstantTo(OpenFraction,Target,DeltaSeconds,1.f/FMath::Max(.1f,SlideSeconds));
    const FVector Offset=LeafTravel*FMath::SmoothStep(0.f,1.f,OpenFraction);
    LeftLeaf->SetRelativeLocation(LeftClosed-Offset);
    RightLeaf->SetRelativeLocation(RightClosed+Offset);
    if (OpenFraction==Target)
    {
        GetWorldTimerManager().ClearTimer(SlideTimer);
    }
}

FVector AJTSAutomaticAccessDoor::GetInteractionTargetWorldLocation() const
{
    if (bPlayerTogglesDoor) return (LeftLeaf->Bounds.Origin+RightLeaf->Bounds.Origin)*.5;
    if (RequiredCarriedItem!=EJTSItemId::None) return GetActorTransform().TransformPosition(DetectionCenter);
    // A side-mounted swipe reader is the target, rather than the center of the whole doorway.
    return bRequireManualActivation && Reader->GetStaticMesh()
        ? Reader->Bounds.Origin : GetComponentsBoundingBox(true).GetCenter();
}

FVector AJTSAutomaticAccessDoor::GetInteractionPromptAnchor_Implementation() const
{
    if (bPlayerTogglesDoor) return GetInteractionTargetWorldLocation();
    if (RequiredCarriedItem!=EJTSItemId::None) return GetInteractionTargetWorldLocation();
    FVector Top;
    return bRequireManualActivation && JTSSurfacePlacementBounds::GetVisualTopCenter(Reader,GetActorUpVector(),16.f,Top)
        ? Top : IInteractable::GetInteractionPromptAnchor_Implementation();
}

bool AJTSAutomaticAccessDoor::CanInteract_Implementation(APawn* Pawn) const
{
    if (bEncounterLocked) return false;
    // A silent proximity door must leave focus available for the controls behind it.
    if (!bPlayerTogglesDoor && !bRequireManualActivation && RequiredCarriedItem == EJTSItemId::None
        && DisplayName.IsEmpty() && LockedPrompt.IsEmpty() && AuthorizedPrompt.IsEmpty()) return false;
    const auto* Character=Cast<AJTSCharacter>(Pawn);
    if (!Character || Character->IsBoarded() || Character->GetHealthComponent()->IsDead()) return false;
    const FVector Local=GetActorTransform().InverseTransformPosition(Character->GetActorLocation())-DetectionCenter;
    if (!bPlayerTogglesDoor && bSingleSidedReader && bRequireManualActivation && !bAuthorized && Local.X<=0) return false;
    return FBox(-ActivationHalfExtents,ActivationHalfExtents).ExpandBy(100).IsInsideOrOn(Local);
}

bool AJTSAutomaticAccessDoor::HasHeldCredential(APawn* Pawn) const
{
    if (!UsesPhysicalItem()) return true;
    const auto* Inventory=Pawn?Pawn->FindComponentByClass<UJTSInventoryComponent>():nullptr;
    if (!Inventory) return false;
    const auto Item=Inventory->GetActiveItem();
    if (Item.IsEmpty() || (RequiredHeldItem!=EJTSItemId::None && Item.ItemId!=RequiredHeldItem)) return false;
    if (RequiredCredentialIds.IsEmpty()) return RequiredCredentialId.IsNone() || Item.CredentialIds.Contains(RequiredCredentialId);
    TSet<FName> Matches;
    for (FName Id : RequiredCredentialIds)
        if (!Id.IsNone() && Item.CredentialIds.Contains(Id)) Matches.Add(Id);
    return Matches.Num()>=FMath::Max(1,RequiredCredentialCount);
}
bool AJTSAutomaticAccessDoor::HasRequiredDevice(APawn* Pawn) const
{
    const auto* Inventory=Pawn?Pawn->FindComponentByClass<UJTSInventoryComponent>():nullptr;
    if (RequiredHeldItem==EJTSItemId::None)
        return !UsesPhysicalItem() || (Inventory && !Inventory->GetActiveItem().IsEmpty());
    return Inventory && Inventory->GetActiveItemId()==RequiredHeldItem;
}
bool AJTSAutomaticAccessDoor::HasCarriedAccess(const APawn* Pawn) const
{
    if (RequiredCarriedItem==EJTSItemId::None) return true;
    const auto* Inventory=Pawn?Pawn->FindComponentByClass<UJTSInventoryComponent>():nullptr;
    return Inventory && Inventory->FindCarriedItem(RequiredCarriedItem).IsValid();
}
bool AJTSAutomaticAccessDoor::CanExecuteInteraction_Implementation(APawn* Pawn) const
{
    if (bPlayerTogglesDoor) return CanInteract_Implementation(Pawn);
    return bRequireManualActivation && !bAuthorized && !UnlockedFlag.IsNone()
        && ReaderState==EJTSAccessReaderState::Idle
        && CanInteract_Implementation(Pawn) && Conditions->IsSatisfied() && HasRequiredDevice(Pawn);
}
void AJTSAutomaticAccessDoor::Interact_Implementation(APawn* Pawn)
{
    if (!HasAuthority() || !CanExecuteInteraction_Implementation(Pawn)) return;
    if (bPlayerTogglesDoor)
    {
        bOpen=!bOpen;
        OnRep_DoorState();
        ForceNetUpdate();
        return;
    }
    if (UsesPhysicalItem())
    {
        ScanningPawn=Pawn;
        ScanningItemId=Pawn->FindComponentByClass<UJTSInventoryComponent>()->GetActiveItem().InstanceId;
        ReaderState=EJTSAccessReaderState::Reading;
        OnRep_ReaderState();ForceNetUpdate();
        GetWorldTimerManager().SetTimer(ReaderTimer,this,&ThisClass::CompleteReaderScan,FMath::Max(.1f,SwipeSeconds),false);
        return;
    }
    ActivateDoor();
}
void AJTSAutomaticAccessDoor::ActivateDoor()
{
    if (auto* Expedition=GetGameInstance()?GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>():nullptr)
    {
        const bool bFirstUnlock = Expedition->SetFacilityFlag(UnlockedFlag);
        if (bFirstUnlock && SealTearSeconds > 0.f)
            SealTearStartTime = FMath::Max(UE_DOUBLE_SMALL_NUMBER, GetSealClock());
        Refresh();
        // A reader may sit outside the doorway's proximity volume. A successful press opens it immediately.
        if (bAuthorized)
        {
            LastPresenceTime=GetWorld()->GetTimeSeconds();bOpen=true;
            OnRep_DoorState();ForceNetUpdate();
        }
    }
}
void AJTSAutomaticAccessDoor::CompleteReaderScan()
{
    APawn* Pawn=ScanningPawn.Get();
    const auto* Inventory=Pawn?Pawn->FindComponentByClass<UJTSInventoryComponent>():nullptr;
    // Read this physical item on the server. A shared expedition permit cannot substitute for its payload.
    if (!Pawn || !CanInteract_Implementation(Pawn) || !Conditions->IsSatisfied() || !HasRequiredDevice(Pawn)
        || !Inventory || Inventory->GetActiveItem().InstanceId!=ScanningItemId)
    {
        ResetReader();return;
    }
    if (HasHeldCredential(Pawn))
    {
        ResetReader();ActivateDoor();
    }
    else
    {
        ReaderState=EJTSAccessReaderState::Denied;OnRep_ReaderState();ForceNetUpdate();
        GetWorldTimerManager().SetTimer(ReaderTimer,this,&ThisClass::ResetReader,1.4f,false);
    }
}
void AJTSAutomaticAccessDoor::ResetReader()
{
    ScanningPawn.Reset();ScanningItemId.Invalidate();
    ReaderState=EJTSAccessReaderState::Idle;OnRep_ReaderState();ForceNetUpdate();
}
void AJTSAutomaticAccessDoor::OnRep_ReaderState()
{
    UMaterialInterface* Material=bAuthorized?AuthorizedMaterial.Get():LockedMaterial.Get();
    if (ReaderState==EJTSAccessReaderState::Reading && ReadingMaterial) Material=ReadingMaterial;
    if (ReaderState==EJTSAccessReaderState::Denied && DeniedMaterial) Material=DeniedMaterial;
    if (Material)
    {
        StatusLight->SetMaterial(0,Material);
        ReverseStatusLight->SetMaterial(0,Material);
    }
}
FText AJTSAutomaticAccessDoor::GetInteractionPrompt_Implementation(APawn* Pawn) const
{
    if (bPlayerTogglesDoor) return bOpen ? NSLOCTEXT("JTS","ToggleDoorClose","[E] 关门") : NSLOCTEXT("JTS","ToggleDoorOpen","[E] 开门");
    if (RequiredCarriedItem!=EJTSItemId::None)
        return (!UnlockedFlag.IsNone() && bAuthorized) || HasCarriedAccess(Pawn)
            ? (Conditions->IsSatisfied() ? AuthorizedPrompt : LockedPrompt) : MissingDevicePrompt;
    if (bRequireManualActivation && !bAuthorized)
    {
        if (!Conditions->IsSatisfied()) return LockedPrompt;
        if (!HasRequiredDevice(Pawn)) return MissingDevicePrompt;
        if (ReaderState==EJTSAccessReaderState::Reading) return NSLOCTEXT("JTS","AccessReaderReading","读取中");
        if (ReaderState==EJTSAccessReaderState::Denied) return MissingCredentialPrompt;
        return ActivationPrompt;
    }
    return bAuthorized?AuthorizedPrompt:LockedPrompt;
}

void AJTSAutomaticAccessDoor::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AJTSAutomaticAccessDoor,bOpen);
    DOREPLIFETIME(AJTSAutomaticAccessDoor,bAuthorized);
    DOREPLIFETIME(AJTSAutomaticAccessDoor,SealTearStartTime);
    DOREPLIFETIME(AJTSAutomaticAccessDoor,ReaderState);
}

void AJTSAutomaticAccessDoor::EndPlay(const EEndPlayReason::Type Reason)
{
    GetWorldTimerManager().ClearTimer(PresenceTimer);
    GetWorldTimerManager().ClearTimer(SlideTimer);
    GetWorldTimerManager().ClearTimer(ReaderTimer);
    GetWorldTimerManager().ClearTimer(SealTimer);
    Super::EndPlay(Reason);
}
