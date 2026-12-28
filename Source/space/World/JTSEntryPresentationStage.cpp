#include "space/World/JTSEntryPresentationStage.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "UnrealClient.h"
#include "space/Core/JTSGameInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "space/Components/JTSAvatarAppearanceComponent.h"
#include "space/Systems/JTSLocalProfileSubsystem.h"

AJTSEntryPresentationStage::AJTSEntryPresentationStage()
{
 RootComponent=CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
 PresentationCamera=CreateDefaultSubobject<UCameraComponent>(TEXT("PresentationCamera"));
 PresentationCamera->SetupAttachment(RootComponent);
 PresentationCamera->bConstrainAspectRatio=false;
 PreviewMesh=CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("PreviewMesh"));
 PreviewMesh->SetupAttachment(RootComponent);
 PreviewMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
 AppearanceComponent=CreateDefaultSubobject<UJTSAvatarAppearanceComponent>(TEXT("Appearance"));
}
void AJTSEntryPresentationStage::BeginPlay()
{
 Super::BeginPlay();
 ShowView(TEXT("Home"));
 if (auto* Instance=Cast<UJTSGameInstance>(GetGameInstance())) Instance->PrewarmCrew();
 if (auto* Local=GetGameInstance()->GetSubsystem<UJTSLocalProfileSubsystem>()) PreviewAppearance(Local->Profile->Appearance);
 if (AppearanceComponent->Catalog && AppearanceComponent->Catalog->PreviewIdle) PreviewMesh->PlayAnimation(AppearanceComponent->Catalog->PreviewIdle,true);
}
void AJTSEntryPresentationStage::EndPlay(const EEndPlayReason::Type Reason)
{
 if (Reason==EEndPlayReason::LevelTransition && GetNetMode()!=NM_DedicatedServer)
 {
  if (auto* Instance=Cast<UJTSGameInstance>(GetGameInstance())) Instance->HoldMenuBackdrop();
 }
 Super::EndPlay(Reason);
}
void AJTSEntryPresentationStage::CalcCamera(float DeltaTime,FMinimalViewInfo& OutResult)
{
 PresentationCamera->GetCameraView(DeltaTime,OutResult);
 FramePresentation(GetWorld(),OutResult);
}

void AJTSEntryPresentationStage::FramePresentation(const UWorld* World,FMinimalViewInfo& View)
{
 // MaintainY converts authored horizontal FOV to vertical using View.AspectRatio.
 // Below 16:9 use the viewport ratio for that conversion to preserve horizontal coverage.
 constexpr float DesignAspect=16.f/9.f;
 View.bConstrainAspectRatio=false;
 View.PostProcessBlendWeight=1.f;
 auto& Post=View.PostProcessSettings;
 Post.bOverride_DepthOfFieldEnabled=true;
 Post.DepthOfFieldEnabled=false;
 Post.bOverride_MotionBlurAmount=true;
 Post.MotionBlurAmount=0.f;
 View.AspectRatioAxisConstraint=AspectRatio_MaintainYFOV;
 View.AspectRatio=DesignAspect;
 const auto* Client=World ? World->GetGameViewport() : nullptr;
 if (Client && Client->Viewport)
 {
  const FIntPoint Size=Client->Viewport->GetSizeXY();
  if (Size.X>0 && Size.Y>0)
   View.AspectRatio=FMath::Clamp(float(Size.X)/Size.Y,1.25f,DesignAspect);
 }
}

void AJTSEntryPresentationStage::ShowView(FName Name)
{
 if (const FJTSMenuCameraView* View=Views.Find(Name))
 {
  const bool bPreview=Name!=TEXT("Home");
  PreviewMesh->SetVisibility(bPreview,true);
  // Recompute the whole view on every navigation, including Back (which
  // clears the widget history before it calls Navigate).
  UStaticMeshComponent* Nearest=nullptr;
  double Best=TNumericLimits<double>::Max();
  for (TActorIterator<AStaticMeshActor> It(GetWorld());It;++It)
  {
   if (!It->ActorHasTag(TEXT("CrewPad"))) continue;
   auto* Pad=It->GetStaticMeshComponent();
   const double Distance=FVector::DistSquared2D(It->GetActorLocation(),PreviewMesh->GetComponentLocation());
   if (Distance<Best) { Best=Distance; Nearest=Pad; }
   Pad->SetCastHiddenShadow(false);
   Pad->SetHiddenInGame(true);
  }
  if (bPreview && Nearest) Nearest->SetHiddenInGame(false);
  PresentationCamera->SetRelativeTransform(View->Transform);
  PresentationCamera->SetFieldOfView(View->FOV);
 }
}
void AJTSEntryPresentationStage::PreviewAppearance(const FJTSAvatarAppearance& A) { AppearanceComponent->Apply(A); }
