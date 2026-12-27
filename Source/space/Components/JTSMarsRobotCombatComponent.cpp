#include "space/Components/JTSMarsRobotCombatComponent.h"

#include "Engine/World.h"
#include "space/Core/JTSWorkshop.h"
#include "EngineUtils.h"
#include "space/Planets/Mars/JTSMineSettlement.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Components/JTSMarsRobotMuzzle.h"
#include "space/Components/JTSMarsRobotMotionComponent.h"
#include "space/Components/JTSPlanetSurfaceSteeringComponent.h"
#include "space/Interaction/InteractionComponent.h"
#include "space/Player/JTSCharacter.h"
#include "space/World/Facility/JTSInteriorZone.h"
#include "space/World/JTSPlanetAnchor.h"

using ERobotAttack = EJTSRobotAction;

UJTSRobotImpactShake::UJTSRobotImpactShake(const FObjectInitializer& Init):Super(Init)
{
    SetRootShakePattern(CreateDefaultSubobject<UJTSRobotImpactPattern>(TEXT("Impact")));
}

void UJTSRobotImpactPattern::GetShakePatternInfoImpl(FCameraShakeInfo& Out) const
{
    Out.Duration=FCameraShakeDuration(.36f);
}

void UJTSRobotImpactPattern::UpdateShakePatternImpl(const FCameraShakePatternUpdateParams& Params,FCameraShakePatternUpdateResult& Out)
{
    Time+=Params.DeltaTime;
    const float Strength=FMath::Max(0.f,1-Time/.36f);
    Out.Rotation.Pitch=1.8f*Strength*FMath::Sin(Time*82);
    Out.Rotation.Roll=Strength*FMath::Sin(Time*65);
}

UJTSMarsRobotCombatComponent::UJTSMarsRobotCombatComponent()
{
    PrimaryComponentTick.bCanEverTick=false;
}

float UJTSMarsRobotCombatComponent::FireFleet(UJTSMarsRobotMotionComponent& Motion,float Dt,float Power,
    const FVector& Aim,float& ThroughDamage,bool bDuel)
{
    ThroughDamage=0;
    const auto& Loadout=Motion.Setup;
    if(!GetOwner()->HasAuthority() || !Loadout.bFleet || Dt<=0) return 0;
    const int32 Count=FMath::Min(Loadout.Weapons.Num(),2);
    float PrimaryDamage=0;
    const FVector Local=GetOwner()->GetActorTransform().InverseTransformPosition(Aim);
    const float Now=Motion.Clock();
    auto& S=Motion.State;
    const auto& P=Loadout.Config();
    const bool Blade=Loadout.Tier==EJTSRobotTier::Medium && Loadout.Weapons.Contains(JTSShop::Laser);
    const bool Hammer=Loadout.Tier==EJTSRobotTier::Heavy && Loadout.Weapons.Contains(JTSShop::Cannon);
    if(bDuel && (Blade || Hammer))
    {
        S.Aim=Local;
        const float Range=Local.Size2D();
        const float Age=Now-S.Started;
        const auto Strike=P.Strike(S.Action);
        const bool Aligned=Local.X>Range*.65f && FMath::Abs(Local.Z)<230;
        if(Strike.Active>0 && LastAge<Strike.Windup+Strike.Active && Age>=Strike.Windup)
        {
            const float Reach=Blade?P.SweepRange:S.Action==ERobotAttack::Kick?P.KickRange+70:
                S.Action==ERobotAttack::Slam?P.SlamRange:P.HammerSwingRange;
            if(Aligned && Range<=Reach)
            {
                PrimaryDamage+=Power*(Loadout.bEnhanced?1.25f:1.f)*Strike.Duration()*1.18f/FMath::Max(1,Count);
                LastAge=Strike.Windup+Strike.Active;
            }
        }
        LastAge=FMath::Max(LastAge,Age);
        if(S.Decide(P,Loadout.Tier,Now,Aligned?Range:BIG_NUMBER,false,false,Local.Y>0,0))
        {
            LastAge=0;
            S.StrikeYaw=FMath::RoundToInt(Local.Rotation().Yaw);
            GetOwner()->ForceNetUpdate();
        }
    }
    else RelaxFleet(Motion);
    for(int32 Slot=0;Slot<Count;++Slot)
    {
        const int32 Kind=Loadout.Weapons[Slot];
        if((S.bHammer || S.bBlade || S.Action!=ERobotAttack::Ranged) &&
            (Hammer || (Blade && Slot==Loadout.Weapons.IndexOfByKey(JTSShop::Laser))))continue;
        // Preserve the chassis power budget across both medium hardpoints.
        float Period=.65f, Scale=1.f;
        switch(Kind)
        {
        case JTSShop::Gun: Period=.10f; Scale=1.12f; break;
        case JTSShop::Laser: Period=.25f; Scale=1.20f; break;
        case JTSShop::Cannon: Period=1.6f; Scale=1.35f; break;
        case JTSShop::Pistol: break;
        default: continue;
        }
        Reload[Slot]-=Dt;
        if(Reload[Slot]>=-UE_KINDA_SMALL_NUMBER) continue;
        const int32 Shots=FMath::CeilToInt((-Reload[Slot]-UE_KINDA_SMALL_NUMBER)/Period);
        Reload[Slot]+=Period*Shots;
        const float Amount=Power*(Loadout.bEnhanced?1.25f:1.f)*Scale*Period*Shots/Count;
        PrimaryDamage+=Amount;
        const bool Pierces=Kind==JTSShop::Cannon;
        if(Pierces) ThroughDamage+=Amount*.75f;
        Motion.FleetShot(Slot,Pierces?Local+Local.GetSafeNormal()*600:Local);
    }
    return PrimaryDamage;
}

void UJTSMarsRobotCombatComponent::RelaxFleet(UJTSMarsRobotMotionComponent& Motion)
{
    if(!Motion.Setup.bFleet || !GetOwner()->HasAuthority())return;
    auto& S=Motion.State;
    S.Aim=FVector::ZeroVector;
    if(S.Action==ERobotAttack::Ranged && !S.bBlade && !S.bHammer)return;
    if(S.Decide(Motion.Setup.Config(),Motion.Setup.Tier,Motion.Clock(),BIG_NUMBER*.5f,false,false,0,0))
    {
        LastAge=0;
        GetOwner()->ForceNetUpdate();
    }
}

void UJTSMarsRobotCombatComponent::SetDefence(AJTSMineSettlement& OwnerMine,int32 SectorIndex,TConstArrayView<AActor*> Robots)
{
    Mine=&OwnerMine;
    Sector=SectorIndex;
    for(auto* Robot:Robots)Opponents.Add(Robot);
}

bool UJTSMarsRobotCombatComponent::InSightZone(const AActor* Actor) const
{
    return Sector<0 || !Mine.IsValid() || Mine->WithinSector(Sector,Actor->GetActorLocation());
}

static FVector RobotAimPoint(AActor* Actor)
{
    if(auto* Motion=Actor->FindComponentByClass<UJTSMarsRobotMotionComponent>())
        if(Motion->IsFleetUnit())return Actor->GetActorLocation()+Actor->GetActorUpVector()*65;
    return Actor->GetActorLocation();
}

void UJTSMarsRobotCombatComponent::Orders(const FVector& Anchor,const TArray<AJTSCharacter*>& Players)
{
    if (!GetOwner()->HasAuthority()) return;
    Opponents.Reset();
    Home=Anchor;
    bHasOrders=true;
    Candidates.Reset();
    for (AJTSCharacter* Player:Players) Candidates.Add(Player);
}

void UJTSMarsRobotCombatComponent::SetRoute(TArray<FVector> Points,const FVector& Facing,bool bRestored)
{
    if (!GetOwner()->HasAuthority() || Points.IsEmpty()) return;
    Route=MoveTemp(Points);
    Waypoint=bRestored ? Route.Num()-1 : FMath::Min(1,Route.Num()-1);
    StationFacing=Facing.GetSafeNormal();
    Home=Route[Waypoint];
    bHasOrders=true;
}

bool UJTSMarsRobotCombatComponent::Clear(const FVector& Start,AActor* Player) const
{
    FCollisionQueryParams Params(SCENE_QUERY_STAT(MarsRobotVisibility),false,GetOwner());
    Params.AddIgnoredActor(Player);
    return !GetWorld()->LineTraceTestByChannel(Start,RobotAimPoint(Player),ECC_Visibility,Params);
}

void UJTSMarsRobotCombatComponent::Steer(const FJTSRobotSetup& Setup,const FVector& Direction,const FVector& Facing,float Dt)
{
    AActor* Bot=GetOwner();
    auto* Steering=Bot->FindComponentByClass<UJTSPlanetSurfaceSteeringComponent>();
    const FVector Start=Bot->GetActorLocation();
    FVector Point=Start;
    const auto& G=Setup.Config().Gait(Setup.Tier);
    const FVector Normal=AJTSInteriorZone::GetGameplayUp(*Setup.Planet,Start);
    const FVector Velocity=FVector::VectorPlaneProject(Bot->GetVelocity(),Normal);
    if (Steering && !bCommitted && (!Direction.IsNearlyZero() || !Velocity.IsNearlyZero()))
    {
        const float Accel=G.TravelSpeed()/FMath::Max(.05f,G.AccelerationTime);
        const float Brake=Accel*1.65f;
        float Speed=G.TravelSpeed();
        const float Remaining=FVector::VectorPlaneProject(Home-Start,Normal).Size();
        if (!Target.IsValid()) Speed=FMath::Min(Speed,FMath::Sqrt(2.f*Brake*Remaining));
        FJTSPlanetSurfaceHit Ahead;
        const FVector Up=AJTSInteriorZone::GetGameplayUp(*Setup.Planet,Point);
        if (Setup.Tier!=EJTSRobotTier::Light &&
            AJTSInteriorZone::ProjectGameplayGround(Setup.Planet,Point+Direction.GetSafeNormal()*Setup.Config().TreadDepth,Ahead))
        {
            const double Rise=(Ahead.ImpactPoint-Point).Dot(Up);
            if (FMath::Abs(Rise)>4)
            {
                // Match body travel to the available tread contacts. The rear pair
                // takes shorter downhill steps and remains planted between them.
                const bool bHeavy=Setup.Tier==EJTSRobotTier::Heavy;
                const double Steps=bHeavy ? (Rise<0 ? 2. : 3.) : 2.;
                Speed=FMath::Min(Speed,float(Steps*Setup.Config().TreadDepth*G.Cadence.X));
            }
        }
        // Use measured velocity so an obstruction also cancels stored momentum.
        const FVector Goal=Direction.GetSafeNormal()*Speed;
        const FVector Drive=FMath::VInterpConstantTo(Velocity,Goal,Dt,Velocity.Dot(Goal-Velocity)<0 ? Brake : Accel);
        Speed=Drive.Size();
        if (!Target.IsValid()) Speed=FMath::Min(Speed,Remaining/Dt);
        if (Drive.IsNearlyZero() || Drive.Dot(Velocity)<=0) Steering->ResetHeading();
        // Bound travel even through a long server frame. Probe checks every intervening tread.
        const int32 Count=FMath::Clamp(FMath::CeilToInt(Speed*Dt/20),1,16);
        for (int32 Step=0;Step<Count;++Step)
        {
            FVector Next,Heading;
            if (!Steering->Advance(Setup.Planet,Point,Drive,Speed,Dt/Count,Next,Heading)) break;
            if (Target.IsValid() && (Next-Home).Size()>Setup.Config().Leash &&
                (Next-Home).SizeSquared()>(Point-Home).SizeSquared()) break;
            Point=Next;
        }
    }
    else if (Steering) Steering->ResetHeading();

    const FVector Up=AJTSInteriorZone::GetGameplayUp(*Setup.Planet,Point);
    const FVector Current=FVector::VectorPlaneProject(Bot->GetActorForwardVector(),Up).GetSafeNormal();
    const FVector GoalFacing=FVector::VectorPlaneProject(Facing,Up).GetSafeNormal(UE_SMALL_NUMBER,Current);
    const double Yaw=FMath::RadiansToDegrees(FMath::Atan2(Up.Dot(Current.Cross(GoalFacing)),Current.Dot(GoalFacing)));
    const double Limit=G.TurnDegreesPerSecond*Dt;
    const FVector Forward=Current.RotateAngleAxis(FMath::Clamp(Yaw,-Limit,Limit),Up);
    Bot->SetActorLocationAndRotation(Point,FRotationMatrix::MakeFromZX(Up,Forward).ToQuat());
    Bot->GetRootComponent()->ComponentVelocity=(Point-Start)/Dt;
}

void UJTSMarsRobotCombatComponent::Hit(UJTSMarsRobotMotionComponent& Motion,float PreviousAge,float Age)
{
    const auto& S=Motion.State;
    const auto& P=Motion.Setup.Config();
    const auto Strike=P.Strike(S.Action);
    if (Strike.Active<=0 || Age<Strike.Windup || PreviousAge>=Strike.Windup+Strike.Active) return;
    const FVector Origin=GetOwner()->GetActorLocation(), Up=GetOwner()->GetActorUpVector();
    const bool bSlam=S.Action==ERobotAttack::Slam;
    const bool bBlade=S.Action==ERobotAttack::Sweep || S.Action==ERobotAttack::Reverse;
    const bool bSwing=S.Action==ERobotAttack::HammerSwing;
    const auto SweepAngle=[&](float T)
    {
        const float Alpha=FMath::Clamp((T-Strike.Windup)/Strike.Active,0.f,1.f);
        return (JTSRobot::SweepProgress(Alpha)-.5f)*(bSwing ? P.HammerDegrees : P.SweepDegrees)*(S.Action==ERobotAttack::Reverse ? -1 : 1);
    };
    TArray<AActor*,TInlineAllocator<8>> Victims;
    for (auto& Weak:Candidates)
        if (auto* C=Weak.Get(); C && !C->IsBoarded() && !C->GetHealthComponent()->IsDead()
            && C->GetGameplayPlanet()==Motion.Setup.Planet) Victims.Add(C);
    if (Mine.IsValid())
        for (AJTSMineStation* W:Mine->Stations)
            if (W && Mine->IsEscorted(*W)) Victims.Add(W);
    if(Mine.IsValid())
        for(auto& Unit:Opponents)
            if(Unit.IsValid() && Mine->IsFieldTarget(Unit.Get())) Victims.Add(Unit.Get());
    for (auto* Victim:Victims)
    {
        if (Struck.Contains(Victim) || !InSightZone(Victim)) continue;
        const FVector Delta=RobotAimPoint(Victim)-(bSlam ? Impact : Origin);
        const FVector Flat=FVector::VectorPlaneProject(Delta,Up);
        const double D=Flat.Size();
        if (FMath::Abs(Delta.Dot(Up)-88)>160) continue;
        const float Yaw=FMath::RadiansToDegrees(FMath::Atan2(Flat.Dot(Up.Cross(Locked)),Flat.Dot(Locked)));
        if (bSlam)
        {
            const float Radius=JTSRobot::ShockReach(P,Age);
            if (Radius<=0 || D>Radius) continue;
        }
        else if (bBlade || bSwing)
        {
            if (bSwing ? D<P.HammerSwingMin || D>P.HammerSwingRange : D>P.SweepRange) continue;
            if (!JTSRobot::InSweep(Yaw,SweepAngle(PreviousAge),SweepAngle(Age),12)) continue;
        }
        else if (D>(S.Action==ERobotAttack::Poke ? P.PokeRange : P.KickRange+70) || FMath::Abs(Yaw)>32) continue;
        if (!Clear(Origin+Up*P.Gait(Motion.Setup.Tier).HitExtent.Z,Victim)) continue;
        Struck.Add(Victim);
        if (auto* W=Cast<AJTSMineStation>(Victim))
        {
            Mine->HitEscort(*W,Strike.Damage);
            continue;
        }
        auto* Player=Cast<AJTSCharacter>(Victim);
        if(!Player)
        {
            if(Mine.IsValid())Mine->HitFleet(Victim,Strike.Damage);
            continue;
        }
        if (Player->GetHealthComponent()->IsInvulnerable()) continue;
        if (bBlade)
            if (auto* Interaction=Player->FindComponentByClass<UInteractionComponent>()) Interaction->InterruptAuthoritativeHold();
        if (bSlam)
            if (auto* PC=Cast<APlayerController>(Player->GetController()))
                PC->ClientStartCameraShake(P.ImpactShake ? P.ImpactShake.Get() : UJTSRobotImpactShake::StaticClass(),
                    FMath::Clamp(1.f-float(D)/FMath::Max(P.ShockRadius,1.f),.25f,1.f));
        Player->GetHealthComponent()->ApplyDamage(Strike.Damage,nullptr,GetOwner());
        if (Strike.KnockbackCm>0 && !Player->GetHealthComponent()->IsDead())
        {
            const FVector Vertical=AJTSInteriorZone::GetGameplayUp(*Motion.Setup.Planet,Player->GetActorLocation());
            const FVector Away=bSwing ? Up.Cross(Flat) : Flat;
            Player->LaunchCharacter(JTSRobot::Launch(Away,Vertical,Player->GetCharacterMovement()->GetGravityZ(),Strike.KnockbackCm),true,true);
        }
    }
}

void UJTSMarsRobotCombatComponent::Simulate(UJTSMarsRobotMotionComponent& Motion,float Now,float Dt)
{
    AActor* Bot=GetOwner();
    if (!Bot->HasAuthority() || !bHasOrders || Dt<=0) return;
    auto& S=Motion.State;
    const auto& Setup=Motion.Setup;
    const auto& P=Setup.Config();
    const auto& G=P.Gait(Setup.Tier);
    const FVector Origin=Bot->GetActorLocation();
    const FVector Up=AJTSInteriorZone::GetGameplayUp(*Setup.Planet,Origin);
    if (HasRoute())
    {
        while (Waypoint+1<Route.Num() && FVector::VectorPlaneProject(Home-Origin,Up).SizeSquared()<=FMath::Square(45.))
            Home=Route[++Waypoint];
        if (Now>=NextPlayerRefresh)
        {
            NextPlayerRefresh=Now+.2f;
            Candidates.Reset();
            for (auto It=GetWorld()->GetPlayerControllerIterator();It;++It)
                if (auto* Player=Cast<AJTSCharacter>(It->Get() ? It->Get()->GetPawn() : nullptr))
                    Candidates.Add(Player);
        }
    }
    const FVector Eye=Origin+Up*G.HitExtent.Z;
    const FVector Forward=Bot->GetActorForwardVector();
    const bool bLight=Setup.Tier==EJTSRobotTier::Light;
    const bool bMedium=Setup.Tier==EJTSRobotTier::Medium;
    Target.Reset();
    // A leash bounds movement, never add it to acquisition range.
    const float Limit=HasRoute()?G.Range: FMath::Min(G.Range,bLight?1050.f:bMedium?1250.f:1450.f);
    float Best=Limit;
    for (auto& Weak:Candidates)
    {
        auto* Player=Weak.Get();
        if (!Player || Player->IsBoarded() || Player->GetHealthComponent()->IsDead() || Player->GetGameplayPlanet()!=Setup.Planet) continue;
        const float Range=FVector::Dist(Eye,Player->GetActorLocation());
        if (Range>=Best || (Player->GetActorLocation()-Home).Size()>(HasRoute()?P.Leash+G.Range:Limit) || !InSightZone(Player) || !Clear(Eye,Player)) continue;
        Best=Range;
        Target=Player;
    }
    // Both patrols and stationary guards see escorts through the same sight test as players.
    if (!Mine.IsValid() && Now>=NextMineSearch)
    {
        NextMineSearch=Now+2;
        for (TActorIterator<AJTSMineSettlement> It(GetWorld());It;++It)
            if (It->Planet==Setup.Planet) {Mine=*It;break;}
    }
    if (Mine.IsValid())
    {
        for(auto& Weak:Opponents)
        {
            auto* Unit=Weak.Get();
            if(!Unit || !Mine->IsFieldTarget(Unit))continue;
            const float Range=FVector::Dist(Eye,RobotAimPoint(Unit));
            if(Range>=Best || FVector::Dist(Home,Unit->GetActorLocation())>Limit ||
                !InSightZone(Unit) || !Clear(Eye,Unit))continue;
            Target=Unit;
            Best=Range;
        }
        float Closest=Best;
        for (AJTSMineStation* W:Mine->Stations)
        {
            if (!W || !Mine->IsEscorted(*W)) continue;
            const float Range=FVector::Dist(Eye,W->GetActorLocation());
            if (Range>=Closest || (W->GetActorLocation()-Home).Size()>(HasRoute()?P.Leash+G.Range:Limit) || !InSightZone(W) || !Clear(Eye,W)) continue;
            Target=W;
            Closest=Best=Range;
        }
    }
    auto* Enemy=Target.Get();
    const auto Damage=[&](float Amount)
    {
        if(auto* Player=Cast<AJTSCharacter>(Enemy)) Player->GetHealthComponent()->ApplyDamage(Amount,nullptr,Bot);
        else if(auto* W=Cast<AJTSMineStation>(Enemy); W && Mine.IsValid()) Mine->HitEscort(*W,Amount);
        else if(Mine.IsValid()) Mine->HitFleet(Enemy,Amount);
    };
    const FVector Delta=Enemy ? RobotAimPoint(Enemy)-Origin : FVector::ZeroVector;
    const FVector Flat=FVector::VectorPlaneProject(Delta,Up);
    const FVector Dir=Flat.GetSafeNormal(UE_SMALL_NUMBER,Forward);
    const FVector Lateral=Up.Cross(Dir);
    const float Distance=Enemy && FMath::Abs(Delta.Dot(Up)-88)<160 ? Flat.Size() : BIG_NUMBER;
    const float Front=Dir.Dot(Forward);
    const uint8 Leg=(Front<0 && !bLight ? 2 : 0)+(Dir.Dot(Bot->GetActorRightVector())>0 ? 1 : 0);
    const bool bBlind=Distance<P.KickRange+70 && (Front<.35 || Delta.Dot(Up)<G.HitExtent.Z*.65);
    const bool bBlocked=bLight && Distance<P.PokeRange && Now>=EscapeUntil &&
        GetWorld()->LineTraceTestByChannel(Eye,Eye-Dir*180,ECC_Visibility,FCollisionQueryParams(SCENE_QUERY_STAT(RobotRear),false,Bot));

    // Test the entire crossed active interval, even when a hitch skips both boundaries.
    const float Age=Now-S.Started;
    Hit(Motion,LastAge,Age);
    LastAge=Age;
    const auto Previous=S.Action;
    // Face a frontal strike before locking its arc. A blind-side kick uses the nearest leg.
    const bool bCanWind=Front>=FMath::Cos(FMath::DegreesToRadians(FMath::Min(179.f,G.TurnDegreesPerSecond*P.Sweep.Windup)));
    const bool bAlign=Enemy && Front<.985f && ((bMedium && !bCanWind && Distance<P.SweepRange && S.CanMove()) ||
        (bLight && bBlocked && S.CanMove()) || (S.bHammer && S.CanMove() && !bBlind && Distance>=P.KickRange));
    if (!bAlign && S.Decide(P,Setup.Tier,Now,Distance,bBlocked,bBlind,Leg,Enemy ? Enemy->GetVelocity().Dot(Lateral) : 0.f))
    {
        if (Previous==ERobotAttack::Poke) {EscapeUntil=Now+.55f; Side=-Side;}
        LastAge=0;
        Struck.Reset();
        if (S.Action!=ERobotAttack::Reverse)
        {
            Locked=S.Action==ERobotAttack::Kick || S.Action==ERobotAttack::Poke || S.Action==ERobotAttack::Sweep ? Dir : Forward;
            S.StrikeYaw=FMath::RoundToInt(Bot->GetActorQuat().UnrotateVector(Dir).Rotation().Yaw);
            Impact=Bot->GetActorTransform().TransformPosition(JTSRobot::ImpactOffset(G));
        }
        Bot->ForceNetUpdate();
    }
    bCommitted=!S.CanMove();
    FVector Direction=FVector::ZeroVector;
    FVector Facing=Bot->GetActorForwardVector();
    if (S.Action==ERobotAttack::DrawHammer && Enemy && !bBlind) Facing=Dir;
    if (S.Action==ERobotAttack::Sweep) Facing=Locked;
    if (!bCommitted)
    {
        if (!Enemy)
        {
            Direction=FVector::VectorPlaneProject(Home-Origin,Up);
            if (Direction.Size()<4)
            {
                Direction=FVector::ZeroVector;
                if (HasRoute()) Facing=StationFacing;
            }
            else Facing=Direction;
        }
        else
        {
            // Retain the pre-attack facing for rear-leg selection during the short melee pause.
            const float Approach=bMedium ? P.SweepRange : S.HammerApproachRange(P,Now);
            if (bAlign || !S.bHammer || Distance>Approach) Facing=Dir;
            if (bAlign && bBlocked) Direction=FVector::ZeroVector;
            else if (bLight && Now<EscapeUntil) Direction=Lateral*Side;
            else if (bLight && S.bRetreat) Direction=-Dir+Lateral*(Side*.55);
            else if (bLight && Distance>1400) Direction=Dir;
            else if (bLight && Distance>=P.RetreatEnd) Direction=Lateral*(Side*.45)-Dir*FMath::Clamp((1200-Distance)/200,-1.f,1.f);
            else if (!bLight && Distance>Approach) Direction=Dir;
            // Short lateral breaks against an aimed gun. Ground probes and the leash still apply.
            if(!bAlign && !S.bHammer && Distance>Approach+100 && Distance<Limit && Enemy->GetActorForwardVector().Dot(-Dir)>.82)
            {
                const float Cycle=FMath::Fmod(Now+.17f*(Bot->GetUniqueID()%17),3.2f);
                if(Cycle<.38f || (Cycle>1.6f && Cycle<1.98f))
                    Direction=Direction*.36+Lateral*(Cycle<1.f?1.:-1.);
            }
        }
    }
    Steer(Setup,Direction,Facing,Dt);
    if (S.Action==ERobotAttack::Sweep)
        S.StrikeYaw=FMath::RoundToInt(Bot->GetActorQuat().UnrotateVector(Locked).Rotation().Yaw);

    const bool bCanFire=Enemy && !S.bHammer && Best<=G.Range && (bLight || bMedium || Front>.98f);
    S.bLaser=bCanFire && G.LaserDPS>0 && (bMedium || !bCommitted);
    if (Enemy) S.Aim=Bot->GetActorTransform().InverseTransformPosition(RobotAimPoint(Enemy));
    else S.Aim=FVector::ZeroVector;
    auto Muzzle=[&](bool bLaser,int32 Rail=0)
    {
        return Bot->GetActorTransform().TransformPosition(JTSRobot::Muzzle(Setup,Motion.Tilt,Motion.Lift,S.Aim,bLaser,Rail));
    };
    if (S.bLaser)
    {
        const FVector Start=Muzzle(true);
        S.bLaser=Clear(Start,Enemy);
        if (S.bLaser)
        {
            LaserClock+=Dt;
            if (LaserClock>=.1f)
            {
                Damage(G.LaserDPS*LaserClock);
                LaserClock=0;
            }
        }
    }
    if (!S.bLaser) LaserClock=0;
    if (bCanFire && (bLight || Front>.98f) && !bCommitted && !S.bBlade && Now>=NextShot)
    {
        NextShot=Now+FMath::Max(.05f,G.ShotInterval);
        const int32 Barrels=Setup.Tier==EJTSRobotTier::Heavy ? 2 : 1;
        bool bFired=false;
        for (int32 I=0;I<Barrels;++I)
        {
            const FVector Start=Muzzle(false,I);
            if (!Clear(Start,Enemy)) continue;
            bFired=true;
            Damage(G.ShotDamage);
        }
        if (bFired) Motion.Shot(S.Aim);
    }
}
