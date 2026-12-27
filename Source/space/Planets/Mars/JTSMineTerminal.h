#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "space/Core/JTSMineProgress.h"
#include "space/Core/JTSWorkshopHistory.h"
#include "JTSMineTerminal.generated.h"

class AJTSMineStation;
class AJTSMineSettlement;

// Only awake sentries, patrols and deployed units require moving samples.
// The level already contains every sleeping sentry's transform.
USTRUCT()
struct FJTSMineTrack
{
    GENERATED_BODY()
    UPROPERTY() int32 Guard=-1;
    UPROPERTY() int32 Unit=-1;
    UPROPERTY() int32 Wave=-1;
    UPROPERTY() uint8 Tier=0;
    UPROPERTY() FVector_NetQuantize10 Local=FVector::ZeroVector;
    UPROPERTY() TObjectPtr<AActor> Body;
};

struct FJTSMineContact
{
    int32 Guard=-1,Unit=-1,Wave=-1,Tier=0;
    TWeakObjectPtr<AActor> Body;
    TWeakObjectPtr<class USkeletalMeshComponent> StandIn;
    FVector Point=FVector::ZeroVector,Goal=FVector::ZeroVector;
    float Remaining=0;
    bool Current=false;
};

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
    UPROPERTY(Replicated) TArray<FJTSMineTrack> Tracks;
    UPROPERTY(Replicated) TArray<uint8> GuardAlive;
    TMap<FIntVector,FJTSMineContact> Contacts;
    float Magnification=1;
    FVector2D LensOffset=FVector2D::ZeroVector;
    void ZoomAt(FVector2D Cursor,float Wheel);
    UFUNCTION(Server,Reliable) void Deploy(const TArray<int32>& Selection,int32 District,int32 Stage);
    virtual void CalcCamera(float DeltaTime,FMinimalViewInfo& OutResult) override;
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
    void RefreshFeed(AJTSMineSettlement& Mine,APlayerController& PC);
    void MoveFeed(const AJTSMineSettlement& Mine,float Dt);
    TArray<TWeakObjectPtr<UPrimitiveComponent>> HiddenBadges;
    FTimerHandle Timer;
    TSharedPtr<class SWidget> Screen;
    bool PreviousCursor=false;
    TFunction<void()> RestoreHud;
    TWeakObjectPtr<AActor> PreviousView;
    TArray<TWeakObjectPtr<AActor>> HiddenForView;
};
