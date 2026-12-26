#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "space/Core/JTSMineProgress.h"
#include "space/Core/JTSWorkshopHistory.h"
#include "JTSMineTerminal.generated.h"

class AJTSMineStation;

// One owner-only view per operator. The expedition owns all persistent state.
UCLASS()
class AJTSMineTerminal : public AActor
{
    GENERATED_BODY()
public:
    AJTSMineTerminal();
    float AvailableKg() const;
    static void Open(AJTSMineStation& Panel,APawn& Pawn);
    UPROPERTY(Replicated) TObjectPtr<AJTSMineStation> Station;
    UPROPERTY(Replicated) FJTSWorkshop Shop;
    UPROPERTY(Replicated) TArray<FJTSMineUnit> Team;
    UPROPERTY(Replicated) TArray<FJTSMinePlant> Sites;
    UPROPERTY(Replicated) TArray<FJTSMineWave> Enemies;
    UPROPERTY(Replicated) FIntPoint Supply=FIntPoint::ZeroValue;
    UPROPERTY(Replicated) int32 Capacity=0;
    UPROPERTY(Replicated) FString Notice;
    UPROPERTY(Replicated) TArray<int32> UndoLoss;
    UFUNCTION(Server,Reliable) void ServerTryPurchaseReclaimSkill(int32 SkillId,int32 ExpectedLevel);
    UFUNCTION(Server,Reliable) void Undo(int32 Revision,const TArray<int32>& Consent);
    UFUNCTION(Server,Reliable) void Submit(const FShopOrder& Order);
    virtual void BeginPlay() override;
    virtual void EndPlay(EEndPlayReason::Type Reason) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
private:
    FJTSWorkshopHistory History;
    bool Allowed() const;
    void Refresh();
    void Show();
    FTimerHandle Timer;
    TSharedPtr<class SWidget> Screen;
    bool PreviousCursor=false;
};
