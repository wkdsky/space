#include "space/World/JTSPreLaunchLobbyStage.h"
#include "Camera/CameraComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "space/Systems/JTSLocalProfileSubsystem.h"
AJTSPreLaunchLobbyStage::AJTSPreLaunchLobbyStage()
{
 RootComponent=CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
 LobbyCamera=CreateDefaultSubobject<UCameraComponent>(TEXT("LobbyCamera"));
 LobbyCamera->SetupAttachment(RootComponent);
 LobbyCamera->bConstrainAspectRatio=false;
}
FVector AJTSPreLaunchLobbyStage::GetPresentationPosition(int32 Index) const
{
 return GetActorTransform().TransformPosition(PresentationOffsets.IsValidIndex(Index) ? PresentationOffsets[Index] : FVector::ZeroVector);
}
// Only the visible local lobby advances this clock. Travel, possession and
// duplicate camera queries must all return the same opening shot.
void AJTSPreLaunchLobbyStage::AdvanceCrewReveal(float DeltaTime,const APawn* Pawn)
{
 if (bArrivalComplete || !ArrivalCamera.IsValid()) return;
 // A joining client can see the lobby before its pawn arrives. Hold the
 // ship shot until replication places that pawn, with a bounded fallback.
 const float Step=FMath::Clamp(DeltaTime,0.f,1.f/15.f);
 if (ArrivalTime==0.f)
 {
  const bool bOnPad=Pawn && PresentationOffsets.ContainsByPredicate([this,Pawn](const FVector& Pad)
  {
   return FVector::DistSquared2D(GetActorTransform().TransformPosition(Pad),Pawn->GetActorLocation())<FMath::Square(85.);
  });
  ArrivalWait+=Step;
  if ((bOnPad && ArrivalWait>=.16f) || ArrivalWait>=2.f) ArrivalTime=Step;
 }
 else ArrivalTime+=Step;
}

// Reverse the same clock, including an early exit during the reveal.
// Let the last menu pose render before requesting travel.
bool AJTSPreLaunchLobbyStage::ReturnToMenu(float DeltaTime)
{
 if (!ArrivalCamera.IsValid() || ArrivalTime<=0.f) return true;
 bArrivalComplete=false;
 const float Step=FMath::Clamp(DeltaTime,0.f,1.f/15.f);
 ArrivalTime=FMath::Max(0.f,FMath::Min(ArrivalTime,RevealDuration)-Step*1.2f);
 return false;
}

void AJTSPreLaunchLobbyStage::CalcCamera(float DeltaTime,FMinimalViewInfo& OutResult)
{
 // Only change the local POV. The authored crew camera remains the target
 // for outfit previews and departure even if either interrupts the reveal.
 LobbyCamera->GetCameraView(DeltaTime,OutResult);
 if (bArrivalComplete) return;
 if (!ArrivalCamera.IsValid())
 {
  for (auto* C:GetComponentsByTag(UCameraComponent::StaticClass(),TEXT("Arrival")))
  {
   if (C!=LobbyCamera.Get()) { ArrivalCamera=Cast<UCameraComponent>(C); break; }
  }
  const auto* Local=GetGameInstance() ? GetGameInstance()->GetSubsystem<UJTSLocalProfileSubsystem>() : nullptr;
  if (!ArrivalCamera.IsValid() || (Local && Local->Profile && Local->Profile->bReducedMotion))
  {
   bArrivalComplete=true;
   return;
  }
 }

 if (ArrivalTime>=RevealDuration) { bArrivalComplete=true; return; }
 const float T=ArrivalTime/RevealDuration;
 const float Travel=T*T*T*(T*(6.f*T-15.f)+10.f);

 const auto* Start=ArrivalCamera.Get();
 const FVector From=Start->GetComponentLocation();
 const FVector To=OutResult.Location;
 OutResult.Location=FMath::Lerp(From,To,Travel);
 // Bow away from the crew as we cross the apron. Drive pitch and yaw
 // independently so an upward tilt never introduces banking.
 const float Arc=4.f*Travel*(1.f-Travel);
 const auto Span=FVector::Dist2D(From,To);
 const FVector Forward=OutResult.Rotation.Vector().GetSafeNormal2D();
 OutResult.Location+=Span*Arc*(.038*FVector::UpVector-.15*Forward);
 const FRotator Opening=Start->GetComponentRotation();
 OutResult.Rotation=Opening+(OutResult.Rotation-Opening).GetNormalized()*Travel;
 OutResult.FOV=FMath::Lerp(Start->FieldOfView,OutResult.FOV,Travel);
}

void AJTSPreLaunchLobbyStage::ShowAppearance(AActor* Target,bool bHeadView)
{
 if (!Target) return;
 bArrivalComplete=true;
 if (!bShowingAppearance)
 {
  SavedCamera=LobbyCamera->GetRelativeTransform();
  SavedFOV=LobbyCamera->FieldOfView;
  bShowingAppearance=true;
 }
 const FTransform& View=bHeadView ? AppearanceHeadView : AppearanceFullView;
 LobbyCamera->SetWorldTransform(View*Target->GetActorTransform());
 LobbyCamera->SetFieldOfView(AppearanceFOV);
}
void AJTSPreLaunchLobbyStage::RestoreCamera()
{
 if (!bShowingAppearance) return;
 LobbyCamera->SetRelativeTransform(SavedCamera);
 LobbyCamera->SetFieldOfView(SavedFOV);
 bShowingAppearance=false;
}
