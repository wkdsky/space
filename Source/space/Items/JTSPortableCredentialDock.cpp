#include "space/Items/JTSPortableCredentialDock.h"
#include "Components/StaticMeshComponent.h"
#include "space/UI/JTSCommunicatorScreen.h"
#include "Components/BoxComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "space/Systems/JTSExpeditionSubsystem.h"
#include "Engine/GameInstance.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Core/JTSGameState.h"
#include "space/Items/JTSItemDefinitionLibrary.h"
#include "space/Items/JTSWorldPickupActor.h"
#include "space/Player/JTSCharacter.h"
#include "space/Player/JTSPlayerState.h"
#include "space/Ships/JTSShipDockActor.h"
#include "space/World/JTSSurfacePlacementBounds.h"
#include "space/World/Facility/JTSControlTerminal.h"

AJTSPortableCredentialDock::AJTSPortableCredentialDock()
{
    bReplicates = true;
    SetReplicateMovement(true);
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled=false;
    Mount = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mount")); SetRootComponent(Mount);
    Device = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Device")); Device->SetupAttachment(Mount);
    Display = CreateDefaultSubobject<UJTSCommunicatorDisplay>(TEXT("Display"));
    Display->SetupAttachment(Device);
    Display->SetWidgetClass(nullptr);
    Display->SetVisibility(false);
    Display->SetTickMode(ETickMode::Disabled);
    Status = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Status")); Status->SetupAttachment(Mount);
    InteractionBounds = CreateDefaultSubobject<UBoxComponent>(TEXT("InteractionBounds"));
    InteractionBounds->SetupAttachment(Mount);
    InteractionBounds->SetRelativeLocation(FVector(0,0,20));
    InteractionBounds->SetBoxExtent(FVector(22,28,26));
    InteractionBounds->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    InteractionBounds->SetCollisionObjectType(ECC_WorldDynamic);
    InteractionBounds->SetCollisionResponseToAllChannels(ECR_Ignore);
    Mount->SetCollisionProfileName(TEXT("BlockAll"));
    Device->SetCollisionProfileName(TEXT("BlockAll"));
    Status->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}
void AJTSPortableCredentialDock::BeginPlay()
{
    Super::BeginPlay();
    SeatedPosition=Device->GetRelativeLocation();
    SeatedScale=Device->GetRelativeScale3D();
    LampScale=Status->GetRelativeScale3D();
    // Older Blueprint defaults may still have the live display and aim blocker assigned.
    Display->SetVisibility(false);
    Display->SetWidgetClass(nullptr);
    Display->SetTickMode(ETickMode::Disabled);
    InteractionBounds->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
    if(!GetOwner() && HasAuthority()) GetWorldTimerManager().SetTimer(TrackingTimer,this,&ThisClass::TrackExpeditionDevice,.3f,true);
    if (HasAuthority()) DockedItem = UJTSItemDefinitionLibrary::MakeInstance(DeviceItemId);
    Refresh();
}
void AJTSPortableCredentialDock::InitializeRackSlot(int32 Index)
{
    if(!HasAuthority()) return;
    RackSlot=Index;
    const auto* Expedition=GetGameInstance()?GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>():nullptr;
    if(Expedition)
    {
        const auto& Save=Expedition->GetSnapshot();
        if(Save.CommunicatorSlots.IsValidIndex(Index)) DockedItem=Save.CommunicatorSlots[Index];
        else if(Save.CommunicatorSlots.IsEmpty())
        {
            TSet<FGuid> External;
            auto Count=[&](const FJTSItemInstance& Item){if(Item.ItemId==DeviceItemId && !Item.IsEmpty()) External.Add(Item.InstanceId);};
            for(const auto& Member:Save.Players)
            {
                for(const auto& Item:Member.ItemInventory) Count(Item);
                for(const auto& Slot:Member.ShipLockerSlots) Count(Slot.StandardItem);
            }
            for(const auto& Pair:Save.AggregationDockedItems) Count(Pair.Value);
            for(const auto& Item:Save.ScannerCargo) Count(Item);
            if(Index<External.Num()) DockedItem.Clear();
        }
    }
    if(Index==0) GetWorldTimerManager().SetTimer(TrackingTimer,this,&ThisClass::TrackExpeditionDevice,.5f,true);
    Refresh();
}
void AJTSPortableCredentialDock::TrackExpeditionDevice()
{
    auto* State=GetWorld()->GetGameState<AJTSGameState>();
    if(!State) return;
    FJTSCredentialTracking Tracking;
    for(TActorIterator<AJTSCharacter> It(GetWorld());It;++It)
        if(It->GetInventoryComponent() && It->GetInventoryComponent()->GetItemCount(DeviceItemId)>0)
        {
            const auto* Player=It->GetPlayerState();
            Tracking={EJTSCredentialLocation::Carried,It->GetActorLocation(),Player?Player->GetPlayerName():TEXT("队员")};
            State->SetCredentialTracking(Tracking);return;
        }
    for(TActorIterator<AJTSWorldPickupActor> It(GetWorld());It;++It)
        if(!It->IsActorBeingDestroyed() && It->GetItemInstance().ItemId==DeviceItemId)
        {
            State->SetCredentialTracking({EJTSCredentialLocation::Dropped,It->GetActorLocation(),FString()});return;
        }
    for(TActorIterator<AJTSControlTerminal> It(GetWorld());It;++It)
        if(It->GetDockedItem().ItemId==DeviceItemId)
        {
            State->SetCredentialTracking({EJTSCredentialLocation::Terminal,It->GetActorLocation()+It->GetActorUpVector()*125,It->TrackingLabel.ToString()});return;
        }
    for(TActorIterator<AJTSPlayerState> It(GetWorld());It;++It)
        for(const auto& Slot:It->GetShipLockerSlots())
            if(Slot.StandardItem.ItemId==DeviceItemId)
            {
                State->SetCredentialTracking({EJTSCredentialLocation::Locker,GetActorLocation(),It->GetPlayerName()});return;
            }
    State->SetCredentialTracking(Tracking);
}
TArray<FName> AJTSPortableCredentialDock::EarnedPermits() const
{
    TArray<FName> Result;
    const auto* State = GetWorld()->GetGameState<AJTSGameState>();
    for (FName Id : ScannablePermitIds) if (State && State->HasImportantItem(Id)) Result.AddUnique(Id);
    return Result;
}
void AJTSPortableCredentialDock::Refresh()
{
    if (HasAuthority())
    {
        bAvailable = !DockedItem.IsEmpty();
        if (bAvailable) for (FName Permit : EarnedPermits()) DockedItem.CredentialIds.AddUnique(Permit);
        ForceNetUpdate();
    }
    OnRep_Available();
}
FVector AJTSPortableCredentialDock::GetInteractionTargetWorldLocation() const
{
    if (const UStaticMeshComponent* Target = GetTargetMesh())
        return GetTargetMeshTransform().TransformPosition(Target->GetStaticMesh()->GetBoundingBox().GetCenter());
    return InteractionBounds->GetComponentLocation();
}

const UStaticMeshComponent* AJTSPortableCredentialDock::GetTargetMesh() const
{
    const UStaticMeshComponent* Target = bAvailable ? Device.Get() : Mount.Get();
    return Target->GetStaticMesh() ? Target : nullptr;
}

FTransform AJTSPortableCredentialDock::GetTargetMeshTransform() const
{
    // Keep aim stable while the device plays its focus and latch animations.
    return bAvailable
        ? FTransform(Device->GetRelativeRotation(), SeatedPosition, SeatedScale) * Mount->GetComponentTransform()
        : Mount->GetComponentTransform();
}

bool AJTSPortableCredentialDock::IntersectsAim(const FVector& Start, const FVector& End, double EdgeTolerance) const
{
    if (const UStaticMeshComponent* Target = GetTargetMesh())
    {
        const FTransform TargetTransform = GetTargetMeshTransform();
        const FVector LocalStart = TargetTransform.InverseTransformPosition(Start);
        const FVector LocalEnd = TargetTransform.InverseTransformPosition(End);
        const FVector LocalTolerance = FVector(EdgeTolerance) * FTransform::GetSafeScaleReciprocal(TargetTransform.GetScale3D().GetAbs());
        return FMath::LineBoxIntersection(Target->GetStaticMesh()->GetBoundingBox().ExpandBy(LocalTolerance),
            LocalStart, LocalEnd, LocalEnd - LocalStart);
    }

    const FTransform& Transform = InteractionBounds->GetComponentTransform();
    const FVector LocalStart = Transform.InverseTransformPositionNoScale(Start);
    const FVector LocalEnd = Transform.InverseTransformPositionNoScale(End);
    const FVector Extent = InteractionBounds->GetScaledBoxExtent() + FVector(EdgeTolerance);
    return FMath::LineBoxIntersection(FBox(-Extent, Extent), LocalStart, LocalEnd, LocalEnd - LocalStart);
}
bool AJTSPortableCredentialDock::CanInteract_Implementation(APawn* Pawn) const
{
    const auto* Character = Cast<AJTSCharacter>(Pawn);
    const auto* Dock = Cast<AJTSShipDockActor>(GetOwner());
    const auto* Inventory = Pawn ? Pawn->FindComponentByClass<UJTSInventoryComponent>() : nullptr;
    const bool bHoldMatch = Inventory && Inventory->GetActiveItemId() == DeviceItemId;
    return Character && !Character->IsBoarded() && !Character->GetHealthComponent()->IsDead()
        && Dock && Dock->CanUseDockAt(Pawn,GetInteractionTargetWorldLocation())
        && (bAvailable || bHoldMatch)
        && FVector::DistSquared(Pawn->GetActorLocation(),GetInteractionTargetWorldLocation()) <= FMath::Square(260.f);
}
bool AJTSPortableCredentialDock::CanExecuteInteraction_Implementation(APawn* Pawn) const
{
    if (!CanInteract_Implementation(Pawn)) return false;
    const auto* Inventory = Pawn->FindComponentByClass<UJTSInventoryComponent>();
    return Inventory && (bAvailable ? Inventory->CanAddItem(DeviceItemId) : Inventory->GetActiveItemId()==DeviceItemId);
}
float AJTSPortableCredentialDock::GetInteractionHoldDuration_Implementation(APawn* Pawn) const
{
    return 0.f;
}
FText AJTSPortableCredentialDock::GetInteractionPrompt_Implementation(APawn* Pawn) const
{
    if (bAvailable) return NSLOCTEXT("JTS","CommsTake","[E] 拿起");
    const auto* Inventory = Pawn ? Pawn->FindComponentByClass<UJTSInventoryComponent>() : nullptr;
    return Inventory && Inventory->GetActiveItemId() == DeviceItemId
        ? NSLOCTEXT("JTS","CommsReturn","[E] 放回")
        : FText::GetEmpty();
}
FText AJTSPortableCredentialDock::GetInteractionLabel_Implementation() const
{
    return UJTSItemDefinitionLibrary::GetItemDisplayName(DeviceItemId);
}
FVector AJTSPortableCredentialDock::GetInteractionPromptAnchor_Implementation() const
{
    FVector Top;
    return JTSSurfacePlacementBounds::GetVisualTopCenter(GetTargetMesh(), GetActorUpVector(), 8.f, Top)
        ? Top : GetInteractionTargetWorldLocation() + GetActorUpVector() * 30.f;
}
void AJTSPortableCredentialDock::Interact_Implementation(APawn* Pawn)
{
    if (!HasAuthority()) return;
    Refresh();
    if (!CanExecuteInteraction_Implementation(Pawn)) return;
    auto* Inventory = Pawn->FindComponentByClass<UJTSInventoryComponent>();
    if (!bAvailable && Inventory->GetActiveItemId()==DeviceItemId)
    {
        FJTSItemInstance Returned;
        if (!Inventory->TryExtractItemAtSlot(Inventory->GetSelectedQuickbarSlot(),Inventory->GetActiveItem().InstanceId,Returned)) return;
        DockedItem=MoveTemp(Returned);
    }
    else
    {
        const FGuid DeviceId = DockedItem.InstanceId;
        if (!MoveDeviceToInventory(Inventory)) return;
        const auto& Slots=Inventory->GetItemSlots();
        for (int32 I=0; I<Slots.Num(); ++I) if (Slots[I].InstanceId==DeviceId) { Inventory->ServerEquipInventorySlot(I,DeviceId); break; }
        return;
    }
    Refresh();
}

bool AJTSPortableCredentialDock::MoveDeviceToInventory(UJTSInventoryComponent* Inventory)
{
    if (!HasAuthority() || !IsValid(Inventory) || !Inventory->CanAddItemInstance(DockedItem)) return false;

    FJTSItemInstance Item = MoveTemp(DockedItem);
    for (FName Permit : EarnedPermits()) Item.CredentialIds.AddUnique(Permit);
    DockedItem.Clear();
    int32 Remaining = Item.StackCount;
    if (!Inventory->TryAddItem(Item, Remaining))
    {
        DockedItem = MoveTemp(Item);
        return false;
    }
    Refresh();
    return true;
}
void AJTSPortableCredentialDock::RecordDockedItemCredential(EJTSItemId ItemId, FName CredentialId, bool bGrant)
{
    if (HasAuthority() && !DockedItem.IsEmpty() && DockedItem.ItemId == ItemId && !CredentialId.IsNone())
    {
        if (bGrant) DockedItem.CredentialIds.AddUnique(CredentialId);
        else DockedItem.CredentialIds.Remove(CredentialId);
        ForceNetUpdate();
    }
}

bool AJTSPortableCredentialDock::RecoverDroppedDevice(AJTSWorldPickupActor* Pickup)
{
    if (!HasAuthority() || !DockedItem.IsEmpty() || !IsValid(Pickup) || Pickup->GetItemInstance().ItemId!=DeviceItemId) return false;
    DockedItem = Pickup->GetItemInstance();
    Pickup->Destroy();
    Refresh();
    return true;
}
void AJTSPortableCredentialDock::OnRep_Available()
{
    if(!bInitialized || bAvailable!=bLastOccupied)
    {
        if(bInitialized && GetNetMode()!=NM_DedicatedServer)
        {
            if(auto* Sound=GetDefault<UJTSCommunicatorArchive>()->LatchSound.LoadSynchronous())
                UGameplayStatics::PlaySoundAtLocation(this,Sound,GetActorLocation(),.35f);
            Slide=0;
            SetActorTickEnabled(true);
        }
        bLastOccupied=bAvailable;
        bInitialized=true;
    }
    Device->SetVisibility(bAvailable);
    Device->SetRelativeScale3D(SeatedScale * ((bLocalFocus && bAvailable) ? 1.045 : 1.0));
    Device->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mount->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    UpdateLamp();
}
void AJTSPortableCredentialDock::Tick(float Delta)
{
    Super::Tick(Delta);
    Slide=FMath::Min(1.f,Slide+Delta*6.f);
    float Ease=1.f-FMath::SmoothStep(0.f,1.f,Slide);
    Device->SetRelativeLocation(SeatedPosition+FVector(5*Ease,0,0));
    Status->SetRelativeScale3D(LampScale * FVector(1, bLocalFocus ? 1.24f : 1.f, (bLocalFocus ? 1.6f : 1.f) + Ease));
    if(Slide>=1.f) SetActorTickEnabled(false);
}
void AJTSPortableCredentialDock::SetSocketFocus(bool Focus)
{
    bLocalFocus=Focus;
    Status->SetRelativeScale3D(LampScale * FVector(1, Focus ? 1.24f : 1.f, Focus ? 1.6f : 1.f));
    Device->SetRelativeScale3D(SeatedScale * ((Focus && bAvailable) ? 1.045 : 1.0));
    UpdateLamp();
}
void AJTSPortableCredentialDock::UpdateLamp()
{
    if(auto* Material=(bLocalFocus || bAvailable)?ReadyMaterial.Get():EmptyMaterial.Get()) Status->SetMaterial(0,Material);
}
bool AJTSPortableCredentialDock::RecoverInventoryDevice(UJTSInventoryComponent* Inventory,int32 Slot)
{
    if(!HasAuthority() || !DockedItem.IsEmpty() || !Inventory) return false;
    const auto Item=Inventory->GetItemAtSlot(Slot);
    if(Item.ItemId!=DeviceItemId || !Inventory->TryExtractItemAtSlot(Slot,Item.InstanceId,DockedItem)) return false;
    Refresh();
    return true;
}
void AJTSPortableCredentialDock::EndPlay(EEndPlayReason::Type Reason)
{
    GetWorldTimerManager().ClearTimer(TrackingTimer);
    Super::EndPlay(Reason);
}
void AJTSPortableCredentialDock::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const { Super::GetLifetimeReplicatedProps(OutLifetimeProps); DOREPLIFETIME(AJTSPortableCredentialDock,bAvailable); }
