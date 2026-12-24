#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "space/Core/JTSWorkshop.h"
#include "JTSWorkshopProjectionComponent.generated.h"

struct FWorkshopDisplay;

/** Read-only miniature of the shared factory. Its lifetime follows the central station. */
UCLASS()
class UJTSWorkshopProjectionComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    void Publish(const FJTSWorkshop& Live,bool bFull);
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
private:
    UPROPERTY(ReplicatedUsing=Render) FJTSWorkshop Shop;
    UPROPERTY(ReplicatedUsing=Render) bool bFleetFull=false;
    UFUNCTION() void Render();
    TSharedPtr<FWorkshopDisplay> Display;
};
