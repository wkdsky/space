#pragma once
#include "CoreMinimal.h"

struct FJTSWorkshop;
struct FShopMachine;
struct FSlateBrush;

// Local monitor scene. Only the replicated workshop snapshot drives production.
class FJTSWorkshopScene
{
public:
    FJTSWorkshopScene();
    ~FJTSWorkshopScene();
    void Update(const FJTSWorkshop& Shop, const FShopMachine* Preview, FVector2D Pan, float Zoom, double Time);
    const FSlateBrush& Floor() const;
    const FSlateBrush& Rack() const;
    bool Ready() const;
private:
    struct FStage;
    TUniquePtr<FStage> Stage;
};
