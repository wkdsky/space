#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Application/SlateUser.h"
#include "HAL/IConsoleManager.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "Input/HittestGrid.h"
#include "InputCoreTypes.h"
#include "Widgets/SWindow.h"
#include "space/Player/JTSPlayerState.h"
#include "space/UI/FrontEnd/JTSFrontEndShellWidget.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "GameFramework/Pawn.h"

// Use the actual window grid even when the OS window is hidden. Never move the desktop cursor.
static FAutoConsoleCommandWithWorldAndArgs LobbyPointerCheck(
 TEXT("JTS.LobbyClick"),TEXT("Offscreen QA: route a left click at a lobby button or the local avatar. HoverAvatar only moves."),
 FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args,UWorld* World)
 {
  if (!World || World->GetNetMode()!=NM_Standalone || Args.Num()!=1 || !FParse::Param(FCommandLine::Get(),TEXT("RenderOffscreen"))) return;
  TArray<UUserWidget*> Shells;
  UWidgetBlueprintLibrary::GetAllWidgetsOfClass(World,Shells,UJTSFrontEndShellWidget::StaticClass());
  for (UUserWidget* Widget:Shells)
  {
   auto* Shell=CastChecked<UJTSFrontEndShellWidget>(Widget);
   if (!Shell->bLobby) continue;
   const bool bMove=Args[0]==TEXT("HoverAvatar");
   const bool bBody=bMove || Args[0]==TEXT("Avatar");
   auto* Target=Shell->FindControl(bBody ? FName(TEXT("Lobby_Avatars")) : FName(*Args[0]));
   if (!Target || !Target->GetCachedWidget()) continue;
   auto& Slate=FSlateApplication::Get();
   auto Window=Slate.FindWidgetWindow(Shell->TakeWidget());
   if (!Window) continue;
   const auto& G=Target->GetCachedGeometry();
   FVector2D P=G.LocalToAbsolute(G.GetLocalSize()*.5f);
   if (bBody)
   {
    auto* Controller=Shell->GetOwningPlayer();
    APawn* Pawn=Controller->GetPawn();
    FVector2D Local;
    if (!Pawn || !UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(Controller,Pawn->GetActorLocation(),Local,false)) return;
    P=UWidgetLayoutLibrary::GetViewportWidgetGeometry(Shell).LocalToAbsolute(Local);
   }
   auto Hits=Window->GetHittestGrid().GetBubblePath(P,0.f,false,0);
   const FWidgetPath Path{MakeArrayView(Hits)};
   if (!Path.IsValid())
   {
    UE_LOG(LogTemp,Warning,TEXT("LobbyClick %s empty hit at %s"),*Args[0],*P.ToString());
    return;
   }
   const auto Leaf=Path.Widgets.Last().Widget;
   const auto* Avatars=Shell->FindControl(TEXT("Lobby_Avatars"));
   const FString Top=Leaf==Target->GetCachedWidget() ? Target->GetName() :
    Avatars && Leaf==Avatars->GetCachedWidget() ? Avatars->GetName() : Leaf->GetTypeAsString();
   auto State=[Shell]()
   {
    const auto* PS=Shell->GetOwningPlayer()->GetPlayerState<AJTSPlayerState>();
    const auto* Modal=Shell->FindControl(TEXT("ConfirmationLayer"));
    return FString::Printf(TEXT("%s/ready%d/dialog%d"),*Shell->GetCurrentPage().ToString(),
     PS && PS->IsReady(),Modal && Modal->IsVisible());
   };
   const FString Before=State();
   // Keep a separate Slate pointer so synthesized desktop moves cannot cancel a held hover.
   static const auto TestUser=Slate.FindOrCreateVirtualUser(0);
   const uint32 User=TestUser->GetUserIndex();
   Slate.RoutePointerMoveEvent(Path,FPointerEvent(User,0,P,P,{},EKeys::Invalid,0.f,{}),false);
   if (bMove)
   {
    UE_LOG(LogTemp,Display,TEXT("LobbyHover top=%s x=%.1f y=%.1f"),*Top,P.X,P.Y);
    return;
   }
   const bool Down=Slate.RoutePointerDownEvent(Path,FPointerEvent(User,0,P,P,{EKeys::LeftMouseButton},EKeys::LeftMouseButton,0.f,{})).IsEventHandled();
   const bool Up=Slate.RoutePointerUpEvent(Path,FPointerEvent(User,0,P,P,{},EKeys::LeftMouseButton,0.f,{})).IsEventHandled();
   UE_LOG(LogTemp,Display,TEXT("LobbyClick target=%s top=%s slate=%s x=%.1f y=%.1f down=%d up=%d before=%s after=%s"),
    *Args[0],*Top,*Leaf->GetTypeAsString(),P.X,P.Y,Down,Up,*Before,*State());
  }
 }));

#endif
