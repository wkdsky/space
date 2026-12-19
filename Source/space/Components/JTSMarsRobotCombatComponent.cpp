#include "space/Components/JTSMarsRobotCombatComponent.h"

#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "space/Components/JTSHealthComponent.h"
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

void UJTSMarsRobotCombatComponent::Orders(const FVector& Anchor,const TArray<AJTSCharacter*>& Players)
{
    if (!GetOwner()->HasAuthority()) return;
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

bool UJTSMarsRobotCombatComponent::Clear(const FVector& Start,AJTSCharacter* Player) const
{
    FCollisionQueryParams Params(SCENE_QUERY_STAT(MarsRobotVisibility),false,GetOwner());
    Params.AddIgnoredActor(Player);
    return !GetWorld()->LineTraceTestByChannel(Start,Player->GetActorLocation(),ECC_Visibility,Params);
}

void UJTSMarsRobotCombatComponent::Steer(const FJTSRobotSetup& Setup,const FVector& Direction,const FVector& Facing,float Dt)
{
    AActor* Bot=GetOwner();
    auto* Steering=Bot->FindComponentByClass<UJTSPlanetSurfaceSteeringComponent>();
    const FVector Start=Bot->GetActorLocation();
    FVector Point=Start;
    if (!Direction.IsNearlyZero() && Steering)
    {
        if (Bot->GetVelocity().Dot(Direction)<0) Steering->ResetHeading();
        const auto& G=Setup.Config().Gait(Setup.Tier);
        float Speed=G.TravelSpeed();
        if (!Target.IsValid()) Speed=FMath::Min(Speed,float((Home-Start).Size()/Dt));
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
        // Bound travel even through a long server frame. Probe checks every intervening tread.
        const int32 Count=FMath::Clamp(FMath::CeilToInt(Speed*Dt/20),1,16);
        for (int32 Step=0;Step<Count;++Step)
        {
            FVector Next,Heading;
            if (!Steering->Advance(Setup.Planet,Point,Direction,Speed,Dt/Count,Next,Heading)) break;
            if (Target.IsValid() && (Next-Home).Size()>Setup.Config().Leash &&
                (Next-Home).SizeSquared()>(Point-Home).SizeSquared()) break;
            Point=Next;
        }
    }
    else if (Steering) Steering->ResetHeading();

    const FVector Up=AJTSInteriorZone::GetGameplayUp(*Setup.Planet,Point);
    const FVector Forward=Facing.IsNearlyZero() ? Bot->GetActorForwardVector() : Facing;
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
        return (Alpha-.5f)*(bSwing ? P.HammerDegrees : P.SweepDegrees)*(S.Action==ERobotAttack::Reverse ? -1 : 1);
    };
    for (auto& Weak:Candidates)
    {
        AJTSCharacter* Player=Weak.Get();
        if (!Player || Struck.Contains(Weak) || Player->IsBoarded() || Player->GetHealthComponent()->IsDead()
            || Player->GetGameplayPlanet()!=Motion.Setup.Planet) continue;
        const FVector Delta=Player->GetActorLocation()-(bSlam ? Impact : Origin);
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
        if (!Clear(Origin+Up*P.Gait(Motion.Setup.Tier).HitExtent.Z,Player)) continue;
        Struck.Add(Weak);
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
    float Best=HasRoute() ? G.Range : G.Range+P.Leash;
    for (auto& Weak:Candidates)
    {
        auto* Player=Weak.Get();
        if (!Player || Player->IsBoarded() || Player->GetHealthComponent()->IsDead() || Player->GetGameplayPlanet()!=Setup.Planet) continue;
        const float Range=FVector::Dist(Eye,Player->GetActorLocation());
        if (Range>=Best || (Player->GetActorLocation()-Home).Size()>P.Leash+G.Range || !Clear(Eye,Player)) continue;
        Best=Range;
        Target=Player;
    }
    auto* Enemy=Target.Get();
    const FVector Delta=Enemy ? Enemy->GetActorLocation()-Origin : FVector::ZeroVector;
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
    if (S.Decide(P,Setup.Tier,Now,Distance,bBlocked,bBlind,Leg,Enemy ? Enemy->GetVelocity().Dot(Lateral) : 0.f))
    {
        if (Previous==ERobotAttack::Poke) {EscapeUntil=Now+.55f; Side=-Side;}
        LastAge=0;
        Struck.Reset();
        if (S.Action!=ERobotAttack::Reverse)
        {
            Locked=Dir;
            if (Enemy && S.Action!=ERobotAttack::Kick && S.Action!=ERobotAttack::HammerIdle && S.Action!=ERobotAttack::DrawHammer)
                Bot->SetActorRotation(FRotationMatrix::MakeFromZX(Up,Dir).ToQuat());
            S.StrikeYaw=FMath::RoundToInt(Bot->GetActorQuat().UnrotateVector(Dir).Rotation().Yaw);
            Impact=Bot->GetActorTransform().TransformPosition(JTSRobot::ImpactOffset(G));
        }
        Bot->ForceNetUpdate();
    }
    bCommitted=!S.CanMove();
    FVector Direction=FVector::ZeroVector;
    FVector Facing=Bot->GetActorForwardVector();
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
            if (!S.bHammer || Distance>Approach) Facing=Dir;
            if (bLight && Now<EscapeUntil) Direction=Lateral*Side;
            else if (bLight && S.bRetreat) Direction=-Dir+Lateral*(Side*.55);
            else if (bLight && Distance>1400) Direction=Dir;
            else if (bLight && Distance>=P.RetreatEnd) Direction=Lateral*(Side*.45)-Dir*FMath::Clamp((1200-Distance)/200,-1.f,1.f);
            else if (!bLight && Distance>Approach) Direction=Dir;
        }
    }
    Steer(Setup,Direction,Facing,Dt);

    const bool bCanFire=Enemy && !S.bHammer && Best<=G.Range;
    S.bLaser=bCanFire && G.LaserDPS>0 && (bMedium || !bCommitted);
    if (Enemy) S.Aim=Bot->GetActorTransform().InverseTransformPosition(Enemy->GetActorLocation());
    else S.Aim=FVector::ZeroVector;
    if (S.bLaser)
    {
        LaserClock+=Dt;
        if (LaserClock>=.1f)
        {
            const FVector Start=Bot->GetActorLocation()+Up*G.HitExtent.Z+Bot->GetActorRightVector()*G.HitExtent.Y*.8;
            if (Clear(Start,Enemy))
            {
                Enemy->GetHealthComponent()->ApplyDamage(G.LaserDPS*LaserClock,nullptr,Bot);
                if (OnBeam) OnBeam(Start,Enemy->GetActorLocation());
            }
            LaserClock=0;
        }
    }
    else LaserClock=0;
    if (bCanFire && !bCommitted && !S.bBlade && Now>=NextShot)
    {
        NextShot=Now+FMath::Max(.05f,G.ShotInterval);
        const int32 Barrels=Setup.Tier==EJTSRobotTier::Heavy ? 2 : 1;
        for (int32 I=0;I<Barrels;++I)
        {
            const FVector Start=Bot->GetActorLocation()+Up*G.HitExtent.Z+
                Bot->GetActorRightVector()*(bLight ? 0 : (I ? .6 : -.6)*G.HitExtent.Y);
            if (!Clear(Start,Enemy)) continue;
            Enemy->GetHealthComponent()->ApplyDamage(G.ShotDamage,nullptr,Bot);
            if (OnBeam) OnBeam(Start,Enemy->GetActorLocation());
        }
        Motion.Shot(S.Aim);
    }
}
