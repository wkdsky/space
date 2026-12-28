#include "JTSMarsEcoStation.h"
#include "JTSMarsMixConsole.h"
#include "JTSMarsMixFocusController.h"
#include "JTSMarsMixProjectorComponent.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "space/Components/JTSCharacterVitalsComponent.h"
#include "Components/SplineComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/PlayerController.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "space/Components/JTSDiscoveryComponent.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Core/JTSGameState.h"
#include "space/Player/JTSCharacter.h"
#include "space/Player/JTSPlayerController.h"
#include "space/Systems/JTSExpeditionSubsystem.h"
#include "space/Systems/JTSMarsPerceptionSubsystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogMarsProbe,Log,All);

AJTSMarsEcoStation::AJTSMarsEcoStation()
{
	bReplicates=true;
	Body=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Port")));
	Body->SetupAttachment(RootComponent);
	InteractionZone=CreateDefaultSubobject<UBoxComponent>(TEXT("InteractionZone"));
	InteractionZone->SetupAttachment(RootComponent);
	InteractionZone->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	InteractionZone->SetCollisionResponseToAllChannels(ECR_Ignore);
	InteractionZone->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);
	Cable=CreateDefaultSubobject<USplineComponent>(TEXT("Cable"));
	Cable->SetupAttachment(RootComponent);
	Closeup=CreateDefaultSubobject<UCameraComponent>(TEXT("Closeup"));
	Closeup->SetupAttachment(RootComponent);
	Closeup->bAutoActivate=false;
	Closeup->bConstrainAspectRatio=false;
	Closeup->SetRelativeLocation(FVector(-14,163,90));
	Closeup->SetRelativeRotation(FVector(107,-163,-87).Rotation());
	Closeup->SetFieldOfView(59);
	for (int32 I=0; I<4; ++I)
	{
		auto* Handle=CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("Handle%d"),I));
		Handles.Add(Handle);
		Handle->SetupAttachment(RootComponent);
		const double Axes[]={135,350,589,825};
		Handle->SetRelativeLocation(FVector(UJTSMarsMixProjectorComponent::ShellMm(Axes[I])*.1,0,0));
		Handle->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	}
}

void AJTSMarsEcoStation::BeginPlay()
{
	Super::BeginPlay();
	for (int32 I=0; I<4; ++I)
	{
		Home[I]=Handles[I]->GetRelativeLocation();
		Neutral[I]=Handles[I]->GetRelativeRotation();
	}
	BindHub();
	if (Kind==EJTSEcoPort::Cable)
	{
		InteractionZone->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		for (const float Cm : BreaksCm)
		{
			auto* Zone=NewObject<UBoxComponent>(this);
			Zone->SetupAttachment(RootComponent);
			Zone->SetRelativeLocation(Cable->GetLocationAtDistanceAlongSpline(Cm,ESplineCoordinateSpace::Local));
			Zone->SetBoxExtent(FVector(48));
			Zone->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
			Zone->SetCollisionResponseToAllChannels(ECR_Overlap);
			Zone->SetGenerateOverlapEvents(false);
			Zone->RegisterComponent();
		}
		if (GetNetMode()!=NM_DedicatedServer)
			GetWorldTimerManager().SetTimer(ProbeTimer,this,&ThisClass::Scan,.02f,true);
	}
}

void AJTSMarsEcoStation::BindHub()
{
	if (!Hub) return;
	Hub->OnState.AddUniqueDynamic(this,&ThisClass::Refresh);
	Refresh();
}

void AJTSMarsEcoStation::Refresh()
{
	if (!IsValid(Hub)) return;
	if (Kind==EJTSEcoPort::Tape)
	{
		const bool Available=Index>=0 && Index<12 && !(Hub->TapeTakenMask & (1<<Index));
		Body->SetVisibility(Available);
		SetActorEnableCollision(Available);
	}
	if (GetNetMode()==NM_DedicatedServer) return;
	if (Kind==EJTSEcoPort::Tube && Hub->Slots.IsValidIndex(Index))
	{
		const auto& S=Hub->Slots[Index];
		if (!S.OwnerPlayerState || !S.OwnerPlayerState->GetPawn() || !S.OwnerPlayerState->GetPawn()->IsLocallyControlled())
			Pose(S.Readings);
	}
	UpdatePresentation();
}

void AJTSMarsEcoStation::Pose(FJTSMixValues V)
{
	// Mesh pivots are calibrated at mid travel. R3's 1:1 relay can retain its original rails.
	const double Axes[]={135,350,589,825};
	for (int32 I=0; I<4; ++I)
	{
		if (I==0 && Handles[I]->ComponentHasTag(TEXT("EcoLampRocker")))
		{
			// The fixed lever and optical carriage follow the same smoothed lamp position.
			const double Roll=FMath::GetMappedRangeValueClamped(FVector2D(90.,180.),FVector2D(-28.,28.),V.Lamp);
			Handles[I]->SetRelativeLocationAndRotation(Home[I],
				FQuat(FVector::ForwardVector,FMath::DegreesToRadians(-Roll))*Neutral[I].Quaternion());
			for (USceneComponent* Child:GetRootComponent()->GetAttachChildren())
			{
				if (IsValid(Child) && Child->ComponentHasTag(TEXT("EcoLampCarriage")))
				{
					Child->SetRelativeLocation(FVector(.1*V.Lamp,0,0));
					break;
				}
			}
			continue;
		}
		const double Angle=I ? V.Get(I)-135 : 0;
		const double X=I ? 1054-(1054-Axes[I])*MarsMix::Cam(Angle) : V.Lamp;
		const double Travel=bRelayRails ? X-Axes[I] :
			UJTSMarsMixProjectorComponent::ShellMm(X)-UJTSMarsMixProjectorComponent::ShellMm(Axes[I]);
		Handles[I]->SetRelativeLocationAndRotation(Home[I]+FVector(.1*Travel,0,0),
			FQuat(FVector::ForwardVector,FMath::DegreesToRadians(-Angle))*Neutral[I].Quaternion());
	}
}

bool AJTSMarsEcoStation::InReach(APawn* Pawn) const
{
	auto* C=Cast<AJTSCharacter>(Pawn);
	auto* State=GetWorld()->GetGameState<AJTSGameState>();
	if (!IsValid(Hub) || !UJTSMarsPerceptionSubsystem::IsActivePlayer(C) || C->IsWindCarried() ||
		!C->GetPlayerState() || !C->GetController() || C->GetWorld()!=GetWorld() || !State ||
		(State->GetGameplayPhase()!=EJTSGameplayPhase::MoonExploration && State->GetGameplayPhase()!=EJTSGameplayPhase::SpaceFlight)) return false;
	const FVector Eye=C->GetPawnViewLocation();
	const FVector Target=InteractionPoint(Pawn);
	if (FVector::DistSquared(Eye,Target)>FMath::Square(RangeCm)) return false;
	if (Kind==EJTSEcoPort::Breaker && FVector::DotProduct((Target-Eye).GetSafeNormal(),C->GetBaseAimRotation().Vector())<.75) return false;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(EcoEye),false,C);
	Params.AddIgnoredActor(this);
	return !GetWorld()->LineTraceTestByChannel(Eye,Target,ECC_Visibility,Params);
}

float AJTSMarsEcoStation::ProbePeriod(float DeltaCm)
{
	return FMath::Abs(DeltaCm)<=74.f ? 0.f : .095f;
}

FVector AJTSMarsEcoStation::InteractionPoint(APawn* Pawn) const
{
	if (Kind==EJTSEcoPort::Cable && Pawn)
		return Pawn->GetActorLocation()-Pawn->GetActorUpVector()*(Pawn->GetSimpleCollisionHalfHeight()-12);
	if (Kind==EJTSEcoPort::Rock) return Body->Bounds.Origin+Body->GetUpVector()*Body->Bounds.BoxExtent.GetMax();
	return GetActorLocation();
}

int32 AJTSMarsEcoStation::Sample(APawn* Pawn, float& Period) const
{
	Period=-1;
	auto* C=Cast<AJTSCharacter>(Pawn);
	if (!IsValid(Hub) || !Hub->Branches.IsValidIndex(Index) || !UJTSMarsPerceptionSubsystem::IsActivePlayer(C) ||
		C->GetInventoryComponent()->GetActiveItemId()!=EJTSItemId::EcoProbeSpade) return INDEX_NONE;
	const FVector Up=C->GetActorUpVector();
	const FVector Feet=C->GetActorLocation()-Up*C->GetSimpleCollisionHalfHeight();
	// The sensing spline is sampled on the real surface. Copper lies 34 cm radially below it.
	const float Along=Cable->GetDistanceAlongSplineAtLocation(Feet,ESplineCoordinateSpace::World);
	const FVector Delta=Feet-Cable->GetLocationAtDistanceAlongSpline(Along,ESplineCoordinateSpace::World);
	if (FMath::Abs(Delta|Up)>45 || FVector::VectorPlaneProject(Delta,Up).SizeSquared()>43*43) return INDEX_NONE;
	Period=ProbePeriod(100);
	for (int32 J=0; J<FMath::Min(8,BreaksCm.Num()); ++J)
		if (!(Hub->Branches[Index].RepairedMask & (1<<J)) && !ProbePeriod(Along-BreaksCm[J]))
		{
			Period=0;
			return J;
		}
	return INDEX_NONE;
}

bool AJTSMarsEcoStation::AtBreak(APawn* Pawn, float& Period) const
{
	return Sample(Pawn,Period)!=INDEX_NONE;
}

void AJTSMarsEcoStation::Scan()
{
	if (!IsValid(Hub) || !Hub->Branches.IsValidIndex(Index)) return;
	const double Now=GetWorld()->GetTimeSeconds();
	for (auto It=GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (!It->IsValid() || !It->Get()->IsLocalController()) continue;
		APawn* Pawn=It->Get()->GetPawn();
		if (!Pawn) continue;
		auto* Focus=Pawn->FindComponentByClass<UJTSMarsMixFocusController>();
		float Period=-1;
		const bool Silent=Focus && Focus->IsProbing() && AtBreak(Pawn,Period);
		if (Period<0)
		{
			if (NextBeep.Remove(Pawn) && Focus) Focus->Feedback.Broadcast(EJTSEcoCue::ProbeSilent,Index,0);
			continue;
		}
		double& Next=NextBeep.FindOrAdd(Pawn);
		if (Silent ? Next<0 : Next>Now) continue;
		Focus->Feedback.Broadcast(Silent?EJTSEcoCue::ProbeSilent:EJTSEcoCue::ProbeGreen,Index,0);
		UE_LOG(LogMarsProbe,Verbose,TEXT("line=%d time=%.4f cue=%s speed=%.2f"),Index,Now,
			Silent?TEXT("silent"):TEXT("green"),Pawn->GetVelocity().Size());
		Next=Silent?-1:(Next>0 && Now-Next<Period ? Next : Now)+Period;
	}
}

int32 AJTSMarsEcoStation::Revision() const
{
	if (!Hub) return -1;
	if (Kind>=EJTSEcoPort::Cable && Kind<=EJTSEcoPort::EDS)
		return Hub->Branches.IsValidIndex(Index)? Hub->Branches[Index].Revision:-1;
	return Hub->DeskRevision;
}

bool AJTSMarsEcoStation::CanInteract_Implementation(APawn* Pawn) const
{
	if (!IsValid(Hub) || !Pawn || Revision()<0) return false;
	if (Kind==EJTSEcoPort::Tube && (Index<0 || Index>=3)) return false;
	switch (Kind)
	{
	case EJTSEcoPort::BadgePod03: return !Hub->bBadge;
	case EJTSEcoPort::Tape: return Index>=0 && Index<12 && !(Hub->TapeTakenMask & (1<<Index));
	case EJTSEcoPort::Cable:
	{
		float Period;
		return AtBreak(Pawn,Period);
	}
	case EJTSEcoPort::Box: return Hub->Branches[Index].BoxState!=EJTSEcoBox::Ready;
	case EJTSEcoPort::Rock: return Pawn->FindComponentByClass<UJTSInventoryComponent>() &&
		Pawn->FindComponentByClass<UJTSInventoryComponent>()->GetActiveItemId()==EJTSItemId::EcoProbeSpade && RockIndex>=0 && RockIndex<4 && (Hub->Branches[Index].RockMask & (1<<RockIndex));
	case EJTSEcoPort::EDS: return !Hub->Branches[Index].bClean;
	case EJTSEcoPort::MainDock: return Hub->MainDock.IsValid() || (!Hub->bPowered && Hub->AllLines() && Hub->bBadge);
	case EJTSEcoPort::Tube: return (HasAuthority() || Hub->Projector->IsReady()) && Hub->Decoding() && Hub->Slots.IsValidIndex(Index) && !Hub->Slots[Index].OwnerPlayerState;
	case EJTSEcoPort::Breaker: return Hub->AllLocked() && (!Hub->BreakerHolder || Hub->BreakerHolder==Pawn->GetPlayerState());
	case EJTSEcoPort::LabDock: return Hub->HasPower() && (!Hub->bCatalog || Hub->LabDock.IsValid());
	case EJTSEcoPort::Airlock: return true;
	case EJTSEcoPort::PoweredDevice: return Hub->HasPower();
	default: return false;
	}
}

bool AJTSMarsEcoStation::CanExecuteInteraction_Implementation(APawn* Pawn) const
{
	return CanInteract_Implementation(Pawn) && (!HasAuthority() || InReach(Pawn));
}

FText AJTSMarsEcoStation::GetInteractionPrompt_Implementation(APawn* Pawn) const
{
	if (!CanInteract_Implementation(Pawn)) return FText::GetEmpty();
	if (Kind==EJTSEcoPort::Cable)
	{
		float Period;
		const int32 Gap=Sample(Pawn,Period);
		if (Gap<0 || !(Hub->Branches[Index].FoundMask & (1<<Gap))) return NSLOCTEXT("Eco","Dig","[左键] 铲开覆土");
		const int32 Left=int32(FPlatformMath::CountBits(uint32(Hub->TapeTakenMask)))-Hub->TapeSpent;
		return Left>0 ? FText::Format(NSLOCTEXT("Eco","Patch","[左键] 修补断点 · 绑带 {0}"),FText::AsNumber(Left)) :
			NSLOCTEXT("Eco","NeedTape","请到工具舱领取修补绑带");
	}
	if (Kind==EJTSEcoPort::Rock) return NSLOCTEXT("Eco","RockToss","[左键] 铲起并抛出");
	return Prompt;
}

float AJTSMarsEcoStation::GetInteractionHoldDuration_Implementation(APawn*) const
{
	return Kind==EJTSEcoPort::Breaker ? .9f:0.f;
}

void AJTSMarsEcoStation::SetInteractionHeld_Implementation(APawn* Pawn, bool Held)
{
	if (HasAuthority() && Hub && Kind==EJTSEcoPort::Breaker && (!Held || InReach(Pawn))) Hub->Hold(Pawn,Held);
}

void AJTSMarsEcoStation::Interact_Implementation(APawn* Pawn)
{
	// All item-changing actions require a revision and an expected GUID via the owner's RPC.
	if (HasAuthority() && Kind==EJTSEcoPort::Breaker && InReach(Pawn)) Hub->FinishHold(Pawn);
}

void AJTSMarsMixConsole::Use(AJTSMarsEcoStation* Port, APawn* Pawn, FGuid Item, int32 Revision)
{
	if (!HasAuthority() || bTransaction || !IsValid(Port) || Port->Hub!=this || !Port->InReach(Pawn) ||
		!Port->CanInteract_Implementation(Pawn) || Revision!=Port->Revision()) return;
	auto* Inventory=Pawn->FindComponentByClass<UJTSInventoryComponent>();
	auto* E=Expedition();
	if (!Inventory || !E) return;
	auto& Data=E->GetMutableSnapshot().EcoBase;
	const auto Held=Inventory->GetActiveItem();
	if (Held.InstanceId!=Item) return;
	TGuardValue<bool> Guard(bTransaction,true);
	const int32 I=Port->Index;
	const auto Kind=Port->Kind;
	if (Kind>=EJTSEcoPort::Cable && Kind<=EJTSEcoPort::EDS)
	{
		auto& B=Branches[I];
		if (Kind==EJTSEcoPort::Cable)
		{
			float Period;
			const int32 Gap=Port->Sample(Pawn,Period);
			if (!Item.IsValid() || !B.DigOrPatch(Gap,Port->BreaksCm.Num(),TapeTakenMask,TapeSpent)) return;
			if (!(B.RepairedMask & (1<<Gap))) Port->MulticastSpade(Pawn,Port->InteractionPoint(Pawn));
		}
		else if (Kind==EJTSEcoPort::Box)
		{
			if (!B.AdvanceBox(Held,Item,Data.SpentCores,[Inventory]()
				{ return Inventory->TryConsumeActiveItem(EJTSItemId::CombinerCoreModule,1); })) return;
			if (B.BoxState==EJTSEcoBox::Diagnosed)
				MulticastCue(B.Diagnosis==EJTSEcoFault::Burnt?EJTSEcoCue::LowTone:EJTSEcoCue::DoubleBeep,I,0);
		}
		else if (Kind==EJTSEcoPort::Rock)
		{
			if (!Item.IsValid()) return;
			Port->MulticastSpade(Pawn,Port->GetActorLocation());
			B.RockMask &= ~(1<<Port->RockIndex);
			++B.Revision;
		}
		else
		{
			const auto Cue=B.Pulse();
			if (Cue!=EJTSEcoCue::Cancel) MulticastCue(Cue,I,B.RockMask);
			if (Cue!=EJTSEcoCue::Sweep) return;
		}
	}
	else if (Kind==EJTSEcoPort::Tape)
	{
		TapeTakenMask |= 1<<I;
		++DeskRevision;
	}
	else if (Kind==EJTSEcoPort::BadgePod03)
	{
		bBadge=true;
		++DeskRevision;
	}
	else if (Kind==EJTSEcoPort::MainDock || Kind==EJTSEcoPort::LabDock)
	{
		const bool Lab=Kind==EJTSEcoPort::LabDock;
		auto& Device=Lab?Data.LabDevice:Data.MainDevice;
		auto& Socket=Lab?LabDock:MainDock;
		auto* Discovery=UJTSDiscoveryComponent::Find(this);
		if (Socket.IsValid())
		{
			int32 Remaining;
			if (Socket!=Device.InstanceId || !Inventory->TryAddItem(Device,Remaining) || Remaining!=0) return;
			Device.Clear();
			Socket.Invalidate();
			if (!Lab)
			{
				for (auto& S:Slots) S.Release();
				Hold(nullptr,false);
			}
		}
		else
		{
			if (!Item.IsValid() || Held.ItemId!=EJTSItemId::PortableCommunicator || Held.StackCount!=1 ||
				Item==MainDock || Item==LabDock || (Lab && !Discovery) ||
				!Inventory->TryExtractItemAtSlot(Inventory->GetSelectedQuickbarSlot(),Item,Device)) return;
			Socket=Item;
			if (Lab) bCatalog=Discovery->RegisterEcoSpecimens();
		}
		++DeskRevision;
	}
	else if (Kind==EJTSEcoPort::Airlock)
	{
		bHatchOpen=!bHatchOpen;
		++DeskRevision;
		Changed(false);
		return;
	}
	else if (Kind==EJTSEcoPort::PoweredDevice)
	{
		if (Port->Supply==EJTSItemId::Water || Port->Supply==EJTSItemId::Food)
			if (auto* Vitals=Pawn->FindComponentByClass<UJTSCharacterVitalsComponent>())
				Vitals->TryConsumeSupply(Port->Supply);
		if (Port->Supply==EJTSItemId::None)
			if (auto* PC=Cast<AJTSPlayerController>(Pawn->GetController()))
				PC->ClientShowExpeditionNotice(Port->DeviceMessage);
		Port->UsePoweredDevice(Pawn);
		return;
	}
	else return;
	Changed();
}

void AJTSMarsEcoStation::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AJTSMarsEcoStation,Hub);
	DOREPLIFETIME(AJTSMarsEcoStation,Kind);
	DOREPLIFETIME(AJTSMarsEcoStation,Index);
	DOREPLIFETIME(AJTSMarsEcoStation,RockIndex);
}
