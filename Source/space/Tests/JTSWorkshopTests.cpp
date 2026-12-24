#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "space/Core/JTSWorkshopHistory.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSWorkshopTest,"JTS.Mars.Mine.WorkshopV7",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FJTSWorkshopTest::RunTest(const FString&)
{
    const int First[]={639,936,1179},Total[]={40,28,20};
    for(int I=0;I<3;++I)
    {
        FJTSWorkshop S;
        S.Stock={50000,50000};
        FShopOrder O;
        O.Op=EShopOp::Starter; O.A=I;
        auto Error=S.Edit(O);
        if(!TestTrue(*FString::Printf(TEXT("Build line %d %s"),I,*Error),Error.IsEmpty()))return false;
        TestFalse(TEXT("Reject stale edit"),S.Edit(O).IsEmpty());
        int Sent=0;
        for(int Step=1;Step<=12000;++Step)
            S.Advance(.05f,[&](int Model,int Target)
            {
                if(!Sent)TestEqual(TEXT("First delivery step"),Step,First[I]);
                TestEqual(TEXT("Tier"),Model,I);
                TestEqual(TEXT("Stand by"),Target,-1);
                ++Sent;
                return true;
            });
        TestEqual(TEXT("Ten minute throughput"),Sent,Total[I]);
        S.Advance(90,[](int,int){return false;});
        auto Stock=S.Stock;
        S.Advance(30,[](int,int){return false;});
        TestTrue(TEXT("Backpressure stops spending"),Stock==S.Stock && S.Machines[0].Ready);
        O.Op=EShopOp::Remove; O.A=1; O.Revision=S.Revision;
        TestFalse(TEXT("Protect live cargo"),S.Edit(O).IsEmpty());
        O.Consent=S.Loss(O);
        TestTrue(TEXT("Confirmed dismantle"),S.Edit(O).IsEmpty() && !S.Find(1));
    }
    FJTSWorkshop Blank;
    FJTSWorkshopHistory History;
    FShopOrder Action;
    auto Apply=[&](EShopOp Op,int A)
    {
        Action.Op=Op; Action.A=A; Action.Revision=Blank.Revision;
        return History.Apply(Blank,Action).IsEmpty();
    };
    Action.Point={1,2};
    TestTrue(TEXT("Place body"),Apply(EShopOp::Place,0));
    TestFalse(TEXT("No overlapping machines"),Apply(EShopOp::Place,1));
    Action.Point={9,1};
    TestTrue(TEXT("Place enhancer"),Apply(EShopOp::Place,4));
    Action.B=2;
    Action.Path={{4,2},{8,2}};
    TestFalse(TEXT("Reject skipped tiles"),Apply(EShopOp::Connect,1));
    Action.Path={{4,2},{5,2},{6,2},{7,2},{8,2}};
    if(!TestTrue(TEXT("Connect adjacent tiles"),Apply(EShopOp::Connect,1)))return false;
    TestTrue(TEXT("Bridge straight sections"),Blank.CheckPath({{6,1},{6,2},{6,3}}).IsEmpty());
    TestFalse(TEXT("No bridge on corners"),Blank.CheckPath({{6,1},{6,2},{7,2}}).IsEmpty());
    auto NoEmit=[](int,int){return false;};
    Apply(EShopOp::Power,1);
    Blank.Advance(4,NoEmit);
    int Work=Blank.Machines[0].Work;
    Apply(EShopOp::Power,1);
    Blank.Advance(10,NoEmit);
    TestEqual(TEXT("Pause preserves work"),Blank.Machines[0].Work,Work);
    Apply(EShopOp::Power,1);
    Blank.Advance(6,NoEmit);
    Action.Point={0,2};
    TestTrue(TEXT("Rewire without losing cargo"),Apply(EShopOp::Move,1) && Blank.Belts[0].Cargo.Contains(1));
    TestTrue(TEXT("Undo relocation"),History.Undo(Blank,Blank.Revision,{}).IsEmpty() && Blank.Belts[0].Cargo.Contains(1));
    Action.Consent.Reset();
    TestFalse(TEXT("No unconfirmed cut"),Apply(EShopOp::Cut,3));
    Action.Consent=Blank.Loss(Action);
    TestTrue(TEXT("Cut"),Apply(EShopOp::Cut,3));
    TestTrue(TEXT("Restored belt stays empty"),History.Undo(Blank,Blank.Revision,{}).IsEmpty() && !Blank.Belts[0].Cargo.Contains(1));
    return true;
}
#endif
