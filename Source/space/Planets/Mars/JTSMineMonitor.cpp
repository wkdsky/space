#include "space/Planets/Mars/JTSMineTerminal.h"
#include "space/Planets/Mars/JTSMineSettlement.h"
#include "space/Components/JTSMarsRobotTypes.h"
#include "Components/MaterialBillboardComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "EngineUtils.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "GameFramework/PlayerController.h"

void AJTSMineTerminal::ZoomAt(FVector2D Cursor,float Wheel)
{
    const float Next=FMath::Clamp(Magnification*FMath::Pow(1.45f,Wheel),1.f,10.f);
    // Preserve the world point under the cursor while changing the projection.
    LensOffset=(LensOffset+Cursor)*(Next/Magnification)-Cursor;
    Magnification=Next;
    const double Span=Next-1.;
    LensOffset.X=FMath::Clamp(LensOffset.X,-Span,Span);
    LensOffset.Y=FMath::Clamp(LensOffset.Y,-Span,Span);
}

void AJTSMineTerminal::RefreshFeed(AJTSMineSettlement& Mine,APlayerController& PC)
{
    const auto Frame=Mine.GetActorTransform();
    auto HideFootBadges=[&](AActor* Body)
    {
        TInlineComponentArray<UMaterialBillboardComponent*> Badges(Body);
        for(auto* Badge:Badges)
            if(!PC.HiddenPrimitiveComponents.Contains(Badge))
            {
                PC.HiddenPrimitiveComponents.Add(Badge);
                HiddenBadges.Add(Badge);
            }
    };
    // The breach squad outside D1 uses the same screen-sized badges as the
    // sentries but is not on the settlement roster. Leave its bodies visible.
    if(Contacts.IsEmpty())
        for(TActorIterator<AJTSPlanetSurfaceCreature> It(GetWorld());It;++It)
            if(It->GetMarsRobot())HideFootBadges(*It);
    for(auto& Pair:Contacts)Pair.Value.Current=false;
    auto Update=[&](int32 Guard,int32 Unit,int32 Wave,int32 Tier,AActor* Body,FVector Goal)
    {
        if(Tier<0 || Tier>2)return;
        auto& C=Contacts.FindOrAdd(FIntVector(Guard,Unit,Wave));
        const bool New=C.Point.IsZero() || C.Tier!=Tier || FVector::DistSquared(Goal,C.Goal)>FMath::Square(450.);
        C.Current=true;
        C.Guard=Guard;
        C.Wave=Wave;
        C.Unit=Unit;
        C.Tier=Tier;
        C.Body=Body;
        if(New || Body)C.Point=Body?Body->GetActorLocation():Goal;
        if(!Goal.Equals(C.Goal,.1))C.Remaining=New || Body?0.f:.2f;
        C.Goal=Goal;
        if(Body)
        {
            if(C.StandIn.IsValid())C.StandIn->DestroyComponent();
            C.StandIn.Reset();
            // Suppress only the distant tier billboard for this observer. The combat
            // actor, articulated limbs, tracers and impacts stay in the main view.
            HideFootBadges(Body);
            return;
        }
        if(!Mine.RobotProfile)return;
        const auto& Gait=Mine.RobotProfile->Gait(static_cast<EJTSRobotTier>(Tier));
        if(!Gait.Rig)return;
        if(C.StandIn.IsValid() && C.StandIn->GetSkeletalMeshAsset()!=Gait.Rig)
        {
            C.StandIn->DestroyComponent();
            C.StandIn.Reset();
        }
        if(C.StandIn.IsValid() && !New)return;
        // Reuse the authored robot in reference pose without creating an AI, collision
        // or an animation tick. These local meshes die with the command session.
        if(!C.StandIn.IsValid())
        {
            auto* Mesh=NewObject<USkeletalMeshComponent>(this);
            Mesh->SetOnlyOwnerSee(true);
            Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Mesh->SetCanEverAffectNavigation(false);
            Mesh->SetCastShadow(false);
            Mesh->SetRenderStatic(true);
            Mesh->SetSkeletalMeshAsset(Gait.Rig);
            Mesh->SetCustomPrimitiveDataFloat(0,Unit>=0?1.f:0.f);
            Mesh->RegisterComponent();
            Mesh->SetComponentTickEnabled(false);
            C.StandIn=Mesh;
        }
        FVector Facing=Mine.GetActorForwardVector();
        if(Mine.Guards.IsValidIndex(Guard))
        {
            const auto& Post=Mine.Guards[Guard];
            if(Mine.Sectors.IsValidIndex(Post.Sector))
                Facing=(Post.Point-Mine.Sectors[Post.Sector].Center).GetSafeNormal(UE_SMALL_NUMBER,Facing);
        }
        const auto Pose=FRotationMatrix::MakeFromZX(Mine.GetActorUpVector(),Facing).ToQuat();
        C.StandIn->SetWorldTransform(Gait.RigTransform*FTransform(Pose,Goal));
    };
    for(const auto& T:Tracks)
    {
        if(T.Guard>=0 && (!GuardAlive.IsValidIndex(T.Guard) || !GuardAlive[T.Guard]))continue;
        Update(T.Guard,T.Unit,T.Wave,T.Tier,IsValid(T.Body)?T.Body.Get():nullptr,Frame.TransformPosition(T.Local));
    }
    for(int32 I=0;I<Mine.Guards.Num();++I)
    {
        if(!GuardAlive.IsValidIndex(I) || !GuardAlive[I])continue;
        const auto* Found=Contacts.Find(FIntVector(I,-1,-1));
        if(!Found || !Found->Current)Update(I,-1,-1,Mine.Guards[I].Model,nullptr,Mine.Guards[I].Point);
    }
    for(auto It=Contacts.CreateIterator();It;++It)
    {
        if(It.Value().Current)continue;
        if(auto* Mesh=It.Value().StandIn.Get())Mesh->DestroyComponent();
        It.RemoveCurrent();
    }
    HiddenBadges.RemoveAll([](const auto& Badge){return !Badge.IsValid();});
}

void AJTSMineTerminal::MoveFeed(const AJTSMineSettlement& Mine,float Dt)
{
    for(auto& Pair:Contacts)
    {
        auto& C=Pair.Value;
        if(auto* Body=C.Body.Get())
        {
            C.Point=Body->GetActorLocation();
            continue;
        }
        if(C.Remaining<=0 || !Mine.RobotProfile)continue;
        const FVector Delta=C.Goal-C.Point;
        C.Point+=Delta*FMath::Min(1.f,Dt/C.Remaining);
        C.Remaining-=Dt;
        if(auto* Mesh=C.StandIn.Get())
        {
            const auto& Gait=Mine.RobotProfile->Gait(static_cast<EJTSRobotTier>(C.Tier));
            const auto Pose=FRotationMatrix::MakeFromZX(Mine.GetActorUpVector(),Delta).ToQuat();
            Mesh->SetWorldTransform(Gait.RigTransform*FTransform(Pose,C.Point));
        }
    }
}
