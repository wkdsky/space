// Included by JTSMineFlowTests.cpp. Use the same isolated expedition, real
// settlement timer, player viewport and JPEG settings as the H-02 review.
void FJTSMineFlowTest::ReviewWalkout()
{
    using namespace JTSShop;
    using E=EJTSMineBay;
    auto& S=Mine->State();
    auto& Team=S.Fleet;
    const auto Frame=Mine->GetActorTransform();
    const double Now=World->GetTimeSeconds();
    auto Camera=[&](FVector Eye,FVector Look,float Fov)
    {
        // Allow a second camera pass without altering the simulation.
        FString Override;
        if(FParse::Value(FCommandLine::Get(),*FString::Printf(TEXT("BayEye%d="),Step),Override,false))
            Eye.InitFromString(Override);
        if(FParse::Value(FCommandLine::Get(),*FString::Printf(TEXT("BayLook%d="),Step),Override,false))
            Look.InitFromString(Override);
        FParse::Value(FCommandLine::Get(),*FString::Printf(TEXT("BayFov%d="),Step),Fov);
        auto* View=World->SpawnActor<ACameraActor>();
        if(!View) return false;
        const FVector Direction=Frame.TransformVectorNoScale(Look-Eye);
        const FMatrix Axes=Step>=5 ? FRotationMatrix::MakeFromXZ(Direction,Frame.GetUnitAxis(EAxis::Z)) :
            FRotationMatrix::MakeFromXY(Direction,-Frame.GetUnitAxis(EAxis::Y));
        View->SetActorLocationAndRotation(Frame.TransformPosition(Eye),Axes.ToQuat());
        View->GetCameraComponent()->SetFieldOfView(Fov);
        View->GetCameraComponent()->SetConstraintAspectRatio(false);
        World->GetFirstPlayerController()->SetViewTarget(View);
        return true;
    };
    auto Capture=[&](const TCHAR* Name)
    {
        auto* Client=World->GetGameViewport();
        if(!Client || !Client->Viewport) return false;
        auto* View=Client->Viewport;
        const FIntPoint Size=View->GetSizeXY();
        TArray<FColor> Pixels;
        if(!View->ReadPixels(Pixels) || Pixels.IsEmpty() || Pixels.Num()!=Size.X*Size.Y) return false;
        for(auto& Pixel:Pixels) Pixel.A=255;
        return FImageUtils::SaveImageByExtension(*(ReviewDir/Name),FImageView(Pixels.GetData(),Size.X,Size.Y),95);
    };
    auto Assemble=[&](int32 Model,TArray<int32> Weapons,bool EnhancedUnit,bool Direct)
    {
        const int32 Before=Team.Num();
        auto& Shop=S.Workshop;
        Shop=FJTSWorkshop{};
        Exp->GetMutableSnapshot().MarsBMBattery.ReserveSeconds=30000;
        if(!WorkshopTest::Build(S,Model,false)) return false;
        const int32 Arm=Shop.Machines.Last().Id;
        for(int32 Slot=0;Slot<Weapons.Num();++Slot)
        {
            FShopOrder Edit;
            Edit.Op=EShopOp::Weapon;
            Edit.Revision=Shop.Revision;
            Edit.A=Arm; Edit.B=Slot; Edit.Out=Weapons[Slot];
            if(!Shop.Edit(Edit,S.Skills,&S).IsEmpty()) return false;
            ++Shop.Arsenal[Weapons[Slot]-Pistol];
        }
        if(Direct)
        {
            FShopOrder Order;
            Order.Op=EShopOp::ExitRoute; Order.A=Arm; Order.Revision=Shop.Revision;
            if(!Shop.Edit(Order,S.Skills,&S).IsEmpty()) return false;
        }
        if(EnhancedUnit)
        {
            FShopOrder Order;
            Order.A=Enhancer; Order.Point={6,4}; Order.Revision=Shop.Revision;
            if(!Shop.Edit(Order,S.Skills,&S).IsEmpty()) return false;
            Shop.Machines.Last().On=true;
        }
        // Advance the conveyor clock only. Exactly one set of weapons is in stock.
        Mine->StepWorkshop(160.f);
        Shop=FJTSWorkshop{};
        return Team.Num()==Before+1 && Team.Last().Weapons==Weapons && Team.Last().Model==Model &&
            Team.Last().bEnhanced==EnhancedUnit && Team.Last().Target==(Direct?0:-1) && Team.Last().Bay==E::Queued;
    };
    auto Reload=[&]()
    {
        auto* Save=NewObject<UJTSExpeditionSaveGame>();
        Save->Snapshot.Mine=S;
        TArray<uint8> Bytes;
        if(!UGameplayStatics::SaveGameToMemory(Save,Bytes)) return false;
        auto* Copy=Cast<UJTSExpeditionSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes));
        if(!Copy || Copy->Snapshot.Mine.Fleet.Num()!=Team.Num()) return false;
        for(int32 I=0;I<Team.Num();++I)
        {
            const auto& A=Team[I];
            const auto& B=Copy->Snapshot.Mine.Fleet[I];
            if(A.Bay!=B.Bay || A.Berth!=B.Berth || A.BayDistance!=B.BayDistance || A.HP!=B.HP ||
                A.Model!=B.Model || A.Weapons!=B.Weapons || A.bEnhanced!=B.bEnhanced || A.Target!=B.Target) return false;
        }
        for(auto& Bot:Mine->Units) if(Bot.IsValid()) Bot->Destroy();
        Mine->Units.Reset();
        S=Copy->Snapshot.Mine;
        Mine->StepFleet(0);
        return true;
    };
    auto Parked=[&]()
    {
        TSet<int32> Occupied;
        for(int32 I=0;I<Team.Num();++I)
        {
            const auto& Unit=Team[I];
            if(Unit.Bay!=E::Parked) continue;
            if(!Mine->Units.IsValidIndex(I) || !Mine->Units[I].IsValid() || !Mine->Berths.IsValidIndex(Unit.Berth)) return false;
            const auto* Bot=Mine->Units[I].Get();
            if(!Bot->GetActorLocation().Equals(Mine->Berths[Unit.Berth],1.) ||
                Bot->GetActorForwardVector().Dot(Mine->GetActorForwardVector())<.995) return false;
            Occupied.Add(Unit.Berth);
        }
        return Occupied.Num()==12;
    };
    if(Step==1)
    {
        S.Skills.Levels[26]=6;
        S.Patrol.Init(600,2);
        if(!Test.TestTrue(TEXT("Expanded roster, twelve physical bays"),S.FleetLimit()==36 && Mine->Berths.Num()==12 &&
            Team.IsEmpty() && Find<AStaticMeshActor>(TEXT("NM_DeckGlass"))!=nullptr)) { Finish(); return; }
        Host->SetActorHiddenInGame(true);
        if(!Camera({-11409,398,644},{-11829,80,119},81)){Test.AddError(TEXT("Walkout camera")); Finish(); return;}
        for(int32 I=0;I<13;++I)
        {
            const int32 Model=I%3;
            TArray<int32> Weapons;
            if(Model==0) Weapons={Pistol};
            else if(Model==1) Weapons={Gun,Laser};
            else Weapons={I==5?Laser:Cannon};
            if(!Test.TestTrue(TEXT("Arm and deliver through workshop"),Assemble(Model,Weapons,I%2==1,false))) {Finish(); return;}
            Test.TestEqual(TEXT("Exclusive reservation"),Team[I].Berth,I<12?I:INDEX_NONE);
        }
        if(!Test.TestTrue(TEXT("Factory dispatch to A"),Assemble(1,{Gun,Gun},true,true))) {Finish();return;}
        if(bWalkoutListen) Mine->PublishSkills();
        Mine->StepFleet(.1f);
        if(!Test.TestTrue(TEXT("Only lead exits at rear gate"),Mine->Units.Num()==14 && Mine->Units[0].IsValid() &&
            Mine->Units[0]->GetActorLocation().Equals(Mine->FactoryGate(),1) && !Mine->Units[1].IsValid() &&
            !Mine->Units[2].IsValid())) {Finish();return;}
        WalkPrevious=Mine->FactoryGate();
        ++Step;
        return;
    }
    if(Team.Num()!=14 || Mine->Units.Num()!=14){Test.AddError(TEXT("Lost fleet members"));Finish();return;}
    if(Step==2)
    {
        for(int32 I=0;I<Team.Num();++I)
        {
            if(!Mine->Units[I].IsValid()) continue;
            auto* Bot=Mine->Units[I].Get();
            const FVector Point=Bot->GetActorLocation();
            const FVector Local=Frame.InverseTransformPosition(Point);
            if(!Observed.Contains(I))
            {
                if(!Test.TestTrue(TEXT("First visible at gate"),FVector::Dist(Point,Mine->FactoryGate())<110)) {Finish();return;}
                Observed.Add(I);
            }
            if(FMath::Abs(Local.Y)<12 && Local.X>-11800 && Local.X<-11200)
            {
                UnderGlass.Add(I);
                if(I==13 && Local.X<-11600) bDirectRear=true;
                if(I==13 && Local.X>-11400) bDirectFront=true;
            }
            for(int32 J=0;J<I;++J)
                if(Mine->Units[J].IsValid() && FVector::Dist(Point,Mine->Units[J]->GetActorLocation())<135)
                {Test.AddError(TEXT("Bay overlap"));Finish();return;}
            if(I==12 && Local.Z<-100) bLiftSeen=true;
        }
        if(!Mine->Units[0].IsValid()){Test.AddError(TEXT("Lead unit missing"));Finish();return;}
        const FVector Current=Mine->Units[0]->GetActorLocation();
        if(FVector::Distance(Current,WalkPrevious)>.1) ++WalkFrames;
        WalkPrevious=Current;
        if(!bCapturedWalk && UnderGlass.Contains(0) && Mine->Units[1].IsValid() && Team[0].BayDistance>515)
        {
            Test.TestTrue(TEXT("Moving across multiple frames"),WalkFrames>=4);
            Test.TestTrue(TEXT("01 Walkout JPEG"),Capture(TEXT("01_Walkout.jpg")));
            bCapturedWalk=true;
            const FVector Before=Current;
            if(!Test.TestTrue(TEXT("Restore walking pair and pending queue"),Reload() && Mine->Units[0].IsValid() &&
                Mine->Units[0]->GetActorLocation().Equals(Before,110) && Team[2].Bay==E::Queued)) {Finish();return;}
        }
        if(!bLineShot && Team[9].BayDistance>360 && Team[9].Bay==E::Parking)
        {
            Test.TestTrue(TEXT("Glass and occupied bays"),Capture(TEXT("GlassWalk.jpg")));
            bLineShot=true;
        }
        if(Team[13].Bay!=E::Field || Team[13].Distance<=0 || !Parked()) return;
        Test.TestTrue(TEXT("All units walked the glass aisle"),bCapturedWalk && Observed.Num()==14 &&
            UnderGlass.Num()==14 && bDirectRear && bDirectFront && Team[13].Route==0);
        Test.TestTrue(TEXT("Lift to reserve"),bLiftSeen && Team[12].Bay==E::Reserve && !Mine->Units[12].IsValid());
        if(!Test.TestTrue(TEXT("Reload twelve occupied bays, reserve and road"),Reload() && Parked() &&
            Team[12].Bay==E::Reserve && !Mine->Units[12].IsValid())){Finish();return;}
        for(int32 I=0;I<12;++I)
        {
            auto* Bot=Mine->Units[I].Get();
            const auto& B=Team[I];
            auto* Motion=Bot->GetMarsRobot();
            const auto* Health=Bot->FindComponentByClass<UJTSHealthComponent>();
            const float Expected=Mine->Models[B.Model].Hull.X*(B.bEnhanced?1.25f:1.f);
            Test.TestTrue(TEXT("Restored loadout and health"),Motion && Motion->MatchesFleet(B) && Motion->Combat &&
                Health && FMath::IsNearlyEqual(Expected,Health->GetMaxHealth()) && FMath::IsNearlyEqual(Expected,B.HP));
            const auto Parts=Bot->GetComponentsByTag(UStaticMeshComponent::StaticClass(),TEXT("FactoryWeapon"));
            Test.TestEqual(TEXT("Slot count"),Parts.Num(),B.Weapons.Num());
            Test.TestTrue(TEXT("Shoulder lights"),Bot->GetComponentsByTag(UStaticMeshComponent::StaticClass(),
                TEXT("FactoryEnhanced")).Num()==int32(B.bEnhanced));
            for(auto* Part:Parts)
            {
                auto* GunMesh=CastChecked<UStaticMeshComponent>(Part);
                const FName Joint=GunMesh->GetAttachSocketName();
                const bool Fits=B.Model==0 ? Joint==TEXT("J_Weapon_FrontGun") :
                    B.Model==1 ? (Joint==TEXT("J_Pitch") || Joint==TEXT("J_FixedLaser")) :
                    Joint==(B.Weapons[0]==Laser?TEXT("J_CrystalCannon"):TEXT("J_Pitch"));
                Test.TestTrue(TEXT("Bearing and muzzle"),Fits && GunMesh->GetStaticMesh() && GunMesh->DoesSocketExist(TEXT("Muzzle")));
                if(B.Model==1 && Parts.Num()==2)
                    Test.TestTrue(TEXT("Separate joints"),Joint!=CastChecked<UStaticMeshComponent>(Parts[0]==Part?Parts[1]:Parts[0])->GetAttachSocketName());
            }
        }
        if(!Camera({-11244,0,588},{-11515,0,97},119)){Test.AddError(TEXT("Glass camera"));Finish();return;}
        ++Step; After=Now+1.4; return;
    }
    if(Step==3)
    {
        Test.TestTrue(TEXT("02 Formation JPEG"),Capture(TEXT("02_Formation.jpg")));
        if(!Camera({-11255,47,309},{-11645,233,132},85)){Test.AddError(TEXT("Bay camera"));Finish();return;}
        ++Step; After=Now+1.4; return;
    }
    if(Step==4)
    {
        Test.TestTrue(TEXT("03 Detail JPEG"),Capture(TEXT("03_Loadouts.jpg")));
        for(int32 I=0;I<6;++I)
        {
            auto* Motion=Mine->Units[I]->GetMarsRobot();
            if(!Motion || !Motion->Combat){Test.AddError(TEXT("Missing friendly combat"));Finish();return;}
            const FVector Aim=Mine->Units[I]->GetActorLocation()+Mine->GetActorForwardVector()*500;
            float Damage=0,Penetration=0;
            int32 Pulses=0;
            for(int32 N=0;N<16;++N)
            {
                float Through=0;
                const float Hit=Motion->Combat->FireFleet(*Motion,.1f,10,Aim,Through);
                Damage+=Hit;
                Penetration+=Through;
                Pulses+=Hit>0;
            }
            if(I==0 || I==3) Test.TestTrue(TEXT("Pistol cadence and +25% damage"),Pulses==3 &&
                FMath::IsNearlyEqual(Damage,I==0?19.5f:24.375f,.01f));
            if(I==1) Test.TestTrue(TEXT("Machine gun plus independent laser pulses"),Pulses==16 &&
                FMath::IsNearlyEqual(Damage,((16*1.12f)+(7*3.f))*.625f,.02f));
            if(I==2) Test.TestTrue(TEXT("Rail penetration"),Pulses==1 && Penetration>0);
            if(I==5) Test.TestTrue(TEXT("Heavy laser pulse train"),Pulses==7 && Penetration==0);
        }
        Team[0].Target=1;
        ++Step; return;
    }
    if(Step>=10)
    {
        static const TCHAR* Names[]={TEXT("Light.jpg"),TEXT("Medium.jpg"),TEXT("Heavy.jpg")};
        Test.TestTrue(TEXT("Joint close-up"),Capture(Names[Step-10]));
        if(Step==10 && Camera({-15004,202,726},{-15200,364,603},45)) Step=11;
        else if(Step==11 && Camera({-14950,276,759},{-15200,158,652},51)) Step=12;
        else if(Step==12 && Camera({-12490,0,835},{-15200,0,617},33)) Step=7;
        else {Test.AddError(TEXT("Detail camera"));Finish();return;}
        After=Now+1;return;
    }
    if(Step>=6)
    {
        if(Step==6 || Step==7)
        {
            Test.TestTrue(TEXT("PIE evidence"),Capture(Step==6?TEXT("Arms.jpg"):TEXT("Factions.jpg")));
            if(Step==6)
            {
                if(!Camera({-15076,684,590},{-15200,570,565},46)){Test.AddError(TEXT("Light camera"));Finish();return;}
                Step=10; After=Now+1; return;
            }
            if(!bWalkoutListen){Finish();return;}
            ++Step;
        }
        UWorld* Peer=nullptr;
        for(const auto& C:GEngine->GetWorldContexts())
            if(C.WorldType==EWorldType::PIE && C.World() && C.World()->GetNetMode()==NM_Client) Peer=C.World();
        auto* Local=Cast<AJTSPlayerController>(World->GetFirstPlayerController());
        auto* Client=Peer ? Cast<AJTSPlayerController>(Peer->GetFirstPlayerController()) : nullptr;
        AJTSPlayerController* Remote=nullptr;
        for(auto It=World->GetPlayerControllerIterator();It;++It)
            if(It->Get() && !It->Get()->IsLocalController()) Remote=Cast<AJTSPlayerController>(It->Get());
        if(!Local || !Client || !Remote || !Client->GetPawn()) return;
        auto Notice=[](UWorld* W) -> UJTSNewIndicatorComponent*
        {
            for(TActorIterator<AJTSMineStation> It(W);It;++It)
                if(It->GetActorLabel()==TEXT("NM_Make1"))return It->FindComponentByClass<UJTSNewIndicatorComponent>();
            return nullptr;
        };
        auto* HostNotice=Notice(World);
        auto* GuestNotice=Notice(Peer);
        if(Step==8)
        {
            LocalCard=Mine->WorkshopKey(Light);
            RemoteCard=Mine->WorkshopKey(Arming);
            Test.TestTrue(TEXT("Both NEW initially"),HostNotice && GuestNotice && HostNotice->IsVisible() && GuestNotice->IsVisible());
            Local->ClientReadFacilityUpdate(Mine->WorkshopKey());
            Local->ClientReadFacilityUpdate(LocalCard);
            Remote->ClientReadFacilityUpdate(RemoteCard);
            ++Step; After=Now+1;return;
        }
        if(!Client->ReadFacilityUpdates.Contains(RemoteCard))return;
        Test.TestTrue(TEXT("NEW isolation"),HostNotice && GuestNotice && !HostNotice->IsVisible() && GuestNotice->IsVisible() &&
            !Client->ReadFacilityUpdates.Contains(Mine->WorkshopKey()) && Local->ReadFacilityUpdates.Contains(LocalCard) &&
            !Local->ReadFacilityUpdates.Contains(RemoteCard) && !Client->ReadFacilityUpdates.Contains(LocalCard));
        auto Verify=[&](UWorld* Side)
        {
            int32 Seen=0,Arms=0,Badges=0;
            for(TActorIterator<AJTSPlanetSurfaceCreature> It(Side);It;++It)
            {
                auto* Motion=It->GetMarsRobot();
                if(!Motion || !Motion->IsFleetUnit())continue;
                const FVector P=Frame.InverseTransformPosition(It->GetActorLocation());
                if(P.X< -12200 || P.X> -11000 || FMath::Abs(P.Y)>390 || FMath::Abs(P.Y)<240)continue;
                auto* Skin=It->FindComponentByClass<USkeletalMeshComponent>();
                if(!Skin || Skin->GetCustomPrimitiveData().Data.Num()==0 || Skin->GetCustomPrimitiveData().Data[0]!=1)continue;
                const auto Parts=It->GetComponentsByTag(UStaticMeshComponent::StaticClass(),TEXT("FactoryWeapon"));
                const int32 Id=Mine->Berths.IndexOfByPredicate([&](const FVector& B){return B.Equals(It->GetActorLocation(),2.);});
                const auto* Unit=Team.FindByPredicate([&](const auto& B){return B.Berth==Id && B.Bay==E::Parked;});
                if(!Unit || !Motion->MatchesFleet(*Unit) || Parts.Num()!=Unit->Weapons.Num())continue;
                auto VisibleBone=[Skin](FName Bone)
                {
                    return Skin->GetBoneIndex(Bone)!=INDEX_NONE &&
                        Skin->GetSocketTransform(Bone,RTS_Component).GetScale3D().Equals(FVector::OneVector,.01);
                };
                if(!VisibleBone(TEXT("J_HoverCore")) ||
                    (Motion->GetTier()==EJTSRobotTier::Heavy && !VisibleBone(TEXT("J_HeadHalo"))) ||
                    !It->GetComponentsByTag(UStaticMeshComponent::StaticClass(),TEXT("RobotCore")).IsEmpty())continue;
                ++Seen;
                Badges+=It->GetComponentsByTag(UStaticMeshComponent::StaticClass(),TEXT("FactoryEnhanced")).Num();
                for(auto* Part:Parts)
                {
                    auto* GunMesh=CastChecked<UStaticMeshComponent>(Part);
                    const FName Joint=GunMesh->GetAttachSocketName();
                    const auto& G=Mine->RobotProfile->Gait(Motion->GetTier());
                    const bool Second=Joint==TEXT("J_FixedLaser");
                    const auto& Bank=Second?G.SecondaryArm:G.PrimaryArm;
                    if(!Unit->Weapons.IsValidIndex(Second?1:0))continue;
                    const int32 K=Unit->Weapons[Second?1:0]-Pistol;
                    if(GunMesh->GetAttachParent()==Skin && Bank.IsValidIndex(K) && Bank[K]==GunMesh->GetStaticMesh() &&
                        GunMesh->GetComponentLocation().Equals(Skin->GetSocketLocation(Joint),.05) &&
                        GunMesh->GetComponentScale().Equals(G.RigTransform.GetScale3D(),.002) &&
                        GunMesh->DoesSocketExist(TEXT("Muzzle"))) ++Arms;
                }
            }
            Test.AddInfo(FString::Printf(TEXT("%s parked=%d arms=%d enhanced=%d"),Side==World?TEXT("Listen"):TEXT("Client"),Seen,Arms,Badges));
            return Seen==12 && Arms==16 && Badges==6;
        };
        const bool ServerOK=Verify(World),ClientOK=Verify(Peer);
        Test.TestTrue(TEXT("Replicated fleet hardware"),ServerOK && ClientOK);
        Test.AddInfo(FString::Printf(TEXT("H02 NEW visible: host=%d client=%d"),HostNotice && HostNotice->IsVisible(),GuestNotice && GuestNotice->IsVisible()));
        Test.AddInfo(FString::Printf(TEXT("NEW host=%d/%d client=%d/%d"),Local->ReadFacilityUpdates.Contains(LocalCard),
            Local->ReadFacilityUpdates.Contains(RemoteCard),Client->ReadFacilityUpdates.Contains(LocalCard),Client->ReadFacilityUpdates.Contains(RemoteCard)));
        Finish();return;
    }
    if(Team[12].Bay==E::Parking && Mine->Units[12].IsValid() &&
        Mine->Units[12]->GetActorLocation().Equals(Mine->FactoryGate(),110)) bRefillSeen=true;
    if(!Parked() || Team[12].Bay!=E::Parked) return;
    Test.TestTrue(TEXT("Dispatch frees the original physical pad for reserve"),bRefillSeen && Team[12].Berth==0 &&
        Team[0].Bay==E::Field && Team[0].Berth<0 && Team[0].Route==1);
    Test.TestTrue(TEXT("Persist reassigned bay"),Reload() && Team[12].Berth==0 && Parked());
    // Inspection row on the existing upper soil bed. Real profiles and replicated
    // settlement spawns, separate from the twelve live delivery reservations.
    for(int32 I=0;I<6;++I)
    {
        const int32 Model=I%3;
        const double Y=I<3 ? 570-Model*206 : -570+Model*206;
        const FVector P(-15200,Y,507);
        const auto Rot=Frame.GetRotation()*FRotator(0,I<3?-16:16,0).Quaternion();
        auto* Bot=Mine->SpawnRobot(Model,Frame.TransformPosition(P),Rot,I<3?&Team[Model]:nullptr);
        if(!Bot || !Bot->GetMarsRobot()){Test.AddError(TEXT("Inspection spawn"));Finish();return;}
        auto* Mark=Bot->FindComponentByClass<UMaterialBillboardComponent>();
        auto* Fade=Mark && Mark->Elements.Num() ? Mark->Elements[0].DistanceToOpacityCurve.Get() : nullptr;
        Test.TestTrue(TEXT("Distance fade and range"),Fade && Fade->GetFloatValue(1700)==0 &&
            Fade->GetFloatValue(1900)>.1f && Fade->GetFloatValue(1900)<.9f && Fade->GetFloatValue(2000)==1 &&
            FVector::Dist(P,FVector(-12490,0,835))>2500);
    }
    if(!Camera({-14680,393,747},{-15200,346,605},67)){Finish();return;}
    ++Step; After=Now+1.5;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSRobotWalkoutPIE,"JTS.Mars.Mine.RobotWalkoutPIE",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::ProductFilter)
bool FJTSRobotWalkoutPIE::RunTest(const FString&)
{
    auto Run=MakeShared<FJTSMineFlowTest>(*this,false);
    Run->bWalkout=true;
    if(!FParse::Value(FCommandLine::Get(),TEXT("ReclaimShots="),Run->ReviewDir))
        Run->ReviewDir=FPaths::ProjectSavedDir()/TEXT("Screenshots/RobotWalkoutPIE");
    IFileManager::Get().MakeDirectory(*Run->ReviewDir,true);
    FAutomationTestFramework::Get().EnqueueLatentCommand(Run);
    return true;
}
