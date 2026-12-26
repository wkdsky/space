#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "space/Core/JTSWorkshopHistory.h"
#include "space/Core/JTSBMBatteryState.h"
#include "space/Tests/JTSWorkshopFixture.h"
#include "space/Systems/JTSLocalProfileSubsystem.h"
#include "Kismet/GameplayStatics.h"
#include "Serialization/ObjectAndNameAsStringProxyArchive.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSWorkshopLineTest,"JTS.Mars.Mine.Workshop.Lines",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FJTSWorkshopLineTest::RunTest(const FString&)
{
    using namespace JTSShop;
    FJTSMineProgress Fresh;
    FShopOrder O;
    for(int I=0;I<DeviceCount;++I)
    {
        O.A=I;
        TestFalse(TEXT("Empty rack"),Unlocked(Fresh.Skills,I));
        TestFalse(TEXT("Reject locked placement"),Fresh.Workshop.Edit(O,Fresh.Skills).IsEmpty());
    }
    TestTrue(TEXT("Blank grid"),Fresh.Workshop.Machines.IsEmpty() && Fresh.Workshop.Belts.IsEmpty());
    Fresh.Skills.Levels[23]=1;
    TestTrue(TEXT("Bundled arming station"),Unlocked(Fresh.Skills,Arming) && Unlocked(Fresh.Skills,Light));
    Fresh.Skills.Levels[31]=Fresh.Skills.Levels[29]=1;
    TestFalse(TEXT("Cannon needs heavy"),Unlocked(Fresh.Skills,Cannon));
    Fresh.Skills.Levels[30]=1;
    TestTrue(TEXT("Heavy only"),Compatible(Fresh.Skills,Heavy,Cannon) && !Compatible(Fresh.Skills,Medium,Cannon));
    TestEqual(TEXT("Base slots"),Fresh.FleetLimit(),12);
    Fresh.Skills.Levels[26]=2;
    TestEqual(TEXT("Expanded slots"),Fresh.FleetLimit(),20);
    Fresh.Skills.Levels[37]=2;
    Fresh.AwardRobotParts(2);
    TestEqual(TEXT("Heavy drop bonus"),Fresh.AvailableParts(),41);

    for(int Model=0;Model<3;++Model)
    {
        FJTSMineProgress Mine;
        FJTSBMBatteryState Battery;
        Battery.ReserveSeconds=30000;
        if(!TestTrue(TEXT("Wire chassis and independent weapon line"),WorkshopTest::Build(Mine,Model)))return false;
        auto& S=Mine.Workshop;
        FShopOrder Rider;
        Rider.A=Enhancer; Rider.Revision=S.Revision; Rider.Point={6,4};
        if(!TestTrue(TEXT("Enhance one core per batch"),S.Edit(Rider,Mine.Skills).IsEmpty()))return false;
        S.Machines.Last().On=true;
        int Count=0;
        S.Advance(150,Mine,Battery,1,[&](const FJTSWorkshopProducedRobot& Robot)
        {
            ++Count;
            TestEqual(TEXT("Tier"),Robot.Model,Model);
            TestTrue(TEXT("Core enhancement survives every tier"),Robot.bEnhanced);
            TestEqual(TEXT("Standby"),Robot.Target,-1);
            TestEqual(TEXT("Required slots"),Robot.Weapons.Num(),Model==1?2:1);
            for(int W:Robot.Weapons)TestTrue(TEXT("Compatible loadout"),Compatible(Mine.Skills,Light+Model,W));
            return true;
        });
        TestEqual(TEXT("One delivery before full"),Count,1);
        TestTrue(TEXT("Shared costs"),Battery.PoolKg()<2000 && Mine.AvailableParts()<532);
        TestTrue(TEXT("Global stock continues"),S.Arsenal[Model==2?Laser-Pistol:0]>0);
        const int Before=Mine.AvailableParts();
        S.Advance(10,Mine,Battery,0,[](const auto&){return false;});
        TestEqual(TEXT("Full suspends assembly"),Mine.AvailableParts(),Before);
    }

    FJTSMineProgress Mine;
    FJTSBMBatteryState Battery;
    Battery.ReserveSeconds=30000;
    if(!TestTrue(TEXT("Unarmed layout"),WorkshopTest::Build(Mine,1,false)))return false;
    auto& S=Mine.Workshop;
    auto& Arm=S.Machines.Last();
    int Sent=0;
    auto Deliver=[&](const FJTSWorkshopProducedRobot& Robot)
    {
        ++Sent;
        TestTrue(TEXT("Enhanced weapon propagates"),Robot.bEnhanced);
        return true;
    };
    S.Advance(100,Mine,Battery,1,Deliver);
    TestTrue(TEXT("Empty arsenal holds chassis"),!Sent && Arm.MissingWeapon && S.Belts.Last().Cargo.Last());
    S.Arsenal[0]=1;
    S.Advance(5,Mine,Battery,1,Deliver);
    TestTrue(TEXT("One pistol cannot fill two slots"),!Sent && Arm.MissingWeapon && S.Arsenal[0]==1 && S.Belts.Last().Cargo.Last());
    S.Arsenal[0]=2;
    S.EnhancedStock[0]=1;
    S.Advance(6,Mine,Battery,1,[](const auto&){return false;});
    TestTrue(TEXT("Rejected delivery is atomic"),S.Arsenal[0]==2 && S.Belts.Last().Cargo.Last());
    S.Advance(1,Mine,Battery,1,Deliver);
    TestTrue(TEXT("Consume both exactly once"),Sent==1 && !S.Arsenal[0] && !S.EnhancedStock[0]);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSWorkshopPowerTest,"JTS.Mars.Mine.Workshop.PowerAndRetrofit",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FJTSWorkshopPowerTest::RunTest(const FString&)
{
    using namespace JTSShop;
    FJTSMineProgress Mine;
    WorkshopTest::UnlockLine(Mine);
    auto& Tree=Mine.Skills;
    auto& S=Mine.Workshop;
    FJTSBMBatteryState Battery;
    Battery.ReserveSeconds=30000;
    FJTSWorkshopHistory History;
    auto Apply=[&](EShopOp Op,int A,FIntPoint Point=FIntPoint::ZeroValue)
    {
        FShopOrder O; O.Op=Op; O.A=A; O.Point=Point; O.Revision=S.Revision;
        return History.Apply(Mine,O).IsEmpty();
    };
    if(!TestTrue(TEXT("Parts machine"),Apply(EShopOp::Place,Parts,{2,2}) && Apply(EShopOp::Power,1)))return false;
    const int Start=Mine.AvailableParts();
    auto Reject=[](const FJTSWorkshopProducedRobot&){return false;};
    S.Advance(10.1f,Mine,Battery,12,Reject);
    TestEqual(TEXT("Parts credited"),Mine.AvailableParts(),Start+1);
    const float Work=S.Find(1)->Work;
    TestTrue(TEXT("Pause"),Apply(EShopOp::Power,1));
    S.Advance(2,Mine,Battery,12,Reject);
    TestEqual(TEXT("Paused batch retained"),S.Find(1)->Work,Work);
    Tree.Levels[35]=2;
    if(!TestTrue(TEXT("Beacon and source"),Apply(EShopOp::Place,Beacon,{8,2}) &&
        Apply(EShopOp::Place,Blank,{2,7}) && Apply(EShopOp::PowerAll,1)))return false;
    S.Power(Tree,Battery,false);
    const float Normal=S.Find(1)->Speed;
    Tree.Levels[68]=Tree.Levels[69]=2;
    S.Power(Tree,Battery,false);
    TestTrue(TEXT("Extended coverage"),Normal>1 && S.Find(1)->Speed>Normal && S.Radius==7);
    const float Base=S.Demand;
    TestTrue(TEXT("Overclock"),Apply(EShopOp::Overclock,1));
    S.Power(Tree,Battery,false);
    TestTrue(TEXT("Extra watts and speed"),S.Demand>Base && S.Find(1)->Speed>Normal*2);
    const auto Port=S.Find(3)->Port(true,0);
    const int Before=Mine.AvailableParts();
    for(int I=0;I<3;++I)
    {
        Tree.Levels[38+I]=0;
        TestFalse(TEXT("Gated upgrade"),Apply(EShopOp::Upgrade,3));
        Tree.Levels[38+I]=1;
        TestTrue(TEXT("Upgrade"),Apply(EShopOp::Upgrade,3));
        TestEqual(TEXT("Stable socket"),S.Find(3)->Port(true,0),Port);
        TestEqual(TEXT("New outputs"),S.Find(3)->Outputs(),I==2?3:2);
    }
    TestEqual(TEXT("Parts charged"),Mine.AvailableParts(),Before-14);
    TestTrue(TEXT("Undo refunds only upgrade"),History.Undo(Mine,S.Revision,{}).IsEmpty() && Mine.AvailableParts()==Before-6);
    Tree.Levels[51]=Tree.Levels[63]=0;
    Battery.ReserveSeconds=12;
    S.Power(Tree,Battery,false);
    TestTrue(TEXT("Smooth brownout"),S.Rate>0 && S.Rate<1 && FMath::IsNearlyEqual(S.Rate,S.Capacity/S.Demand));
    constexpr float ExpectedThresholds[]={.8f,.7f,.5f,.3f,.1f};
    for(int I=0;I<5;++I)
    {
        Tree.Levels[62]=I>0?1:0;
        Tree.Levels[65]=FMath::Max(0,I-1);
        S.Power(Tree,Battery,false);
        TestEqual(FString::Printf(TEXT("Voltage threshold stage %d"),I),S.Threshold,ExpectedThresholds[I]);
    }
    Tree.Levels[63]=3;
    Tree.Levels[51]=2;
    for(int Id:{32,36,44,45,46,64,67})Tree.Levels[Id]=MAX_int32;
    S.Power(Tree,Battery,false);
    TestTrue(TEXT("Savings floors"),MaterialFactor(Tree,true)>=.2f && MaterialFactor(Tree,true)<1 &&
        S.Find(1)->Watts>=Devices[Parts].Watts*.2f && S.Find(2)->Watts>0);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSWorkshopLogisticsTest,"JTS.Mars.Mine.Workshop.BeltsAndSave",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FJTSWorkshopLogisticsTest::RunTest(const FString&)
{
    using namespace JTSShop;
    FJTSMineProgress Mine;
    auto& S=Mine.Workshop;
    S.Machines.AddDefaulted_GetRef().Kind=6;
    S.Restore();
    TestTrue(TEXT("V7 reset before kind lookup"),S.Machines.IsEmpty() && S.LayoutVersion==8);
    if(!TestTrue(TEXT("Build"),WorkshopTest::Build(Mine,0)))return false;
    TestTrue(TEXT("Straight bridge"),S.CheckPath({{6,3},{6,4},{6,5}}).IsEmpty());
    TestFalse(TEXT("Corner rejected"),S.CheckPath({{6,3},{6,4},{7,4}}).IsEmpty());
    auto Place=[&](int Kind,FIntPoint P)
    {
        FShopOrder O; O.Revision=S.Revision; O.A=Kind; O.Point=P;
        return S.Edit(O,Mine.Skills,&Mine).IsEmpty();
    };
    TestFalse(TEXT("No bare-floor rider"),Place(Enhancer,{0,0}));
    TestFalse(TEXT("No bend rider"),Place(Enhancer,{9,4}));
    if(!TestTrue(TEXT("Straddle straight"),Place(Enhancer,{6,4})))return false;
    TestFalse(TEXT("No double reinforcement"),Place(Enhancer,{7,4}));
    TestFalse(TEXT("No bridge through rider"),S.CheckPath({{6,3},{6,4},{6,5}}).IsEmpty());
    if(!TestTrue(TEXT("Duplicate on weapon line"),Place(Doubler,{6,18})))return false;
    FShopOrder O; O.Op=EShopOp::Cut; O.A=S.Belts[0].Id; O.Revision=S.Revision;
    TestFalse(TEXT("No orphan riders"),S.Edit(O,Mine.Skills).IsEmpty());
    FJTSBMBatteryState Battery;
    Battery.ReserveSeconds=30000;
    auto Reject=[](const auto&){return false;};
    auto& Double=S.Machines.Last();
    Double.On=true;
    S.Machines[S.Machines.Num()-2].On=true;
    S.Belts.Last().Cargo[1]=Loaded;
    S.Belts[0].Cargo[1]=Loaded;
    S.Advance(1.1f,Mine,Battery,12,Reject);
    TestTrue(TEXT("Enhancement flag"),(S.Belts[0].Cargo[1]&Enhanced)!=0);
    TestTrue(TEXT("Duplicate buffered or destroyed"),Double.Flash>0 ?
        (S.Belts.Last().Cargo[1]&Extra)!=0 : Double.Flash<0 && !S.Belts.Last().Cargo[1]);
    TestTrue(TEXT("Beacon"),Place(Beacon,{2,23}));
    S.Machines[1].Overclock=true;
    S.Machines[1].Level=3;
    S.Arsenal[0]=4;
    S.EnhancedStock[0]=2;
    S.Power(Mine.Skills,Battery,false);
    TArray<uint8> Bytes;
    FMemoryWriter Writer(Bytes);
    FObjectAndNameAsStringProxyArchive Out(Writer,false);
    FJTSWorkshop::StaticStruct()->SerializeItem(Out,&S,nullptr);
    FJTSWorkshop Copy;
    FMemoryReader Reader(Bytes);
    FObjectAndNameAsStringProxyArchive In(Reader,true);
    FJTSWorkshop::StaticStruct()->SerializeItem(In,&Copy,nullptr);
    Copy.Restore();
    TestTrue(TEXT("Save all fields"),FJTSWorkshop::StaticStruct()->CompareScriptStruct(&Copy,&S,0));

    auto* Profile=NewObject<UJTSLocalProfileSave>();
    Profile->ReadWorkshopUpdates.Add(TEXT("test/H02/Device/4"));
    TArray<uint8> ProfileBytes;
    if(!TestTrue(TEXT("Save local reads in memory"),UGameplayStatics::SaveGameToMemory(Profile,ProfileBytes)))return false;
    const auto* Saved=Cast<UJTSLocalProfileSave>(UGameplayStatics::LoadGameFromMemory(ProfileBytes));
    TestTrue(TEXT("Two devices under #23 have independent read state"),Saved &&
        Saved->ReadWorkshopUpdates.Contains(TEXT("test/H02/Device/4")) &&
        !Saved->ReadWorkshopUpdates.Contains(TEXT("test/H02/Device/11")));
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSWorkshopEditingTest,"JTS.Mars.Mine.Workshop.Editing",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FJTSWorkshopEditingTest::RunTest(const FString&)
{
    using namespace JTSShop;
    FJTSMineProgress Mine;
    if(!TestTrue(TEXT("Build layout"),WorkshopTest::Build(Mine,1)))return false;
    auto& S=Mine.Workshop;
    FJTSWorkshopHistory History;
    FShopOrder O;
    O.Op=EShopOp::Weapon; O.A=S.Belts[S.Belts.Num()-2].To;
    O.Revision=S.Revision; O.B=1; O.Out=Cannon;
    TestFalse(TEXT("Reject a heavy weapon in a medium slot"),History.Apply(Mine,O).IsEmpty());
    O.Out=Laser;
    if(!TestTrue(TEXT("Mix two weapons"),History.Apply(Mine,O).IsEmpty()))return false;
    TestTrue(TEXT("Second slot only"),S.Find(O.A)->Weapons[0]==Pistol && S.Find(O.A)->Weapons[1]==Laser);
    TestFalse(TEXT("Reject stale order"),History.Apply(Mine,O).IsEmpty());
    S.Belts[0].Cargo[2]=Loaded|Enhanced;
    O.Op=EShopOp::Move; O.A=S.Belts[0].From; O.Point={1,3}; O.Revision=S.Revision;
    if(!TestTrue(TEXT("Reroute"),History.Apply(Mine,O).IsEmpty()))return false;
    TestTrue(TEXT("Undo move keeps live enhanced cargo"),History.Undo(Mine,S.Revision,{}).IsEmpty() &&
        S.Belts[0].Cargo.Contains(uint8(Loaded|Enhanced)));
    O.Op=EShopOp::Cut; O.A=S.Belts[0].Id; O.Revision=S.Revision;
    TestFalse(TEXT("Reject unconfirmed loss"),History.Apply(Mine,O).IsEmpty());
    O.Consent=S.Loss(O);
    TestTrue(TEXT("Confirmed cut"),History.Apply(Mine,O).IsEmpty());
    TestTrue(TEXT("Undo cannot mint cargo"),History.Undo(Mine,S.Revision,{}).IsEmpty() &&
        !S.Belts[0].Cargo.Contains(uint8(Loaded|Enhanced)));
    return true;
}
#endif
