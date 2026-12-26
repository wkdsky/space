#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "JTSEMPProjectile.generated.h"

class UJTSNoctisComponent;
class AJTSInteriorZone;

UCLASS()
class UJTSEMPFlight : public UProjectileMovementComponent
{
    GENERATED_BODY()
public:
    TWeakObjectPtr<AJTSInteriorZone> Hall;
    virtual FVector ComputeAcceleration(const FVector& InVelocity, float DeltaTime) const override;
};

UCLASS()
class AJTSEMPProjectile : public AActor
{
    GENERATED_BODY()
public:
    AJTSEMPProjectile();
    void Launch(UJTSNoctisComponent* Arena, AJTSInteriorZone* Hall, const FVector& Direction);
private:
    UPROPERTY() TObjectPtr<class USphereComponent> Shell;
    UPROPERTY() TObjectPtr<class UStaticMeshComponent> Body;
    UPROPERTY() TObjectPtr<UJTSEMPFlight> Movement;
    TWeakObjectPtr<UJTSNoctisComponent> Encounter;
    UFUNCTION() void Impact(const FHitResult& Hit);
};
