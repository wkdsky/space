#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Editor.h"
#include "Camera/CameraComponent.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "ImageUtils.h"
#include "HAL/FileManager.h"
#include "Layout/WidgetPath.h"
#include "Widgets/SViewport.h"
#include "Widgets/SWindow.h"
#include "UnrealClient.h"
#include "space/Components/JTSNewIndicatorComponent.h"
#include "Camera/CameraActor.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/StaticMeshActor.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/MaterialBillboardComponent.h"
#include "Curves/CurveFloat.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "ProceduralMeshComponent.h"
#include "space/Components/JTSWallClimbComponent.h"
#include "space/UI/JTSWorkshopGeometry.h"
#include "space/Tests/JTSWorkshopFixture.h"
#include "EngineUtils.h"
#include "Engine/TriggerBox.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "Kismet/GameplayStatics.h"
#include "space/Characters/JTSPlanetBoss.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/Core/JTSGameState.h"
#include "space/Modes/JTSGameplayGameModeBase.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Components/JTSCreatureTacticsComponent.h"
#include "space/World/JTSRoomAmbushSettlement.h"
#include "space/Components/JTSMarsRobotMotionComponent.h"
#include "space/Components/JTSMarsRobotCombatComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/DecalActor.h"
#include "space/Planets/Mars/JTSMarsB4Devices.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Interaction/InteractionComponent.h"
#include "space/Items/JTSItemDefinitionLibrary.h"
#include "space/Items/JTSWorldPickupActor.h"
#include "space/World/JTSNoctisInteraction.h"
#include "space/World/JTSNoctisComponent.h"
#include "Engine/GameInstance.h"
#include "UObject/Package.h"
#include "space/Planets/Mars/JTSMineSettlement.h"
#include "space/Planets/Mars/JTSReclaimEcology.h"
#include "space/Planets/Mars/JTSMineTerminal.h"
#include "Animation/AnimSequence.h"
#include "Engine/SkeletalMesh.h"
#include "space/Planets/Mars/JTSBreachSwarmDirector.h"
#include "space/Player/JTSCharacter.h"
#include "space/Player/JTSPlayerController.h"
#include "space/Ships/JTSSpacecraftActor.h"
#include "space/Systems/JTSExpeditionSubsystem.h"
#include "space/Systems/JTSExpeditionSaveGame.h"
#include "space/World/Facility/JTSPhysicalElevator.h"
#include "space/World/Facility/JTSInteriorZone.h"
#include "space/World/Facility/JTSInteriorTransit.h"
#include "space/World/Facility/JTSAutomaticAccessDoor.h"
#include "space/World/JTSNestBossEncounter.h"
#include "space/World/JTSPlanetAnchor.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSReclaimSkillTest,"JTS.Mars.Mine.ReclaimSkills",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::ProductFilter)
bool FJTSReclaimSkillTest::RunTest(const FString&)
{
    FJTSMineProgress Mine;
    auto& Tree=Mine.Skills;
    int32 BM=0, Scene=0, Locked=0;
    for(const auto& Node:FJTSReclaimSkill::All())
    {
        BM+=Node.Id!=0 && Node.bBM;
        Scene+=*Node.Scene!=0;
        Locked+=!Tree.Unlocked(Node.Id);
        TestTrue(TEXT("Unique ID"),FJTSReclaimSkill::Find(Node.Id)==&Node);
        for(int32 Parent:Node.Parents) TestNotNull(TEXT("Valid parent"),FJTSReclaimSkill::Find(Parent));
    }
    TestTrue(TEXT("65 branch nodes plus hub"),FJTSReclaimSkill::All().Num()==66 && BM==15 && Scene==38);
    TestTrue(TEXT("Initial ranks"),Locked==63 && Tree.Level(0)==1 && Tree.Level(48)==1 &&
        Tree.Unlocked(51) && !Tree.Level(51) && !Tree.Unlocked(33));
    Tree.Levels[1]=2;
    TestFalse(TEXT("Triple requires max double"),Tree.MeetsRequirements(*FJTSReclaimSkill::Find(2)));
    Tree.Levels[1]=3;
    TestTrue(TEXT("Triple unlocked at max double"),Tree.MeetsRequirements(*FJTSReclaimSkill::Find(2)));
    Tree.Levels[47]=1;
    TestFalse(TEXT("Both parents required"),Tree.MeetsRequirements(*FJTSReclaimSkill::Find(12)));
    FJTSBMBatteryState Battery;
    Battery.UpgradeStacks.SetNumZeroed(int32(EJTSBMUpgrade::Count));
    Battery.UpgradeStacks[int32(EJTSBMUpgrade::BlowerChain)]=4;
    Battery.UpgradeStacks[int32(EJTSBMUpgrade::CritChance)]=1;
    Tree.Levels[8]=2;
    Tree.Levels[51]=2;
    Tree.Levels[62]=1;
    Tree.MergeBattery(Battery);
    Tree.MergeBattery(Battery);
    TestTrue(TEXT("Idempotent bridge"),Tree.Level(7)==4 && Battery.GetStacks(EJTSBMUpgrade::ExtraDropChance)==3 &&
        Battery.GetStacks(EJTSBMUpgrade::BatchDepositBonus)==2 && Battery.CapacityStage==EJTSBMCapacityStage::Full &&
        Battery.FullThreshold()==.70f && Tree.MeetsRequirements(*FJTSReclaimSkill::Find(12)));
    TestFalse(TEXT("Storm needs five rows"),Tree.MeetsRequirements(*FJTSReclaimSkill::Find(9)));
    Mine.Product={50,2};
    Mine.Wallet.X=3;
    TestTrue(TEXT("Insufficient parts cannot consume steel"),!Mine.SpendParts(6) && Mine.AvailableParts()==5);
    TestTrue(TEXT("Parts debit spans sources once"),Mine.SpendParts(4) && Mine.Product==FIntPoint(50,0) &&
        Mine.Wallet.X==1 && Mine.AvailableParts()==1);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSReclaimEcologyTest,"JTS.Mars.Mine.ReclaimEcology",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::ProductFilter)
bool FJTSReclaimEcologyTest::RunTest(const FString&)
{
    using namespace Reclaim;
    FJTSMineProgress S;
    auto& L=S.Skills.Levels;
    auto Advance=[](FJTSMineProgress& Bed,int Steps)
    {
        for(int I=0;I<Steps;++I) AdvanceSoil(Bed,.25f);
    };
    Advance(S,80);
    TestTrue(TEXT("Dormant bed, hand cart only"),!S.Worms && S.SoilActivity[0]==0 &&
        S.ReclaimTimers.Birth==0 && Fertility(S,0)==1 && WindSpeed(S.Skills)==0);
    for(int Gen=0; Gen<3; ++Gen)
    {
        const auto Drive=FJTSReclaimDrive::Evaluate(105.f,Gen>0,Gen==2,2,1);
        const float Base=Gen==2 ? 240.f : Gen ? 170.f : 105.f;
        TestTrue(TEXT("Each generation stacks flat speed before the percentage"),
            FMath::IsNearlyEqual(Drive.Speed,(Base+63.f)*1.15f) && Drive.bZeroTurn==(Gen==2));
    }
    const auto Small=FRoller::For(S.Skills);
    L[55]=1;
    const auto Wide=FRoller::For(S.Skills);
    L[56]=1;
    const auto Twin=FRoller::For(S.Skills);
    L[58]=1;
    const auto Heavy=FRoller::For(S.Skills);
    TestTrue(TEXT("Wider heads and denser work"),Small.Width<Wide.Width && Wide.Width<Twin.Width &&
        Twin.Width<Heavy.Width && Small.Spacing>Wide.Spacing && Wide.Spacing>Twin.Spacing && Twin.Spacing>Heavy.Spacing);
    L[4]=3;
    L[55]=L[58]=MAX_int32;
    const auto MaxRoller=FRoller::For(S.Skills);
    TestTrue(TEXT("Finite distance floor"),MaxRoller.Spacing>=15. && MaxRoller.Spacing<Heavy.Spacing && MaxRoller.Width<340.);
    for(int I=0; I<Rows; ++I)
        TestEqual(TEXT("01 to 05 in local Y"),Row(-1800.+900.*I,2250.),I);
    L[7]=4;
    const double Four=WindSpeed(S.Skills);
    L[9]=1;
    TestEqual(TEXT("Cannot storm on four lanes"),WindSpeed(S.Skills),Four);
    L[7]=5;
    const double Storm=WindSpeed(S.Skills);
    L[8]=1;
    TestTrue(TEXT("Storm and batch speed"),Storm>Four*1.9 && WindSpeed(S.Skills)>Storm);

    FJTSBMBatteryState Batch;
    S.Skills.MergeBattery(Batch);
    TestTrue(TEXT("Batch and five-lane surge"),FMath::IsNearlyEqual(Batch.SurgeChance(3),.27f,1.e-6f) &&
        FMath::IsNearlyEqual(Batch.BatchChargeBonusPerKilogram(),3.75f));
    Batch.UpgradeStacks[int32(EJTSBMUpgrade::BlowerChain)]=4;
    TestTrue(TEXT("Debug downgrade disables storm surge too"),FMath::IsNearlyEqual(Batch.SurgeChance(3),.15f,1.e-6f));

    FJTSMineProgress Soil;
    auto& Levels=Soil.Skills.Levels;
    Levels[49]=Levels[50]=1;
    TestTrue(TEXT("Default target"),Soil.SwarmCapacity()==24 && Soil.LarvaeTenths()==3 && Soil.AdultTarget()==17);
    for(int Pods=0; Pods<=3; ++Pods)
    {
        auto Copy=Soil;
        Copy.Skills.Levels[15]=Pods ? 1 : 0;
        Copy.Skills.Levels[52]=FMath::Max(0,Pods-1);
        Advance(Copy,32);
        TestEqual(TEXT("One natural birth plus one per nursery"),Copy.LarvaeCount,1+Pods);
    }
    Levels[15]=1;
    Levels[52]=2;
    Levels[13]=1;
    Levels[14]=MAX_int32;
    Advance(Soil,5);
    TestTrue(TEXT("Safe cooldown at unlimited rank"),Soil.Worms==0 && Soil.SwarmCapacity()==30);
    Advance(Soil,1);
    TestTrue(TEXT("Birth at floor, no instant maturation"),Soil.LarvaeCount==4 && Soil.AdultCount==0);
    for(int Ratio=0;Ratio<3;++Ratio)
    {
        auto Copy=Soil;
        Copy.SwarmRatioIndex=Ratio;
        Advance(Copy,240);
        TestTrue(TEXT("Ratio caps adult jobs without overflowing bed"),Copy.AdultTarget()==21-6*Ratio &&
            Copy.AdultCount<=Copy.AdultTarget() && Copy.AdultCount>=Copy.AdultTarget()-1 &&
            Copy.Worms==Copy.LarvaeCount+Copy.AdultCount && Copy.Worms<=Copy.SwarmCapacity());
    }
    Soil.AdultCount=Soil.Worms=10;
    Soil.LarvaeCount=0;
    Soil.ReclaimTimers.Aging=118.f;
    auto LongLived=Soil;
    LongLived.Skills.Levels[17]=1;
    Advance(Soil,1);
    Advance(LongLived,1);
    TestTrue(TEXT("Longevity delays loss"),Soil.AdultCount==9 && LongLived.AdultCount==10);
    Levels[10]=2;
    Levels[47]=Levels[12]=Levels[16]=Levels[18]=1;
    Levels[11]=4;
    Levels[19]=2;
    Soil.FeederStock=2;
    Soil.ReclaimTimers.Compost=CompostPeriod;
    Soil.SoilActivity.Init(0,Cells);
    Advance(Soil,1);
    TestTrue(TEXT("No spray without a blower"),Soil.FeederStock==2 && Soil.CompostSeconds[0]==0);
    Levels[7]=1;
    Soil.LarvaeCount=3;
    Soil.Worms=Soil.AdultCount+Soil.LarvaeCount;
    Advance(Soil,1);
    TestTrue(TEXT("East and west stack on lane 01 only"),FertilizerYield(Soil,3)==5 && Soil.FeederStock==1 &&
        Soil.LarvaeCount==2 && Soil.FertilizerSeconds[2]==20 && Soil.CompostSeconds[2]==20 &&
        Fertility(Soil,2)>3.f && Fertility(Soil,3)==1 && Soil.SoilActivity[0]==100.f);
    Levels[7]=5;
    Advance(Soil,32);
    // At +5 s the second east dose raises row 02. At +8 s the west line
    // selects the three remaining low-activity rows, leaving row 01 to decay.
    TestTrue(TEXT("Second east dose on row 02"),Soil.FeederStock==0 && Soil.FertilizerSeconds[Cols]==17.f);
    for(int Cell=0; Cell<Cells; ++Cell)
    {
        const float Remaining=Cell<Cols ? 12.f : Cell<2*Cols ? 0.f : 20.f;
        TestEqual(FString::Printf(TEXT("West coverage at cell %d"),Cell),Soil.CompostSeconds[Cell],Remaining);
    }
    TestTrue(TEXT("Real adult work"),Soil.ReclaimTimers.Tilling>=1 && ChooseTillingCell(Soil,5)!=INDEX_NONE);
    Soil.SwarmRatioIndex=2;
    auto* Envelope=NewObject<UJTSExpeditionSaveGame>();
    Envelope->Snapshot.Mine=Soil;
    TArray<uint8> Bytes;
    if(!TestTrue(TEXT("Serialize ecology"),UGameplayStatics::SaveGameToMemory(Envelope,Bytes))) return false;
    auto* Reload=Cast<UJTSExpeditionSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes));
    if(!TestNotNull(TEXT("Reload expedition in memory"),Reload)) return false;
    const auto& Saved=Reload->Snapshot.Mine;
    TestTrue(TEXT("Census, timers and both buffs survive reload"),Saved.LarvaeCount==Soil.LarvaeCount &&
        Saved.AdultCount==Soil.AdultCount && Saved.SwarmRatioIndex==2 && Saved.CompostSeconds==Soil.CompostSeconds &&
        Saved.FertilizerSeconds==Soil.FertilizerSeconds && Saved.ReclaimTimers.Tilling==Soil.ReclaimTimers.Tilling &&
        Saved.ReclaimTimers.Birth==Soil.ReclaimTimers.Birth && Saved.ReclaimTimers.Aging==Soil.ReclaimTimers.Aging);
    Levels[12]=0;
    Advance(Soil,81);
    TestEqual(TEXT("Both sources expire"),Fertility(Soil,0),1.f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMineEconomyTest,"JTS.Mars.Mine.Production",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::ProductFilter)
bool FJTSMineEconomyTest::RunTest(const FString&)
{
    FJTSExpeditionSnapshot Legacy;
    Legacy.ImportantItemIds.Add(FJTSMineProgress::LogisticsChip());
    Legacy.RefreshMineAuthority();
    TestTrue(TEXT("Old chip restores only AUTH-N1"),Legacy.Mine.AuthorityMask==1);
    for(int I=1;I<=3;++I)Legacy.FacilityFlagIds.Add(FJTSMineProgress::AuthFlag(I));
    Legacy.RefreshMineAuthority();
    TestTrue(TEXT("Restored authorities do not imply occupation"),Legacy.Mine.HasFullAuthority() && !Legacy.Mine.PlayerProduction());

    FJTSMineProgress S;
    AJTSMineSettlement::Initialize(S);
    for(int I=0;I<5;++I) AJTSMineSettlement::Produce(S);
    TestEqual(TEXT("Enemy cargo never enters player stock"),S.Product,FIntPoint::ZeroValue);
    S.Plants[0].Relay=0;
    for(int I=0;I<5;++I) AJTSMineSettlement::Produce(S);
    TestEqual(TEXT("In-flight ore survives a change of owner"),S.Plants[0].Missing,0);
    for(int I=0;I<2;++I) AJTSMineSettlement::Produce(S);
    TestEqual(TEXT("Two empty batches before response"),S.Plants[0].Missing,2);
    for(auto& P:S.Plants)P.Relay=0;
    S.AuthorityMask=14;
    for(int I=0;I<36;++I) AJTSMineSettlement::Produce(S);
    TestEqual(TEXT("All factories held without AUTH-N1 remain on standby"),S.Product,FIntPoint::ZeroValue);
    S.AuthorityMask=15;
    for(int Split=0;Split<=4;Split++)
    {
        S.Split=Split;
        for(int I=0;I<36;++I) AJTSMineSettlement::Produce(S);
        const auto Before=S.Product;
        for(int I=0;I<6;++I) AJTSMineSettlement::Produce(S);
        TestEqual(TEXT("Thirty seconds at steady state"),S.Product-Before,FIntPoint(6*(4-Split),6*Split));
    }
    return true;
}

class FJTSMineFlowTest final : public IAutomationLatentCommand
{
public:
    FJTSMineFlowTest(FAutomationTestBase& InTest,bool InRight,bool KeyOnly=false):Test(InTest),First(InRight?1:0),bKeyOnly(KeyOnly){}
    ~FJTSMineFlowTest()
    {
        FWorldDelegates::OnWorldTickStart.Remove(Admission);
        if(!Settings)return;
        auto* D=GetMutableDefault<UJTSExpeditionSubsystem>();
        D->SaveSlotPrefix=OldPrefix; D->SaveSlotName=OldName;
        UGameplayStatics::DeleteGameInSlot(Prefix+TEXT("_04"),0);
    }
    template<class T> T* Find(const FString& Name)
    {
        for(TActorIterator<T> It(World);It;++It) if(It->GetActorLabel()==Name)return *It;
        return nullptr;
    }
    void Place(FVector Foot,bool Walking=false)
    {
        const FVector Up=AJTSInteriorZone::GetGameplayUp(*Mine->Planet,Foot);
        Host->SetActorLocationAndRotation(Foot+Up*99,FRotationMatrix::MakeFromZX(Up,Mine->GetActorForwardVector()).ToQuat(),false,nullptr,ETeleportType::TeleportPhysics);
        Host->GetCharacterMovement()->StopMovementImmediately();
        Host->GetCharacterMovement()->SetMovementMode(Walking?MOVE_Walking:MOVE_None);
    }
    void Activate(AActor* A)
    {
        Host->FindComponentByClass<UInteractionComponent>()->ServerTryInteract(A);
    }
    void Press(const FString& Label,FVector Offset=FVector(-105,0,0))
    {
        auto* P=Find<AJTSMineStation>(TEXT("NM_")+Label);
        if(!Test.TestNotNull(*Label,P))return;
        Host->SetActorLocationAndRotation(P->GetActorTransform().TransformPositionNoScale(Offset),P->GetActorRotation(),false,nullptr,ETeleportType::TeleportPhysics);
        Host->GetCharacterMovement()->DisableMovement();
        FHitResult Hit;
        if(World->LineTraceSingleByChannel(Hit,Host->GetPawnViewLocation(),P->GetActorLocation(),
            ECC_Visibility,FCollisionQueryParams(SCENE_QUERY_STAT(MinePickup),false,Host)) && Hit.GetActor() && Hit.GetActor()!=P)
            Test.AddInfo(FString::Printf(TEXT("%s sightline touches %s"),*Label,*Hit.GetActor()->GetActorLabel()));
        Activate(P);
    }
    void MoveTo(const FVector& Local){Place(Mine->GetActorTransform().TransformPosition(Local*100));}
    void Defeat(AJTSNestBossEncounter& Fight)
    {
        auto* H=Fight.ActiveBoss->Health.Get();
        H->SetInvulnerable(false);
        H->ApplyDamage(100000,Host->GetController(),Host,true);
        Test.TestTrue(TEXT("Encounter recorded"),Exp->GetSnapshot().DefeatedEncounterIds.Contains(Fight.EncounterId));
    }
    void CheckPath(const TCHAR* Label,const TArray<FVector>& Points)
    {
        const auto* Cap=Host->GetCapsuleComponent();
        const float Radius=Cap->GetScaledCapsuleRadius();
        const auto Shape=FCollisionShape::MakeCapsule(Radius,Cap->GetScaledCapsuleHalfHeight());
        FCollisionQueryParams Query(SCENE_QUERY_STAT(MinePassage),false,Host);
        for(int I=1;I<Points.Num();++I)
        {
            int N=FMath::Max(1,FMath::CeilToInt(FVector::Dist(Points[I-1],Points[I])/45));
            FVector Prev=FVector::ZeroVector;
            for(int J=0;J<=N;++J)
            {
                const FVector P=FMath::Lerp(Points[I-1],Points[I],double(J)/N);
                const FVector Up=AJTSInteriorZone::GetGameplayUp(*Mine->Planet,P);
                FHitResult Hit;
                const auto Local=Mine->GetActorTransform().InverseTransformPosition(P)*.01;
                // A ray can land on the vertical bevel of a tread. Check the supporting surface under the foot too.
                const bool Ground=World->LineTraceSingleByChannel(Hit,P+Up*54,P-Up*77,ECC_Pawn,Query);
                if(Ground && FVector::DotProduct(Up,Hit.ImpactNormal)<.68)
                {
                    FHitResult Foot;
                    if(World->SweepSingleByChannel(Foot,P+Up*(Radius+54),P+Up*(Radius-77),FQuat::Identity,
                        ECC_Pawn,FCollisionShape::MakeSphere(Radius),Query) && !Foot.bStartPenetrating &&
                        FMath::Abs((Foot.Location-Hit.ImpactPoint).Dot(Up)-Radius)<6)
                        Hit=Foot;
                }
                if(!Ground || !AJTSInteriorZone::FindAt(World,P) || FVector::DotProduct(Up,Hit.ImpactNormal)<.68)
                {
                    Test.AddError(FString::Printf(TEXT("%s: floor gap %s (%s, up %.2f)"),Label,*Local.ToString(),Hit.GetActor()?*Hit.GetActor()->GetActorLabel():TEXT("unknown"),FVector::DotProduct(Up,Hit.ImpactNormal)));return;
                }
                const FVector Center=P+Up*((Hit.ImpactPoint-P).Dot(Up)+Shape.GetCapsuleHalfHeight()+28);
                if(J && World->SweepSingleByChannel(Hit,Prev,Center,FQuat::FindBetweenNormals(FVector::UpVector,Up),ECC_Pawn,Shape,Query))
                {
                    Test.AddError(FString::Printf(TEXT("%s: blocked %s by %s"),Label,*Local.ToString(),Hit.GetActor()?*Hit.GetActor()->GetActorLabel():TEXT("unknown")));return;
                }
                Prev=Center;
            }
        }
    }
    void CargoRun()
    {
        using W=FJTSMineCargo;
        const auto* Junction=Find<AStaticMeshActor>(TEXT("MC_NT_06_Shaft1"));
        if(!Test.TestNotNull(TEXT("Original junction"),Junction))return;
        const auto Rail=[Junction](double X,double Y)
        {
            return Junction->GetActorTransform().TransformPositionNoScale({(Y+12.8)*100,-(X+303)*100,0});
        };
        auto* Mouth=Find<AActor>(TEXT("MC_V3_BM_BreachPortalFrame"));
        const FVector Hole=Mouth->GetActorLocation();
        CheckPath(TEXT("Breach"),{Hole-Mouth->GetActorForwardVector()*100,Hole+Mouth->GetActorForwardVector()*300,
            Rail(-317,0),Rail(-315,0)});
        CheckPath(TEXT("Refuge to king"),{Rail(-315,0),Rail(-303,0),Rail(-303,-11.7),
            Rail(-298,-11.7),Rail(-291,-13),Rail(-282,-15),Rail(-270,-18)});
        CheckPath(TEXT("Conveyor walk"),{Rail(-314,0),Rail(-297,0),Rail(-290,-2.5),Rail(-216,-2.8)});
        auto* Worm=Find<AJTSMineStation>(TEXT("NM_Worm0"));
        auto& X=Mine->Cargo[0];
        Host->GetInventoryComponent()->RestoreItems({UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::PortableCommunicator)},0);
        Test.TestTrue(TEXT("Empty tunnel"),!Worm->Shown && X.Mode==W::Unused);
        auto* Nest=Find<AJTSRoomAmbushSettlement>(TEXT("MC_BM_Worms"));
        if(!Test.TestTrue(TEXT("BM soil"),Nest && Nest->Room)) return;
        auto* Room=Nest->Room.Get();
        FJTSPlanetSurfaceHit Hit;
        const auto Spot=Room->GetActorTransform().TransformPositionNoScale(FVector(310,-1800,-630));
        if(!Test.TestTrue(TEXT("BM floor"),AJTSInteriorZone::ProjectFloor(Mine->Planet,Spot,Hit))) return;
        Place(Hit.ImpactPoint-Room->GetActorForwardVector()*115);
        auto* Class=LoadClass<AJTSPlanetSurfaceCreature>(nullptr,
            TEXT("/Game/Space/Planets/MarsSystem/Mars/RefAssets/BP_Mars_Earthworm.BP_Mars_Earthworm_C"));
        const FTransform Pose(Room->GetActorQuat(),Hit.ImpactPoint);
        auto* Adult=World->SpawnActorDeferred<AJTSPlanetSurfaceCreature>(Class,Pose,nullptr,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
        if(!Test.TestNotNull(TEXT("BM adult"),Adult)) return;
        Adult->FinishSpawning(Pose);
        auto* T=Adult->FindComponentByClass<UJTSCreatureTacticsComponent>();
        if(!Test.TestTrue(TEXT("Buried adult"),T && T->ConfigureRoomWorm(Room,nullptr,Nest))) return;
        Mine->FindExposedWorms();
        Test.TestFalse(TEXT("Buried adult stays wild"),T->bIsTamed);
        T->Posture=EJTSCreaturePosture::Attack;
        Mine->FindExposedWorms();
        if(!Test.TestTrue(TEXT("Exposed adult closes mouth"),T->bIsTamed && X.Source.Get()==Adult)) return;
        for(int I=0;I<14;++I) Mine->MoveCargo(.1f);
        Mine->UpdateStations();
        if(!Test.TestTrue(TEXT("Docile freight"),X.Mode==W::Calm && Worm->Lit && Worm->WormBody && Worm->WormSkin && !Worm->Mesh->IsVisible()))return;
        const auto Fresh=X;
        const auto Start=Worm->GetActorTransform();
        for(int I=0;I<140;++I) Mine->MoveCargo(.1f);
        Test.TestTrue(TEXT("Invitation stays available for fourteen seconds"),X.Mode==W::Calm);
        for(int I=0;I<18;++I) Mine->MoveCargo(.1f);
        Test.TestTrue(TEXT("Unclaimed worm sinks"),X.Mode==W::Burrowing && (Worm->GetActorLocation()-Start.GetLocation()).Dot(Worm->GetActorUpVector())<-20);
        for(int I=0;I<12;++I) Mine->MoveCargo(.1f);
        Test.TestTrue(TEXT("Unclaimed worm frees slot without credit"),X.Mode==W::Unused && !Worm->Shown && Mine->State().Worms==0);
        X=Fresh;
        Worm->SetActorTransform(Start);
        Mine->UpdateStations();
        Activate(Worm);
        if(!Test.TestTrue(TEXT("E starts following"),X.Mode==W::Follow))return;
        Activate(Worm);
        if(!Test.TestTrue(TEXT("E stops following"),X.Mode==W::Calm))return;
        for(int I=0;I<175;++I) Mine->MoveCargo(.1f);
        Test.TestTrue(TEXT("Commanded stop does not expire"),X.Mode==W::Calm && X.Delay==0);
        Activate(Worm);
        Test.TestTrue(TEXT("E resumes"),X.Mode==W::Follow);
        auto* Second=Find<AJTSMineStation>(TEXT("NM_Worm1"));
        auto* Third=Find<AJTSMineStation>(TEXT("NM_Worm2"));
        for(auto* Extra:{Second,Third})
        {
            Extra->SetActorLocation(Worm->GetActorLocation());
            Extra->SetWormBody(Worm->WormSkin,Worm->ClosedPose);
            Mine->Cargo[Extra->Slot].Mode=W::Calm;
            Mine->Use(*Extra,*Host);
            Test.TestTrue(TEXT("Additional follower accepted"),Mine->Cargo[Extra->Slot].Mode==W::Follow);
        }
        auto* Fourth=Find<AJTSMineStation>(TEXT("NM_Worm3"));
        Fourth->SetActorLocation(Worm->GetActorLocation());
        Mine->Cargo[3].Mode=W::Calm;
        Mine->Use(*Fourth,*Host);
        Test.TestTrue(TEXT("Fourth refused"),Mine->Cargo[3].Mode==W::Calm);
        Mine->Cargo[3]={};
        Mine->UpdateStations();
        const FVector Entry=Hole-Mouth->GetActorForwardVector()*100;
        if(!Test.TestTrue(TEXT("Breach floor"),AJTSInteriorZone::ProjectFloor(Mine->Planet,Entry,Hit))) return;
        for(auto* Follower:{Worm,Second,Third})
            Follower->SetActorLocation(Hit.ImpactPoint+Mouth->GetActorUpVector()*36);
        for(FVector Goal:{Hole+Mouth->GetActorForwardVector()*300,Rail(-317,0),Rail(-315,0),Rail(-304,0),Rail(-292,0),Rail(-292,10)})
        {
            Place(Goal);
            for(int I=0;I<32;++I) Mine->MoveCargo(.1f);
            if(X.Mode==W::Follow && FVector::Dist(Worm->GetActorLocation(),Goal)>220)
                Test.AddError(FString::Printf(TEXT("Follower stuck at %s toward %s"),*Worm->GetActorLocation().ToString(),*Goal.ToString()));
        }
        if(!Test.TestTrue(TEXT("Automatic queue"),X.Mode==W::Queue || X.Mode==W::Riding))return;
        for(int I=0;I<760;++I) Mine->MoveCargo(.1f);
        for(int I=1;I<=2;++I)
            Test.TestTrue(TEXT("All three reach separate receiving berths"),Mine->Cargo[I].Mode==W::Delivered && Mine->Cargo[I].Seat!=X.Seat);
        Test.TestTrue(TEXT("Distinct berths"),Mine->Cargo[1].Seat!=Mine->Cargo[2].Seat);
        if(!Test.TestTrue(TEXT("Unload at end pad"),X.Mode==W::Delivered))return;
        Mine->UpdateStations();
        Place(Worm->GetActorLocation()-Worm->GetActorUpVector()*42-Worm->GetActorRightVector()*105);
        Activate(Worm);
        if(!Test.TestTrue(TEXT("E resumes follow"),X.Mode==W::Guide))return;
        Activate(Worm);
        Test.TestFalse(TEXT("Stop after delivery"),X.Handler.IsValid());
        Activate(Worm);
        Test.TestTrue(TEXT("Resume after delivery"),X.Handler.Get()==Host);
        if(!Test.TestNotNull(TEXT("Bound reclamation soil"),Mine->ReclaimBed.Get()))return;
        Test.TestNotNull(TEXT("Entrance wall marking"),Find<ADecalActor>(TEXT("NM_D1_ReclaimArrow")));
        auto Walk=[&](const TArray<FVector>& Path)
        {
            FVector From=Host->GetActorLocation()-Host->GetActorUpVector()*60;
            for(auto Point:Path)
            {
                const int Steps=FMath::Max(1,FMath::CeilToInt(FVector::Dist(From,Point)/42));
                for(int Step=1;Step<=Steps;++Step)
                {
                    Place(FMath::Lerp(From,Point,double(Step)/Steps)-Mine->GetActorUpVector()*40);
                    Mine->MoveCargo(.1f);
                    if(FVector::Dist(Host->GetActorLocation(),Worm->GetActorLocation())>350)
                    {
                        const auto T=Mine->GetActorTransform();
                        Test.AddError(FString::Printf(TEXT("Escort stalled at %s heading toward %s, pending %s"),
                            *T.InverseTransformPosition(Worm->GetActorLocation()).ToString(),
                            *T.InverseTransformPosition(Point).ToString(),
                            X.Trail.IsEmpty()?TEXT("none"):*T.InverseTransformPosition(X.Trail[0]).ToString()));
                        return false;
                    }
                }
                From=Point;
            }
            return true;
        };
        if(!Walk(Mine->Guide.Points))return;
        for(int I=0;I<35;++I) Mine->MoveCargo(.1f);
        if(!Test.TestTrue(TEXT("Stays with handler at maze mouth"),X.Mode==W::Guide && X.Handler.Get()==Host && Mine->State().Worms==0))return;

        const auto Up=Mine->GetActorUpVector();
        const auto Axis=Mine->GetActorForwardVector();
        const auto Side=Mine->GetActorRightVector();
        const auto Origin=Mine->Stairs.Points[2]-Up*40;
        auto* Guard=Mine->SpawnRobot(0,Origin,FRotationMatrix::MakeFromZX(Up,-Axis).ToQuat());
        if(!Test.TestNotNull(TEXT("D1 test guard"),Guard))return;
        auto* Motion=Guard->GetMarsRobot();
        auto* Combat=Motion->Combat.Get();
        const auto SavedHost=Host->GetActorTransform();
        const auto SavedBody=Worm->GetActorTransform();
        Place(Origin-Axis*350+Side*150);
        Worm->SetActorLocation(Origin-Axis*540-Side*140+Up*36);
        auto* Cover=NewObject<UBoxComponent>(Mine);
        Cover->SetBoxExtent(FVector(18,70,165));
        Cover->SetWorldLocationAndRotation(Origin-Axis*270-Side*70+Up*100,Mine->GetActorQuat());
        Cover->SetCollisionProfileName(TEXT("BlockAllDynamic"));
        Cover->RegisterComponent();
        Combat->Orders(Origin,{Host});
        const float Now=World->GetTimeSeconds();
        Combat->Simulate(*Motion,Now,.025f);
        Test.TestTrue(TEXT("Player targeted while worm behind cover"),Combat->GetCombatTarget()==Host);
        Cover->DestroyComponent();
        const float Before=X.Health;
        for(int I=1;I<=12 && X.Health==Before;++I) Combat->Simulate(*Motion,Now+I*.1f,.1f);
        Test.TestTrue(TEXT("Visible worm outranks closer player and takes damage"),Combat->GetCombatTarget()==Worm && X.Health<Before);
        // Exercise the loss branch, then restore this fixture for the guarded-route success case.
        const auto Wounded=X;
        Mine->HitEscort(*Worm,X.Health);
        Combat->Simulate(*Motion,Now+1.3f,.1f);
        Test.TestTrue(TEXT("Lost escort gives no credit and releases targeting"),
            !Worm->Shown && X.Mode==W::Rest && Mine->State().Worms==0 && Combat->GetCombatTarget()==Host);
        Guard->Destroy();
        X=Wounded;
        Mine->UpdateStations();
        Host->SetActorTransform(SavedHost);
        Worm->SetActorTransform(SavedBody);
        for(int I=0;I<Mine->Guards.Num();++I)
            if(Mine->Guards[I].District==3 && Mine->Guards[I].Stage==0) Mine->KillGuard(I);
        for(int I=0;I<30;++I) Mine->MoveCargo(.1f);
        Test.TestTrue(TEXT("Clearing alone never auto-delivers"),X.Mode==W::Guide && X.Handler.Get()==Host);
        if(!Walk(Mine->Stairs.Points))return;
        for(int I=0;I<12 && X.Mode==W::Guide;++I) Mine->MoveCargo(.1f);
        if(!Test.TestTrue(TEXT("Only soil releases handler"),X.Mode==W::Planting && !X.Handler.IsValid()))
        {
            Test.AddError(FString::Printf(TEXT("Bed-local escort %s mode %d, pending %d"),
                *Mine->ReclaimBed->GetActorTransform().InverseTransformPosition(Worm->GetActorLocation()).ToString(),int(X.Mode),X.Trail.Num()));
            return;
        }
        for(int I=0;I<30;++I) Mine->MoveCargo(.1f);
        Test.TestTrue(TEXT("Submerged once"),Mine->State().Worms==1 && !Worm->Shown && X.Mode==W::Unused);
    }
    void BuildRobot(int Model)
    {
        auto& S=Mine->State();
        auto& Shop=S.Workshop;
        auto& Battery=Exp->GetMutableSnapshot().MarsBMBattery;
        const auto Previous=Battery;
        const auto Product=S.Product;
        const auto Tree=S.Skills;
        const int Before=S.Fleet.Num();
        Shop=FJTSWorkshop{};
        Battery.ReserveSeconds=30000;
        if(!Test.TestTrue(TEXT("Build armed line"),WorkshopTest::Build(S,Model)))return;
        for(int I=0;I<180 && S.Fleet.Num()==Before;++I)Mine->StepWorkshop(1.f);
        Test.TestTrue(TEXT("Armed handoff"),S.Fleet.Num()==Before+1 && S.Fleet.Last().Model==Model &&
            S.Fleet.Last().Weapons.Num()==(Model==1?2:1));
        Battery=Previous;
        S.Product=Product;
        S.Skills=Tree;
        Exp->SyncProgression();
        Mine->UpdateStations();
        Shop=FJTSWorkshop{};
    }
    void IssueOrder(int32 Unit,int32 Route)
    {
        Press(TEXT("Make0"));
        for(TActorIterator<AJTSMineTerminal> It(World);It;++It)
            if(It->GetOwner()==Host->GetController())
            {
                It->Deploy({Unit},Route,-1);
                FShopOrder Close; Close.Op=EShopOp::Close; It->Submit(Close);
                break;
            }
    }
    void FleetRun()
    {
        // Isolate the four deployment paths from the independently timed patrols.
        auto& S=Mine->State();
        S.Waves.Reset();
        BuildRobot(2);
        if(!Test.TestEqual(TEXT("Manufactured one heavy unit"),S.Fleet.Num(),1))return;
        for(int I=0;I<4;++I)
        {
            IssueOrder(0,I);
            if(!Test.TestEqual(TEXT("Assigned to factory"),S.Fleet[0].Target,I))return;
            // This synchronous route test has no advancing world clock. Exercise the
            // route and relay with a cleared lane. Live hostile combat has its own PIE test.
            for(int32 K=0;K<Mine->Guards.Num();++K)
                if(Mine->Guards[K].District==I && S.Guards[K]>0)Mine->KillGuard(K);
            for(int T=0;T<4000 && !S.Plants[I].Held();T++)
            {
                Mine->StepFleet(.25f);
                if(Mine->Units[0].IsValid()) Mine->Units[0]->GetMarsRobot()->Advance(.25f);
            }
            auto* Allied=Mine->Units[0].Get();
            const auto* Motion=Allied ? Allied->GetMarsRobot() : nullptr;
            if (!Test.TestTrue(TEXT("Manufactured heavy uses the friendly rig without hostile combat"),
                Motion && Motion->GetTier()==EJTSRobotTier::Heavy && Motion->IsFleetUnit()
                && Motion->Combat && !Motion->Combat->IsEngaged() && !Allied->GetActorEnableCollision())) return;
            if(!Test.TestTrue(*FString::Printf(TEXT("Capture %c"),'A'+I),
                S.Plants[I].Held() && S.Plants[I].Locks<=0 && Mine->Cleared(I,5)))return;
        }
        Mine->UpdateStations();
        Test.TestTrue(TEXT("Fourth relay publishes full production"),S.PlayerProduction() && Mine->IsProductionOnline());
        Press(TEXT("Split"));
        Test.TestEqual(TEXT("Joint production enabled"),S.Split,3);
        Press(TEXT("Recall"));
        for(int T=0;T<1000 && S.Fleet[0].Route>=0;T++)
        {
            Mine->StepFleet(.25f);
            if(Mine->Units[0].IsValid()) Mine->Units[0]->GetMarsRobot()->Advance(.25f);
        }
        Test.TestEqual(TEXT("Returned to berth"),S.Fleet[0].Route,-1);
    }
    bool RideShaft(int Shaft, bool Up)
    {
        const FString Base=FString::Printf(TEXT("MC_Shaft%d_"),Shaft);
        auto* Transit=Find<AJTSInteriorTransit>(Base+(Up?TEXT("TransitInside"):TEXT("TransitSurface")));
        auto* Inside=Find<AJTSInteriorTransit>(Base+TEXT("TransitInside"));
        auto* Outside=Find<AJTSInteriorTransit>(Base+TEXT("TransitSurface"));
        auto* Gate=Find<AJTSAutomaticAccessDoor>(Base+TEXT("BlastDoor"));
        auto* Liner=Find<AStaticMeshActor>(Base+TEXT("RideLiner"));
        auto* PC=World->GetFirstPlayerController();
        if(!Test.TestTrue(TEXT("Original escape assembly"),Gate && Liner && Inside && Outside && Outside->Destination && Transit && Transit->Destination
            && Transit->RideViewStart && Transit->RideViewEnd && Transit->RideSeconds==6.5f
            && Inside->RideWalls.Contains(Liner) && Inside->Mesh->GetStaticMesh()->GetName()==TEXT("SM_Refuge_AccessLadder")))
            return true;
        const float Now=World->GetTimeSeconds();
        switch(RidePhase)
        {
        case 0:
            Place(Gate->GetActorLocation()-Gate->GetActorForwardVector()*155);
            After=Now+1.55f;break;
        case 1:
        {
            const auto Origin=Gate->GetActorLocation();
            Test.TestTrue(TEXT("Hydraulic door opened"),Gate->bOpen);
            CheckPath(TEXT("Refuge to ladder"),{Origin-Gate->GetActorForwardVector()*155,Origin+Gate->GetActorForwardVector()*265,
                Outside->Destination->GetActorLocation()-Gate->GetActorUpVector()*102});
            Place(Inside->GetActorLocation()-Inside->GetActorForwardVector()*145);
            InitialLiner=Liner->GetActorLocation();
            MaxLinerTravel=0.;
            Activate(Inside);After=Now+.1f;break;
        }
        case 2:
        case 4:
            // The liner wraps every 65 cm. Sample across the ride to avoid hitting the wrap at a single frame.
            if(Up)
            {
                MaxLinerTravel=FMath::Max(MaxLinerTravel,FVector::Dist(InitialLiner,Liner->GetActorLocation()));
                if(Now<Transit->RideStartedAt+1.2)return false;
                Test.TestTrue(*FString::Printf(TEXT("Shaft %d liner scrolls (%.1f cm)"),Shaft,MaxLinerTravel),MaxLinerTravel>1.);
            }
            Test.TestTrue(TEXT("Ride camera takes control"),Transit->bRiding && PC->GetViewTarget()!=Host);
            After=Now+6.35f;break;
        case 3:
            Test.TestTrue(TEXT("Surface unlocked and camera restored"),Mine->Flag(Inside->InsideUnlockFlag)
                && !Inside->bRiding && PC->GetViewTarget()==Host && FVector::Dist(Host->GetActorLocation(),Inside->Destination->GetActorLocation())<300);
            Test.TestTrue(TEXT("Liner reset"),Liner->GetActorLocation().Equals(InitialLiner,1));
            if(Shaft==2){RidePhase=0;return true;}
            Activate(Outside);After=Now+1.2f;break;
        case 5:
            Test.TestTrue(TEXT("Down ride returns inside"),!Transit->bRiding && PC->GetViewTarget()==Host &&
                FVector::Dist(Host->GetActorLocation(),Transit->Destination->GetActorLocation())<300);
            RidePhase=0;return true;
        }
        ++RidePhase;
        return false;
    }
    void Line(const TCHAR* Name,TArray<FVector> P)
    {
        for(auto& V:P)V=Mine->GetActorTransform().TransformPosition(V*100);
        CheckPath(Name,P);
    }
    void ProbeHub()
    {
        Line(TEXT("Field to bridge"),{{-176,0,5},{-128,0,5},{-122,0,5},{-119,0,5}});
        Line(TEXT("Gallery to shaft 2"),{{-119,6,5},{-119,13.1,5},{-119,22.6,5}});
        auto* Exit=Find<AJTSInteriorTransit>(TEXT("MC_Shaft2_TransitInside"));
        if(Exit)Test.TestTrue(TEXT("Shaft 2 at gallery level"),Mine->GetActorTransform()
            .InverseTransformPosition(Exit->GetActorLocation()).Equals({-11751,3182,501.5},4));
        Line(TEXT("Observation floor"),{{-122,3,5},{-115,3,5},{-109,3,5}});
        for(double S:{-1.,1.})
            Line(TEXT("Gallery to H"),{{-119,0,5},{-119,S*6,5},{-119,S*13.1,5},
                {-117.5,S*13.1,5},{-111,S*13.1,1.65},{-109.55,S*13.1,1.65},
                {-109.55,S*7.9,1.65},{-108.1,S*7.9,1.65},{-103,S*7.9,0},{-100,0,0}});
        CheckPath(TEXT("D1 stairs"),Mine->Stairs.Points);
        for(auto& Road:Mine->Roads)CheckPath(TEXT("H exit"),{Road.Points[0],Road.Points[1],Road.Points[2]});
        Line(TEXT("H shortcut"),{{-100,0,0},{-78,0,0}});
    }
    void Probe()
    {
        ProbeHub();
        Line(TEXT("H to lift"),{{-100,0,0},{-57.91,0,0},{-30.09,0,-5},{5,0,-5}});
        for(double S:{-1.,1.})
        {
            Line(TEXT("Patrol to control"),{{4,0,-5},{-5,0,-5},{-5,S*33.53,-5},{-5,S*43.08,3},{-5,S*50.91,3},{-5,S*65.08,13},{-5,S*75,13},{26,S*75,13},{26,S*69.93,13},{26,S*51.83,20},{26,S*42,20}});
            Line(TEXT("Key"),{{26,S*42,20},{24.93,S*31.98,20},{23.41,S*17.84,10},{23,0,10}});
            Line(TEXT("Reader"),{{26,S*42,20},{39.5,S*55.5,20}});
        }
        CheckPath(TEXT("Bypass"),Mine->Guide.Points);
        for(auto& Road:Mine->Roads)CheckPath(TEXT("Factory"),Road.Points);
    }
    void AimAndUse(AJTSMineStation* P)
    {
        if(!Test.TestNotNull(TEXT("Hub interaction target"),P))return;
        auto* Camera=CastChecked<APlayerController>(Host->GetController())->PlayerCameraManager.Get();
        auto Aim=Camera->GetCameraCacheView();
        const auto Point=P->Action==EJTSMineAction::Spread?P->InteractionPoint(Host):P->GetActorLocation();
        const FVector Up=Mine->GetActorUpVector();
        const FVector Back=FVector::VectorPlaneProject(Host->GetActorLocation()-Point,Up).GetSafeNormal();
        Aim.Location=Host->GetPawnViewLocation()+Up*92+Back*195;
        Aim.Rotation=FRotationMatrix::MakeFromXZ(Point-Aim.Location,Up).Rotator();
        Camera->SetCameraCachePOV(Aim);
        auto* Use=Host->FindComponentByClass<UInteractionComponent>();
        Use->RefreshInteractable();
        if(!Test.TestTrue(*FString::Printf(TEXT("Aiming at %s selected %s"),*P->GetActorLabel(),
            *GetNameSafe(Use->GetCurrentInteractable())),Use->GetCurrentInteractable()==P))return;
        Test.TestTrue(*FString::Printf(TEXT("E accepted for %s"),*P->GetActorLabel()),Use->TryInteract());
    }
    void CheckBioProcessor()
    {
        auto& S=Mine->State();
        auto* Bag=Host->GetInventoryComponent();
        auto Use=[this](const TCHAR* Name)
        {
            auto* P=Find<AJTSMineStation>(FString(TEXT("NM_"))+Name);
            if(!Test.TestNotNull(Name,P))return;
            const auto Local=Mine->GetActorTransform().InverseTransformPosition(P->GetActorLocation())*.01;
            MoveTo({Local.X,Local.Y-1.55,5});
            AimAndUse(P);
        };
        auto Corpse=UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::MoonAntCorpse);
        Bag->RestoreItems({Corpse},0);
        Use(TEXT("BioFeed"));
        Test.TestTrue(TEXT("Adult food and water only"),S.BioOutput==FIntVector(3,1,0) && Bag->GetActiveItem().IsEmpty());
        Use(TEXT("BioFood"));
        Use(TEXT("BioWater"));
        Test.TestTrue(TEXT("Independent outlets"),S.BioOutput==FIntVector(2,0,0) &&
            Bag->GetItemCount(EJTSItemId::Food)==1 && Bag->GetItemCount(EJTSItemId::Water)==1);
        auto& Fuel=Exp->GetMutableSnapshot().MarsBMBattery.ReserveSeconds;
        Fuel=15.f*20;
        const auto Before=Fuel;
        Mine->PurchaseSkill(47,0);
        Test.TestTrue(TEXT("Missing parent charges nothing"),Fuel==Before && !S.Skills.Unlocked(47));
        Mine->PurchaseSkill(49,0);
        Mine->PurchaseSkill(47,0);
        Test.TestTrue(TEXT("Fertilizer unlocked for 3+10 kg"),Mine->IsSkillUnlocked(47) && Fuel==Before-15.f*13);
        Mine->PurchaseSkill(47,0);
        Test.TestEqual(TEXT("Stale duplicate is free"),Fuel,Before-15.f*13);
        Use(TEXT("BioCompost"));
        Bag->RestoreItems({Corpse},0);
        Use(TEXT("BioFeed"));
        Use(TEXT("BioFeed"));
        Test.TestTrue(TEXT("Single corpse, fertilizer only"),S.BioOutput==FIntVector(2,0,3));
        Use(TEXT("BioFertilizer"));
        Use(TEXT("BioFertilizer"));
        Use(TEXT("BioSupply"));
        Test.TestTrue(TEXT("Mode keeps pending stock"),!S.bFertilizerMode && S.BioOutput.Z==1);
        auto* Doser=Find<AJTSMineStation>(TEXT("NM_Doser"));
        if(!Test.TestNotNull(TEXT("Doser"),Doser))return;
        S.Plow=2;
        Mine->UpdateStations();
        Test.TestTrue(TEXT("Legacy T2 cannot unlock the feeder"),!Doser->Shown &&
            Doser->Mesh->GetCollisionEnabled()==ECollisionEnabled::NoCollision && !Mine->UseBioStation(*Doser,*Host));
        S.Plow=1;
        Test.TestTrue(TEXT("No feeding without #12"),!S.FeederStock && Bag->GetItemCount(EJTSItemId::Fertilizer)==2);
        MoveTo({-151,0,5});
        const float BeforeDose=S.SoilStock[7];
        AimAndUse(Find<AJTSMineStation>(TEXT("NM_Spread")));
        Test.TestTrue(TEXT("Manual application to center cell"),S.SoilActivity[7]==40 && S.SoilStock[7]==BeforeDose+1.f && S.FertilizerSeconds[7]==15.f &&
            S.SoilActivity[0]==0 && Bag->GetItemCount(EJTSItemId::Fertilizer)==1);
        Fuel=15.f*1000;
        Mine->PurchaseSkill(53,0);
        Mine->PurchaseSkill(7,0);
        Mine->PurchaseSkill(12,0);
        Test.TestTrue(TEXT("Only the first blower and the feeder are active at chain rank one"),
            Mine->IsFacilityActive(701) && !Mine->IsFacilityActive(702) && Doser->Shown && Doser->Enabled);
        Use(TEXT("Doser"));
        Test.TestTrue(TEXT("Automatic feeder accepts one dose"),S.FeederStock==1 && !Bag->GetItemCount(EJTSItemId::Fertilizer));
        Mine->StepReclaim(.1f);
        Test.TestTrue(TEXT("Dose goes to inactive cell"),!S.FeederStock && S.SoilActivity[0]>39 && S.SoilStock[0]>=1);
        S.Plow=1;
        S.SoilActivity.Init(0,15);
        S.SoilStock.Init(0,15);
        S.FertilizerSeconds.Init(0,15);
    }
    void RunHub()
    {
        Exp->SetFacilityFlag(Mine->Breach);
        ProbeHub();
        for(double Side:{-1.,1.})
        {
            auto* Climb=Host->FindComponentByClass<UJTSWallClimbComponent>();
            const auto Up=Mine->GetActorUpVector();
            for(FVector P:{FVector(-103,Side*7.9,0),FVector(-101,Side*6,0),FVector(-100,0,0)})
            {
                MoveTo(P);
                const FVector Center=Host->GetActorLocation();
                FHitResult Contact;
                if(!Test.TestTrue(TEXT("Stair exit contact"),World->LineTraceSingleByChannel(Contact,Center,
                    Center-Up*170,ECC_Pawn,FCollisionQueryParams(SCENE_QUERY_STAT(HubLanding),false,Host))))return;
                Climb->ArmJumpGrab();
                Climb->TryJumpLandingGrip(Contact);
                Test.TestFalse(TEXT("No landing or automatic grip on H"),Climb->IsClimbing() || Climb->TryAutoAttach());
                Test.TestTrue(TEXT("Player stays above platform"),(Host->GetActorLocation()-Contact.ImpactPoint).Dot(Up)>80);
            }
        }
        auto& S=Mine->State();
        auto* Table=Find<AJTSMineStation>(TEXT("NM_Make1"));
        if(!Test.TestNotNull(TEXT("Projection anchor"),Table))return;
        auto CheckProjection=[&]()
        {
            using namespace WorkshopStage;
            TArray<UInstancedStaticMeshComponent*> Batches;
            Table->GetComponents(Batches);
            int Expected[Count]={};
            for(const auto& M:S.Workshop.Machines)
                Machine(M,Pose(M.Center(),0,M.Rotation*90),0,[&](int Kind,const FTransform&){++Expected[Kind];});
            for(const auto& E:S.Workshop.Belts)
                for(auto Occupied:E.Cargo)Expected[Payload(E.Item)]+=Occupied!=0;
            int Tracks=0;
            for(const auto& E:S.Workshop.Belts)Tracks+=E.Cells.Num();
            int Found=0;
            LoadCatalogue([&](int I,UStaticMesh* Asset){
                int N=0;
                for(auto* Batch:Batches)if(Batch->GetStaticMesh()==Asset)
                {
                    N+=Batch->GetInstanceCount();
                    Test.TestFalse(TEXT("Nonblocking projection"),Batch->IsCollisionEnabled());
                    if(I<=Heavy)
                    {
                        int Index=0;
                        for(const auto& M:S.Workshop.Machines)if(Housing(M.Kind)==I)
                        {
                            FTransform X;
                            Test.TestTrue(TEXT("Real machine pose"),Batch->GetInstanceTransform(Index++,X)
                                && X.Equals(Pose(V(M.Origin)+V(M.Size())*.5,0,M.Rotation*90),.01));
                        }
                    }
                }
                if(I<=Coil)Test.TestEqual(Keys[I],N,Expected[I]);
                if(I>=Belt && I<=Bridge)Found+=N;
            });
            Test.TestEqual(TEXT("All actual belt cells"),Found,Tracks);
        };
        CheckProjection();
        S.Waves.Reset();
        for(const auto& P:{FVector(-117.5,0,5),FVector(-112.5,0,5),FVector(-115,-3.4,5),FVector(-115,3.4,5)})
        {
            MoveTo(P);
            auto* Pad=Find<AJTSMineStation>(TEXT("NM_Make2"));
            if(!Test.TestNotNull(TEXT("Workshop pad"),Pad))return;
            FHitResult Hit;
            World->LineTraceSingleByChannel(Hit,Host->GetPawnViewLocation(),Pad->GetActorLocation(),ECC_Visibility,
                FCollisionQueryParams(SCENE_QUERY_STAT(WorkshopAim),false,Host));
            const auto Frame=Mine->GetActorTransform();
            Test.TestTrue(*FString::Printf(TEXT("Table visible from %s to %s (hit %s at %s, query %d response %d)"),
                *Frame.InverseTransformPosition(Host->GetPawnViewLocation()).ToString(),
                *Frame.InverseTransformPosition(Pad->GetActorLocation()).ToString(),
                Hit.GetActor()?*Hit.GetActor()->GetActorLabel():TEXT("none"),
                *Frame.InverseTransformPosition(Hit.ImpactPoint).ToString(),
                int(Pad->Mesh->GetCollisionEnabled()),int(Pad->Mesh->GetCollisionResponseToChannel(ECC_Visibility))),Hit.GetActor()==Pad);
            AimAndUse(Pad);
            bool Opened=false;
            for(TActorIterator<AJTSMineTerminal> It(World);It;++It)
                if(It->GetOwner()==Host->GetController() && It->Station==Pad)
                {
                    Opened=true;
                    FShopOrder Close; Close.Op=EShopOp::Close; It->Submit(Close);
                }
            Test.TestTrue(TEXT("All four sides open placement"),Opened);
        }
        const auto SavedBattery=Exp->GetSnapshot().MarsBMBattery;
        const auto SavedTree=S.Skills;
        const auto SavedProduct=S.Product;
        WorkshopTest::UnlockLine(S);
        Exp->GetMutableSnapshot().MarsBMBattery.ReserveSeconds=30000;
        for(int Index:{0,2})
        {
            if(Index){MoveTo({-115,-3.1,5});AimAndUse(Find<AJTSMineStation>(TEXT("NM_Make2")));}
            else Press(TEXT("Make0"));
            AJTSMineTerminal* Terminal=nullptr;
            for(TActorIterator<AJTSMineTerminal> It(World);It;++It)
                if(It->GetOwner()==Host->GetController())Terminal=*It;
            if(!Test.TestNotNull(TEXT("E opens private terminal"),Terminal))return;
            Test.TestEqual(TEXT("Correct side"),Terminal->Station->Slot,Index);
            Test.TestEqual(TEXT("No instant manufacture"),S.Fleet.Num(),0);
            FShopOrder O;
            O.Op=EShopOp::Place; O.A=JTSShop::Light; O.Revision=S.Workshop.Revision;
            Terminal->Submit(O);
            Test.TestEqual(TEXT("Only factory screen edits layout"),S.Workshop.Machines.Num(),Index?1:0);
            O.Op=EShopOp::Close;
            Terminal->Submit(O);
            if(Index)
            {
                S.Workshop=FJTSWorkshop{};
                if(!Test.TestTrue(TEXT("Wire real line"),WorkshopTest::Build(S,0)))return;
                Mine->StepWorkshop(9);
                CheckProjection();
                for(int T=0;T<90 && S.Fleet.IsEmpty();++T)Mine->StepWorkshop(1);
                Test.TestEqual(TEXT("Closed screen keeps producing"),S.Fleet.Num(),1);
                S.Fleet.Reset();
                auto& E=S.Workshop.Belts[0];
                E.Cargo.Init(1,E.Cells.Num());
                for(auto& M:S.Workshop.Machines)if(M.Id==E.To)M.On=false;
                Mine->StepWorkshop(0);
                CheckProjection();
                auto* Signals=Table->FindComponentByClass<UProceduralMeshComponent>();
                if(Signals && Signals->GetProcMeshSection(0))
                    Test.TestTrue(TEXT("Queue marked at stopped receiver"),
                        Signals->GetProcMeshSection(0)->ProcVertexBuffer.ContainsByPredicate(
                            [](const auto& Vtx){return Vtx.Color==FColor(255,22,9);}));
                else Test.AddError(TEXT("Missing projection signals"));
                S.Workshop=FJTSWorkshop{};
                S.Product=SavedProduct;
                S.Skills=SavedTree;
                Exp->GetMutableSnapshot().MarsBMBattery=SavedBattery;
                Exp->SyncProgression();
                Mine->StepWorkshop(0);
                CheckProjection();
                if(Signals)Test.TestEqual(TEXT("Empty table clears signals"),Signals->GetNumSections(),0);
            }
        }
        if(!Test.TestNotNull(TEXT("Reclaim soil"),Mine->ReclaimBed.Get())) return;
        Mine->StepReclaim(.1f);
        if(!Test.TestEqual(TEXT("Three columns and five rows"),S.SoilActivity.Num(),15)) return;
        Test.TestEqual(TEXT("Dormant soil"),S.SoilActivity[0],0.f);
        CheckBioProcessor();
        S.Worms=1;
        Mine->StepReclaim(.1f);
        const float One=S.SoilActivity[0];
        S.Worms=4;
        Mine->StepReclaim(.1f);
        Test.TestTrue(TEXT("Additional worms speed recovery"),One>0 && S.SoilActivity[0]>2*One);
        S.SoilActivity.Init(80.f,15);
        S.SoilStock.Init(2.f,15);
        S.Plow=4;
        Test.TestEqual(TEXT("Three machines in the side recess"),Mine->Drivers.Num(),3);
        for(int I=0;I<65;++I) Mine->StepReclaim(.1f);
        for(const auto& Driver:Mine->Drivers)
            Test.TestTrue(TEXT("Machine clears dock and reaches soil"),FMath::Abs(Driver.Last.Y)<Mine->ReclaimBed->Bounds->GetUnscaledBoxExtent().Y);
        Test.TestTrue(TEXT("Autonomous pass consumes soil"),S.SoilStock.ContainsByPredicate([](float V){return V<2.f;}));
        S.Plow=1;
        auto& BM=Exp->GetMutableSnapshot().MarsBMBattery;
        BM.bPowered=false;
        BM.UpgradeStacks.SetNum(int(EJTSBMUpgrade::Count));
        BM.UpgradeStacks[int(EJTSBMUpgrade::BlowerChain)]=1;
        const auto Field=Mine->ReclaimBed->GetActorTransform();
        const FTransform Pose(Field.GetRotation(),Field.TransformPosition({1250,-1800,40}));
        auto* Drop=World->SpawnActorDeferred<AJTSWorldPickupActor>(AJTSWorldPickupActor::StaticClass(),Pose,
            Mine,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
        if(!Test.TestNotNull(TEXT("Feedstock"),Drop))return;
        Drop->InitializeItemInstance(UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::Vermicake));
        Drop->FinishSpawning(Pose);
        const float Before=BM.ReserveSeconds;
        const int32 Harvested=S.Harvest;
        const int32 PartsBefore=S.AvailableParts();
        for(int I=0;I<60;++I) Mine->StepReclaim(.1f);
        Test.TestTrue(TEXT("Chain credits one drop once, including possible surge"),S.Harvest==Harvested+1 &&
            S.AvailableParts()==PartsBefore && (BM.ReserveSeconds==Before+BM.ChargePerKilogram() ||
            BM.ReserveSeconds==Before+BM.ChargePerKilogram()+BM.FuelPerKg));
        for(int I=0;I<3;++I)BuildRobot(I);
        if(!Test.TestEqual(TEXT("Three assembled robots"),S.Fleet.Num(),3))return;
        for(int Tick=0;Tick<180;++Tick)
        {
            Mine->StepFleet(.1f);
            for(auto& U:Mine->Units)if(U.IsValid()) U->GetMarsRobot()->Advance(.1f);
        }
        for(int I=0;I<3;++I)
            if(!Test.TestTrue(TEXT("Standing by under glass"),Mine->Units[I].IsValid() &&
                Mine->Units[I]->GetActorLocation().Equals(Mine->Berths[I],1.)))return;
        Press(TEXT("Make0"));
        for(TActorIterator<AJTSMineTerminal> It(World);It;++It)
            if(It->GetOwner()==Host->GetController())
            {
                FShopOrder O; O.Op=EShopOp::Dispatch; O.A=2; O.B=1;
                It->Submit(O);
                Test.TestEqual(TEXT("Command screen assigns one robot"),S.Fleet[2].Target,1);
                O.B=-1;
                It->Submit(O);
                O.Op=EShopOp::Close;
                It->Submit(O);
                break;
            }
        IssueOrder(0,0);
        IssueOrder(1,2);
        const auto Frame=Mine->GetActorTransform();
        FHitResult Hit;
        Test.TestTrue(TEXT("Gate blocks player"),World->LineTraceSingleByChannel(Hit,
            Frame.TransformPosition({-10800,0,95}),Frame.TransformPosition({-11200,0,95}),ECC_Pawn)
            && Hit.GetActor()==Find<AStaticMeshActor>(TEXT("NM_HangarBarrier")));
        // This synchronous test bypasses both the settlement timer and the creature motion tick.
        auto AdvanceFleet=[&]()
        {
            Mine->StepFleet(.05f);
            for(auto& U:Mine->Units)if(U.IsValid())U->GetMarsRobot()->Advance(.05f);
        };
        Test.TestTrue(TEXT("Commands accepted"),S.Fleet[0].Target==0 && S.Fleet[1].Target==2);
        int Crossed=0;
        for(int Tick=0;Tick<360;++Tick)
        {
            AdvanceFleet();
            for(int I=0;I<2;++I)
            {
                const auto P=Frame.InverseTransformPosition(Mine->Units[I]->GetActorLocation());
                if(FMath::Abs(P.X+10971)<35 && FMath::Abs(P.Y)<5 && I==Crossed)++Crossed;
            }
            if(S.Fleet[1].Distance>0)break;
        }
        Test.TestEqual(TEXT("Ordered gate crossings"),Crossed,2);
        Test.TestTrue(TEXT("Independent orders"),S.Fleet[0].Route==0 && S.Fleet[1].Route==2 &&
            Mine->Units[2]->GetActorLocation().Equals(Mine->Berths[2],1.));
        Press(TEXT("Recall"));
        for(int I=0;I<800 && (S.Fleet[0].Route>=0 || S.Fleet[1].Route>=0);++I)AdvanceFleet();
        Mine->StepFleet(.1f);
        for(auto& U:Mine->Units)if(U.IsValid())U->GetMarsRobot()->Advance(.1f);
        for(int I=0;I<3;++I)Test.TestTrue(TEXT("Returned to original parking slot"),
            Mine->Units[I]->GetActorLocation().Equals(Mine->Berths[I],1.));
    }
    bool RideMineLift(int32 Destination)
    {
        auto* Button=Find<AJTSPhysicalElevatorButton>(FString::Printf(TEXT("NM_Lift%d_1"),Destination));
        if(!Test.TestTrue(TEXT("Cabin selection bound to stop"),
            Button && Button->Elevator==Lift && Button->Stop==Destination && Button->bCabinButton))return false;
        Place(Lift->GetStopLocation(Lift->GetStop())-Lift->GetActorForwardVector()*115,true);
        Activate(Button);
        return Test.TestTrue(TEXT("Cabin departs for selected floor"),Lift->GetPhase()==EJTSElevatorPhase::Closing
            && Lift->GetDestinationStop()==Destination);
    }
    bool Arrived(int32 Destination)
    {
        if(Lift->GetPhase()!=EJTSElevatorPhase::Stopped || Lift->GetStop()!=Destination)return false;
        Test.TestTrue(TEXT("Passenger travels on physical floor"),Lift->IsInsideCabin(*Host));
        return true;
    }
    bool ClearAuthorityRoom(int32 Index)
    {
        AJTSMineStation* Console=nullptr;
        for(AJTSMineStation* Station:Mine->Stations)
            if(Station && Station->Action==EJTSMineAction::Authority && Station->Slot==Index)Console=Station;
        if(!Test.TestNotNull(TEXT("NX authority terminal"),Console)){Finish();return false;}
        const auto Flag=FJTSMineProgress::AuthFlag(Index);
        const FVector Approach=Console->GetActorLocation()+Mine->GetActorForwardVector()*125-Mine->GetActorUpVector()*20;
        if(!WaitingForClear)
        {
            Place(Approach);
            Activate(Console);
            Test.TestFalse(TEXT("Live NX garrison blocks processing authority"),Mine->Flag(Flag));
            struct FSettlementAccess : AJTSPlanetEnemySettlement
            {
                static auto GuardsAt(AJTSPlanetEnemySettlement* Settlement)
                {
                    return Settlement->*(&FSettlementAccess::SpawnedEnemies);
                }
            };
            int32 Count=0;
            for(TActorIterator<AJTSPlanetEnemySettlement> It(World);It;++It)
            {
                if(!It->ActorHasTag(FJTSMineProgress::GuardTag(Index)))continue;
                for(const auto& Enemy:FSettlementAccess::GuardsAt(*It))
                    if(auto* Health=Enemy.IsValid()?Enemy->FindComponentByClass<UJTSHealthComponent>():nullptr)
                    {
                        Health->ApplyDamage(10000,Host->GetController(),Host,true);
                        ++Count;
                    }
            }
            if(!Test.TestEqual(TEXT("Three separate NX defenders"),Count,3)){Finish();return false;}
            WaitingForClear=true;
            After=World->GetTimeSeconds()+.5f;
            return false;
        }
        WaitingForClear=false;
        Place(Approach+Mine->GetActorForwardVector()*500);
        Activate(Console);
        Test.TestFalse(TEXT("Remote authorization rejected"),Mine->Flag(Flag));
        Place(Approach);
        Activate(Console);
        if(!Test.TestTrue(TEXT("NX room granted once cleared"),Mine->Flag(Flag))){Finish();return false;}
        Test.TestFalse(TEXT("Repeat authorization rejected"),Console->CanExecuteInteraction_Implementation(Host));
        Test.TestEqual(TEXT("All three NX terminals required"),Lift->CanRequest(2),Index==3);
        return true;
    }
    bool Update() override
    {
        if(Step<0)return GEditor->PlayWorld==nullptr;
        if(!Settings)
        {
            auto* D=GetMutableDefault<UJTSExpeditionSubsystem>();
            OldPrefix=D->SaveSlotPrefix;OldName=D->SaveSlotName;
            D->SaveSlotPrefix=D->SaveSlotName=Prefix;
            Settings.Reset(DuplicateObject(GetDefault<ULevelEditorPlaySettings>(),GetTransientPackage()));
            bWalkoutListen=bWalkout && FParse::Param(FCommandLine::Get(),TEXT("WalkoutListen"));
            if(bWalkoutListen)
            {
                // Direct-map PIE has no lobby travel URL. Match the project's other
                // listen tests for the initial connection, then close admission.
                Settings->bLaunchSeparateServer=false;
                Admission=FWorldDelegates::OnWorldTickStart.AddLambda([](UWorld* W,ELevelTick,float)
                {
                    if(W->WorldType!=EWorldType::PIE || W->GetNetMode()!=NM_ListenServer)return;
                    if(auto* Mode=W->GetAuthGameMode<AJTSGameplayGameModeBase>())
                        if(auto* Flag=FindFProperty<FBoolProperty>(Mode->GetClass(),TEXT("bRequireMatchingBuildVersion")))
                            Flag->SetPropertyValue_InContainer(Mode,false);
                    if(auto* GS=W->GetGameState<AJTSGameState>())
                    {
                        GS->SetGameplayPhase(EJTSGameplayPhase::WaitingToStart);
                        GS->SetAcceptingNewPlayers(true);
                    }
                });
            }
            Settings->SetPlayNetMode(bWalkoutListen ? PIE_ListenServer : PIE_Standalone);
            Settings->SetPlayNumberOfClients(bWalkoutListen ? 2 : 1);
            Settings->SetRunUnderOneProcess(true);
            Settings->EnableGameSound=false;
            if(bWalkout)
            {
                Settings->NewWindowWidth=1440;
                Settings->NewWindowHeight=800;
                Settings->SetClientWindowSize({1440,800});
            }
            else if(bSkillReview)
            {
                Settings->NewWindowWidth=1920;
                Settings->NewWindowHeight=1080;
                Settings->SetClientWindowSize({1920,1080});
            }
            FRequestPlaySessionParams R;
            R.EditorPlaySettings=Settings.Get();
            R.GlobalMapOverride=TEXT("/Game/Space/Maps/L_SpaceWorld");
            R.bAllowOnlineSubsystem=false;
            GEditor->RequestPlaySession(R);
            Deadline=FPlatformTime::Seconds()+180;
            return false;
        }
        if(FPlatformTime::Seconds()>Deadline)
        {
            Test.AddError(FString::Printf(TEXT("Mine timeout stage %d"),Step));Finish();return false;
        }
        if(!World && bWalkoutListen)
        {
            for(const auto& C:GEngine->GetWorldContexts())
                if(C.WorldType==EWorldType::PIE && C.World() && C.World()->GetNetMode()==NM_ListenServer) World=C.World();
        }
        else if(!World)World=GEditor->PlayWorld;
        if(!World || !World->HasBegunPlay() || World->GetTimeSeconds()<After)return false;
        if(bWalkout && Step>0){ReviewWalkout();return false;}
        if(bEcologyOnly && Step>0){CheckReclaimLoop();return false;}
        if(bSkillReview && Step>0){ReviewSkills();return false;}
        auto Next=[this](float Delay=0.f){After=World->GetTimeSeconds()+Delay;Test.AddInfo(FString::Printf(TEXT("Mine stage %d"),++Step));};
        if(Step==0)
        {
            auto* PC=Cast<AJTSPlayerController>(World->GetFirstPlayerController());
            auto* GS=World->GetGameState<AJTSGameState>();
            if(!PC||!GS)return false;
            APlayerController* Guest=nullptr;
            if(bWalkoutListen)
            {
                for(auto It=World->GetPlayerControllerIterator();It;++It)
                    if(It->Get() && !It->Get()->IsLocalController()) Guest=It->Get();
                if(!Guest || !Guest->GetPawn())return false;
            }
            if(!Exp)
            {
                if(bWalkoutListen)
                {
                    FWorldDelegates::OnWorldTickStart.Remove(Admission);
                    GS->SetGameplayPhase(EJTSGameplayPhase::SpaceFlight);
                    GS->SetAcceptingNewPlayers(false);
                }
                Exp=World->GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>();
                Exp->BeginNewExpeditionInSlot(4,TEXT("Mine regression"));
                PC->ServerRequestDebugPlanet(TEXT("Mars"),false);return false;
            }
            if(GS->GetCurrentPlanetId()!=TEXT("Mars"))return false;
            if(auto* Ship=GS->GetActiveSpacecraft())
            {
                Ship->TryDisembarkPlayerForController(PC);
                if(Guest) Ship->TryDisembarkPlayerForController(Guest);
            }
            Host=Cast<AJTSCharacter>(PC->GetPawn());
            if(!Host||Host->IsBoarded())return false;
            Mine=Find<AJTSMineSettlement>(TEXT("NM_Settlement"));
            Lift=Find<AJTSPhysicalElevator>(TEXT("NM_Lift"));
            BR=Find<AJTSNestBossEncounter>(TEXT("MC_Encounter_Tuantuan"));
            King=Find<AJTSNestBossEncounter>(TEXT("MC_WormKing_Encounter"));
            Boss=Find<AJTSNestBossEncounter>(TEXT("MC_Encounter_Fabricator"));
            Door=Find<AJTSAutomaticAccessDoor>(TEXT("MC_Fabricator_Buffer_BlastDoor"));
            if(!Test.TestTrue(TEXT("Mine fixtures"),Mine&&Lift&&BR&&King&&Boss&&Boss->TriggerRoom&&Door&&BR->ActivationVolume
                && Mine->Roads.Num()==4 && !Mine->Guards.IsEmpty() && Mine->Sentries.Num()==Mine->Guards.Num())){Finish();return false;}
            Host->SetGameplayPlanet(Mine->Planet);Host->InitializePlanetFrame();
            Host->GetHealthComponent()->SetInvulnerable(true);
            if(bWalkout || bSkillReview)
            {
                Exp->SetFacilityFlag(Mine->Breach);
                auto& B=Exp->GetMutableSnapshot().MarsBMBattery;
                B.bPowered=false;
                B.ReserveSeconds=100*B.FuelPerKg;
                Exp->SyncProgression();
                // Offscreen PIE can clamp the initial window to its virtual desktop.
                if(!ReviewDir.IsEmpty() && FParse::Param(FCommandLine::Get(),TEXT("RenderOffscreen")))
                {
                    auto* Client=World->GetGameViewport();
                    if(auto Window=Client->GetWindow())
                    {
                        const FIntPoint Delta=((bWalkout || bWorkshopReview)?FIntPoint(1440,800):FIntPoint(1920,1080))-Client->Viewport->GetSizeXY();
                        Window->ReshapeWindow(FVector2f::ZeroVector,FVector2f(Window->GetSizeInScreen())+FVector2f(Delta));
                    }
                }
                if(Guest)
                {
                    auto* Other=Cast<AJTSCharacter>(Guest->GetPawn());
                    if(!Other || Other->IsBoarded())return false;
                    Other->SetGameplayPlanet(Mine->Planet);
                    Other->InitializePlanetFrame();
                    Other->GetHealthComponent()->SetInvulnerable(true);
                    Other->SetActorLocation(Mine->GetActorTransform().TransformPosition(FVector(-11600,-580,600)),false,nullptr,ETeleportType::TeleportPhysics);
                    Other->GetCharacterMovement()->DisableMovement();
                }
                if(bWalkout)MoveTo({-115.5,1.05,5});
                else if(bCommandReview)MoveTo({-109,0,5});
                else if(bWorkshopReview)MoveTo({-117.5,0,5});
                else MoveTo({-114.2,-6.7,5});
                Next(1.5f);
                return false;
            }
            if(bEcologyOnly)
            {
                Exp->SetFacilityFlag(Mine->Breach);
                auto& Battery=Exp->GetMutableSnapshot().MarsBMBattery;
                Battery.bPowered=false;
                Battery.ReserveSeconds=Battery.FuelPerKg*5000;
                Exp->SyncProgression();
                MoveTo({-125.9,-19.6,5});
                Next(.5f);
                return false;
            }
            if(bHubOnly){RunHub();Finish();return false;}
            for(FName Flag:{FName("Mars_Power"),FName("Mars_BR_Authorized"),FName("Mars_SeedVault_Open")})Exp->SetFacilityFlag(Flag);
            if (bUnitOnly)
            {
                Exp->SetFacilityFlag(Mine->Breach);
                Exp->SetFacilityFlag(Mine->KeyFlag);
                for (FName Reader : Mine->ReaderFlags) Exp->SetFacilityFlag(Reader);
                Exp->SetFacilityFlag(Mine->AccessFlag);
                for (int I=1; I<=3; ++I) Exp->SetFacilityFlag(FJTSMineProgress::AuthFlag(I));
                Deadline=FPlatformTime::Seconds()+45;
                Place(Boss->GetActorLocation()+Boss->GetActorForwardVector()*2200);
                Next();
                return false;
            }
            Place(BR->ActivationVolume->GetActorLocation()-BR->ActivationVolume->GetActorUpVector()*90);
            Next();
        }
        else if (bUnitOnly)
        {
            using M = ENocAction;
            auto* N = Boss->Noctis.Get();
            auto* Unit = Boss->ActiveBoss.Get();
            if (!Unit || !N->IsConfigured()) return false;
            if (Step == 1 && N->Action == M::Volley)
            {
                Test.TestTrue(TEXT("Outer player draws cannon"),Unit->Combat->GetAction()==EJTSBossAction::CryoBlast);
                Test.TestTrue(TEXT("Muzzle on forward barrel"),Unit->Mesh->DoesSocketExist(TEXT("muzzleR")) &&
                    Unit->GetActorTransform().InverseTransformPosition(Unit->Mesh->GetSocketLocation(TEXT("muzzleR"))).X > 450);
                const auto* Asset = Unit->Mesh->GetSkeletalMeshAsset();
                Test.TestTrue(TEXT("Tower fills hall below hatch"),Asset && Asset->GetBounds().BoxExtent.Z > 900
                    && Asset->GetBounds().BoxExtent.Z < 1175);
                Next();
            }
            else if (Step == 2 && N->Action == M::FollowUp)
            {
                Test.TestTrue(TEXT("Relock grants dodge time"),N->ActionEnd-N->ActionStart-N->TrackTime>.7);
                Place(Boss->GetActorLocation()+Boss->GetActorForwardVector()*880);
                Next();
            }
            else if (Step == 3 && N->Action == M::Low)
            {
                Test.TestTrue(TEXT("Close sweep"),Unit->Combat->GetAction()==EJTSBossAction::Sweep);
                Next();
            }
            else if (Step == 4 && N->Action == M::Press)
            {
                Test.TestTrue(TEXT("Close press"),Unit->Combat->GetAction()==EJTSBossAction::Slam);
                Test.TestTrue(TEXT("Anvil bait keeps press"),N->SelectStrike(M::Press,1800,true)==M::Press);
                Test.TestTrue(TEXT("Outer sweep reaches retreating players"),N->SelectStrike(M::Low,2100,false)==M::High);
                Unit->Health->ApplyDamage(Unit->Health->GetMaxHealth(),Host->GetController(),Host,true);
                Test.TestEqual(TEXT("Armor holds through first transition"),N->Phase,2);
                Next();
            }
            else if (Step == 5 && N->Action == M::Flood)
            {
                Unit->Health->ApplyDamage(Unit->Health->GetMaxHealth(),Host->GetController(),Host,true);
                Test.TestEqual(TEXT("Pressure escalates"),N->Phase,3);
                Next();
            }
            else if (Step == 6 && N->Action == M::Wave && N->Now()-N->ActionStart > 1.5)
            {
                Test.TestFalse(TEXT("Final phase drops armor"),N->ArmorClosed());
                Defeat(*Boss);
                Test.TestTrue(TEXT("Victory clears action"),N->Action==M::Idle);
                Finish();
            }
        }
        else if(Step==1 && BR->ActiveBoss && BR->ActiveBoss->Combat->IsEncounterActive())
        {
            Defeat(*BR);Test.TestTrue(TEXT("Breach opens"),Mine->Flag(Mine->Breach));
            Place(King->GetActorLocation()+King->GetActorForwardVector()*430);
            Next(3);
        }
        else if(Step==2 && King->ActiveBoss)
        {
            Defeat(*King);
            Test.TestTrue(TEXT("Intact king"),King->ActiveBoss->bKeepIntactCorpse && King->ActiveBoss->GetLifeSpan()==0);
            Test.TestTrue(TEXT("Immediate drop"),Find<AJTSMineStation>(TEXT("NM_Scent"))->Shown);
            Test.TestEqual(TEXT("Seven breach drones"),Find<AJTSBreachSwarmDirector>(TEXT("MC_V3_BM_BreachSwarm"))->GetWaveDrones().Num(),7);
            Next(.3f);
        }
        else if(Step==3)
        {
            if(LeverStep==0)
            {
                if(!bKeyOnly && !First && !RideShaft(1,RidePhase<4))return false;
                Press(TEXT("Lever"),FVector(-120,0,90));
                Test.TestTrue(TEXT("King drops the lever"),Mine->LeverHolder.Get()==Host && Mine->Handle->GetAttachParentActor()==Host);
                Press(TEXT("Scent"));
                Test.TestTrue(TEXT("Scent collected"),Mine->Carrier.Get()==Host);
                Press(TEXT("Pin"));
                Test.TestFalse(TEXT("Insertion does not power rail"),Mine->Flag(Mine->RailFlag));
                LeverStep=1; After=World->GetTimeSeconds()+1.2;return false;
            }
            if(LeverStep==1)
            {
                Test.TestTrue(TEXT("Inserted and stopped"),Mine->Flag(Mine->LeverFlag) && !Mine->Flag(Mine->RailFlag));
                Press(TEXT("Pin"));
                LeverStep=2; After=World->GetTimeSeconds()+1;return false;
            }
            Test.TestTrue(TEXT("Physical pull starts train"),Mine->Flag(Mine->RailFlag) && Mine->Carts.Num()>=12);
            Exp->SetFacilityFlag(TEXT("Mars_Power"));
            Exp->GetMutableSnapshot().MarsBMBattery.ReserveSeconds=60;
            Test.TestTrue(TEXT("Unlock and pay for worm key"),Exp->UseBMShop(Host,-1,0) && Exp->UseBMShop(Host,0,9));
            Test.TestTrue(TEXT("Drops, cart and shared fingerprint"),Mine->Flag(Mine->RailFlag)&&Mine->Flag(Mine->PrintFlag));
            if(bKeyOnly)
            {
                Test.TestEqual(TEXT("Key consumed one pheromone"),Host->GetInventoryComponent()->GetItemCount(EJTSItemId::WormKingPheromone),0);
                CargoRun();
                Finish();
                return false;
            }
            Probe();
            if(!First) CargoRun();
            Test.TestFalse(TEXT("No authorization"),Lift->HasPower());
            Test.TestNull(TEXT("Old exit absent"),Find<AJTSInteriorTransit>(TEXT("MC_Fabricator_Return")));
            MoveTo({26,First?42.:-42.,20});Next(.5f);
        }
        else if(Step==4 || Step==5)
        {
            int Side=Step==4?First:1-First;
            FString Panel=Side?TEXT("PC1"):TEXT("PC0");
            if(!WaitingForClear)
            {
                Press(Panel,FVector(104,0,0));
                Test.TestFalse(TEXT("Live garrison blocks authorization"),Mine->Flag(Mine->ReaderFlags[Side]));
                if(Step==4)Press(TEXT("Key"));
                Test.TestTrue(TEXT("Shared key"),Mine->Flag(Mine->KeyFlag));
                int N=0;
                for(int J=0;J<Mine->Guards.Num();++J)
                    if(Mine->Guards[J].District==4+Side && Mine->Guards[J].Stage==0)
                        if(auto* A=Mine->Sentries[J].Actor.Get())
                        {A->FindComponentByClass<UJTSHealthComponent>()->ApplyDamage(10000,Host->GetController(),Host,true);++N;}
                Test.TestEqual(TEXT("Six active guards"),N,6);
                if(N!=6){Finish();return false;}
                WaitingForClear=true;
                After=World->GetTimeSeconds()+.25;
                return false;
            }
            WaitingForClear=false;
            Press(Panel,FVector(104,0,0));
            if(!Test.TestTrue(TEXT("Authorized after clearance"),Mine->Flag(Mine->ReaderFlags[Side]))){Finish();return false;}
            Test.TestEqual(TEXT("Both readers required"),Lift->HasPower(),Step==5);
            MoveTo({26,First?-42.:42.,20});Next(.4f);
        }
        else if(Step==6)
        {
            Test.TestFalse(TEXT("Zero factories controlled"),Mine->State().Plants.ContainsByPredicate([](const auto& P){return P.Held();}));
            Test.TestTrue(TEXT("N includes extra platform posts"),Mine->Guards.Num()>147 && Mine->Sentries.Num()==Mine->Guards.Num());
            Test.TestEqual(TEXT("P1 and P2 routes retained"),Mine->Patrols.Num(),2);
            const FTransform Frame=Mine->GetActorTransform();
            auto Height=[&](int32 Stop){return Frame.InverseTransformPosition(Lift->GetStopLocation(Stop)).Z;};
            Test.TestTrue(TEXT("N0 / NX / N authored elevations"),FMath::IsNearlyEqual(Height(1),-500.,1.)
                && FMath::IsNearlyEqual(Height(0),-2800.,1.) && FMath::IsNearlyEqual(Height(2),-5500.,1.));
            auto* Hall=Find<AJTSPhysicalElevatorButton>(TEXT("NM_Lift2_0"));
            Test.TestTrue(TEXT("N call panel"),Hall && Hall->Elevator==Lift && Hall->Stop==2 && !Hall->bCabinButton);
            Lift->Request(2,true);
            Lift->Request(2,false);
            Test.TestFalse(TEXT("No N call queued while locked"),Lift->IsCallPending(2,true)||Lift->IsCallPending(2,false));
            Place(Lift->GetStopLocation(1),true);Next(.6f);
        }
        else if(Step==7)
        {
            if(!RideMineLift(0)){Finish();return false;}
            Next();
        }
        else if(Step==8)
        {
            if(!Arrived(0))return false;
            Test.TestNull(TEXT("NX outside encounter"),Boss->ActiveBoss.Get());
            Next();
        }
        else if(Step>=9 && Step<=11)
        {
            if(ClearAuthorityRoom(Step-8))Next(.2f);
        }
        else if(Step==12)
        {
            if(!RideMineLift(2)){Finish();return false;}
            Test.TestEqual(TEXT("N is below NX despite larger stop ID"),Lift->GetDirection(),-1);
            Next();
        }
        else if(Step==13)
        {
            if(!Arrived(2))return false;
            Test.TestNull(TEXT("Waiting room outside encounter"),Boss->ActiveBoss.Get());
            MoveTo({-2.35,0,-55});Activate(Door);Next(1.2f);
        }
        else if(Step==14)
        {
            Test.TestTrue(TEXT("Door opens"),Door->bOpen);
            CheckPath(TEXT("Waiting room to boss"),{Lift->GetStopLocation(2),Boss->TriggerRoom->GetActorLocation()-Mine->GetActorUpVector()*1150+Mine->GetActorForwardVector()*1750});
            MoveTo({-13,0,-55});Next();
        }
        else if(Step==15 && Boss->ActiveBoss)
        {
            Test.TestTrue(TEXT("N locks both doors"),Boss->bArenaClosed && !Door->bOpen);
            Test.TestTrue(TEXT("N rejects EMP during wake"),Boss->Noctis->IsConfigured() && !Boss->Noctis->CanThrow());
            Defeat(*Boss);
            Test.TestTrue(TEXT("N leaves open after victory"),Door->bOpen);
            Test.TestFalse(TEXT("Doorway unsealed"),Boss->bArenaClosed);
            Test.TestFalse(TEXT("Defeat alone does not grant AUTH-N1"),Mine->Flag(FJTSMineProgress::AuthFlag(0)));
            Next();
        }
        else if(Step==16)
        {
            auto& Snapshot=Exp->GetSnapshot();
            const FName Chip=FJTSMineProgress::LogisticsChip();
            if(!Snapshot.ImportantItemIds.Contains(Chip))
            {
                auto* Fixture = Boss->Noctis->Fixture(TEXT("Terminal"));
                if (!Test.TestNotNull(TEXT("N chip terminal bound"),Fixture)) { Finish(); return false; }
                AJTSNoctisInteraction* Receiver=nullptr;
                for (TActorIterator<AJTSNoctisInteraction> It(World); It; ++It)
                    if (It->GetOwner()==Boss && FVector::Dist(It->GetActorLocation(),Fixture->GetActorLocation())<200.)
                        { Receiver=*It; break; }
                if (!Test.TestNotNull(TEXT("N terminal awaits signature"),Receiver)) { Finish(); return false; }
                Place(Fixture->GetActorLocation()+Fixture->GetActorForwardVector()*115);
                Activate(Receiver);
                Test.TestFalse(TEXT("No duplicate signature"),IsValid(Receiver));
            }
            Test.TestTrue(TEXT("Chip retained and all four authorities granted"),Snapshot.ImportantItemIds.Contains(Chip)
                && Mine->Flag(FJTSMineProgress::AuthFlag(0)) && Mine->State().HasFullAuthority());
            MoveTo({0,0,-55});Next(.5f);
        }
        else if(Step==17)
        {
            if(!RideMineLift(1)){Finish();return false;}
            Lift->Request(0,false);
            Test.TestTrue(TEXT("Upward return serves queued NX before N0"),Lift->GetDirection()==1
                && Lift->IsCallPending(0,false) && Lift->IsCallPending(1,true));
            Next();
        }
        else if(Step==18)
        {
            if(!Arrived(0))return false;
            Test.TestTrue(TEXT("Only NX request cleared"),!Lift->IsCallPending(0,false)&&Lift->IsCallPending(1,true));
            Next();
        }
        else if(Step==19)
        {
            if(!Arrived(1))return false;
            Test.TestFalse(TEXT("Final destination served"),Lift->IsCallPending(1,true));
            Next();
        }
        else if(Step==20)
        {
            if(!RideShaft(2,true))return false;
            auto* Exit=Find<AJTSInteriorTransit>(TEXT("MC_Shaft2_TransitInside"));
            Test.TestTrue(TEXT("Shaft 2 returns to surface"),Mine->Flag(Exit->InsideUnlockFlag) && FVector::Dist(Host->GetActorLocation(),Exit->Destination->GetActorLocation())<300);
            if(First) FleetRun();
            Finish();
        }
        return false;
    }
    bool bCommandReview=false;
    bool bSkillReview=false;
    bool bWorkshopReview=false;
    bool bWalkout=false,bWalkoutListen=false,bLineShot=false;
    FString LocalCard,RemoteCard;
    FDelegateHandle Admission;
    FString ReviewDir;
    bool bHubOnly=false;
    bool bEcologyOnly=false;
    bool bUnitOnly=false;
private:
    void ReviewWalkout();
    TSet<int32> Observed,UnderGlass;
    FVector WalkPrevious=FVector::ZeroVector;
    int32 WalkFrames=0;
    bool bCapturedWalk=false,bLiftSeen=false,bRefillSeen=false,bDirectRear=false,bDirectFront=false;
    bool bObservedCake=false;
    float ReserveBefore=0;
    void Finish(){GEditor->RequestEndPlayMap();Step=-1;}
    void CheckReclaimLoop()
    {
        auto& S=Mine->State();
        auto& Battery=Exp->GetMutableSnapshot().MarsBMBattery;
        auto* Panel=Find<AJTSMineStation>(TEXT("NM_Swarm"));
        if(!Test.TestNotNull(TEXT("Census console"),Panel)){Finish();return;}
        if(Step==1)
        {
            Test.TestTrue(TEXT("No initial census, wind or ecology"),!Panel->Shown && !S.Worms && !S.Harvest && !S.Skills.Level(7));
            Mine->PurchaseSkill(49,0);
            AimAndUse(Panel);
            Test.TestTrue(TEXT("Read only before nursery"),S.SwarmRatioIndex==0 && Panel->Readings.Num()==4 &&
                Panel->Readings[2]==24 && Panel->Readings[3]==3);
            if(!Test.TestNotNull(TEXT("Field for lane checks"),Mine->ReclaimBed.Get())){Finish();return;}
            auto* Bounds=Mine->ReclaimBed->Bounds.Get();
            const FVector Extent=Bounds->GetUnscaledBoxExtent();
            const FTransform Field=Bounds->GetComponentTransform();
            for(int Lane=0; Lane<5; ++Lane)
            {
                const FVector Point(Extent.X-12,Extent.Y*((2*Lane+1.)/5.-1.),30.);
                const FTransform Pose(Field.GetRotation(),Field.TransformPosition(Point));
                auto* Drop=World->SpawnActorDeferred<AJTSWorldPickupActor>(AJTSWorldPickupActor::StaticClass(),
                    Pose,Mine,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
                if(!Test.TestNotNull(TEXT("Lane probe"),Drop)){Finish();return;}
                Drop->InitializeItemInstance(UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::Vermicake));
                Drop->FinishSpawning(Pose);
            }
            Mine->PurchaseSkill(53,0);
            for(int Tier=0; Tier<=5; ++Tier)
            {
                if(Tier) Mine->PurchaseSkill(7,Tier-1);
                Mine->StepReclaim(.1f);
                Test.TestEqual(TEXT("Only the next enabled lane credits its probe"),S.Harvest,Tier);
            }
            for(int Id:{50,15,52,52,14,13,47,8,9,12,18,19,16,17,1,5,5,5,5})
                Mine->PurchaseSkill(Id,S.Skills.Level(Id));
            Test.TestTrue(TEXT("Bought ecology, five lanes, storm and weight"),S.Skills.Unlocked(18) && S.Skills.Unlocked(16) &&
                S.Skills.Level(7)==5 && S.Skills.Unlocked(9) && S.Skills.Level(5)==4);
            ReserveBefore=Battery.ReserveSeconds;
        }
        else if(Step<=4)
        {
            AimAndUse(Panel);
            const int Index=(Step-1)%3;
            Test.TestTrue(TEXT("Server cycles 5:5, 7:3, 3:7"),S.SwarmRatioIndex==Index && Panel->Readings.Num()==4 &&
                Panel->Readings[2]==30 && Panel->Readings[3]==3+2*Index);
        }
        else
        {
            if(!bObservedCake)
                for(TActorIterator<AJTSWorldPickupActor> It(World);It;++It)
                    if(It->GetOwner()==Mine && It->IsGroundFeedstock())
                    {
                        const auto Stack=It->GetItemInstance();
                        bObservedCake=Stack.BlockGrams.Num()==Stack.StackCount && Stack.FeedstockGrams()>=1750*Stack.StackCount &&
                            (Stack.bAmberBlock || Stack.SampleSpanCm>0.f);
                        if(bObservedCake) break;
                    }
            if(S.Harvest<=5) return;
            Test.TestTrue(TEXT("Unattended weighted pickup reaches shared reserve"),bObservedCake &&
                Battery.ReserveSeconds>ReserveBefore && S.Plow==1 && S.AdultCount>0);
            Test.TestTrue(TEXT("Census refreshed and west line sprayed without east input"),Panel->Readings.Num()==4 &&
                Panel->Readings[0]==S.LarvaeCount && Panel->Readings[1]==S.AdultCount && !S.FeederStock &&
                S.CompostSeconds.ContainsByPredicate([](float Time){return Time>0.f;}));
            Finish();
            return;
        }
        ++Step;
        After=World->GetTimeSeconds()+.4f;
    }

    void ReviewWorkshop(TSharedPtr<SWidget> Screen,TFunctionRef<void(const TCHAR*)> Capture)
    {
        auto& S=Mine->State();
        auto& Shop=S.Workshop;
        auto* Pad=Find<AJTSMineStation>(TEXT("NM_Make2"));
        auto* Table=Find<AJTSMineStation>(TEXT("NM_Make1"));
        auto* New=Table?Table->FindComponentByClass<UJTSNewIndicatorComponent>():nullptr;
        auto IsPanel=[&](){return Screen && Screen->GetTypeAsString()==TEXT("SJTSWorkshop");};
        auto Click=[&](FVector2D Position)
        {
            const auto G=Screen->GetCachedGeometry();
            auto P=G.LocalToAbsolute(Position*FMath::Min(G.GetLocalSize().X/1440.,G.GetLocalSize().Y/800.));
            Screen->OnMouseButtonDown(G,FPointerEvent(0,P,P,{EKeys::LeftMouseButton},EKeys::LeftMouseButton,0.f,{}));
            Screen->OnMouseButtonUp(G,FPointerEvent(0,P,P,{},EKeys::LeftMouseButton,0.f,{}));
        };
        if(!Test.TestTrue(TEXT("H02 anchors"),Pad && Table)){Finish();return;}
        if(Step==1)AimAndUse(Pad);
        else if(Step==2)
        {
            if(!Test.TestTrue(TEXT("Blank H02"),IsPanel() && !S.Skills.Unlocked(23) && Shop.Machines.IsEmpty()))
                {Finish();return;}
            Capture(TEXT("01_Empty.jpg"));
            Screen->OnKeyDown(Screen->GetCachedGeometry(),FKeyEvent(EKeys::E,{},0,false,0,0));
            auto& Battery=Exp->GetMutableSnapshot().MarsBMBattery;
            Battery.ReserveSeconds=2500*Battery.FuelPerKg;
            if(!Test.TestTrue(TEXT("Wire medium line"),WorkshopTest::Build(S,1,true,{8,5}))){Finish();return;}
            S.Skills.MergeBattery(Battery);
            Mine->PublishSkills();
            Exp->SyncProgression();
            auto Edit=[&](EShopOp Op,int A,FIntPoint P=FIntPoint::ZeroValue)
            {
                FShopOrder O; O.Revision=Shop.Revision; O.Op=Op; O.A=A; O.Point=P;
                const auto Error=Shop.Edit(O,S.Skills,&S);
                if(!Error.IsEmpty())Test.AddError(Error);
                return Shop.Serial;
            };
            auto AddLine=[&](int X,int Weapon)
            {
                const int From=Edit(EShopOp::Place,JTSShop::Blank,{X,26});
                const int To=Edit(EShopOp::Place,Weapon,{X+8,26});
                FShopOrder O; O.Revision=Shop.Revision; O.Op=EShopOp::Connect; O.A=From; O.B=To;
                for(int I=X+3;I<X+8;++I)O.Path.Add({I,27});
                Test.TestTrue(TEXT("Weapon feed"),Shop.Edit(O,S.Skills,&S).IsEmpty());
            };
            AddLine(10,JTSShop::Gun);
            AddLine(26,JTSShop::Laser);
            Edit(EShopOp::Place,JTSShop::Beacon,{26,16});
            Edit(EShopOp::Place,JTSShop::Parts,{30,21});
            Edit(EShopOp::Place,JTSShop::Enhancer,{14,9});
            for(const auto& M:Shop.Machines)
            {
                if(M.Kind==JTSShop::Arming || M.Kind==JTSShop::Core)
                {
                    for(int L=0;L<3;++L)Edit(EShopOp::Upgrade,M.Id);
                    Edit(EShopOp::Overclock,M.Id);
                }
                if(M.Kind==JTSShop::Medium)for(int L=0;L<2;++L)Edit(EShopOp::Upgrade,M.Id);
                if(M.Kind==JTSShop::Light)Edit(EShopOp::Upgrade,M.Id);
            }
            Edit(EShopOp::PowerAll,1);
            Mine->StepWorkshop(79.f);
        }
        else if(Step==3)
        {
            Test.TestTrue(TEXT("H02 NEW after unlock"),New && New->IsVisible());
            AimAndUse(Pad);
        }
        else if(Step==4)
        {
            if(!Test.TestTrue(TEXT("Running H02"),IsPanel() && !S.Fleet.IsEmpty())){Finish();return;}
            Test.TestTrue(TEXT("Opened H02 clears scene NEW"),New && !New->IsVisible());
            Test.TestTrue(TEXT("Enhanced delivery"),S.Fleet[0].bEnhanced && S.Fleet[0].Weapons.Num()==2);
            Test.AddInfo(FString::Printf(TEXT("H02 delivered=%d stock=%d/%d/%d/%d demand=%.1f capacity=%.1f"),
                S.Fleet.Num(),Shop.Arsenal[0],Shop.Arsenal[1],Shop.Arsenal[2],Shop.Arsenal[3],Shop.Demand,Shop.Capacity));
            Capture(TEXT("02_Production.jpg"));
            // Framed line spans [10,46) x [8,29), with the arming table centred at (43,13).
            Click(FVector2D(228,63)+(FVector2D(28,17)+FVector2D(15,-5.5)*1.44)*21.);
        }
        else if(Step==5 && IsPanel())Click({92,451});
        else if(Step==6)
        {
            const auto* Arm=Shop.Machines.FindByPredicate([](const auto& M){return M.Kind==JTSShop::Arming;});
            if(!Test.TestTrue(TEXT("Arming details visible"),IsPanel())){Finish();return;}
            Test.TestTrue(TEXT("Slate changed slot two to machine gun"),Arm && Arm->Level==3 && Arm->Overclock &&
                Arm->Weapons.Num()==2 && Arm->Weapons[1]==JTSShop::Gun);
            Capture(TEXT("03_Arming.jpg"));
            Click({135,737});
        }
        else
        {
            auto* Reader=Cast<AJTSPlayerController>(World->GetFirstPlayerController());
            if(!Test.TestTrue(TEXT("Back to shelf"),Reader && IsPanel())){Finish();return;}
            const FString Card=Mine->WorkshopKey(JTSShop::Light);
            const FString Other=Mine->WorkshopKey(JTSShop::Arming);
            Test.TestTrue(TEXT("Opening the table leaves cards unread"),!Card.IsEmpty() &&
                !Reader->ReadFacilityUpdates.Contains(Card) && !Reader->ReadFacilityUpdates.Contains(Other));
            Click({85,445});
            Test.TestTrue(TEXT("Reading prototype keeps bundled arming card NEW"),
                Reader->ReadFacilityUpdates.Contains(Card) && !Reader->ReadFacilityUpdates.Contains(Other));
            Screen->OnKeyDown(Screen->GetCachedGeometry(),FKeyEvent(EKeys::E,{},0,false,0,0));
            Finish();
            return;
        }
        ++Step;
        After=World->GetTimeSeconds()+(Step==2 || Step==4?2.f:.55f);
    }

    // Exercise the real E interaction, focused Slate widget and owner RPC, in an isolated expedition.
    void ReviewSkills()
    {
        auto* PC=World->GetFirstPlayerController();
        auto* View=World->GetGameViewport();
        auto& Slate=FSlateApplication::Get();
        auto Screen=Slate.GetKeyboardFocusedWidget();
        const auto& Battery=Exp->GetSnapshot().MarsBMBattery;
        auto Capture=[&](const TCHAR* File,bool UI)
        {
            if(ReviewDir.IsEmpty())return;
            TArray<FColor> Pixels;
            FIntPoint Size=View->Viewport->GetSizeXY();
            if(UI)
            {
                FIntVector Dim=FIntVector::ZeroValue;
                auto Widget=View->GetGameViewportWidget();
                if(Widget && Slate.TakeScreenshot(Widget.ToSharedRef(),Pixels,Dim)) Size={Dim.X,Dim.Y};
            }
            else View->Viewport->ReadPixels(Pixels);
            for(auto& Pixel:Pixels) Pixel.A=255;
            Test.TestTrue(File,Size.X>0 && Size.Y>0 && Pixels.Num()==Size.X*Size.Y &&
                FImageUtils::SaveImageByExtension(*(ReviewDir/File),FImageView(Pixels.GetData(),Size.X,Size.Y),bWorkshopReview?82:0));
        };
        if(bCommandReview)
        {
            auto& S=Mine->State();
            AJTSMineTerminal* Terminal=Cast<AJTSMineTerminal>(PC->GetViewTarget());
            if(Step==1)
            {
                Test.TestTrue(TEXT("Full platform plan loaded"),Mine->Sectors.Num()>80);
                for(int32 I=0;I<Mine->Sectors.Num();++I)
                {
                    const auto& Site=Mine->Sectors[I];
                    if(Site.Code!=TEXT("H"))Test.TestTrue(*Site.Code.ToString(),Mine->Guards.ContainsByPredicate([I](const auto& Guard){return Guard.Sector==I;}));
                    for(int32 Other:Site.Neighbours)
                    {
                        const FVector Axis=(Mine->Sectors[Other].Center-Site.Center).GetSafeNormal();
                        Test.TestFalse(TEXT("Neighbour may not lock platform centre"),Mine->WithinSector(Other,Site.Center+Axis*Site.Radius*.2));
                    }
                }
                for(int32 I=0;I<6;++I)
                {
                    auto& B=S.Fleet.AddDefaulted_GetRef();
                    B.Model=I%3;
                    B.HP=Mine->Models[B.Model].MaxHull(B);
                    B.Weapons={B.Model==2?JTSShop::Cannon:JTSShop::Laser};
                    if(B.Model==1)B.Weapons.Add(JTSShop::Gun);
                }
                Mine->UpdateStations();
                Press(TEXT("AssignA"),FVector(-35,0,125));
            }
            else if(Step==2)
            {
                if(!Test.TestNotNull(TEXT("Front glass opens command"),Terminal)){Finish();return;}
                Test.TestTrue(TEXT("Focused command overlay"),Screen && Screen->GetTypeAsString()==TEXT("SJTSMineCommand"));
                int32 Bodies=0;
                for(const auto& Pair:Terminal->Contacts)
                {
                    const auto& C=Pair.Value;
                    if(C.Guard>=0 && (C.Body.IsValid()!=C.StandIn.IsValid()))++Bodies;
                }
                Test.TestEqual(TEXT("One visible robot per occupied guard slot"),Bodies,Mine->Guards.Num());
                Capture(TEXT("N_Command.png"),true);
                if(Screen)
                {
                    const auto G=Screen->GetCachedGeometry();
                    const FVector2D Area=G.GetLocalSize();
                    const double Scale=FMath::Min(Area.X/1600.,Area.Y/900.);
                    auto Mouse=[&](double X,double Y,bool Down)
                    {
                        FVector2D Point=G.LocalToAbsolute(FVector2D(X,Y)*Scale);
                        const FPointerEvent E(0,Point,Point,{EKeys::LeftMouseButton},EKeys::LeftMouseButton,0.f,{});
                        if(Down)Screen->OnMouseButtonDown(G,E);
                        else Screen->OnMouseButtonUp(G,E);
                    };
                    Mouse(8,Area.Y/Scale-84,true);
                    Mouse(195,Area.Y/Scale-4,false);
                    const auto* Plant=Mine->Sectors.FindByPredicate([](const auto& Site){return Site.Code==TEXT("A");});
                    FVector2D Pad;
                    int32 Width=0,Height=0;
                    PC->GetViewportSize(Width,Height);
                    if(!Test.TestTrue(TEXT("World-space factory target"),Plant && PC->ProjectWorldLocationToScreen(Plant->Center,Pad,true)))
                    {Finish();return;}
                    Pad=Pad*Area/FVector2D(Width,Height)/Scale;
                    Mouse(Pad.X,Pad.Y,true);
                    Mouse(Pad.X,Pad.Y,false);
                    Test.TestTrue(TEXT("Box select two and send to A"),S.Fleet[0].Target==0 && S.Fleet[1].Target==0 && S.Fleet[2].Target==-1);
                    Terminal->Deploy({0,1},-1,-1);
                    Mouse(58,Area.Y/Scale-41,true);
                    Mouse(Pad.X,Pad.Y,false);
                    Test.TestTrue(TEXT("Drag one portrait to A"),S.Fleet[0].Target==0 && S.Fleet[1].Target==-1);
                    Terminal->Deploy({0},-1,-1);
                }
                Terminal->Deploy({1,3},0,1);
                Test.TestTrue(TEXT("Group to A2"),S.Fleet[1].TargetStage==1 && S.Fleet[3].Target==0 && S.Fleet[0].Target<0);
                Terminal->Deploy({1,100},1,-1);
                Test.TestTrue(TEXT("Invalid selection rejected atomically"),S.Fleet[1].Target==0);
                Terminal->Deploy({0,2,4,5},2,-1);
            }
            else if(Step==3)
            {
                Capture(TEXT("N_Orders.png"),true);
                if(!Terminal){Test.AddError(TEXT("View dropped"));Finish();return;}
                Terminal->Deploy({0,1,2,3,4,5},-1,-1);
                // Place a field pair on remote platforms to exercise the real creature clocks.
                for(int32 I:{1,2})
                {
                    auto& B=S.Fleet[I];
                    if(Mine->Units[I].IsValid())Mine->Units[I]->Destroy();
                    Mine->Units[I].Reset();
                    B.Bay=EJTSMineBay::Field;
                    B.Berth=-1;
                    B.Target=B.Route=I-1;
                    B.TargetStage=-1;
                    B.Returning=false;
                    const int32 Guard=Mine->Guards.IndexOfByPredicate([&](const auto& G)
                        {return G.District==B.Route && G.Stage==4 && G.Model==2;});
                    if(!Test.TestTrue(TEXT("Heavy guard at fifth post"),Guard>=0)){Finish();return;}
                    for(int32 K=0;K<Mine->Guards.Num();++K)
                        if(K!=Guard && Mine->Guards[K].District==B.Route && Mine->Guards[K].Stage==4)S.Guards[K]=0;
                    B.Distance=Mine->Guards[Guard].Along;
                    const FVector Origin=Mine->Guards[Guard].Point-Mine->GetActorForwardVector()*(I==1?175:360);
                    Mine->MoveFleetUnit(I,B.Model,Origin);
                    if(!Test.TestTrue(TEXT("Field robot spawned"),Mine->Units[I].IsValid())){Finish();return;}
                    Mine->Units[I]->SetActorRotation(Mine->GetActorRotation());
                }
                FVector2D Point;
                int32 Width=0,Height=0;
                PC->GetViewportSize(Width,Height);
                if(PC->ProjectWorldLocationToScreen(Mine->Units[1]->GetActorLocation(),Point,true))
                {
                    Terminal->ZoomAt({2*Point.X/Width-1,1-2*Point.Y/Height},7);
                    // Centre the observation lens on this fight as with a middle-button drag.
                    Terminal->LensOffset+=FVector2D(2*Point.X/Width-1,1-2*Point.Y/Height);
                    Terminal->ZoomAt(FVector2D::ZeroVector,0);
                }
            }
            else if(Step==4)
            {
                if(!Terminal){Test.AddError(TEXT("View dropped"));Finish();return;}
                Capture(TEXT("N_Live.png"),true);
                int32 Guards=0;
                for(const auto& Pair:Terminal->Contacts)
                {
                    const auto& C=Pair.Value;
                    if(C.Guard>=0)++Guards;
                    if(C.Body.IsValid())Test.TestTrue(TEXT("Live labels follow real actors"),
                        FVector::Dist(C.Point,C.Body->GetActorLocation())<85 && !C.StandIn.IsValid());
                }
                Test.TestTrue(TEXT("Vacated positions gone from feed"),Guards<Mine->Guards.Num());
                for(int32 I:{1,2})
                {
                    const auto& B=S.Fleet[I];
                    bool Wounded=false,Awake=false;
                    for(int32 K=0;K<Mine->Guards.Num();++K)
                    {
                        const auto& Guard=Mine->Guards[K];
                        if(Guard.District!=I-1 || Guard.Stage!=4)continue;
                        Wounded|=Guard.Model==2 && S.Guards[K]>0 && S.Guards[K]<Guard.HP;
                        Awake|=Mine->Sentries[K].Actor.IsValid();
                    }
                    Test.TestTrue(TEXT("Remote enemies materialized and took damage"),Awake && Wounded);
                    Test.TestTrue(TEXT("Guard counterfire reaches field hull"),B.HP<Mine->Models[B.Model].MaxHull(B));
                }
                FShopOrder Order;Order.Op=EShopOp::Close;Terminal->Submit(Order);
            }
            else
            {
                Test.TestTrue(TEXT("Camera released"),PC->GetViewTarget()==Host);
                Finish();return;
            }
            ++Step;
            After=World->GetTimeSeconds()+2.5f;
            return;
        }
        if(bWorkshopReview)
        {
            ReviewWorkshop(Screen,[&](const TCHAR* File){Capture(File,true);});
            return;
        }
        auto Point=[&](int32 Id,bool Click)
        {
            if(!Screen || Screen->GetTypeAsString()!=TEXT("SJTSReclaimSkillTree"))return false;
            FWidgetPath FocusPath;
            if(!Slate.GeneratePathToWidgetUnchecked(Screen.ToSharedRef(),FocusPath))return false;
            // Slate pointer routing requires a cursor entry for every widget along the path.
            TArray<FWidgetAndPointer> Widgets;
            for(int32 Index=0;Index<FocusPath.Widgets.Num();++Index) Widgets.Emplace(FocusPath.Widgets[Index]);
            const FWidgetPath Path{MakeArrayView(Widgets)};
            const auto G=Screen->GetCachedGeometry();
            const auto& Node=*FJTSReclaimSkill::Find(Id);
            const FVector2D Size=G.GetLocalSize();
            const double Scale=FMath::Min(Size.X/1600.,Size.Y/900.);
            const FVector2D Center=FVector2D(614,449)+(Node.Position+Node.Size*.5-FVector2D(1675,780))*.365;
            const FVector2D P=G.LocalToAbsolute(Size*.5+(Center-FVector2D(800,450))*Scale);
            Slate.RoutePointerMoveEvent(Path,FPointerEvent(0,P,P,{},EKeys::Invalid,0.f,{}),false);
            if(Click)
            {
                Slate.RoutePointerDownEvent(Path,FPointerEvent(0,P,P,{EKeys::LeftMouseButton},EKeys::LeftMouseButton,0.f,{}));
                Slate.RoutePointerUpEvent(Path,FPointerEvent(0,P,P,{},EKeys::LeftMouseButton,0.f,{}));
            }
            return true;
        };
        auto Close=[&]()
        {
            if(Screen)Screen->OnKeyDown(Screen->GetCachedGeometry(),FKeyEvent(EKeys::E,{},0,false,0,0));
        };
        auto Check=[&](bool Success,const TCHAR* What)
        {
            if(!Test.TestTrue(What,Success)){Finish();return false;}
            Test.AddInfo(What);
            return true;
        };
        const auto Frame=Mine->GetActorTransform();
        auto* Feed=Find<AJTSMineStation>(TEXT("NM_BioFeed"));
        auto* Mode=Find<AJTSMineStation>(TEXT("NM_BioCompost"));
        auto* Marker=Feed?Feed->FindComponentByClass<UJTSNewIndicatorComponent>():nullptr;
        float Delay=.5f;
        Test.AddInfo(FString::Printf(TEXT("Skill review %d / %s / %.2f kg / %d parts"),Step,
            Screen?*Screen->GetTypeAsString():TEXT("none"),Battery.PoolKg(),Mine->State().AvailableParts()));
        switch(Step)
        {
        case 1:
            AimAndUse(Find<AJTSMineStation>(TEXT("NM_Tech11")));
            break;
        case 2:
            if(!Check(Point(47,true),TEXT("Selected locked #47 on the skill tree")))return;
            break;
        case 3:
            Capture(TEXT("01_SkillTree_47.png"),true);
            if(!Check(Point(49,true) && Mine->IsSkillUnlocked(49) && Battery.PoolKg()==97,TEXT("#49 cost 3 kg")))return;
            break;
        case 4:
            if(!Check(Point(47,true) && Mine->IsSkillUnlocked(47) && Battery.PoolKg()==87 && Mine->State().AvailableParts()==32,
                TEXT("#47 cost 10 kg and zero parts")))return;
            break;
        case 5:
        {
            Close();
            if(!Check(Feed && Mode && Marker && Marker->IsVisible(),TEXT("Bio processor NEW visible")))return;
            const FVector Eye=Frame.TransformPosition(FVector(-11435,365,678));
            const FVector Target=Frame.TransformPosition(FVector(-11422,797,638));
            auto* Camera=World->SpawnActor<ACameraActor>(Eye,FRotationMatrix::MakeFromXZ(Target-Eye,Mine->GetActorUpVector()).Rotator());
            Camera->GetCameraComponent()->SetFieldOfView(68);
            Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
            PC->SetViewTarget(Camera);
            Delay=2.5f;
            break;
        }
        case 6:
            Capture(TEXT("02_BioProcessor_NEW.png"),false);
            if(!Check(Mode && Marker && Marker->IsVisible(),TEXT("NEW persisted until E")))return;
            {
                const auto Local=Frame.InverseTransformPosition(Mode->GetActorLocation())*.01;
                MoveTo({Local.X,Local.Y-1.55,5});
                AimAndUse(Mode);
                MoveTo({-114.2,-6.7,5});
            }
            Delay=1.f;
            break;
        case 7:
            if(!Check(Mine->State().bFertilizerMode && Marker && !Marker->IsVisible(),TEXT("E enabled fertilizer and cleared NEW")))return;
            Capture(TEXT("03_BioProcessor_Read.png"),false);
            PC->SetViewTarget(Host);
            MoveTo({-117.5,0,5});
            break;
        case 8:
            AimAndUse(Find<AJTSMineStation>(TEXT("NM_Make2")));
            Delay=2.f;
            break;
        case 9:
            if(!Check(Screen && Screen->GetTypeAsString()==TEXT("SJTSWorkshop"),TEXT("Factory opened")))return;
            Capture(TEXT("04_RobotFactory.png"),true);
            Close();
            Finish();
            return;
        }
        ++Step;
        After=World->GetTimeSeconds()+Delay;
    }
    FAutomationTestBase& Test;
    int32 RidePhase=0,LeverStep=0;
    FVector InitialLiner=FVector::ZeroVector;
    double MaxLinerTravel=0.;
    bool WaitingForClear=false;
    int First=0,Step=0;
    bool bKeyOnly=false;
    double After=0,Deadline=0;
    FString Prefix=TEXT("Noctis_")+FGuid::NewGuid().ToString(EGuidFormats::Digits),OldPrefix,OldName;
    TStrongObjectPtr<ULevelEditorPlaySettings> Settings;
    UWorld* World=nullptr;
    UJTSExpeditionSubsystem* Exp=nullptr;
    AJTSMineSettlement* Mine=nullptr;
    AJTSCharacter* Host=nullptr;
    AJTSNestBossEncounter *BR=nullptr,*King=nullptr,*Boss=nullptr;
    AJTSPhysicalElevator* Lift=nullptr;
    AJTSAutomaticAccessDoor* Door=nullptr;
};

#include "space/Tests/JTSRobotWalkout.inl"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSUnitPressureTest,"JTS.Mars.Mine.UnitPressure",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::ProductFilter)
bool FJTSUnitPressureTest::RunTest(const FString&)
{
    auto Run=MakeShared<FJTSMineFlowTest>(*this,false);
    Run->bUnitOnly=true;
    FAutomationTestFramework::Get().EnqueueLatentCommand(Run);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMineCommandReview,"JTS.Mars.Mine.CommandPIE",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::ProductFilter)
bool FJTSMineCommandReview::RunTest(const FString&)
{
    auto Run=MakeShared<FJTSMineFlowTest>(*this,false);
    Run->bSkillReview=Run->bCommandReview=true;
    FParse::Value(FCommandLine::Get(),TEXT("ReclaimShots="),Run->ReviewDir);
    FAutomationTestFramework::Get().EnqueueLatentCommand(Run);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMineWorkshopReview,"JTS.Mars.Mine.H02PanelPIE",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::ProductFilter)
bool FJTSMineWorkshopReview::RunTest(const FString&)
{
    auto Run=MakeShared<FJTSMineFlowTest>(*this,false);
    Run->bSkillReview=Run->bWorkshopReview=true;
    FParse::Value(FCommandLine::Get(),TEXT("ReclaimShots="),Run->ReviewDir);
    FAutomationTestFramework::Get().EnqueueLatentCommand(Run);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMineSkillReview,"JTS.Mars.Mine.SkillPanelPIE",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::ProductFilter)
bool FJTSMineSkillReview::RunTest(const FString&)
{
    auto Run=MakeShared<FJTSMineFlowTest>(*this,false);
    Run->bSkillReview=true;
    FParse::Value(FCommandLine::Get(),TEXT("ReclaimShots="),Run->ReviewDir);
    FAutomationTestFramework::Get().EnqueueLatentCommand(Run);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMineEcologyPIETest,"JTS.Mars.Mine.ReclaimLoopPIE",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::ProductFilter)
bool FJTSMineEcologyPIETest::RunTest(const FString&)
{
    auto Run=MakeShared<FJTSMineFlowTest>(*this,false);
    Run->bEcologyOnly=true;
    FAutomationTestFramework::Get().EnqueueLatentCommand(Run);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMineHubTest,"JTS.Mars.Mine.ReclaimHub",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::ProductFilter)
bool FJTSMineHubTest::RunTest(const FString&)
{
    auto Run=MakeShared<FJTSMineFlowTest>(*this,false);
    Run->bHubOnly=true;
    FAutomationTestFramework::Get().EnqueueLatentCommand(Run);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMineWormKeyTest,"JTS.Mars.Mine.WormKey",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::ProductFilter)
bool FJTSMineWormKeyTest::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(FJTSMineFlowTest(*this,false,true));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMineRouteTest,"JTS.Mars.Mine.RoundTrip",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::ProductFilter)
bool FJTSMineRouteTest::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(FJTSMineFlowTest(*this,false));
    ADD_LATENT_AUTOMATION_COMMAND(FJTSMineFlowTest(*this,true));
    return true;
}
#endif

