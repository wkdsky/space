#include "space/World/JTSPreLaunchLobbyStage.h"
#include "Camera/CameraComponent.h"
#include "space/World/JTSEntryPresentationStage.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/LightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/PointLight.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "Misc/App.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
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
void AJTSPreLaunchLobbyStage::PostInitializeComponents()
{
 Super::PostInitializeComponents();
 if (GetNetMode()==NM_DedicatedServer) return;
 for (auto* Component:GetComponentsByTag(UCameraComponent::StaticClass(),TEXT("Arrival")))
 {
  if (Component!=LobbyCamera.Get()) { ArrivalCamera=Cast<UCameraComponent>(Component); break; }
 }
 const auto* Local=GetGameInstance() ? GetGameInstance()->GetSubsystem<UJTSLocalProfileSubsystem>() : nullptr;
 bInstant=!ArrivalCamera.IsValid() || (Local && Local->Profile && Local->Profile->bReducedMotion);
 if (bInstant) { ArrivalTime=RevealDuration; Fade=1.f; }
}

void AJTSPreLaunchLobbyStage::BeginPlay()
{
 Super::BeginPlay();
 if (GetNetMode()==NM_DedicatedServer) return;
 for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
  if (It->ActorHasTag(TEXT("CrewPad"))) Pads.Add(It->GetStaticMeshComponent());
 if (CrewLight) FullIntensity=CrewLight->GetLightComponent()->Intensity;
 ApplyPresentation();
 // Client possession can happen after the first viewport draw. Keep automatic
 // pawn camera management off only for the lifetime of this room.
 if (auto* PC=GetWorld()->GetFirstPlayerController(); PC && PC->IsLocalController())
 {
  if (PC->bAutoManageActiveCameraTarget)
  {
   PC->bAutoManageActiveCameraTarget=false;
   ManagedController=PC;
  }
  PC->SetViewTarget(this);
  if (PC->PlayerCameraManager) PC->PlayerCameraManager->UpdateCamera(0.f);
 }
}

void AJTSPreLaunchLobbyStage::EndPlay(const EEndPlayReason::Type Reason)
{
 if (auto* PC=ManagedController.Get()) PC->bAutoManageActiveCameraTarget=true;
 if (auto* LocalPC=GetWorld()->GetFirstPlayerController())
 {
  for (const auto& Pair:HiddenCrew)
   if (auto* Mesh=Pair.Key.Get())
   {
    LocalPC->HiddenPrimitiveComponents.RemoveSingle(Mesh);
    Mesh->SetCastShadow(Pair.Value);
   }
 }
 HiddenCrew.Reset();
 Super::EndPlay(Reason);
}

void AJTSPreLaunchLobbyStage::FadeMesh(UMeshComponent* Mesh,float Alpha)
{
 if (!Mesh) return;
 // Keep both pad and suit render proxies warm during travel. Local camera
 // filtering keeps even the fallback material out of the opening shot.
 const bool bFullyFaded=Alpha<=.01f;
 if (auto* PC=GetWorld()->GetFirstPlayerController(); PC && PC->IsLocalController())
 {
  if (bFullyFaded && !HiddenCrew.Contains(Mesh))
  {
   HiddenCrew.Add(Mesh,Mesh->CastShadow!=0);
   PC->HiddenPrimitiveComponents.Add(Mesh);
   Mesh->SetCastShadow(false);
  }
  else if (!bFullyFaded)
  {
   bool bShadow=false;
   if (HiddenCrew.RemoveAndCopyValue(Mesh,bShadow))
   {
    PC->HiddenPrimitiveComponents.RemoveSingle(Mesh);
    Mesh->SetCastShadow(bShadow);
   }
  }
 }
 static const FName Opacity(TEXT("CrewOpacity"));
 for (int32 Index=0;Index<Mesh->GetNumMaterials();++Index)
 {
  UMaterialInterface* Material=Mesh->GetMaterial(Index);
  if (!Material) continue;
  auto* MID=Cast<UMaterialInstanceDynamic>(Material);
  // The outfit may already have dynamic colors or decals from replication.
  if (const auto* Replacement=CrewFadeMaterials.Find(Material->GetMaterial()))
  {
   auto* Original=MID;
   MID=Mesh->CreateDynamicMaterialInstance(Index,Replacement->Get());
   if (MID && Original) MID->CopyInterpParameters(Original);
  }
  else if (!MID && Cast<UStaticMeshComponent>(Mesh)) MID=Mesh->CreateDynamicMaterialInstance(Index);
  if (MID)
  {
   // The pad contracts in the vertex shader. Feed TSR the prior radius as well.
   if (Mesh->IsA<UStaticMeshComponent>())
    MID->SetScalarParameterValue(TEXT("PreviousCrewOpacity"),Alpha>=1.f ? 1.f : MID->K2_GetScalarParameterValue(Opacity));
   MID->SetScalarParameterValue(Opacity,bFullyFaded ? 0.f : Alpha);
  }
  if (auto* Ink=Cast<UMaterialInstanceDynamic>(Mesh->GetOverlayMaterial(true,Index)))
   Ink->SetScalarParameterValue(Opacity,bFullyFaded ? 0.f : Alpha);
 }
}

void AJTSPreLaunchLobbyStage::ApplyPresentation()
{
 const float Others=FMath::SmoothStep(0.f,1.f,Lineup);
 for (auto& Pad:Pads)
  if (Pad.IsValid()) FadeMesh(Pad.Get(),Fade*(Pad==PreviewPad ? 1.f : Others));
 if (CrewLight) CrewLight->GetLightComponent()->SetIntensity(FullIntensity*Fade);
 // Re-evaluate during the transition so a newly replicated pawn inherits the
 // current fade. After settling, newly joined crew use their normal materials.
 for (TActorIterator<ACharacter> It(GetWorld());It;++It)
  FadeMesh(It->GetMesh(),Fade*(*It==PreviewActor.Get() ? 1.f : Others));
}

float AJTSPreLaunchLobbyStage::GetHomeScrimOpacity() const
{
 if (bInstant) return 0.f;
 return ReturnTime>=0.f ? FMath::SmoothStep(.55f,1.f,ReturnTime) : 1.f-FMath::SmoothStep(0.f,.45f,ArrivalTime);
}

float AJTSPreLaunchLobbyStage::GetLobbyOpacity() const
{
 return ReturnTime>=0.f ? 1.f-FMath::SmoothStep(0.f,.14f,ReturnTime) : FMath::SmoothStep(.80f,1.02f,ArrivalTime);
}

namespace
{
 double PresentationSeconds()
 {
  // FApp time on the first Slate tick can still be the start of blocking map travel.
  return FApp::UseFixedTimeStep() ? FApp::GetCurrentTime() : FPlatformTime::Seconds();
 }
}

// One clock drives the camera, both material scans and both Slate layers.
void AJTSPreLaunchLobbyStage::AdvanceCrewReveal(float DeltaTime)
{
 const float Step=FMath::Max(DeltaTime,0.f);
 if (ArrivalTime<RevealDuration)
 {
  // Present the exact Home pose once, including on a slow first frame.
  if (bOpeningFrame) { RevealStart=PresentationSeconds(); bOpeningFrame=false; return; }
  ArrivalTime=FMath::Clamp(float(PresentationSeconds()-RevealStart),0.f,RevealDuration);
  Fade=FMath::SmoothStep(.20f,.90f,ArrivalTime);
 }
 else
 {
  const float Target=bShowingAppearance ? 0.f : 1.f;
  if (Lineup==Target) return;
  Lineup=bInstant ? Target : FMath::FInterpConstantTo(Lineup,Target,Step,1.f/.35f);
 }
 ApplyPresentation();
}

bool AJTSPreLaunchLobbyStage::ReturnToMenu(float DeltaTime)
{
 if (ReturnTime>=1.f) return true; // Allow the exact opening pose one draw before travel.
 if (ReturnTime<0.f)
 {
  RevealStart=PresentationSeconds();
  ReturnOrigin=ArrivalTime;
 }
 ReturnTime=FMath::Clamp(float(PresentationSeconds()-RevealStart),0.f,1.f);
 if (1.f-ReturnTime<UE_KINDA_SMALL_NUMBER) ReturnTime=1.f;
 ArrivalTime=ReturnOrigin*(1.f-ReturnTime);
 Fade=1.f-FMath::SmoothStep(0.f,.42f,ReturnTime);
 ApplyPresentation();
 return false;
}

void AJTSPreLaunchLobbyStage::CalcCamera(float DeltaTime,FMinimalViewInfo& OutResult)
{
 // Keep late spawns hidden even during the replication wait before UI ticks.
 if (Fade==0.f && GetNetMode()!=NM_DedicatedServer)
  ApplyPresentation();
 if (ArrivalTime==0.f && ArrivalCamera.IsValid())
 {
  ArrivalCamera->GetCameraView(DeltaTime,OutResult);
  AJTSEntryPresentationStage::FramePresentation(GetWorld(),OutResult);
  return;
 }
 LobbyCamera->GetCameraView(DeltaTime,OutResult);
 AJTSEntryPresentationStage::FramePresentation(GetWorld(),OutResult);
 if (ArrivalTime>=RevealDuration || !ArrivalCamera.IsValid()) return;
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

UStaticMeshComponent* AJTSPreLaunchLobbyStage::NearestPad(const FVector& Position) const
{
 UStaticMeshComponent* Result=nullptr;
 double Best=TNumericLimits<double>::Max();
 for (const auto& Pad:Pads)
 {
  if (!Pad.IsValid()) continue;
  const double Distance=FVector::DistSquared2D(Pad->GetComponentLocation(),Position);
  if (Distance<Best) { Best=Distance; Result=Pad.Get(); }
 }
 return Result;
}

void AJTSPreLaunchLobbyStage::ShowAppearance(AActor* Target,bool bHeadView)
{
 if (!Target || !AcceptsCrewInput()) return;
 // An early click takes ownership of the shot before changing the lobby transform.
 ArrivalTime=RevealDuration;
 Fade=1.f;
 PreviewActor=Target;
 PreviewPad=NearestPad(Target->GetActorLocation());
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
