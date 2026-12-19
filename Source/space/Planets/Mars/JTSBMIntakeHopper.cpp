#include "space/Planets/Mars/JTSBMIntakeHopper.h"

#include "Components/PointLightComponent.h"
#include "EngineUtils.h"
#include "space/Planets/Mars/JTSBMTransport.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Components/StaticMeshComponent.h"
#include "Kismet/GameplayStatics.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Player/JTSCharacter.h"
#include "space/Systems/JTSExpeditionSubsystem.h"
#include "space/Systems/JTSMarsPerceptionSubsystem.h"
#include "space/UI/JTSFloatingDamageActor.h"
#include "space/Planets/Mars/JTSMarsB4Devices.h"

AJTSBMIntakeHopper::AJTSBMIntakeHopper()
{
    SetNetCullDistanceSquared(FMath::Square(18000.));
    IntakeLED = CreateDefaultSubobject<UPointLightComponent>(TEXT("IntakeLED"));
    IntakeLED->SetupAttachment(GetRootComponent());
    IntakeLED->SetRelativeLocation(FVector(56, 0, 94));
    IntakeLED->SetAttenuationRadius(145.f);
    IntakeLED->SetIntensity(125.f);
    IntakeLED->SetCastShadows(false);
    IntakeLED->SetVisibility(false);
}

FVector AJTSBMIntakeHopper::GetDeviceInteractionPoint() const
{
    return GetActorTransform().TransformPositionNoScale(IntakeOffset);
}

FText AJTSBMIntakeHopper::GetInteractionLabel_Implementation() const
{
    return NSLOCTEXT("BM", "IntakeName", "蠕窝投料口");
}

FText AJTSBMIntakeHopper::GetInteractionPrompt_Implementation(APawn* Pawn) const
{
    const auto* Perception = GetWorld()->GetSubsystem<UJTSMarsPerceptionSubsystem>();
    if (!Perception || !Perception->HasFacilityFlag(AJTSWindrowTurner::PowerFlag))
        return NSLOCTEXT("BM", "IntakeOffline", "等待地表太阳能供电");
    const auto* Inventory = Pawn ? Pawn->FindComponentByClass<UJTSInventoryComponent>() : nullptr;
    const int32 Count = Inventory ? Inventory->GetItemCount(EJTSItemId::Vermicake) : 0;
    return Count > 0 ? FText::Format(NSLOCTEXT("BM", "DepositBatch", "[E] 投入蠕窝 ×{0}"), Count)
        : NSLOCTEXT("BM", "EmptyPack", "未携带蠕窝");
}

void AJTSBMIntakeHopper::BeginPlay()
{
    Super::BeginPlay();
    GetWorldTimerManager().ClearTimer(DeviceTimer);
    // The visible rim and rollers are separate scenery. The hidden throat selects the E target.
    if (GrateHalfLength > 0 && Mesh->GetStaticMesh())
    {
        const double HalfWidth = Mesh->GetStaticMesh()->GetBounds().BoxExtent.Y;
        FVector Size = Mesh->GetRelativeScale3D();
        Size.Y = GrateHalfLength / FMath::Max(1., HalfWidth);
        Mesh->SetRelativeScale3D(Size);
    }
    Mesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Mesh->SetCollisionResponseToAllChannels(ECR_Ignore);
    Mesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
}

bool AJTSBMIntakeHopper::CanInteract_Implementation(APawn* Pawn) const
{
    return Pawn && FVector::DistSquared(Pawn->GetActorLocation(), GetDeviceInteractionPoint()) <= FMath::Square(IntakeRadius)
        && Super::CanInteract_Implementation(Pawn);
}

bool AJTSBMIntakeHopper::CanExecuteInteraction_Implementation(APawn* Pawn) const
{
    if (!CanInteract_Implementation(Pawn)) return false;
    const auto* Perception = GetWorld()->GetSubsystem<UJTSMarsPerceptionSubsystem>();
    const auto* Inventory = Pawn->FindComponentByClass<UJTSInventoryComponent>();
    return Perception && Perception->HasFacilityFlag(AJTSWindrowTurner::PowerFlag)
        && Inventory && Inventory->GetItemCount(EJTSItemId::Vermicake) > 0;
}

void AJTSBMIntakeHopper::Interact_Implementation(APawn* Pawn)
{
    if (!HasAuthority() || !CanExecuteInteraction_Implementation(Pawn)) return;
    auto* Expedition = GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>();
    if (!Expedition) return;
    const auto Cue = Expedition->ConsumeMarsBMFeedstock(Cast<AJTSCharacter>(Pawn));
    if (Cue.WeightGrams > 0) MulticastIntake(Cue);
}

void AJTSBMIntakeHopper::MulticastIntake_Implementation(FJTSBMIntakeCue Cue)
{
    if (GetNetMode() == NM_DedicatedServer) return;
    const bool bCrit = Cue.bSurge || Cue.bBatchPulse;
    for (TActorIterator<AJTSBMTransport> It(GetWorld()); It; ++It) It->Flash(bCrit);
    IntakeLED->SetLightColor(bCrit ? FLinearColor(1.f, .59f, .1f) : FLinearColor(.18f, .82f, 1.f));
    IntakeLED->SetVisibility(true);
    GetWorldTimerManager().SetTimer(PulseTimer, FTimerDelegate::CreateWeakLambda(this,
        [this] { IntakeLED->SetVisibility(false); }), .4f, false);
    if (IntakeSound) UGameplayStatics::PlaySoundAtLocation(this, IntakeSound, GetActorLocation(), 1.f, bCrit ? 1.3f : 1.f);
    const FVector Popup = GetActorTransform().TransformPositionNoScale(PopupOffset);
    if (auto* Actor = GetWorld()->SpawnActor<AJTSFloatingDamageActor>(Popup, GetActorRotation()))
        Actor->InitializeIntake(Cue, GetActorUpVector());
    IntakeReceived(Cue);
}
