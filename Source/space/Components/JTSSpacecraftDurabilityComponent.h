#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/NetSerialization.h"
#include "space/Items/JTSResourceType.h"
#include "JTSSpacecraftDurabilityComponent.generated.h"

/** Most recent non-thermal contact. Zero serial cancels any presentation in progress. */
USTRUCT()
struct FJTSHullImpact
{
    GENERATED_BODY()

    UPROPERTY() uint16 Serial = 0;
    UPROPERTY() FVector_NetQuantizeNormal ShipLocalHitDir = FVector::ForwardVector;
    // Zero for generic damage without a contact point. Resolve against the visual hull locally.
    UPROPERTY() FVector_NetQuantize10 LocalPoint = FVector::ZeroVector;
    UPROPERTY() float DamageFraction = 0.f;
};

/** Hull damage is authoritative; disabled ships preserve inertial velocity. */
UCLASS(ClassGroup=(Ship),meta=(BlueprintSpawnableComponent))
class SPACE_API UJTSSpacecraftDurabilityComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UJTSSpacecraftDurabilityComponent();
    UPROPERTY(EditAnywhere) float MaximumHull=600;
    UPROPERTY(EditAnywhere) TMap<EJTSResourceType,int32> ReconstructionCosts;
    UPROPERTY(Replicated,BlueprintReadOnly) float Hull=600;
    UPROPERTY(Replicated,BlueprintReadOnly) bool bDisabled=false;
    UPROPERTY(Replicated,BlueprintReadOnly) float EstimatedSurvivalSeconds=0;
    UFUNCTION(BlueprintCallable,BlueprintAuthorityOnly) bool Reconstruct(APawn* Pawn);
    void ProcessSolarSegment(const FVector& Start, double Seconds, double Remaining = 0.);
    void RestoreHull(float Value);
    const FJTSHullImpact& GetImpact() const { return Impact; }
    void RecordCollision(const FHitResult& Hit);
protected:
    virtual void BeginPlay() override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
private:
    UPROPERTY(Replicated, Transient) FJTSHullImpact Impact;
    uint16 LastSerial = 0;
    FVector PendingPointOffset = FVector::ZeroVector;
    UFUNCTION() void OnPointDamage(AActor* Actor, float Damage, AController* Instigator, FVector Location,
        UPrimitiveComponent* Component, FName Bone, FVector ShotDirection, const UDamageType* Type, AActor* Causer);
    void RecordImpact(AActor* Causer, FVector Offset, float Fraction);
    TOptional<FVector> LastSolarPosition;
    double NextSolarSample = 0., LastSolarRate = 0.;
    double PendingSolarDamage = 0., SolarBatchSeconds = 0.;
    UFUNCTION() void OnDamage(AActor* Actor,float Damage,const UDamageType* Type,AController* Instigator,AActor* Causer);
    double LastDamageTime=-100;
    float RecentDamageRate=0;
};
