#include "JTSMarsMixFocusController.h"
#include "Net/UnrealNetwork.h"
#include "space/Components/JTSInventoryComponent.h"
#include "EngineUtils.h"
#include "Engine/StaticMesh.h"
#include "JTSMarsEcoStation.h"
#include "JTSMarsEcoPresentation.h"
#include "JTSMarsMixConsole.h"
#include "JTSMarsMixProjectorComponent.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "space/Interaction/InteractionComponent.h"
#include "space/UI/JTSPrototypeHUD.h"
#include "space/UI/JTSPrototypeHUDWidget.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SNullWidget.h"

class SJTSEcoFocus final : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SJTSEcoFocus) {}
		SLATE_ARGUMENT(UJTSMarsMixFocusController*, Focus)
	SLATE_END_ARGS()
	void Construct(const FArguments& Args)
	{
		F=Args._Focus;
		if (auto* HUD=Cast<AJTSPrototypeHUD>(F->PC->GetHUD()))
		{
			GameHUD=HUD;
			bWasShown=HUD->bShowHUD;
			HUD->bShowHUD=false;
			if (auto* Widget=HUD->GetPrototypeWidget())
			{
				GameWidget=Widget;
				PreviousVisibility=Widget->GetVisibility();
				Widget->SetVisibility(ESlateVisibility::Collapsed);
			}
		}
		// A full-viewport input surface. The physical switches are the only filter controls.
		ChildSlot[SNullWidget::NullWidget];
		auto* Port=F->Station.Get();
		for (const auto& L:Port->Hub->Presentation->Links)
			if (L.Mode==EJTSEcoDisplay::Screen && L.Index==Port->Index && L.Material)
				Screens.Add(L.Material.Get());
		for (int32 I=0; I<3; ++I)
		{
			auto& Filter=Filters[I];
			const FName SwitchTag(*FString::Printf(TEXT("EcoFilter%d"),I+1));
			for (USceneComponent* Part:Port->GetRootComponent()->GetAttachChildren())
			{
				auto* Button=Cast<UStaticMeshComponent>(Part);
				if (!Button || !Button->ComponentHasTag(SwitchTag)) continue;
				Filter.Switch=Button;
				const int32 LampSlot=Button->GetMaterialIndex(TEXT("MI_Eco_FilterLight"));
				if (LampSlot!=INDEX_NONE) Filter.Lamp=Button->CreateDynamicMaterialInstance(LampSlot);
				break;
			}
			auto* Lens=Port->Handles[I+1].Get();
			for (FName Name:Lens->GetMaterialSlotNames())
				if (Name.ToString().StartsWith(TEXT("MI_Eco_Etch")))
					Filter.Patterns.Add(Lens->CreateDynamicMaterialInstance(Lens->GetMaterialIndex(Name)));
			SetFilter(I,true);
		}
	}
	void RestoreFilters()
	{
		// The station may already be gone on loss of possession. Restore surviving materials directly.
		for (int32 I=0; I<3; ++I)
			if (!Filters[I].bShown) SetFilter(I,true);
	}
	void RestoreHUD()
	{
		if (GameHUD.IsValid()) GameHUD->bShowHUD=bWasShown;
		if (GameWidget.IsValid()) GameWidget->SetVisibility(PreviousVisibility);
	}
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry&,const FKeyEvent& E) override
	{
		if (!F.IsValid() || F->bLeaving || !F->Station.IsValid()) return FReply::Unhandled();
		F->bFine=E.IsShiftDown();
		const auto Key=E.GetKey();
		if (Key==EKeys::Escape) F->ExitFocus();
		if (Key==EKeys::Left || Key==EKeys::Right) F->Direction=Key==EKeys::Left?-1:1;
		const FKey Keys[]={EKeys::Q,EKeys::W,EKeys::E,EKeys::R};
		for (int32 I=0; I<4; ++I) if (Key==Keys[I]) F->Select(I);
		return FReply::Handled();
	}
	virtual FReply OnKeyUp(const FGeometry&,const FKeyEvent& E) override
	{
		if (F.IsValid())
		{
			F->bFine=E.IsShiftDown();
			if (E.GetKey()==EKeys::Left || E.GetKey()==EKeys::Right) F->Direction=0;
		}
		return FReply::Handled();
	}
	virtual FReply OnMouseWheel(const FGeometry&,const FPointerEvent& E) override
	{
		if (F.IsValid()) { F->bFine=E.IsShiftDown(); F->Nudge(E.GetWheelDelta()*(F->Current?.5:.25)); }
		return FReply::Handled();
	}
	// UI-only input is consumed by Slate before the viewport updates its cached cursor.
	bool ViewportPoint(const FGeometry& Geometry, const FPointerEvent& Event, FVector2D& Out) const
	{
		int32 Width, Height;
		F->PC->GetViewportSize(Width,Height);
		const FVector2D Size=Geometry.GetLocalSize();
		if (Width<=0 || Height<=0 || Size.X<=0 || Size.Y<=0) return false;
		Out=Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition())*FVector2D(Width/Size.X,Height/Size.Y);
		return true;
	}
	virtual FReply OnMouseButtonDown(const FGeometry& Geometry,const FPointerEvent& E) override
	{
		if (!F.IsValid() || F->bLeaving || !F->Station.IsValid() || !F->PC.IsValid()) return FReply::Handled();
		if (E.GetEffectingButton()==EKeys::RightMouseButton) { F->ExitFocus(); return FReply::Handled().ReleaseMouseCapture(); }
		if (E.GetEffectingButton()!=EKeys::LeftMouseButton) return FReply::Handled();
		F->bDragging=false;
		FHitResult Hit;
		FVector2D Cursor;
		if (!ViewportPoint(Geometry,E,Cursor) || !F->PC->GetHitResultAtScreenPosition(Cursor,ECC_Visibility,false,Hit))
			return FReply::Handled();
		auto* Part=Hit.GetComponent();
		if (!Part || Part->GetAttachParent()!=F->Station->GetRootComponent()) return FReply::Handled();
		for (int32 I=0; I<3; ++I)
		{
			if (Part!=Filters[I].Switch.Get()) continue;
			SetFilter(I,!Filters[I].bShown);
			return FReply::Handled();
		}
		const int32 Handle=F->Station->Handles.IndexOfByKey(Part);
		if (Handle==INDEX_NONE) return FReply::Handled();
		F->Select(Handle);
		LastCursor=Cursor;
		F->bDragging=true;
		bOrbit=false;
		Travel=FVector2D::ZeroVector;
		return FReply::Handled().CaptureMouse(AsShared());
	}
	virtual FReply OnMouseButtonDoubleClick(const FGeometry& Geometry,const FPointerEvent& E) override
	{
		return OnMouseButtonDown(Geometry,E);
	}
	virtual FReply OnMouseMove(const FGeometry& Geometry,const FPointerEvent& E) override
	{
		if (!F.IsValid() || !F->bDragging || !F->Station.IsValid() || !F->PC.IsValid()) return FReply::Handled();
		F->bFine=E.IsShiftDown();
		FVector2D Cursor;
		if (!ViewportPoint(Geometry,E,Cursor)) return FReply::Handled();
		// Keep deltas, hit tests and projected pivots in the same viewport pixel space, including PIE DPI scaling.
		const FVector2D D=Cursor-LastCursor;
		LastCursor=Cursor;
		double Delta=D.X*(F->Current?.42:.19);
		FVector2D Pivot;
		if (F->Current &&
			F->PC->ProjectWorldLocationToScreen(F->Station->Handles[F->Current]->GetComponentLocation(),Pivot))
		{
			const FVector2D B=Cursor-Pivot, A=B-D;
			// Once the pointer follows the ring, stay in angular space through both horizontal tangents.
			Travel+=D;
			if (!bOrbit && FMath::Abs(Travel.Y)>4 && FMath::Abs(Travel.Y)>FMath::Abs(Travel.X)*.45 &&
				B.Size()>16 && A.Size()>16) bOrbit=true;
			if (bOrbit)
				Delta=(B.Size()>14 && A.Size()>14) ? FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan2(A^B,A|B)),-25.,25.):0.;
		}
		F->Nudge(Delta);
		return FReply::Handled();
	}
	virtual FReply OnMouseButtonUp(const FGeometry&,const FPointerEvent&) override
	{
		if (F.IsValid()) F->bDragging=false;
		return FReply::Handled().ReleaseMouseCapture();
	}
	virtual void OnMouseCaptureLost(const FCaptureLostEvent&) override { if (F.IsValid()) F->bDragging=false; }
	virtual void OnFocusLost(const FFocusEvent&) override { if (F.IsValid()) F->ExitFocus(); }
private:
	struct FLocalFilter
	{
		TWeakObjectPtr<UStaticMeshComponent> Switch;
		TWeakObjectPtr<UMaterialInstanceDynamic> Lamp;
		TArray<TWeakObjectPtr<UMaterialInstanceDynamic>> Patterns;
		bool bShown=true;
	};
	FLocalFilter Filters[3];
	TArray<TWeakObjectPtr<UMaterialInstanceDynamic>> Screens;
	void SetFilter(int32 I,bool bShow)
	{
		auto& Filter=Filters[I];
		Filter.bShown=bShow;
		const float Value=bShow?1.f:0.f;
		if (auto* Lamp=Filter.Lamp.Get()) Lamp->SetScalarParameterValue(TEXT("Lit"),Value);
		for (const auto& Pattern:Filter.Patterns)
			if (auto* Mat=Pattern.Get()) Mat->SetScalarParameterValue(TEXT("VisiblePattern"),Value);
		const FName Channel(*FString::Printf(TEXT("Show%d"),I+1));
		for (const auto& Screen:Screens)
			if (auto* Mat=Screen.Get()) Mat->SetScalarParameterValue(Channel,Value);
	}
	TWeakObjectPtr<AJTSPrototypeHUD> GameHUD;
	TWeakObjectPtr<UJTSPrototypeHUDWidget> GameWidget;
	ESlateVisibility PreviousVisibility=ESlateVisibility::Collapsed;
	bool bWasShown=false;
	FVector2D LastCursor=FVector2D::ZeroVector, Travel=FVector2D::ZeroVector;
	bool bOrbit=false;
	TWeakObjectPtr<UJTSMarsMixFocusController> F;
};

UJTSMarsMixFocusController::UJTSMarsMixFocusController()
{
	SetIsReplicatedByDefault(true);
	bAutoActivate=false;
	PrimaryComponentTick.bCanEverTick=true;
	PrimaryComponentTick.bStartWithTickEnabled=false;
}

void UJTSMarsMixFocusController::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(UJTSMarsMixFocusController,ProbeItem,COND_SkipOwner);
}

void UJTSMarsMixFocusController::SetProbing(bool Held)
{
	auto* Inventory=GetOwner()->FindComponentByClass<UJTSInventoryComponent>();
	const FGuid Next=Held && Inventory && Inventory->GetActiveItemId()==EJTSItemId::EcoProbeSpade
		? Inventory->GetActiveItem().InstanceId : FGuid();
	if (Next==ProbeItem) return;
	ProbeItem=Next;
	ServerSetProbe(Next);
	if (!Next.IsValid()) Feedback.Broadcast(EJTSEcoCue::ProbeSilent,0,0);
}

void UJTSMarsMixFocusController::ServerSetProbe_Implementation(FGuid Item)
{
	auto* Inventory=GetOwner()->FindComponentByClass<UJTSInventoryComponent>();
	ProbeItem=Inventory && Inventory->GetActiveItemId()==EJTSItemId::EcoProbeSpade &&
		Inventory->GetActiveItem().InstanceId==Item ? Item : FGuid();
}

bool UJTSMarsMixFocusController::IsProbing() const
{
	if (!ProbeItem.IsValid()) return false;
	auto* Inventory=GetOwner()->FindComponentByClass<UJTSInventoryComponent>();
	return Inventory && Inventory->GetActiveItemId()==EJTSItemId::EcoProbeSpade &&
		Inventory->GetActiveItem().InstanceId==ProbeItem;
}

void UJTSMarsMixFocusController::UseSpade(AJTSMarsEcoStation* Target)
{
	auto* Pawn=Cast<APawn>(GetOwner());
	auto* Inventory=GetOwner()->FindComponentByClass<UJTSInventoryComponent>();
	if (!Pawn || !Inventory || Inventory->GetActiveItemId()!=EJTSItemId::EcoProbeSpade) return;
	if (!Target || (Target->Kind!=EJTSEcoPort::Rock && Target->Kind!=EJTSEcoPort::Cable))
	{
		// A first-person camera can look past the break directly under the capsule.
		Target=nullptr;
		for (TActorIterator<AJTSMarsEcoStation> It(GetWorld()); It; ++It)
			if (It->Kind==EJTSEcoPort::Cable && It->CanInteract_Implementation(Pawn)) { Target=*It; break; }
	}
	if (Target && Target->CanExecuteInteraction_Implementation(Pawn))
		ServerUseEco(Target,Inventory->GetActiveItem().InstanceId,Target->Revision());
}

void UJTSMarsMixFocusController::ServerUseEco_Implementation(AJTSMarsEcoStation* Port,FGuid Expected,int32 Revision)
{
	if (!IsValid(Port) || !IsValid(Port->Hub)) return;
	const bool Spade=Port->Kind==EJTSEcoPort::Rock || Port->Kind==EJTSEcoPort::Cable;
	const double Time=GetWorld()->GetTimeSeconds();
	if (Spade && Time-LastSpadeUse<.95) return;
	const int32 Before=Port->Revision();
	Port->Hub->Use(Port,Cast<APawn>(GetOwner()),Expected,Revision);
	if (Spade && Port->Revision()!=Before) LastSpadeUse=Time;
}

void UJTSMarsMixFocusController::ServerBeginTube_Implementation(AJTSMarsEcoStation* Port)
{
	if (!IsValid(Port) || !IsValid(Port->Hub) || !Port->Hub->BeginTube(Port,Cast<APawn>(GetOwner()))) return;
	const auto& S=Port->Hub->Slots[Port->Index];
	ClientFocus(Port,S.Epoch,S.Readings);
}

void UJTSMarsMixFocusController::ServerEndTube_Implementation(AJTSMarsMixConsole* Hub,int32 Index,int32 Token)
{
	if (IsValid(Hub)) Hub->EndTube(Cast<APawn>(GetOwner()),Index,Token);
}

void UJTSMarsMixFocusController::ServerTubeAction_Implementation(AJTSMarsMixConsole* Hub,int32 Index,int32 Token,EJTSMixAction Request)
{
	if (IsValid(Hub)) Hub->TubeAction(Cast<APawn>(GetOwner()),Index,Token,Request);
}

void UJTSMarsMixFocusController::ServerAdjustTube_Implementation(AJTSMarsMixConsole* Hub,int32 Index,int32 Token,
	int32 Number,FJTSMixValues Values,bool Held)
{
	if (IsValid(Hub)) Hub->AdjustTube(Cast<APawn>(GetOwner()),Index,Token,Number,Values,Held);
}

void UJTSMarsMixFocusController::ClientProbe_Implementation(EJTSEcoCue Cue,int32 Index)
{
	Feedback.Broadcast(Cue,Index,0);
}

float UJTSMarsMixFocusController::CubicEaseInOut(float Alpha)
{
	const float T=FMath::Clamp(Alpha,0.f,1.f);
	const float U=1-T;
	return T<.5f ? 4*T*T*T : 1-4*U*U*U;
}

void UJTSMarsMixFocusController::ClientFocus_Implementation(AJTSMarsEcoStation* Port,int32 Token,FJTSMixValues Readings)
{
	auto* Pawn=CastChecked<APawn>(GetOwner());
	auto* Controller=Cast<APlayerController>(Pawn->GetController());
	if (!IsValid(Port) || !IsValid(Port->Hub)) return;
	if (!Controller || !Controller->IsLocalController() || !Controller->PlayerCameraManager || !GetWorld()->GetGameViewport() ||
		!Port->Hub->Projector->IsReady() || !Port->Hub->Slots.IsValidIndex(Port->Index) || Camera)
	{
		ServerEndTube(Port->Hub,Port->Index,Token);
		return;
	}
	PC=Controller;
	Previous=PC->GetViewTarget();
	Station=Port;
	Epoch=Token;
	Exact=Display=Readings;
	for (int32 I=0; I<4; ++I) Velocity.At(I)=0;
	Current=View=Hint=Seq=0;
	Direction=Elapsed=SendIn=0;
	bReceived=bDirty=bDragging=bLeaving=bFine=bHeldLast=false;
	APlayerCameraManager* PCM=PC->PlayerCameraManager;
	Origin=FTransform(PCM->GetCameraRotation(),PCM->GetCameraLocation());
	OriginFov=PCM->GetFOVAngle();
	Camera=GetWorld()->SpawnActor<ACameraActor>(Origin.GetLocation(),Origin.Rotator());
	if (!Camera) { ServerEndTube(Port->Hub,Port->Index,Token); return; }
	Camera->GetCameraComponent()->bConstrainAspectRatio=false;
	Camera->GetCameraComponent()->SetFieldOfView(OriginFov);
	PC->SetViewTarget(Camera);
	PC->SetIgnoreMoveInput(true);
	PC->SetIgnoreLookInput(true);
	bCursor=PC->bShowMouseCursor;
	PC->bShowMouseCursor=true;
	Bar=SNew(SJTSEcoFocus).Focus(this);
	GetWorld()->GetGameViewport()->AddViewportWidgetContent(Bar.ToSharedRef(),100);
	PC->SetInputMode(FInputModeUIOnly().SetWidgetToFocus(Bar).SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock));
	Port->Hub->Projector->SetActiveTube(Port->Index);
	UpdateLight();
	SetComponentTickEnabled(true);
}

void UJTSMarsMixFocusController::Select(int32 Index)
{
	if (bLeaving) return;
	Current=Index;
	UpdateLight();
}

void UJTSMarsMixFocusController::UpdateLight()
{
	if (!Station.IsValid() || !Station->Hub) return;
	for (int32 I=0; I<4; ++I) Station->Handles[I]->SetRenderCustomDepth(!bLeaving && I==Current);
}

void UJTSMarsMixFocusController::Nudge(double Amount)
{
	if (!Station.IsValid() || !Station->Hub || bLeaving || !bReceived) return;
	double& V=Exact.At(Current);
	const double Before=V;
	V=FMath::Clamp(V+Amount*(bFine?.15:1.),Current?0.:90.,Current?270.:180.);
	if (V==Before) return;
	bDirty=true;
	Station->Hub->Projector->Preview(Station->Index,Exact);
}

void UJTSMarsMixFocusController::Send(bool Held)
{
	if (bDirty || Held || bHeldLast) ++Seq; // An unchanged sequence is an idle heartbeat.
	ServerAdjustTube(Station->Hub,Station->Index,Epoch,Seq,Exact,Held);
	bHeldLast=Held;
	bDirty=false;
	SendIn=Held ? .05f : .5f;
}

void UJTSMarsMixFocusController::TickComponent(float Dt,ELevelTick Type,FActorComponentTickFunction* Tick)
{
	Super::TickComponent(Dt,Type,Tick);
	if (!PC.IsValid() || !IsValid(Camera) || PC->GetViewTarget()!=Camera) { ExitFocus(); Cleanup(); return; }
	if (!Station.IsValid() || !IsValid(Station->Hub) || !Station->Hub->Decoding() ||
		!FSlateApplication::Get().IsActive() || PC->GetPawn()!=GetOwner()) ExitFocus();
	Elapsed+=Dt;
	const float Blend=CubicEaseInOut(Elapsed/.4f);
	FMinimalViewInfo To;
	if (bLeaving)
	{
		auto* Target=Previous.IsValid()?Previous.Get():GetOwner();
		Target->CalcCamera(Dt,To);
	}
	else
	{
		Station->Closeup->GetCameraView(Dt,To);
		int32 Width,Height;
		PC->GetViewportSize(Width,Height);
		// Keep the optical assembly framed even on ultrawide viewports.
		if (Height>0 && Width>2*Height)
			To.FOV=2.f*FMath::RadiansToDegrees(FMath::Atan(FMath::Tan(FMath::DegreesToRadians(To.FOV*.5f))*Width/(2.f*Height)));
	}
	Camera->SetActorLocationAndRotation(FMath::Lerp(Origin.GetLocation(),To.Location,Blend),
		FQuat::Slerp(Origin.GetRotation(),To.Rotation.Quaternion(),Blend));
	Camera->GetCameraComponent()->SetFieldOfView(FMath::Lerp(OriginFov,To.FOV,Blend));
	if (bLeaving) { if (Blend>=1) Cleanup(); return; }

	const auto& S=Station->Hub->Slots[Station->Index];
	if (S.OwnerPlayerState!=PC->PlayerState || S.Epoch<Epoch)
	{
		if (bReceived || (S.Epoch>=Epoch && Elapsed>2)) ExitFocus();
		return;
	}
	bReceived=true;
	if (S.Epoch!=Epoch)
	{
		Epoch=S.Epoch;
		Seq=S.Seq;
		Exact=S.Readings;
		bDirty=bHeldLast=false;
		Station->Hub->Projector->Preview(Station->Index,Exact);
		UpdateLight();
	}
	if (Direction) Nudge(Direction*Dt*(Current?82.:32.));
	SendIn-=Dt;
	const bool Held=bDragging || Direction!=0;
	if (SendIn<=0 || (SendIn<=.45f && (bDirty || Held) && !bHeldLast)) Send(Held);

	// Exact critically damped spring solution. Never feed visual lag back into M2 or the RPC.
	constexpr double Omega=46;
	const double Decay=FMath::Exp(-Omega*Dt);
	for (int32 I=0; I<4; ++I)
	{
		double& V=Velocity.At(I);
		const double Error=Display.Get(I)-Exact.Get(I);
		const double C=V+Omega*Error;
		Display.At(I)=Exact.Get(I)+(Error+C*Dt)*Decay;
		V=(V-C*Omega*Dt)*Decay;
	}
	Station->Pose(Display);
}

void UJTSMarsMixFocusController::ExitFocus()
{
	if (bLeaving || (!Camera && !Bar)) return;
	bLeaving=true;
	Elapsed=0;
	Direction=0;
	bDragging=bFine=false;
	if (Bar)
	{
		Bar->RestoreFilters();
		Bar->SetVisibility(EVisibility::Hidden);
	}
	if (IsValid(Camera))
	{
		Origin=Camera->GetActorTransform();
		OriginFov=Camera->GetCameraComponent()->FieldOfView;
	}
	if (Station.IsValid() && Station->Hub)
	{
		UpdateLight();
		auto* Hub=Station->Hub.Get();
		const int32 I=Station->Index;
		ServerEndTube(Hub,I,Epoch);
		Hub->Projector->SetActiveTube(-1);
		if (Hub->Slots.IsValidIndex(I)) Station->Pose(Hub->Slots[I].Readings);
	}
	if (auto* Interaction=GetOwner()->FindComponentByClass<UInteractionComponent>()) Interaction->CancelInteraction();
}

void UJTSMarsMixFocusController::Cleanup()
{
	SetComponentTickEnabled(false);
	if (Bar && GetWorld()->GetGameViewport()) GetWorld()->GetGameViewport()->RemoveViewportWidgetContent(Bar.ToSharedRef());
	if (Bar) Bar->RestoreHUD();
	Bar.Reset();
	if (PC.IsValid() && (Camera || Previous.IsValid()))
	{
		if (PC->GetViewTarget()==Camera) PC->SetViewTarget(Previous.IsValid()?Previous.Get():GetOwner());
		PC->SetIgnoreLookInput(false);
		PC->SetIgnoreMoveInput(false);
		PC->bShowMouseCursor=bCursor;
		PC->SetInputMode(FInputModeGameOnly());
		Previous.Reset();
	}
	if (IsValid(Camera)) Camera->Destroy();
	Camera=nullptr;
	Station.Reset();
}

void UJTSMarsMixFocusController::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Camera || Bar) { ExitFocus(); Cleanup(); }
	Super::EndPlay(Reason);
}
