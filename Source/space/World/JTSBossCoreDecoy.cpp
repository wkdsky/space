#include "space/World/JTSBossCoreDecoy.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Engine/DamageEvents.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "Net/UnrealNetwork.h"
#include "space/Characters/JTSPlanetBoss.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Player/JTSCharacter.h"
AJTSBossCoreDecoy::AJTSBossCoreDecoy() { bReplicates=true; SetReplicateMovement(true); Mesh=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Core")); SetRootComponent(Mesh); Mesh->SetCollisionProfileName(TEXT("BlockAllDynamic")); }
void AJTSBossCoreDecoy::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    RefreshIdentity();
}

void AJTSBossCoreDecoy::BeginPlay()
{
    Super::BeginPlay();
    RefreshIdentity();
}

void AJTSBossCoreDecoy::EndPlay(const EEndPlayReason::Type Reason)
{
    GetWorldTimerManager().ClearAllTimersForObject(this);
    Super::EndPlay(Reason);
}

void AJTSBossCoreDecoy::RefreshIdentity()
{
    const int32 Plate = Mesh->GetMaterialIndex(PlateSlot);
    if (Plate != INDEX_NONE) Mesh->SetMaterial(Plate, bOriginal ? FactoryPlate.Get() : nullptr);
    Extinguish();
    if (!GetWorld()->IsGameWorld())
    {
        const int32 Lamp = Mesh->GetMaterialIndex(IndicatorSlot);
        if (bOriginal && Lamp != INDEX_NONE) Mesh->SetMaterial(Lamp, ActiveIndicator);
        return;
    }
    if (!HasActorBegunPlay() && !IsActorBeginningPlay()) return;
    GetWorldTimerManager().ClearAllTimersForObject(this);
    if (bOriginal && GetNetMode() != NM_DedicatedServer)
    {
        GetWorldTimerManager().SetTimer(TestTimer, this, &ThisClass::SelfTest, 2.4f, true, .12f);
        if (IlluminatedPlate)
            GetWorldTimerManager().SetTimer(PlateTimer, this, &ThisClass::UpdateLocalPlate, .1f, true, 0.f);
    }
}

void AJTSBossCoreDecoy::UpdateLocalPlate()
{
    const int32 Slot = Mesh->GetMaterialIndex(PlateSlot);
    UMaterialInterface* Material = IsNameplateLit(UGameplayStatics::GetPlayerPawn(this, 0))
        ? IlluminatedPlate.Get() : FactoryPlate.Get();
    if (Slot != INDEX_NONE && Mesh->GetMaterial(Slot) != Material) Mesh->SetMaterial(Slot, Material);
}

void AJTSBossCoreDecoy::SelfTest()
{
    Flash();
    const APawn* Viewer = UGameplayStatics::GetPlayerPawn(this, 0);
    if (!Viewer || FVector::DistSquared(Viewer->GetActorLocation(), GetActorLocation()) > FMath::Square(550.f)) return;
    const auto* Inventory = Viewer->FindComponentByClass<UJTSInventoryComponent>();
    if (Inventory && Inventory->GetActiveItemId() == EJTSItemId::PortableCommunicator)
        GetWorldTimerManager().SetTimer(EchoTimer, this, &ThisClass::Flash, .31f);
}

void AJTSBossCoreDecoy::Flash()
{
    const int32 Lamp = Mesh->GetMaterialIndex(IndicatorSlot);
    if (Lamp != INDEX_NONE) Mesh->SetMaterial(Lamp, ActiveIndicator);
    if (FactoryTone) UGameplayStatics::PlaySoundAtLocation(this, FactoryTone, GetActorLocation());
    GetWorldTimerManager().SetTimer(FlashTimer, this, &ThisClass::Extinguish, .16f);
}

void AJTSBossCoreDecoy::Extinguish()
{
    const int32 Lamp = Mesh->GetMaterialIndex(IndicatorSlot);
    if (Lamp != INDEX_NONE) Mesh->SetMaterial(Lamp, nullptr);
}

bool AJTSBossCoreDecoy::IsNameplateLit(const APawn* V) const
{
    const auto* I=V?V->FindComponentByClass<UJTSInventoryComponent>():nullptr;
    if (!bOriginal || !I || !I->IsWaistLampEquipped() || FVector::DistSquared(V->GetActorLocation(),GetActorLocation())>FMath::Square(1400.f)) return false;
    const FVector Eye=V->GetPawnViewLocation(), D=(GetActorLocation()-Eye).GetSafeNormal();
    if (FVector::DotProduct(V->GetViewRotation().Vector(),D)<.7f) return false;
    FHitResult H; FCollisionQueryParams Q(SCENE_QUERY_STAT(CoreNameplate),false,V); Q.AddIgnoredActor(this); if (Boss) Q.AddIgnoredActor(Boss);
    return !GetWorld()->LineTraceSingleByChannel(H,Eye,GetActorLocation(),ECC_Visibility,Q);
}
float AJTSBossCoreDecoy::TakeDamage(float D,const FDamageEvent& E,AController* C,AActor* Causer)
{
    if (!HasAuthority() || D<=0 || !Boss || Boss->Health->IsDead()) return 0;
    if (bOriginal) return Boss->TakeDamage(D,E,C,this);
    for (TActorIterator<AJTSCharacter> It(GetWorld());It;++It) if (FVector::DistSquared(It->GetActorLocation(),GetActorLocation())<FMath::Square(350.f)) It->GetHealthComponent()->ApplyDamage(ExplosionDamage,C,this);
    Destroy(); return D;
}
bool AJTSBossCoreDecoy::CanReceiveMeleeHit_Implementation(APawn* P) const { const auto* H=P?P->FindComponentByClass<UJTSHealthComponent>():nullptr; return Boss && !Boss->Health->IsDead() && H && !H->IsDead(); }
void AJTSBossCoreDecoy::ReceiveMeleeHit_Implementation(APawn* P,EJTSMeleeAttackType Type) { if (HasAuthority() && CanReceiveMeleeHit_Implementation(P)) TakeDamage(Type==EJTSMeleeAttackType::Tool?24:10,FDamageEvent(),P->GetController(),P); }
FText AJTSBossCoreDecoy::GetMeleeTargetDisplayName_Implementation() const { return NSLOCTEXT("JTS","CorePod","坩埚核心"); }
FText AJTSBossCoreDecoy::GetMeleeTargetPrompt_Implementation(APawn*) const { return FText::GetEmpty(); }
void AJTSBossCoreDecoy::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const { Super::GetLifetimeReplicatedProps(OutLifetimeProps); DOREPLIFETIME(AJTSBossCoreDecoy,Boss); DOREPLIFETIME(AJTSBossCoreDecoy,bOriginal); }
