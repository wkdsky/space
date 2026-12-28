#include "JTSMarsMixConsole.h"
#include "JTSMarsEcoStation.h"
#include "JTSMarsEcoPresentation.h"
#include "JTSMarsMixProjectorComponent.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "GameFramework/PlayerState.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "space/Systems/JTSExpeditionSubsystem.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Components/JTSDiscoveryComponent.h"

AJTSMarsMixConsole::AJTSMarsMixConsole()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	Presentation = CreateDefaultSubobject<UJTSMarsEcoPresentation>(TEXT("Presentation"));
	Projector = CreateDefaultSubobject<UJTSMarsMixProjectorComponent>(TEXT("Projector"));
}

UJTSExpeditionSubsystem* AJTSMarsMixConsole::Expedition() const
{
	return GetGameInstance() ? GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>() : nullptr;
}

void AJTSMarsMixConsole::BeginPlay()
{
	Super::BeginPlay();
	if (HasAuthority())
	{
		auto* E = Expedition();
		if (!E) return;
		auto& Snapshot = E->GetMutableSnapshot();
		Snapshot.EcoBase.Migrate(Snapshot.FacilityFlagIds);
		Restore(Snapshot.EcoBase);
		Changed();
	}
	else RefreshView();
}

void AJTSMarsMixConsole::Restore(FJTSEcoSave& Data)
{
	if (Data.Schema != 2 || Data.Version != 2 || Data.Round < 1) return;
	Seed = Data.Seed ? Data.Seed : FMath::RandRange(1,MAX_int32-1);
	Round = Data.Round;
	MarsMix::Generator(Seed).Make(Round,Layout);
	LayoutSeed = Seed;
	LayoutRound = Round;
	Branches = Data.Branches;
	Branches.SetNum(3);
	Slots.SetNum(3);
	for (int32 I=0; I<3; ++I)
	{
		auto& B = Branches[I];
		B.BranchId = I;
		if (!B.Revision && !B.bClean) B.RockMask = (1 << FMath::Clamp(RockCounts[I],2,4))-1;
		auto& S = Slots[I];
		S.Reset(Layout[I]);
		if (Data.Readings.IsValidIndex(I) && Data.Readings[I].Valid())
		{
			S.Readings = Data.Readings[I];
			S.bLocked = (Data.LockedMask & (1<<I)) && MarsMix::Check(Layout[I], S.Values(S.Readings));
		}
	}
	TapeTakenMask = Data.TapeTakenMask & 0xfff;
	TapeSpent = FMath::Clamp(Data.TapeSpent,0,12);
	bBadge = Data.bBadge;
	bPowered = Data.bPowered;
	bCatalog = Data.bCatalog;
	if (Data.MainDevice.ItemId == EJTSItemId::PortableCommunicator && Data.MainDevice.StackCount == 1)
		MainDock = Data.MainDevice.InstanceId;
	if (Data.LabDevice.ItemId == EJTSItemId::PortableCommunicator && Data.LabDevice.StackCount == 1)
		LabDock = Data.LabDevice.InstanceId;
}

void AJTSMarsMixConsole::SaveProgress(FJTSEcoSave& Data) const
{
	if (Slots.Num()!=3) return;
	Data.Schema=2;
	Data.TapeTakenMask=TapeTakenMask;
	Data.TapeSpent=TapeSpent;
	Data.Version=Version;
	Data.Seed=Seed;
	Data.Round=Round;
	Data.Branches=Branches;
	Data.bBadge=bBadge;
	Data.bPowered=bPowered;
	Data.bCatalog=bCatalog;
	Data.LockedMask=0;
	Data.Readings.SetNum(3);
	for (int32 I=0; I<3; ++I)
	{
		Data.Readings[I]=Slots[I].Readings;
		if (Slots[I].bLocked) Data.LockedMask |= 1<<I;
	}
}

void AJTSMarsMixConsole::Changed(bool Save)
{
	if (Save)
		if (auto* E=Expedition())
		{
			SaveProgress(E->GetMutableSnapshot().EcoBase);
			E->RequestSave();
		}
	ForceNetUpdate();
	RefreshView();
}

void AJTSMarsMixConsole::RefreshView()
{
	if (Version!=2 || !Seed || Round<1 || Slots.Num()!=3) return;
	if (LayoutSeed!=Seed || LayoutRound!=Round)
	{
		MarsMix::Generator(Seed).Make(Round,Layout);
		LayoutSeed=Seed;
		LayoutRound=Round;
	}
	if (GetNetMode()!=NM_DedicatedServer) Projector->Sync();
	OnState.Broadcast();
}

bool AJTSMarsMixConsole::LineLit(int32 Index) const { return Branches.IsValidIndex(Index) && Branches[Index].IsLit(); }
bool AJTSMarsMixConsole::AllLines() const { return LineLit(0) && LineLit(1) && LineLit(2); }
bool AJTSMarsMixConsole::Decoding() const { return !bPowered && bBadge && MainDock.IsValid() && AllLines() && Slots.Num()==3; }

bool AJTSMarsMixConsole::AllLocked() const
{
	if (!Decoding()) return false;
	for (int32 I=0; I<3; ++I)
		if (!Slots[I].bLocked || !MarsMix::Check(Layout[I],FJTSMixSlot::Values(Slots[I].Readings))) return false;
	return true;
}

bool AJTSMarsMixConsole::BeginTube(AJTSMarsEcoStation* Port, APawn* Pawn)
{
	if (!HasAuthority() || !IsValid(Port) || Port->Hub!=this || Port->Kind!=EJTSEcoPort::Tube ||
		!Port->InReach(Pawn) || !Decoding() || !Slots.IsValidIndex(Port->Index)) return false;
	auto* PS=Pawn->GetPlayerState();
	for (const auto& S:Slots) if (S.OwnerPlayerState==PS) return false;
	auto& S=Slots[Port->Index];
	if (!S.Claim(PS,GetWorld()->GetTimeSeconds())) return false;
	S.Station=Port;
	if (!GetWorldTimerManager().IsTimerActive(PollTimer))
		GetWorldTimerManager().SetTimer(PollTimer,this,&ThisClass::Poll,.025f,true);
	Changed(false);
	return true;
}

bool AJTSMarsMixConsole::Owns(APawn* Pawn, int32 Index, int32 Epoch) const
{
	if (!HasAuthority() || !IsValid(Pawn) || !Slots.IsValidIndex(Index)) return false;
	const auto& S=Slots[Index];
	return S.OwnerPlayerState && S.OwnerPlayerState==Pawn->GetPlayerState() && S.Epoch==Epoch;
}

void AJTSMarsMixConsole::EndTube(APawn* Pawn, int32 Index, int32 Epoch)
{
	if (!Owns(Pawn,Index,Epoch)) return;
	Slots[Index].Release();
	Changed();
}

void AJTSMarsMixConsole::TubeAction(APawn* Pawn, int32 Index, int32 Epoch, EJTSMixAction Action)
{
	if (Action==EJTSMixAction::Leave) { EndTube(Pawn,Index,Epoch); return; }
	if (!Owns(Pawn,Index,Epoch) || !Decoding()) return;
	auto& S=Slots[Index];
	if (!S.Station.IsValid() || !S.Station->InReach(Pawn)) return;
	if (Action==EJTSMixAction::Unlock && S.bLocked) S.Unlock();
	else if (Action==EJTSMixAction::Reset) S.Reset(Layout[Index]);
	else return;
	++S.Epoch; // invalidate unreliable packets still in flight
	S.Seq=0;
	if (BreakerHolder) Hold(nullptr,false);
	Changed();
}

void AJTSMarsMixConsole::AdjustTube(APawn* Pawn, int32 Index, int32 Epoch, int32 Seq, FJTSMixValues Values, bool Held)
{
	if (!Owns(Pawn,Index,Epoch) || !Decoding()) return;
	auto& S=Slots[Index];
	if (Seq==S.Seq) { S.LastContact=GetWorld()->GetTimeSeconds(); return; }
	if (S.Station.IsValid() && S.Station->InReach(Pawn) && S.Adjust(Epoch,Seq,Values,Held,GetWorld()->GetTimeSeconds()))
	{
		S.LastContact=S.LastPacket;
		if (BreakerHolder && !S.bLocked) Hold(nullptr,false);
		Changed();
	}
}

void AJTSMarsMixConsole::Poll()
{
	bool Active=false, Dirty=false;
	for (int32 I=0; I<Slots.Num(); ++I)
	{
		auto& S=Slots[I];
		if (!S.Station.IsValid() && !S.OwnerPlayerState && S.StableSince<0) continue;
		if (GetWorld()->GetTimeSeconds()-S.LastContact>4. || !Decoding() || !IsValid(S.OwnerPlayerState) || !S.Station.IsValid() || !S.Station->InReach(S.OwnerPlayerState->GetPawn()))
		{
			S.Release();
			Dirty=true;
			continue;
		}
		Active=true;
		if (S.Settle(Layout[I],GetWorld()->GetTimeSeconds())) Dirty=true;
	}
	if (!Active) GetWorldTimerManager().ClearTimer(PollTimer);
	if (Dirty) Changed();
}

void AJTSMarsMixConsole::Hold(APawn* Pawn, bool Pressed)
{
	if (!HasAuthority()) return;
	if (Pressed)
	{
		if (!AllLocked() || BreakerHolder || !Pawn || !Pawn->GetPlayerState()) return;
		BreakerHolder=Pawn->GetPlayerState();
		BreakerHoldStart=GetWorld()->GetTimeSeconds();
		MulticastCue(EJTSEcoCue::Charging,0,0);
	}
	else
	{
		if (BreakerHoldStart<0 || (Pawn && Pawn->GetPlayerState()!=BreakerHolder)) return;
		BreakerHolder=nullptr;
		BreakerHoldStart=-1;
		MulticastCue(EJTSEcoCue::Cancel,0,0);
	}
	Changed(false);
}

bool AJTSMarsMixConsole::FinishHold(APawn* Pawn)
{
	auto* E=Expedition();
	if (!HasAuthority() || !Pawn || !BreakerHolder || BreakerHolder!=Pawn->GetPlayerState() ||
		BreakerHoldStart<0 || GetWorld()->GetTimeSeconds()-BreakerHoldStart<double(.9f) || !AllLocked() || !E ||
		E->GetSnapshot().EcoBase.MainDevice.InstanceId!=MainDock) return false;
	bPowered=true;
	BreakerHolder=nullptr;
	BreakerHoldStart=-1;
	for (auto& S:Slots) S.Release();
	SaveProgress(E->GetMutableSnapshot().EcoBase);
	E->SetFacilityFlag(TEXT("Mars_Power"));
	MulticastCue(EJTSEcoCue::Power,0,0);
	Changed(false);
	return true;
}

void AJTSMarsMixConsole::MulticastCue_Implementation(EJTSEcoCue Cue, int32 Index, int32 Detail)
{
	if (GetNetMode()!=NM_DedicatedServer) OnCue.Broadcast(Cue,Index,Detail);
}

void AJTSMarsMixConsole::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AJTSMarsMixConsole,Version);
	DOREPLIFETIME(AJTSMarsMixConsole,bHatchOpen);
	DOREPLIFETIME(AJTSMarsMixConsole,Seed);
	DOREPLIFETIME(AJTSMarsMixConsole,Round);
	DOREPLIFETIME(AJTSMarsMixConsole,Slots);
	DOREPLIFETIME(AJTSMarsMixConsole,Branches);
	DOREPLIFETIME(AJTSMarsMixConsole,TapeTakenMask);
	DOREPLIFETIME(AJTSMarsMixConsole,TapeSpent);
	DOREPLIFETIME(AJTSMarsMixConsole,bBadge);
	DOREPLIFETIME(AJTSMarsMixConsole,bPowered);
	DOREPLIFETIME(AJTSMarsMixConsole,bCatalog);
	DOREPLIFETIME(AJTSMarsMixConsole,MainDock);
	DOREPLIFETIME(AJTSMarsMixConsole,LabDock);
	DOREPLIFETIME(AJTSMarsMixConsole,DeskRevision);
	DOREPLIFETIME(AJTSMarsMixConsole,BreakerHolder);
	DOREPLIFETIME(AJTSMarsMixConsole,BreakerHoldStart);
}
