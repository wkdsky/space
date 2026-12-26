#include "space/Items/JTSExpeditionKeyPickup.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Sound/SoundAttenuation.h"
#include "TimerManager.h"
#include "space/Core/JTSGameState.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Modes/JTSGameplayGameModeBase.h"
#include "space/Player/JTSCharacter.h"
#include "space/Ships/JTSSpacecraftActor.h"
#include "space/Components/JTSBossStasisPresentationComponent.h"

AJTSExpeditionKeyPickup::AJTSExpeditionKeyPickup()
{
	PrimaryActorTick.bCanEverTick = false; bReplicates = true; SetReplicateMovement(true);
	SetNetCullDistanceSquared(FMath::Square(30000.f));
	InteractionVolume = CreateDefaultSubobject<USphereComponent>(TEXT("InteractionVolume")); SetRootComponent(InteractionVolume);
	InteractionVolume->InitSphereRadius(40);
	InteractionVolume->SetCollisionObjectType(ECC_WorldDynamic);
	InteractionVolume->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	InteractionVolume->SetCollisionResponseToAllChannels(ECR_Ignore);
	InteractionVolume->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	InteractionVolume->SetGenerateOverlapEvents(false); InteractionVolume->SetCanEverAffectNavigation(false);
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CardMesh")); Mesh->SetupAttachment(RootComponent);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision); Mesh->SetCanEverAffectNavigation(false);
}
void AJTSExpeditionKeyPickup::BeginPlay()
{
	Super::BeginPlay();
	if (AActor* Source = GetOwner())
		if (auto* View = Source->FindComponentByClass<UJTSBossStasisPresentationComponent>())
			View->HandOffCollar();
	if (HasAuthority() && bCollectOnContact)
	{
		InteractionVolume->OnComponentBeginOverlap.AddDynamic(this, &ThisClass::OnContact);
		InteractionVolume->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
		InteractionVolume->SetGenerateOverlapEvents(true);
		if (bCollected) return;
	}
	if (GetNetMode() == NM_DedicatedServer || BeaconIntensity <= 0) return;
	Beacon = NewObject<UPointLightComponent>(this);
	Beacon->SetupAttachment(RootComponent);
	Beacon->SetRelativeLocation(FVector(0, 0, 35));
	Beacon->SetLightColor(BeaconColor);
	Beacon->SetAttenuationRadius(500);
	Beacon->SetCastShadows(false);
	Beacon->RegisterComponent();
	BeaconMaterial = Mesh->CreateDynamicMaterialInstance(BeaconMaterialSlot);
	PulseBeacon();
	GetWorldTimerManager().SetTimer(BeaconTimer, this, &ThisClass::PulseBeacon, .045f, true);
	if (BeaconSound)
	{
		auto* Attenuation = NewObject<USoundAttenuation>(this);
		Attenuation->Attenuation.AttenuationShapeExtents = FVector(400, 0, 0);
		Attenuation->Attenuation.FalloffDistance = 1800;
		UGameplayStatics::PlaySoundAtLocation(this, BeaconSound, GetActorLocation(), 1.f, 1.f, 0.f, Attenuation);
	}
}
void AJTSExpeditionKeyPickup::PulseBeacon()
{
	const float Phase = FMath::Cos(GetWorld()->GetTimeSeconds() * 2.f * UE_PI * 2.f);
	const float Flash = .18f + .82f * FMath::Pow((1.f + Phase) * .5f, 2.f);
	Beacon->SetIntensity(BeaconIntensity * Flash);
	if (BeaconMaterial) BeaconMaterial->SetScalarParameterValue(TEXT("BeaconPulse"), Flash);
}
bool AJTSExpeditionKeyPickup::CanInteract_Implementation(APawn* Pawn) const
{
	const auto* Character = Cast<AJTSCharacter>(Pawn);
	const auto* State = GetWorld()->GetGameState<AJTSGameState>();
	return !bCollected && !ImportantItemId.IsNone() && Character && !Character->GetHealthComponent()->IsDead()
		&& FVector::DistSquared(Pawn->GetActorLocation(), GetActorLocation()) < FMath::Square(350.f)
		&& (!State || !State->HasImportantItem(ImportantItemId));
}
FText AJTSExpeditionKeyPickup::GetInteractionPrompt_Implementation(APawn*) const
{
	if (ImportantItemId == FJTSMineProgress::LogisticsChip())
		return NSLOCTEXT("JTS", "MineChipPickup", "[E] 拾取物流芯片 · AUTH-N1");
	return NSLOCTEXT("JTS", "ImportantPickupAction", "[E] 拾取");
}
void AJTSExpeditionKeyPickup::Interact_Implementation(APawn* Pawn)
{
	if (!HasAuthority() || !CanInteract_Implementation(Pawn)) return;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(ImportantItemPickup), false, Pawn); Query.AddIgnoredActor(this);
	FHitResult Hit;
	if (GetWorld()->LineTraceSingleByChannel(Hit, Pawn->GetPawnViewLocation(), GetActorLocation(), ECC_Visibility, Query)) return;
	Collect();
}
void AJTSExpeditionKeyPickup::OnContact(UPrimitiveComponent*, AActor* OtherActor, UPrimitiveComponent*,
	int32, bool, const FHitResult&)
{
	auto* Pawn = Cast<APawn>(OtherActor);
	if (HasAuthority() && bCollectOnContact && CanInteract_Implementation(Pawn)) Collect();
}
void AJTSExpeditionKeyPickup::Collect()
{
	auto* Mode = GetWorld()->GetAuthGameMode<AJTSGameplayGameModeBase>();
	if (!Mode || bCollected) return;
	bCollected = true;
	if (!Mode->GrantImportantItem(ImportantItemId, PickupNotice))
	{
		bCollected = false;
		return;
	}
	if (const auto* State = GetWorld()->GetGameState<AJTSGameState>(); State && State->GetActiveSpacecraft())
		State->GetActiveSpacecraft()->DepositResourceAmounts(ResourceReward);
	InteractionVolume->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (BeaconAfterCollectionSeconds > 0.f)
		SetLifeSpan(BeaconAfterCollectionSeconds);
	else Destroy();
}
