#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/ScopeExit.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Engine/TextureRenderTarget2D.h"
#include "UnrealClient.h"
#include "RenderingThread.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Kismet/GameplayStatics.h"
#include "space/Planets/Mars/EcoBase/JTSMarsEcoStation.h"
#include "space/Planets/Mars/EcoBase/JTSMarsMixConsole.h"
#include "space/Planets/Mars/EcoBase/JTSMarsMixFocusController.h"
#include "space/Planets/Mars/EcoBase/JTSMarsMixProjectorComponent.h"
#include "space/Components/JTSDiscoveryComponent.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Core/JTSGameState.h"
#include "space/Items/JTSItemDefinitionLibrary.h"
#include "space/Player/JTSCharacter.h"
#include "space/Systems/JTSExpeditionSaveGame.h"
#include "space/Systems/JTSLocalProfileSubsystem.h"
#include "space/Systems/JTSExpeditionSubsystem.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSAvatarSaveRoundTrip,"JTS.Mars.AvatarAppearanceSave",
 EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FJTSAvatarSaveRoundTrip::RunTest(const FString&)
{
 auto* Profile = NewObject<UJTSLocalProfileSave>();
 auto& A = Profile->Appearance;
 TestTrue(TEXT("Missing fields default to graphite / tape / plain"),
  A.BeltColor == FColor(54,58,64) && A.ChestPatch == EJTSAvatarPatch::YellowTape && A.ShoulderPatch == EJTSAvatarPatch::None);
 A.HelmetColor=FColor::Cyan; A.UpperColor=FColor::Magenta; A.LowerColor=FColor::Red; A.BeltColor=FColor::Yellow;
 for (int32 I=0; I<8; ++I)
 {
  A.ChestPatch=EJTSAvatarPatch(I); A.ShoulderPatch=EJTSAvatarPatch(7-I);
  TArray<uint8> Bytes;
  if (!TestTrue(TEXT("write profile"),UGameplayStatics::SaveGameToMemory(Profile,Bytes))) return false;
  auto* Copy=Cast<UJTSLocalProfileSave>(UGameplayStatics::LoadGameFromMemory(Bytes));
  TestTrue(TEXT("four colors and independent patch pair"),Copy && Copy->Appearance==A && A.IsValid());
 }
 A.ShoulderPatch=EJTSAvatarPatch(8);
 TestFalse(TEXT("invalid patch rejected"), A.IsValid());
 return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMarsEcoOptics,"JTS.Mars.EcoBase.M2",
	EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FJTSMarsEcoOptics::RunTest(const FString&)
{
	MarsMix::Puzzle P;
	TestTrue(TEXT("M2-0000A707-1"),MarsMix::Generator(42759).Make(1,P));
	TestTrue(TEXT("example order"),P[0].order==MarsMix::Trio{24,9,7} && P[1].order==MarsMix::Trio{3,20,16} && P[2].order==MarsMix::Trio{26,4,14});
	TestTrue(TEXT("example goals"),P[0].goal==MarsMix::Values{163,75.2,31.5,26.1} &&
		P[1].goal==MarsMix::Values{156,28,89.4,103.9} && P[2].goal==MarsMix::Values{109,223.2,184.2,140.2});
	using Projector=UJTSMarsMixProjectorComponent;
	TArray<uint8> Packet;
	const auto Dir=FPaths::ProjectContentDir()/GetDefault<Projector>()->DataDirectory;
	if (!TestTrue(TEXT("ARM2"),FFileHelper::LoadFileToArray(Packet,*(Dir/TEXT("Masks.m2"))) && Projector::ValidPacket(Packet))) return false;
	for (const auto& T:P)
	{
		TestTrue(TEXT("goal"),MarsMix::Check(T,T.goal));
		TestFalse(TEXT("symmetric impostor"),MarsMix::Check(T,MarsMix::Alternate(T)));
		for (int32 Id:T.order)
		{
			MarsMix::Paths Paths;
			TestTrue(TEXT("plate"),MarsMix::LoadMask(Packet.GetData(),Packet.Num(),T.ids[0],Id,Paths) && !Paths.empty());
		}
	}
	for (int32 Offset:{0,4,8,692})
	{
		Packet[Offset]^=1;
		TestFalse(TEXT("header corruption"),Projector::ValidPacket(Packet));
		Packet[Offset]^=1;
	}
	FMemory::Memcpy(&Packet[12],&Packet[8],4);
	TestFalse(TEXT("offset overlap"),Projector::ValidPacket(Packet));
	TestTrue(TEXT("shell mapping"),Projector::ShellMm(0)==0 && Projector::ShellMm(850)==1500 && Projector::ShellMm(1054)==2100);
	using Focus=UJTSMarsMixFocusController;
	TestTrue(TEXT("cubic symmetry"),Focus::CubicEaseInOut(.25f)==.0625f && Focus::CubicEaseInOut(.75f)==.9375f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMarsEcoAuthority,"JTS.Mars.EcoBase.Authority",
	EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FJTSMarsEcoAuthority::RunTest(const FString&)
{
	auto* Game=NewObject<UGameInstance>(GEngine);
	Game->InitializeStandalone();
	auto* W=Game->GetWorld();
	W->InitializeActorsForPlay(FURL());
	auto* State=W->SpawnActor<AJTSGameState>();
	W->SetGameState(State);
	ON_SCOPE_EXIT
	{
		W->EndPlay(EEndPlayReason::Quit);
		Game->Shutdown();
		W->DestroyWorld(false);
		GEngine->DestroyWorldContext(W);
	};
	State->SetGameplayPhase(EJTSGameplayPhase::MoonExploration);
	State->SetCurrentPlanetId(TEXT("Mars"));
	auto* E=Game->GetSubsystem<UJTSExpeditionSubsystem>();
	auto& Snapshot=E->GetMutableSnapshot();
	const FName Power(TEXT("Mars_Power"));
	auto* Hub=W->SpawnActor<AJTSMarsMixConsole>();
	auto* Port=W->SpawnActor<AJTSMarsEcoStation>();
	Port->Hub=Hub;
	Port->Prompt=FText::FromString(TEXT("Use"));
	auto* Pawn=W->SpawnActor<AJTSCharacter>(FVector(-130,0,0),FRotator::ZeroRotator);
	auto* Controller=W->SpawnActor<APlayerController>();
	Controller->Possess(Pawn);
	if (!Pawn->GetPlayerState()) Pawn->SetPlayerState(W->SpawnActor<APlayerState>());
	auto* Inv=Pawn->GetInventoryComponent();
	Snapshot.EcoBase.Migrate(Snapshot.FacilityFlagIds);
	Snapshot.EcoBase.Seed=42759;
	Hub->Restore(Snapshot.EcoBase);
	Port->Kind=EJTSEcoPort::PoweredDevice;
	TestTrue(TEXT("blackout no prompt"),!Port->CanInteract_Implementation(Pawn) && Port->GetInteractionPrompt_Implementation(Pawn).IsEmpty());
	Port->Kind=EJTSEcoPort::BadgePod03;
	Hub->Use(Port,Pawn,Inv->GetActiveItem().InstanceId,0);
	TestTrue(TEXT("POD 03 team flag without slot"),Hub->bBadge && Snapshot.EcoBase.bBadge && Inv->GetUsedSlotCount()==0 && !Port->CanInteract_Implementation(Pawn));
	auto* Peer=W->SpawnActor<AJTSCharacter>(FVector(-120,240,0),FRotator::ZeroRotator);
	TestFalse(TEXT("badge already shared with peer"),Port->CanInteract_Implementation(Peer));
	TestTrue(TEXT("probe before/over/after"),FMath::IsNearlyEqual(Port->ProbePeriod(-75),.095f) && Port->ProbePeriod(-74)==0 && Port->ProbePeriod(74)==0 && Port->ProbePeriod(75)>0);
	const auto Core=EJTSItemId::CombinerCoreModule;
	const auto Spade=EJTSItemId::EcoProbeSpade;
	TestTrue(TEXT("tools cannot stack"),Inv->GetEffectiveStackLimit(Core)==1 && Inv->GetEffectiveStackLimit(Spade)==1);
	if (!TestTrue(TEXT("two cores fit"),Inv->TryAddItemById(Core,2))) return false;
	const auto A=Inv->GetItemAtSlot(0), B=Inv->GetItemAtSlot(1);
	TestTrue(TEXT("distinct GUID"),A.InstanceId.IsValid() && B.InstanceId.IsValid() && A.InstanceId!=B.InstanceId && !A.CanStackWith(B));
	const auto Tool=UJTSItemDefinitionLibrary::MakeInstance(Spade);
	auto& Used=Snapshot.EcoBase.SpentCores;
	for (int32 I=0; I<3; ++I)
	{
		auto& Line=Hub->Branches[I];
		auto Never=[](){return false;};
		TestTrue(TEXT("EDS blocked"),Line.Pulse()==EJTSEcoCue::Arc && !Line.bClean);
		TestFalse(TEXT("core cannot bypass probe"),Line.AdvanceBox(A,A.InstanceId,Used,Never));
		TestTrue(TEXT("probe diagnosis"),Line.AdvanceBox(Tool,Tool.InstanceId,Used,Never));
		TestTrue(TEXT("eject or reset"),Line.AdvanceBox({},FGuid(),Used,Never));
		if (I<2)
		{
			Inv->SelectQuickbarSlot(I);
			const auto Held=Inv->GetActiveItem();
			if (I) TestFalse(TEXT("cross-box replay"),Line.AdvanceBox(A,A.InstanceId,Used,[]{return true;}));
			TestFalse(TEXT("mismatched GUID"),Line.AdvanceBox(Held,FGuid::NewGuid(),Used,[]{return true;}));
			Port->Kind=EJTSEcoPort::Box;
			Port->Index=I;
			const int32 Seen=Line.Revision;
			Hub->Use(Port,Pawn,Held.InstanceId,Seen);
			Hub->Use(Port,Pawn,Held.InstanceId,Seen);
		}
		TestTrue(TEXT("box ready"),Line.BoxState==EJTSEcoBox::Ready);
		TestTrue(TEXT("rocks arc only"),Line.Pulse()==EJTSEcoCue::Arc && !Line.bClean);
		Line.RockMask=0;
		TestTrue(TEXT("clean alone insufficient"),Line.Pulse()==EJTSEcoCue::Sweep && !Line.IsLit());
		Line.WireState=EJTSEcoWire::Repaired;
	}
	TestTrue(TEXT("A/B two, C zero"),Used.Num()==2 && !Inv->GetItemCount(Core));
	Hub->Changed();
	TestTrue(TEXT("three lamps no main power"),Hub->AllLines() && !Hub->bPowered && !Snapshot.FacilityFlagIds.Contains(Power));
	// Race a peer for every physical roll, then replay the captured revision.
	Port->Kind=EJTSEcoPort::Tape;
	auto* PeerPC=W->SpawnActor<APlayerController>();
	PeerPC->Possess(Peer);
	if (!Peer->GetPlayerState()) Peer->SetPlayerState(W->SpawnActor<APlayerState>());
	for (int32 J=0;J<12;++J)
	{
		Port->Index=J;
		const int32 Seen=Port->Revision();
		Hub->Use(Port,J%2?Pawn:Peer,FGuid(),Seen);
		Hub->Use(Port,J%2?Peer:Pawn,FGuid(),Seen);
		TestEqual(TEXT("one physical roll per transaction"),Port->Revision(),Seen+1);
	}
	TestEqual(TEXT("12 finite rolls"),Hub->TapeTakenMask,4095);
	for (int32 J=0;J<3;++J)
	{
		auto& Line=Hub->Branches[J];
		Line.WireState=EJTSEcoWire::Buried;
		const int32 N=J?3:2;
		for (int32 K=N-1;K>=0;--K)
		{
			TestTrue(TEXT("dig"),Line.DigOrPatch(K,N,0,Hub->TapeSpent));
			TestFalse(TEXT("no free tape"),Line.DigOrPatch(K,N,0,Hub->TapeSpent));
			TestTrue(TEXT("spend one"),Line.DigOrPatch(K,N,Hub->TapeTakenMask,Hub->TapeSpent));
			TestFalse(TEXT("replay"),Line.DigOrPatch(K,N,Hub->TapeTakenMask,Hub->TapeSpent));
			TestEqual(TEXT("whole branch required"),Line.IsLit(),K==0);
		}
	}
	TestEqual(TEXT("4 rolls remain"),Hub->TapeSpent,8);
	auto Device=UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::PortableCommunicator);
	Inv->RestoreItems({Device},0);
	Port->Kind=EJTSEcoPort::MainDock;
	Hub->Use(Port,Pawn,Device.InstanceId,Port->Revision());
	if (!TestTrue(TEXT("main docking"),Hub->Decoding())) return false;
	Port->Kind=EJTSEcoPort::Tube;
	Port->Index=0;
	TestTrue(TEXT("claim tube"),Hub->BeginTube(Port,Pawn));
	Port->Index=1;
	TestFalse(TEXT("no second slot"),Hub->BeginTube(Port,Pawn));
	for (int32 I=1; I<3; ++I) TestTrue(TEXT("independent owners"),Hub->Slots[I].Claim(W->SpawnActor<APlayerState>(),0));
	for (int32 I=0; I<3; ++I)
	{
		const auto& T=Hub->Puzzle()[I];
		auto& S=Hub->Slots[I];
		FJTSMixValues V;
		for (int32 J=0; J<4; ++J) V.At(J)=T.goal[J];
		auto Bad=V;
		Bad.Lamp=181;
		TestFalse(TEXT("travel"),S.Adjust(S.Epoch,1,Bad,false,1));
		Bad.FarAngle=std::numeric_limits<double>::quiet_NaN();
		TestFalse(TEXT("NaN"),S.Adjust(S.Epoch,1,Bad,false,1));
		TestFalse(TEXT("epoch"),S.Adjust(S.Epoch+1,1,V,false,1));
		TestTrue(TEXT("release"),S.Adjust(S.Epoch,1,V,false,1));
		TestFalse(TEXT("packet flood"),S.Adjust(S.Epoch,2,V,true,1.01));
		Bad=V;
		Bad.NearAngle=V.NearAngle<135?270:0;
		TestFalse(TEXT("mechanical speed"),S.Adjust(S.Epoch,2,Bad,true,1.05));
		TestFalse(TEXT("replay"),S.Adjust(S.Epoch,1,V,false,1.1));
		TestFalse(TEXT("premature"),S.Settle(T,1.44));
		TestTrue(TEXT("interrupt"),S.Adjust(S.Epoch,2,V,true,1.44) && !S.Settle(T,2));
		TestTrue(TEXT("stable"),S.Adjust(S.Epoch,3,V,false,2) && S.Settle(T,2.451) && S.bLocked);
	}
	auto& First=Hub->Slots[0];
	First.Unlock();
	TestTrue(TEXT("unlock continuous"),First.Readings.Lamp==163 && !First.bLocked);
	First.Reset(Hub->Puzzle()[0]);
	TestTrue(TEXT("isolated reset"),First.Readings.Lamp==139.6 && Hub->Slots[1].bLocked && Hub->Slots[2].Readings.Lamp==109);
	for (int32 I=0; I<4; ++I) First.Readings.At(I)=Hub->Puzzle()[0].goal[I];
	First.StableSince=1;
	First.Settle(Hub->Puzzle()[0],2);
	// Real possess/claim paths for three concurrent owners and a fourth contender.
	for (auto& Slot:Hub->Slots) Slot.Release();
	TArray<AJTSCharacter*> Team={Pawn,Peer};
	for (int32 J=2;J<4;++J)
	{
		auto* Member=W->SpawnActor<AJTSCharacter>(FVector(120,J==2?120:-120,0),FRotator::ZeroRotator);
		W->SpawnActor<APlayerController>()->Possess(Member);
		if (!Member->GetPlayerState()) Member->SetPlayerState(W->SpawnActor<APlayerState>());
		Team.Add(Member);
	}
	TArray<AJTSMarsEcoStation*> Stations;
	for (int32 J=0;J<3;++J)
	{
		auto* P=W->SpawnActor<AJTSMarsEcoStation>();
		P->Hub=Hub; P->Kind=EJTSEcoPort::Tube; P->Index=J;
		Stations.Add(P);
		TestTrue(TEXT("independent station"),Hub->BeginTube(P,Team[J]));
		TestFalse(TEXT("fourth excluded"),Hub->BeginTube(P,Team[3]));
	}
	W->TimeSeconds+=.25;
	for (int32 J=0;J<3;++J)
	{
		auto& S=Hub->Slots[J];
		Hub->AdjustTube(Team[J],J,S.Epoch,3+J,S.Readings,false);
		Hub->AdjustTube(Team[3],J,S.Epoch,15,S.Readings,true);
		TestEqual(TEXT("skip lost packets and isolate peers"),S.Seq,3+J);
	}
	Team[1]->GetController()->UnPossess();
	Team[2]->SetActorLocation(FVector(1600,0,0));
	Hub->Poll();
	TestTrue(TEXT("disconnect and out of range"),First.OwnerPlayerState && !Hub->Slots[1].OwnerPlayerState && !Hub->Slots[2].OwnerPlayerState);
	W->TimeSeconds+=4.1;
	Hub->Poll();
	TestFalse(TEXT("timeout releases stale owner"),IsValid(First.OwnerPlayerState));
	Hub->Hold(Pawn,true);
	TestFalse(TEXT("early breaker"),Hub->FinishHold(Pawn));
	Hub->Hold(Pawn,false);
	TestFalse(TEXT("released breaker"),Hub->FinishHold(Pawn));
	Hub->Hold(Pawn,true);
	Port->Kind=EJTSEcoPort::MainDock;
	Hub->Use(Port,Pawn,Inv->GetActiveItem().InstanceId,Port->Revision());
	TestTrue(TEXT("undock cancels"),!Hub->BreakerHolder && !First.OwnerPlayerState && !Hub->Decoding());
	Hub->Use(Port,Pawn,Device.InstanceId,Port->Revision());
	Hub->Hold(Pawn,true);
	W->TimeSeconds+=.901;
	TestTrue(TEXT("breaker once"),Hub->FinishHold(Pawn) && !Hub->FinishHold(Pawn) && Snapshot.FacilityFlagIds.Contains(Power));
	auto* Discovery=State->GetDiscoveryComponent();
	auto* Catalog=NewObject<UJTSAnalysisCatalog>();
	auto& Ice=Catalog->Entries.AddDefaulted_GetRef();
	Ice.ItemId=EJTSItemId::MoonAntCorpse;
	Ice.SpecimenId=TEXT("Mars_Icegill");
	Discovery->SetCatalog(Catalog);
	TestTrue(TEXT("B2 hidden in guide"),UJTSDiscoveryComponent::DisplayName(Pawn,EJTSItemId::MoonAntCorpse,TEXT("ShadowMantis")).ToString()==TEXT("???"));
	TestFalse(TEXT("power alone unknown"),Discovery->Knows(EJTSItemId::MoonAntCorpse,TEXT("ShadowMantis")));
	Hub->Use(Port,Pawn,Inv->GetActiveItem().InstanceId,Port->Revision());
	Port->Kind=EJTSEcoPort::LabDock;
	Hub->Use(Port,Pawn,Device.InstanceId,Port->Revision());
	TestTrue(TEXT("B2 guide reveals real name"),UJTSDiscoveryComponent::DisplayName(Pawn,EJTSItemId::MoonAntCorpse,TEXT("ShadowMantis")).ToString()==TEXT("影螳"));
	TestTrue(TEXT("lab registration"),Hub->bCatalog && Snapshot.AnalyzedTypes.Num()==5);
	for (FName Id:{FName("BioLouseYoung"),FName("BioLouseAdult"),FName("ShadowMantis"),FName("Mars_Icegill"),FName("Mars_Worm")})
		TestTrue(TEXT("known specimen"),Discovery->Knows(EJTSItemId::MoonAntCorpse,Id));
	auto* Save=NewObject<UJTSExpeditionSaveGame>();
	Save->Snapshot=Snapshot;
	TArray<uint8> Bytes;
	UGameplayStatics::SaveGameToMemory(Save,Bytes);
	auto* Copy=Cast<UJTSExpeditionSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes));
	TestTrue(TEXT("round trip"),Copy && Copy->Snapshot.EcoBase.TapeSpent==8 && Copy->Snapshot.EcoBase.TapeTakenMask==4095 &&
		Copy->Snapshot.EcoBase.Branches[2].RepairedMask==7 && Copy->Snapshot.EcoBase.LockedMask==7 && Copy->Snapshot.EcoBase.SpentCores.Num()==2 &&
		Copy->Snapshot.EcoBase.LabDevice.InstanceId==Device.InstanceId && Copy->Snapshot.AnalyzedTypes.Num()==5 && Copy->Snapshot.EcoBase.bPowered);
	FJTSEcoSave R5;
	R5.Schema=1;
	R5.Branches.SetNum(3);
	R5.Branches[1].WireState=EJTSEcoWire::Exposed;
	R5.Branches[2].WireState=EJTSEcoWire::Repaired;
	TSet<FName> NoFlags;
	R5.Migrate(NoFlags);
	R5.Migrate(NoFlags);
	TestTrue(TEXT("R5 migration idempotent"),R5.Schema==2 && R5.Branches[1].FoundMask==1 &&
		R5.Branches[2].RepairedMask==255 && !R5.TapeSpent);
	FJTSEcoSave Old;
	TSet<FName> Flags={TEXT("Mars_Sector_A_Repaired"),TEXT("Mars_Sector_B_Repaired"),TEXT("Mars_Sector_C_Repaired")};
	Old.Migrate(Flags);
	TestTrue(TEXT("legacy lamps only"),Old.Branches[2].IsLit() && !Old.bPowered && !Flags.Contains(Power));
	Flags.Add(Power);
	Old.Migrate(Flags);
	TestTrue(TEXT("old power retained"),Old.bPowered);
	return true;
}

namespace
{
// Exercise the shipping async parser, RHI upload and component cache without opening a gameplay map.
class FEcoScreenReadback final : public IAutomationLatentCommand
{
public:
	explicit FEcoScreenReadback(FAutomationTestBase* InTest) : Test(InTest) {}
	virtual bool Update() override
	{
		if (!Hub)
		{
			Game=NewObject<UGameInstance>(GEngine);
			Game->InitializeStandalone();
			Game->GetSubsystem<UJTSExpeditionSubsystem>()->GetMutableSnapshot().EcoBase.Seed=42759;
			auto* W=Game->GetWorld();
			W->InitializeActorsForPlay(FURL());
			Hub=W->SpawnActor<AJTSMarsMixConsole>();
			if (!Hub->HasActorBegunPlay()) Hub->DispatchBeginPlay();
			Start=FPlatformTime::Seconds();
			return false;
		}
		auto* Projector=Hub->Projector.Get();
		if (FPlatformTime::Seconds()-Start>10)
		{
			Test->AddError(TEXT("Timed out waiting for the three rendered ARM2 screens"));
			return Done();
		}
		if (!Projector->IsReady() || Projector->Screens.Num()!=3) return false;
		TArray<FColor> Current[3];
		for (int32 I=0; I<3; ++I)
		{
			auto* RT=Projector->Screens[I].Get();
			if (!RT || RT->SizeX!=512 || RT->SizeY!=512 || RT->bAutoGenerateMips ||
				!RT->GameThread_GetRenderTargetResource()->ReadPixels(Current[I]) || Current[I].Num()!=512*512)
			{
				Test->AddError(TEXT("Missing or invalid 512px RT"));
				return Done();
			}
			int32 R=0,G=0,B=0,A=0;
			for (const auto& P:Current[I]) { R+=P.R; G+=P.G; B+=P.B; A+=P.A; }
			if (!R || !G || !B || !A) return false;
		}
		if (Original[0].IsEmpty())
		{
			for (int32 I=0; I<3; ++I) Original[I]=MoveTemp(Current[I]);
			Hub->GetWorld()->TimeSeconds+=.1;
			Projector->SetActiveTube(0);
			auto V=Hub->Slots[0].Readings;
			V.NearAngle+=10;
			Projector->Preview(0,V);
			return false;
		}
		if (Original[0]==Current[0]) return false;
		Test->TestTrue(TEXT("two idle screens unchanged"),Original[1]==Current[1] && Original[2]==Current[2]);
		for (int32 K=0; K<Original[0].Num(); ++K)
			if (Original[0][K].A!=Current[0][K].A || Original[0][K].G!=Current[0][K].G || Original[0][K].B!=Current[0][K].B)
			{
				Test->AddError(TEXT("Near-ring adjustment contaminated target or another layer"));
				break;
			}
		return Done();
	}
private:
	bool Done()
	{
		auto* W=Game->GetWorld();
		Hub->RouteEndPlay(EEndPlayReason::Quit);
		Game->Shutdown();
		W->DestroyWorld(false);
		GEngine->DestroyWorldContext(W);
		return true;
	}
	FAutomationTestBase* Test;
	UGameInstance* Game=nullptr;
	AJTSMarsMixConsole* Hub=nullptr;
	double Start=0;
	TArray<FColor> Original[3];
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMarsEcoScreenTest,"JTS.Mars.EcoBase.ScreenReadback",
	EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter|EAutomationTestFlags::NonNullRHI)
bool FJTSMarsEcoScreenTest::RunTest(const FString&)
{
	ADD_LATENT_AUTOMATION_COMMAND(FEcoScreenReadback(this));
	return true;
}

#if WITH_EDITOR
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"

// Opt-in standalone PIE fixture. Only changes the disposable presentation state in this world.
// The authority automation case above separately verifies inventory, occupancy, hold and saving.
static FAutoConsoleCommandWithWorldAndArgs GEcoReview(
	TEXT("JTS.Eco.Review"),TEXT("Isolated PIE only (-EcoReview): blackout, lit, solar, goals, focus <index>, release."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args,UWorld* World)
{
	if (!World || World->WorldType!=EWorldType::PIE || World->GetNetMode()!=NM_Standalone ||
		!FParse::Param(FCommandLine::Get(),TEXT("EcoReview")) || Args.IsEmpty()) return;
	APlayerController* PC=World->GetFirstPlayerController();
	if (!PC || !PC->PlayerState) return;
	APawn* Pawn=PC->GetPawn();
	auto* Focus=Pawn?Pawn->FindComponentByClass<UJTSMarsMixFocusController>():nullptr;
	for (TActorIterator<AJTSMarsMixConsole> It(World);It;++It)
	{
		auto* Hub=*It;
		if (!Hub->Projector->IsReady() || Hub->Branches.Num()!=3 || Hub->Slots.Num()!=3) continue;
		const FString& Mode=Args[0];
		if (Mode==TEXT("goals"))
		{
			for (int32 I=0;I<3;++I)
			{
				const auto& G=Hub->Puzzle()[I].goal;
				UE_LOG(LogTemp,Display,TEXT("EcoReview Goal %d %.6f %.6f %.6f %.6f"),I,G[0],G[1],G[2],G[3]);
			}
			continue;
		}
		if (Mode==TEXT("release"))
		{
			for (auto& S:Hub->Slots) S.Release();
			if (Focus) Focus->ExitFocus();
			continue;
		}
		const bool Inspect=Mode==TEXT("focus");
		const bool Solar=Mode==TEXT("solar");
		const bool Lit=Mode==TEXT("lit");
		if (!Inspect && !Solar && !Lit && Mode!=TEXT("blackout")) return;
		Hub->bPowered=Lit;
		Hub->bBadge=Inspect || Lit;
		Hub->MainDock=Inspect?FGuid::NewGuid():FGuid();
		for (int32 I=0;I<3;++I)
		{
			auto& Branch=Hub->Branches[I];
			Branch.WireState=(Lit || Inspect || Solar)?EJTSEcoWire::Repaired:EJTSEcoWire::Buried;
			Branch.BoxState=(Lit || Inspect || Solar)?EJTSEcoBox::Ready:EJTSEcoBox::Closed;
			Branch.bClean=Lit || Inspect || (Solar && I==2);
			Branch.RockMask=Branch.bClean?0:7;
		}
		Hub->OnState.Broadcast();
		if (Solar) Hub->OnCue.Broadcast(EJTSEcoCue::Sweep,2,0);
		UE_LOG(LogTemp,Display,TEXT("EcoReview %s: %d screens, pawn %s"),*Mode,Hub->Projector->Screens.Num(),*GetNameSafe(Pawn));
		if (!Inspect || !Focus) continue;
		const int32 I=Args.Num()>1?FMath::Clamp(FCString::Atoi(*Args[1]),0,2):2;
		for (TActorIterator<AJTSMarsEcoStation> Port(World);Port;++Port)
		{
			if (Port->Hub!=Hub || Port->Kind!=EJTSEcoPort::Tube || Port->Index!=I) continue;
			auto& S=Hub->Slots[I];
			const bool InRange=Port->InReach(Pawn);
			if (InRange) Focus->ServerBeginTube(*Port);
			else if (S.Claim(PC->PlayerState,World->GetTimeSeconds()))
			{
				S.Station=*Port;
				Focus->ClientFocus(*Port,S.Epoch,S.Readings);
			}
			UE_LOG(LogTemp,Display,TEXT("EcoReview tube %d LOS=%d occupied=%d"),I,InRange,S.OwnerPlayerState==PC->PlayerState);
			break;
		}
	}
}));
#endif

#endif
