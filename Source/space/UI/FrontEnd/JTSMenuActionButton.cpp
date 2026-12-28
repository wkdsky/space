#include "space/UI/FrontEnd/JTSMenuActionButton.h"
#include "Kismet/GameplayStatics.h"
#include "space/Systems/JTSLocalProfileSubsystem.h"
TSharedRef<SWidget> UJTSMenuActionButton::RebuildWidget()
{
 OnClicked.AddUniqueDynamic(this,&UJTSMenuActionButton::Invoke);
 OnHovered.AddUniqueDynamic(this,&UJTSMenuActionButton::Hover);
 // Home actions use the same authored highlight for keyboard, gamepad and mouse.
 if (!IsDesignTime() && GetName().StartsWith(TEXT("Home_")))
 {
  const FButtonStyle Idle=GetStyle();
  OnReceivedFocus.BindWeakLambda(this,[this,Idle]()
  {
   FButtonStyle Focused=Idle;
   Focused.Normal=Idle.Hovered;
   SetStyle(Focused);
  });
  OnLostFocus.BindWeakLambda(this,[this,Idle](){ SetStyle(Idle); });
 }
 return Super::RebuildWidget();
}
void UJTSMenuActionButton::Invoke()
{
 if (GetWorld() && GetWorld()->GetGameInstance())
 {
  if (ClickSound) UGameplayStatics::PlaySound2D(this,ClickSound);
 }
 OnAction.Broadcast(Action,Index);
}
void UJTSMenuActionButton::Hover()
{
 if (GetWorld() && GetWorld()->GetGameInstance())
 {
  if (FocusSound) UGameplayStatics::PlaySound2D(this,FocusSound);
  const auto* Local=GetWorld()->GetGameInstance()->GetSubsystem<UJTSLocalProfileSubsystem>();
  const auto SlateButton=GetCachedWidget();
  if (Action!=TEXT("Saves") || !SlateButton || !Local || !Local->Profile || Local->Profile->bReducedMotion) return;
  // A short lift that settles back on the icon column without an idle tick.
  SlateButton->RegisterActiveTimer(0.f,FWidgetActiveTimerDelegate::CreateWeakLambda(this,
   [this,Elapsed=0.f](double,float Delta) mutable
   {
    Elapsed=FMath::Min(1.f,Elapsed+Delta/.24f);
    SetRenderTranslation(FVector2D(0.f,-12.f*Elapsed*(1.f-Elapsed)));
    return Elapsed<1.f ? EActiveTimerReturnType::Continue : EActiveTimerReturnType::Stop;
   }));
 }
}
