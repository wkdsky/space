#include "space/UI/FrontEnd/JTSMenuActionButton.h"
#include "Kismet/GameplayStatics.h"
#include "space/Systems/JTSLocalProfileSubsystem.h"
TSharedRef<SWidget> UJTSMenuActionButton::RebuildWidget()
{
 OnClicked.AddUniqueDynamic(this,&UJTSMenuActionButton::Invoke);
 OnHovered.AddUniqueDynamic(this,&UJTSMenuActionButton::Hover);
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
 }
}
