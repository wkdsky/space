#include "space/Components/JTSSpacecraftDurabilityComponent.h"
#include "Engine/World.h"
#include "space/World/JTSSpaceWorldManager.h"
#include "space/Components/JTSCompressedSpaceComponent.h"
#include "Engine/GameInstance.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"
#include "space/Ships/JTSSpacecraftActor.h"
#include "space/Player/JTSCharacter.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Items/JTSItemDefinitionLibrary.h"
#include "space/Core/JTSGameState.h"
#include "space/Systems/JTSExpeditionSubsystem.h"
UJTSSpacecraftDurabilityComponent::UJTSSpacecraftDurabilityComponent() { SetIsReplicatedByDefault(true); PrimaryComponentTick.bCanEverTick=false; }
void UJTSSpacecraftDurabilityComponent::BeginPlay()
{
    Super::BeginPlay();
    if (GetOwner()->HasAuthority())
    {
        Hull=MaximumHull;
        GetOwner()->OnTakePointDamage.AddDynamic(this, &ThisClass::OnPointDamage);
        GetOwner()->OnTakeAnyDamage.AddDynamic(this,&ThisClass::OnDamage);
    }
}

void UJTSSpacecraftDurabilityComponent::OnPointDamage(AActor* Actor, float, AController*, FVector Location,
    UPrimitiveComponent*, FName, FVector, const UDamageType*, AActor*)
{
    // AActor broadcasts the point delegate immediately before the common damage delegate.
    PendingPointOffset = Location - Actor->GetActorLocation();
}

void UJTSSpacecraftDurabilityComponent::RecordImpact(AActor* Causer, FVector Offset, float Fraction)
{
    AActor* Ship = GetOwner();
    if (Causer)
    {
        const auto* Manager = AJTSSpaceWorldManager::FindSpaceWorldManager(Ship);
        if (Manager && Manager->CompressedSpace && Manager->CompressedSpace->Star.Core.Get() == Causer) return;
    }
    const FTransform Pose = Ship->GetActorTransform();
    Impact.LocalPoint = Pose.InverseTransformVector(Offset);
    if (Offset.IsNearlyZero() && IsValid(Causer)) Offset = Causer->GetActorLocation() - Pose.GetLocation();
    Impact.ShipLocalHitDir = Pose.InverseTransformVectorNoScale(Offset).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
    Impact.DamageFraction = Fraction;
    // Keep the counter across restores even if reset and the next hit replicate in one frame.
    if (++LastSerial == 0) ++LastSerial;
    Impact.Serial = LastSerial;
}

void UJTSSpacecraftDurabilityComponent::RecordCollision(const FHitResult& Hit)
{
    if (!GetOwner()->HasAuthority() || bDisabled || !Hit.IsValidBlockingHit()) return;
    RecordImpact(Hit.GetActor(), Hit.ImpactPoint - GetOwner()->GetActorLocation(), 0.f);
    GetOwner()->ForceNetUpdate();
}

void UJTSSpacecraftDurabilityComponent::OnDamage(AActor*,float Damage,const UDamageType*,AController*,AActor* Causer)
{
    const FVector Offset = PendingPointOffset;
    PendingPointOffset = FVector::ZeroVector;
    if (!GetOwner()->HasAuthority() || bDisabled || !FMath::IsFinite(Damage) || Damage<=0) return;
    RecordImpact(Causer, Offset, FMath::Clamp(Damage / FMath::Max(MaximumHull, 1.f), 0.f, 1.f));
    const double Now=GetWorld()->GetTimeSeconds();
    RecentDamageRate=Now-LastDamageTime>3?Damage: FMath::Lerp(RecentDamageRate,Damage/FMath::Max(.2,Now-LastDamageTime),.4f);
    Hull=FMath::Max(0.f,Hull-Damage); bDisabled=Hull<=0;
    EstimatedSurvivalSeconds=Hull/FMath::Max(1.f,RecentDamageRate); LastDamageTime=Now;
    GetOwner()->ForceNetUpdate();
    const auto* State = GetWorld()->GetGameState<AJTSGameState>();
    if (bDisabled && (!State || !State->GetSolarHeat().IsTerminal()))
        GetWorld()->GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>()->RequestSave();
}
void UJTSSpacecraftDurabilityComponent::RestoreHull(float Value)
{
    if (!GetOwner()->HasAuthority()) return;
    Hull = FMath::Clamp(Value, 0.f, MaximumHull);
    bDisabled = Hull <= 0;
    Impact = {};
    GetOwner()->ForceNetUpdate();
}
bool UJTSSpacecraftDurabilityComponent::Reconstruct(APawn* Pawn)
{
    if (const auto* State = GetWorld()->GetGameState<AJTSGameState>(); State && State->GetSolarHeat().IsTerminal()) return false;
    auto* Ship=Cast<AJTSSpacecraftActor>(GetOwner()); auto* C=Cast<AJTSCharacter>(Pawn);
    if (!Ship || !Ship->HasAuthority() || !bDisabled || !C || C->GetHealthComponent()->IsDead()
        || FVector::DistSquared(C->GetActorLocation(),Ship->GetActorLocation())>FMath::Square(1800.f)) return false;
    TArray<UJTSInventoryComponent*> Nearby;
    for (TActorIterator<AJTSCharacter> It(GetWorld());It;++It)
        if (!It->GetHealthComponent()->IsDead() && FVector::DistSquared(It->GetActorLocation(),Ship->GetActorLocation())<=FMath::Square(1800.f)) Nearby.Add(It->GetInventoryComponent());
    TMap<EJTSResourceType,int32> ShipCosts;
    for (const auto& Cost:ReconstructionCosts)
    {
        if (Cost.Value<0) return false;
        int64 Available=Ship->GetResourceAmount(Cost.Key);
        for (const auto* I:Nearby) Available+=I->GetResourceAmount(Cost.Key);
        if (Available<Cost.Value) return false;
        const int32 FromShip = FMath::Min(Cost.Value,Ship->GetResourceAmount(Cost.Key));
        if (FromShip > 0) ShipCosts.Add(Cost.Key, FromShip);
    }
    // A free repair or a repair funded entirely by nearby crew has no ship debit.
    if (!ShipCosts.IsEmpty() && !Ship->TryConsumeResourceAmounts(ShipCosts)) return false;
    for (const auto& Cost:ReconstructionCosts)
    {
        int32 Remaining=Cost.Value-ShipCosts.FindRef(Cost.Key);
        for (auto* I:Nearby) { const int32 Take=FMath::Min(Remaining,I->GetResourceAmount(Cost.Key)); if (Take) I->TryRemoveItem(UJTSItemDefinitionLibrary::GetItemIdForResource(Cost.Key),Take); Remaining-=Take; }
    }
    RestoreHull(MaximumHull); EstimatedSurvivalSeconds=0; Ship->ForceNetUpdate();
    GetWorld()->GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>()->RequestSave(); return true;
}
void UJTSSpacecraftDurabilityComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const { Super::GetLifetimeReplicatedProps(OutLifetimeProps); DOREPLIFETIME(UJTSSpacecraftDurabilityComponent,Impact); DOREPLIFETIME(UJTSSpacecraftDurabilityComponent,Hull); DOREPLIFETIME(UJTSSpacecraftDurabilityComponent,bDisabled); DOREPLIFETIME(UJTSSpacecraftDurabilityComponent,EstimatedSurvivalSeconds); }
