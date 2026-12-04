#include "space/Planets/Mars/JTSBMIntakeHopper.h"

#include "Components/PointLightComponent.h"
#include "Engine/GameInstance.h"
#include "GameFramework/PlayerController.h"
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
    return NSLOCTEXT("BM", "IntakeName", "蚓珀块自动投入口");
}

FText AJTSBMIntakeHopper::GetInteractionPrompt_Implementation(APawn* Pawn) const
{
    const auto* Perception = GetWorld()->GetSubsystem<UJTSMarsPerceptionSubsystem>();
    return Perception && Perception->HasFacilityFlag(AJTSWindrowTurner::PowerFlag)
        ? NSLOCTEXT("BM", "AutoIntake", "靠近 2 米自动投入全部蚓珀块")
        : NSLOCTEXT("BM", "IntakeOffline", "等待地表太阳能供电");
}

void AJTSBMIntakeHopper::UpdateDevice()
{
    const auto* Perception = GetWorld()->GetSubsystem<UJTSMarsPerceptionSubsystem>();
    if (!Perception || !Perception->HasFacilityFlag(AJTSWindrowTurner::PowerFlag)) return;
    auto* Expedition = GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>();
    if (!Expedition) return;
    const FVector Point = GetDeviceInteractionPoint();
    for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
    {
        const auto* Controller = It->Get();
        auto* Character = Controller ? Cast<AJTSCharacter>(Controller->GetPawn()) : nullptr;
        if (!UJTSMarsPerceptionSubsystem::IsActivePlayer(Character)
            || FVector::DistSquared(Character->GetActorLocation(), Point) > FMath::Square(IntakeRadius)
            || Character->GetInventoryComponent()->GetItemCount(EJTSItemId::Vermicake) <= 0) continue;
        FHitResult Hit;
        const FCollisionQueryParams Query(SCENE_QUERY_STAT(BMIntake), true, Character);
        if (GetWorld()->LineTraceSingleByChannel(Hit, Character->GetActorLocation(), Point, ECC_Visibility, Query)
            && Hit.GetActor() != this) continue;
        const auto Cue = Expedition->ConsumeMarsBMFeedstock(Character);
        if (Cue.WeightGrams > 0) MulticastIntake(Cue);
    }
}

void AJTSBMIntakeHopper::MulticastIntake_Implementation(FJTSBMIntakeCue Cue)
{
    if (GetNetMode() == NM_DedicatedServer) return;
    const bool bCrit = Cue.bSurge;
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
