#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "JTSPreLaunchLobbyStage.generated.h"

/** Crew camera and spawn pads; scene geometry belongs to the map. */
UCLASS()
class SPACE_API AJTSPreLaunchLobbyStage : public AActor
{
 GENERATED_BODY()
public:
 AJTSPreLaunchLobbyStage();
 virtual void CalcCamera(float DeltaTime,FMinimalViewInfo& OutResult) override;
 void AdvanceCrewReveal(float DeltaTime,const APawn* LocalPawn);
 bool ReturnToMenu(float DeltaTime);
 bool IsRevealingCrew() const { return !bArrivalComplete; }
 UFUNCTION(BlueprintPure) FVector GetPresentationPosition(int32 SlotIndex) const;
 /** Local presentation camera only; offsets are relative to the selected crew member. */
 void ShowAppearance(AActor* Target,bool bHeadView);
 void RestoreCamera();
 UPROPERTY(EditAnywhere, Category="Appearance") FTransform AppearanceFullView;
 UPROPERTY(EditAnywhere, Category="Appearance") FTransform AppearanceHeadView;
 UPROPERTY(EditAnywhere, Category="Appearance") float AppearanceFOV=50.f;
 UPROPERTY(VisibleAnywhere) TObjectPtr<class UCameraComponent> LobbyCamera;
 UPROPERTY(EditAnywhere) TArray<FVector> PresentationOffsets;
 UPROPERTY(EditAnywhere) FRotator PresentationRotation;
 UPROPERTY(EditInstanceOnly, Category="Presentation") TObjectPtr<class ACameraActor> DepartureView;
private:
 TWeakObjectPtr<UCameraComponent> ArrivalCamera;
 static constexpr float RevealDuration=2.1f;
 float ArrivalWait=0.f;
 float ArrivalTime=0.f;
 bool bArrivalComplete=false;
 bool bShowingAppearance=false;
 FTransform SavedCamera;
 float SavedFOV=50.f;
};
