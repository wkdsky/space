#include "JTSMarsEcoPresentation.h"
#include "JTSMarsMixConsole.h"
#include "JTSMarsEcoStation.h"
#include "JTSMarsMixProjectorComponent.h"
#include "JTSMarsMixFocusController.h"
#include "Components/StaticMeshComponent.h"
#include "Components/LightComponent.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "Sound/SoundBase.h"
#include "Components/AudioComponent.h"
#include "TimerManager.h"

static void StopRockArc(FJTSEcoDisplayLink& Link)
{
	if (UNiagaraComponent* FX=Link.ActiveArc.Get())
	{
		Link.ActiveArc.Reset();
		FX->DeactivateImmediate();
		if (IsValid(FX)) FX->DestroyComponent();
	}
}

void UJTSMarsEcoPresentation::BeginPlay()
{
	Super::BeginPlay();
	if (Links.IsEmpty()) return;
	auto* Hub = CastChecked<AJTSMarsMixConsole>(GetOwner());
	for (auto& L : Links)
	{
		if (!IsValid(L.Target)) continue;
		L.Rest = L.Target->GetRootComponent()->GetRelativeTransform();
		if (L.Slot >= 0 && GetNetMode()!=NM_DedicatedServer)
			if (auto* Mesh = L.Target->FindComponentByClass<UStaticMeshComponent>())
				L.Material = Mesh->CreateDynamicMaterialInstance(L.Slot);
	}
	// Both cradles display the same device. The lab anchor is at the foot of the old upright handset.
	if (GetNetMode()!=NM_DedicatedServer)
	{
		UStaticMeshComponent* MainHandset = nullptr;
		UStaticMeshComponent* LabHandset = nullptr;
		for (const auto& Link : Links)
		{
			if (!IsValid(Link.Target)) continue;
			if (Link.Mode == EJTSEcoDisplay::MainDevice) MainHandset = Link.Target->FindComponentByClass<UStaticMeshComponent>();
			if (Link.Mode == EJTSEcoDisplay::LabDevice) LabHandset = Link.Target->FindComponentByClass<UStaticMeshComponent>();
		}
		if (MainHandset && LabHandset && MainHandset->GetStaticMesh() && LabHandset->GetStaticMesh() != MainHandset->GetStaticMesh())
		{
			const FVector Up = LabHandset->GetUpVector();
			const FQuat Facing = FRotationMatrix::MakeFromXZ(-LabHandset->GetForwardVector(), Up).ToQuat();
			const FVector Scale = MainHandset->GetComponentScale();
			UStaticMesh* Tablet = MainHandset->GetStaticMesh();
			const FVector Center = LabHandset->GetComponentLocation() - Up * Tablet->GetBoundingBox().Min.Z * Scale.Z;
			LabHandset->SetStaticMesh(Tablet);
			LabHandset->SetWorldTransform(FTransform(Facing, Center, Scale));
		}
	}
	Hub->OnState.AddUniqueDynamic(this,&ThisClass::Apply);
	if (GetNetMode()!=NM_DedicatedServer)
	{
		Hub->Projector->OnReady.AddUniqueDynamic(this,&ThisClass::Apply);
		Hub->OnCue.AddUniqueDynamic(this,&ThisClass::Cue);
		BindPlayer();
	}
	Apply();
}

void UJTSMarsEcoPresentation::BindPlayer()
{
	if (auto* Controller = GetWorld()->GetFirstPlayerController())
		if (APawn* Pawn = Controller->GetPawn())
			if (auto* Focus = Pawn->FindComponentByClass<UJTSMarsMixFocusController>())
			{
				Focus->Feedback.AddUniqueDynamic(this,&ThisClass::LocalCue);
				Controller->OnPossessedPawnChanged.AddUniqueDynamic(this,&ThisClass::PawnChanged);
				return;
			}
	GetWorld()->GetTimerManager().SetTimer(BindTimer,this,&ThisClass::BindPlayer,.5f,false);
}

void UJTSMarsEcoPresentation::PawnChanged(APawn* Previous, APawn* Current)
{
	if (Previous)
		if (auto* Focus=Previous->FindComponentByClass<UJTSMarsMixFocusController>())
			Focus->Feedback.RemoveDynamic(this,&ThisClass::LocalCue);
	BindPlayer();
}

void UJTSMarsEcoPresentation::Apply()
{
	using D = EJTSEcoDisplay;
	auto* Hub = CastChecked<AJTSMarsMixConsole>(GetOwner());
	auto& Timers = GetWorld()->GetTimerManager();
	if (!Hub->bPowered) Zone = -1;
	else if (!bInitialized) Zone = 3;
	else if (Zone<3 && !Timers.IsTimerActive(ZoneTimer))
	{
		++Zone;
		if (Zone<3) Timers.SetTimer(ZoneTimer,FTimerDelegate::CreateWeakLambda(this,[this]()
		{
			GetWorld()->GetTimerManager().ClearTimer(ZoneTimer);
			Apply();
		}),.32f,false);
	}
	bInitialized |= Hub->Seed!=0;
	for (auto& L : Links)
	{
		if (!IsValid(L.Target)) continue;
		const int32 I=L.Index;
		const auto* B=Hub->Branches.IsValidIndex(I) ? &Hub->Branches[I] : nullptr;
		bool On=false;
		switch (L.Mode)
		{
		case D::Powered: On=Zone>=I; break;
		case D::Emergency: On=!Hub->bPowered; break;
		case D::Line: On=Hub->LineLit(I); break;
		case D::Panel: On=B && B->bClean; break;
		case D::Screen:
			if (L.Material && Hub->Projector->Screens.IsValidIndex(I))
			{
				On=Hub->Decoding() || Hub->HasPower();
				if (L.Last!=int32(On)) L.Material->SetTextureParameterValue(TEXT("Projection"),Hub->Projector->Screens[I]);
			}
			break;
		case D::Beam: On=Hub->Decoding() || Hub->HasPower(); break;
		case D::Badge: On=!Hub->bBadge; break;
		case D::Stone:
			On=!B || (!B->bClean && (B->RockMask & (1<<FMath::Clamp(L.Bit,0,3))));
			if (!On) StopRockArc(L);
			break;
		case D::Sand: On=!B || B->WireState==EJTSEcoWire::Buried; break;
		case D::Joint: On=B && B->WireState!=EJTSEcoWire::Buried; break;
		case D::Door: On=B && B->BoxState!=EJTSEcoBox::Closed; break;
		case D::Burnt: On=!B || B->BoxState==EJTSEcoBox::Closed || B->BoxState==EJTSEcoBox::Diagnosed; break;
		case D::Spare: On=B && B->BoxState==EJTSEcoBox::Ready; break;
		case D::MainDevice: On=Hub->MainDock.IsValid(); break;
		case D::LabDevice: On=Hub->LabDock.IsValid(); break;
		case D::Lever: On=Hub->bPowered || Hub->BreakerHolder!=nullptr; break;
		case D::Hatch: On=Hub->bHatchOpen; break;
		case D::TubeLock: On=false; break;
		case D::LockLamp: On=Hub->bPowered && I!=2; break;
		default: continue;
		}
		if (L.Last==int32(On)) continue;
		L.Last=On;
		if (L.Slot>=0)
		{
			if (L.Material)
				L.Material->SetScalarParameterValue(L.Mode==D::Panel?TEXT("CleanAlpha"):TEXT("Lit"),On?1.f:0.f);
		}
		else if (L.Mode==D::Door || L.Mode==D::Lever || L.Mode==D::Hatch)
			L.Target->GetRootComponent()->SetRelativeTransform(On?L.Offset*L.Rest:L.Rest);
		else if (auto* Light=L.Target->FindComponentByClass<ULightComponent>())
			Light->SetVisibility(On);
		else
		{
			// The station also owns the transient shovel, airborne rock and dust.
			// Hiding the actor would cull the entire throw on the frame the mask changes.
			if (L.Mode==D::Stone && L.Target->IsA<AJTSMarsEcoStation>())
				CastChecked<AJTSMarsEcoStation>(L.Target)->Body->SetVisibility(On);
			else
				L.Target->SetActorHiddenInGame(!On);
			if (L.Mode==D::Badge || L.Mode==D::Stone || L.Mode==D::Sand || L.Mode==D::Joint)
				L.Target->SetActorEnableCollision(On);
		}
	}
}

void UJTSMarsEcoPresentation::LocalCue(EJTSEcoCue Event,int32 Index,int32 Detail)
{
	if (Event!=EJTSEcoCue::ProbeGreen && Event!=EJTSEcoCue::ProbeSilent) return;
	if (IsValid(Beep)) Beep->Stop();
	if (IsValid(ProbeLamp)) ProbeLamp->SetScalarParameterValue(TEXT("Lit"),0);
	GetWorld()->GetTimerManager().ClearTimer(ProbeFlash);
	if (Event==EJTSEcoCue::ProbeSilent) return;
	auto* PC=GetWorld()->GetFirstPlayerController();
	if (!PC || !PC->GetPawn()) return;
	if (Sounds.IsValidIndex(0) && Sounds[0]) Beep=UGameplayStatics::SpawnSound2D(this,Sounds[0],.4f,1.35f);
	TArray<UStaticMeshComponent*> Parts;
	PC->GetPawn()->GetComponents(Parts,true);
	for (auto* Part:Parts)
	{
		const int32 Slot=Part->GetMaterialIndex(TEXT("MI_Eco_ProbeLED"));
		if (Slot<0) continue;
		if (!IsValid(ProbeLamp) || Part->GetMaterial(Slot)!=ProbeLamp)
			ProbeLamp=Part->CreateDynamicMaterialInstance(Slot);
		if (IsValid(ProbeLamp)) ProbeLamp->SetScalarParameterValue(TEXT("Lit"),1);
		GetWorld()->GetTimerManager().SetTimer(ProbeFlash,FTimerDelegate::CreateWeakLambda(this,[this]()
		{
			if (IsValid(ProbeLamp)) ProbeLamp->SetScalarParameterValue(TEXT("Lit"),0);
			if (IsValid(Beep)) Beep->Stop();
		}),.048f,false);
		break;
	}
}

void UJTSMarsEcoPresentation::Cue(EJTSEcoCue Event,int32 Index,int32 Detail)
{
	using D=EJTSEcoDisplay;
	using C=EJTSEcoCue;
	if (Event==C::Click || Event==C::InAngle || Event==C::Breathe || Event==C::Locked) return;
	FVector At=GetOwner()->GetActorLocation();
	const auto& Branches=CastChecked<AJTSMarsMixConsole>(GetOwner())->Branches;
	if (Event==C::Arc)
	{
		if (!Branches.IsValidIndex(Index) || Branches[Index].bClean) return;
		Detail &= Branches[Index].RockMask;
		if (!Detail) return;
	}
	if (Event==C::Sweep) StartSweep(Index);
	for (auto& L:Links)
	{
		if (L.Index!=Index || !IsValid(L.Target)) continue;
		if (L.Mode==D::Door && (Event==C::LowTone || Event==C::DoubleBeep)) At=L.Target->GetActorLocation();
		if (Event==C::Sweep && L.Mode==D::SweepPoint)
			At=L.Target->GetActorTransform().TransformPosition(L.Offset.GetLocation());
		if (L.Mode!=D::Stone || (Event!=C::Sweep && Event!=C::Arc)) continue;
		StopRockArc(L);
		if (Event==C::Arc && Arc && (Detail & (1<<FMath::Clamp(L.Bit,0,3))))
		{
			At=L.Target->GetActorTransform().TransformPosition(L.Offset.GetLocation());
			L.ActiveArc=UNiagaraFunctionLibrary::SpawnSystemAtLocation(this,Arc,At,L.Target->GetActorRotation(),L.Offset.GetScale3D());
		}
	}
	if (!Sounds.IsValidIndex(int32(Event)) || !Sounds[int32(Event)]) return;
	auto Play=[this,At,Event]()
	{
		UGameplayStatics::PlaySoundAtLocation(this,Sounds[int32(Event)],At,.65f,Event==C::LowTone?.52f:1.f);
	};
	Play();
	if (Event==C::DoubleBeep)
	{
		FTimerHandle Repeat;
		GetWorld()->GetTimerManager().SetTimer(Repeat,FTimerDelegate::CreateWeakLambda(this,MoveTemp(Play)),.18f,false);
	}
}
