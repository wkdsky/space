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
 virtual void PostInitializeComponents() override;
 virtual void BeginPlay() override;
 virtual void EndPlay(const EEndPlayReason::Type Reason) override;
 virtual void CalcCamera(float DeltaTime,FMinimalViewInfo& OutResult) override;
 void AdvanceCrewReveal(float DeltaTime);
 bool ReturnToMenu(float DeltaTime);
 float GetHomeScrimOpacity() const;
 float GetLobbyOpacity() const;
 static constexpr float InteractiveOpacity=.65f;
 bool AcceptsCrewInput() const { return ReturnTime<0.f && GetLobbyOpacity()>=InteractiveOpacity; }
 class UStaticMeshComponent* NearestPad(const FVector& Position) const;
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
 UPROPERTY(EditInstanceOnly, Category="Presentation") TObjectPtr<class APointLight> CrewLight;
 UPROPERTY(EditInstanceOnly, Category="Presentation") TMap<TObjectPtr<class UMaterialInterface>,TObjectPtr<UMaterialInterface>> CrewFadeMaterials;
private:
 void FadeMesh(class UMeshComponent* Mesh,float Alpha);
 void ApplyPresentation();
 TMap<TWeakObjectPtr<UMeshComponent>,bool> HiddenCrew;
 TArray<TWeakObjectPtr<class UStaticMeshComponent>> Pads;
 TWeakObjectPtr<UStaticMeshComponent> PreviewPad;
 TWeakObjectPtr<AActor> PreviewActor;
 TWeakObjectPtr<APlayerController> ManagedController;
 float FullIntensity=0.f;
 float Fade=0.f;
 float Lineup=1.f;
 TWeakObjectPtr<UCameraComponent> ArrivalCamera;
 static constexpr float RevealDuration=1.15f;
 float ReturnTime=-1.f;
 double RevealStart=0.;
 float ReturnOrigin=RevealDuration;
 float ArrivalTime=0.f;
 bool bInstant=false;
 bool bOpeningFrame=true;
 bool bShowingAppearance=false;
 FTransform SavedCamera;
 float SavedFOV=50.f;
};
