#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "JTSFacilityPowerReveal.generated.h"
class AJTSFacilityController;
class AJTSGameState;
class AJTSCharacter;
class AJTSPlayerController;
class UJTSFacilityConditionComponent;
class UCameraComponent;
class AGameStateBase;

/**
 * Briefly frames a newly unlocked facility for eligible local players and restores their camera and input.
 * The server can listen to a facility activation or to expedition conditions. Condition reveals use
 * the expedition subsystem's saved flags to consume the event before broadcasting it.
 */
UCLASS(Blueprintable)
class SPACE_API AJTSFacilityPowerReveal : public AActor
{
    GENERATED_BODY()
public:
    AJTSFacilityPowerReveal();
    UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> SceneRoot;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UCameraComponent> Camera;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UJTSFacilityConditionComponent> Conditions;
    UPROPERTY(EditInstanceOnly) TObjectPtr<AJTSFacilityController> Source;
    /** Used when Conditions has requirements. The first completed state consumes this flag. */
    UPROPERTY(EditInstanceOnly) FName CompletedFlag;
    UPROPERTY(EditAnywhere) FVector CameraStart=FVector(700,850,500);
    UPROPERTY(EditAnywhere) FVector CameraEnd=FVector(380,520,360);
    UPROPERTY(EditAnywhere) FVector Focus=FVector(0,0,400);
    UPROPERTY(EditAnywhere, meta=(ClampMin="5", ClampMax="170")) float StartFieldOfView=54.f;
    UPROPERTY(EditAnywhere, meta=(ClampMin="5", ClampMax="170")) float EndFieldOfView=46.f;
    UPROPERTY(EditAnywhere) float Duration=4.f;
    UPROPERTY(EditAnywhere) float AudienceRadius=18000;
    UPROPERTY(EditAnywhere) bool bRequireInterior=false;
    /** Condition reveals can wait until an expedition member returns to this authored room. */
    UPROPERTY(EditInstanceOnly) TObjectPtr<class AJTSInteriorZone> AudienceZone;
    UPROPERTY(EditAnywhere) FText Notice;
    UPROPERTY(EditAnywhere, meta=(ClampMin="0", ClampMax="1")) float NoticeVerticalAnchor=1.f / 3.f;
    UPROPERTY(EditAnywhere) TObjectPtr<class USoundBase> PowerOnSound;
    UPROPERTY(EditAnywhere, meta=(ClampMin="0", ClampMax="1")) float SoundVolume=1.f;
protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(EEndPlayReason::Type Reason) override;
private:
    struct FLocalView
    {
        TWeakObjectPtr<AJTSPlayerController> Controller;
        TWeakObjectPtr<AJTSCharacter> Pawn;
        TWeakObjectPtr<AActor> PreviousTarget;
    };

    UFUNCTION() void OnPowerChanged(bool bActive);
    UFUNCTION() void OnConditionsChanged();
    TArray<AJTSCharacter*> GetAudience() const;
    UFUNCTION(NetMulticast, Reliable) void MulticastReveal(const TArray<AJTSCharacter*>& Audience);
    void BindGameState(AGameStateBase* NewState);
    void ReceiveInitialState();
    void EvaluateConditions(bool bPlayReveal);
    void CheckPendingAudience();
    bool IsInAudience(const AJTSCharacter* Pawn) const;
    bool CanView(const AJTSCharacter* Pawn) const;
    void StartLocalReveal();
    void UpdateCamera(float Alpha);
    void Advance();
    void Restore(const FLocalView& View, bool bBlend);

    TWeakObjectPtr<AJTSGameState> GameState;
    FTimerHandle InitialStateTimer;
    FTimerHandle AudienceTimer;
    FTimerHandle CameraTimer;
    double ReceivedAt=0;
    double StartedAt=0;
    bool bInitialStateReceived=false;
    bool bRevealConsumed=false;
    bool bWaitingForConditions=false;
    TArray<FLocalView> LocalViews;
};
