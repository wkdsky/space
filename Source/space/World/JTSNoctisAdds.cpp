#include "space/World/JTSNoctisAdds.h"

#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Net/UnrealNetwork.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/Components/JTSCreatureTacticsComponent.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Components/JTSMarsRobotCombatComponent.h"
#include "space/Components/JTSMarsRobotMotionComponent.h"
#include "space/Components/JTSPlanetSurfaceSteeringComponent.h"
#include "space/World/Facility/JTSInteriorZone.h"
#include "space/World/JTSNestBossEncounter.h"
#include "space/World/JTSNoctisComponent.h"
#include "space/World/JTSPlanetAnchor.h"

namespace NoctisAdds
{
    constexpr float DiveRadius = 255.f;
    constexpr float WormRadius = 185.f;
    constexpr float LockTime = 1.55f;
    constexpr float DiveTime = .68f;
    constexpr float BurrowTime = 1.4f;

    void Strike(APawn& Victim, float Damage, AActor* Source)
    {
        if (auto* HP = Victim.FindComponentByClass<UJTSHealthComponent>())
            HP->ApplyDamage(Damage, nullptr, Source);
    }
}

UJTSNoctisAdds::UJTSNoctisAdds()
{
    PrimaryComponentTick.bCanEverTick = false;
    SetIsReplicatedByDefault(true);
}

void UJTSNoctisAdds::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UJTSNoctisAdds, bNorthWarning);
    DOREPLIFETIME(UJTSNoctisAdds, bNorthOpen);
    DOREPLIFETIME(UJTSNoctisAdds, Motions);
}

void UJTSNoctisAdds::EndPlay(const EEndPlayReason::Type Reason)
{
    Stop();
    Super::EndPlay(Reason);
}

void UJTSNoctisAdds::Stop()
{
    if (!GetOwner() || !GetOwner()->HasAuthority()) return;
    Party = 0;
    for (const FUnit& Unit : Units)
        if (auto* Body = Unit.Body.Get()) Body->Destroy();
    Units.Reset();
    Recipes.Reset();
    bNorthOpen = bNorthWarning = false;
    GateUntil = 0.;
    RefreshWarnings();
    GetOwner()->ForceNetUpdate();
}

void UJTSNoctisAdds::Start(int32 Players, bool bNorthSealed, const TArray<TSubclassOf<AActor>>& Classes,
    AActor* NorthAnchor, const TArray<AActor*>& Air, const TArray<AActor*>& Ground)
{
    if (!GetOwner()->HasAuthority()) return;
    Stop();
    Party = FMath::Clamp(Players, 1, 4);
    bSealed = bNorthSealed;
    Recipes = Classes;
    LastMove = GetWorld()->GetTimeSeconds();
    constexpr float First[] = {17.f, 12.f, 24.f, 20.f};
    for (int32 K = 0; K < ChannelCount; ++K)
    {
        Ordinal[K] = 0;
        Beat[K] = LastMove + First[K];
        Vents[K].Reset();
    }
    const auto Local = GetOwner()->GetActorTransform();
    if (IsValid(NorthAnchor)) Vents[Robot].Add(Local.InverseTransformPositionNoScale(NorthAnchor->GetActorLocation()));
    for (auto* Vent : Air)
        if (IsValid(Vent)) Vents[Mantis].Add(Local.InverseTransformPositionNoScale(Vent->GetActorLocation()));
    for (auto* Vent : Ground)
        if (IsValid(Vent)) Vents[Worm].Add(Local.InverseTransformPositionNoScale(Vent->GetActorLocation()));
    Vents[Louse] = Vents[Worm];
}

void UJTSNoctisAdds::Spawn(EChannel Kind, int32 Slot, int32 Size, double Now)
{
    auto* Arena = CastChecked<AJTSNestBossEncounter>(GetOwner());
    if (!Arena->Planet || Vents[Kind].IsEmpty()) return;
    const int32 Serial = Ordinal[Kind]++;
    const int32 Recipe = Kind == Robot ? Serial % 2 : Kind == Mantis ? 2 : Kind == Worm ? 3 : 4 + Serial % 2;
    if (!Recipes.IsValidIndex(Recipe) || !Recipes[Recipe] ||
        !Recipes[Recipe]->IsChildOf(AJTSPlanetSurfaceCreature::StaticClass())) return;
    const FTransform Frame = Arena->GetActorTransform();
    FVector Point = Vents[Kind][(Kind == Louse ? (Serial - Slot) / 2 : Serial) % Vents[Kind].Num()];
    // Pairs use a common drain and fan out on either side of its mouth.
    if (Kind == Louse) Point += FVector(-Point.Y, Point.X, 0).GetSafeNormal() * (Slot ? 38. : -38.);
    if (Kind == Robot) Point.Y += (Slot - .5 * (Size - 1)) * 77.;
    const FVector Face = Kind == Robot ? FVector::ForwardVector : -Point.GetSafeNormal2D();
    FActorSpawnParameters Params;
    Params.Owner = Arena;
    Params.OverrideLevel = Arena->GetLevel();
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    const FTransform Pose(Frame.GetRotation() * Face.Rotation().Quaternion(), Frame.TransformPositionNoScale(Point));
    auto* Body = GetWorld()->SpawnActor<AJTSPlanetSurfaceCreature>(Recipes[Recipe], Pose, Params);
    if (!Body) return;
    // The encounter drives steering and attacks. Never start a second settlement behavior timer.
    Body->ActivePlanet = Arena->Planet.Get();
    auto* Tactics = Body->CreatureTactics.Get();
    float Speed = 720.f;
    if (Kind == Robot)
    {
        FJTSRobotSetup Setup;
        Setup.Planet = Arena->Planet;
        Setup.Profile = Tactics->RobotProfile;
        Setup.Tier = Tactics->RobotTier;
        Speed = Setup.Config().Gait(Setup.Tier).TravelSpeed();
        auto* Motion = Body->InstallMarsRobot(Setup);
        if (!Motion) { Body->Destroy(); return; }
        // Keep the rig, foot contacts and hit box, but remove the normal ranged combat driver.
        if (Motion->Combat) Motion->Combat->DestroyComponent();
        Motion->Combat = nullptr;
    }
    else if (Kind != Worm) Body->SetState(EJTSForagerState::Walk, 0);
    constexpr float Pool[] = {50, 68, 90, 25};
    Body->Health->SetMaxHealth(Pool[Kind], true);
    Body->ForceNetUpdate();
    FUnit& Unit = Units.AddDefaulted_GetRef();
    Unit.Body = Body;
    Unit.Motion.Id = ++NextId;
    Unit.Motion.Kind = Kind;
    Unit.Motion.Body = Body;
    Unit.Kind = Kind;
    Unit.Origin = Point;
    Unit.Speed = Speed;
    Unit.Until = Now + (Kind == Mantis ? .85 : Kind == Robot ? 1.15 : 0.);
}

void UJTSNoctisAdds::EMP(FVector Landing)
{
    if (!GetOwner()->HasAuthority() || !Party) return;
    Units.RemoveAll([Landing](const FUnit& Unit)
    {
        auto* Body = Unit.Body.Get();
        if (!Body) return true;
        if (FVector::DistSquared(Body->GetActorLocation(), Landing) > FMath::Square(600.)) return false;
        Body->Destroy();
        return true;
    });
    RefreshWarnings();
}

void UJTSNoctisAdds::Step(float DeltaSeconds, int32 Phase, bool bPauseMantis, const TArray<APawn*>& Living)
{
    if (!Party || !GetOwner()->HasAuthority() || DeltaSeconds <= 0) return;
    const double Now = GetWorld()->GetTimeSeconds();
    const int32 Caps[] = {2 + Party * 2, 1 + Party / 2, Party + 1, Party + 1};
    const int32 Intervals[] = {14 - Party, 19 - Party * 2, 22 - Party * 2, 18 - Party * 2};
    const int32 Batches[] = {1 + Party, 1, 1, 2};
    int32 FreeDives = bPauseMantis ? 0 : (Party > 2 ? 2 : 1);
    int32 Counts[ChannelCount] = {};
    Units.RemoveAll([](const FUnit& Unit)
    {
        auto* Body = Unit.Body.Get();
        if (!Body) return true;
        if (Body->IsAlive()) return false;
        Body->Destroy();
        return true;
    });
    for (const FUnit& Unit : Units)
    {
        ++Counts[Unit.Kind];
        if (Unit.Kind == Mantis && (Unit.Move == EMove::Lock || Unit.Move == EMove::Dive)) --FreeDives;
    }
    for (int32 K = 0; K < ChannelCount; ++K)
    {
        if ((K == Robot && bSealed) || Now < Beat[K]) continue;
        // Consume missed and full beats, spawning at most one batch after a hitch.
        Beat[K] += (1 + FMath::FloorToInt((Now - Beat[K]) / Intervals[K])) * Intervals[K];
        const int32 Count = FMath::Min(Batches[K], Caps[K] - Counts[K]);
        if (K == Robot && Count > 0) GateUntil = Now + 3.;
        for (int32 Slot = 0; Slot < Count; ++Slot) Spawn(EChannel(K), Slot, Count, Now);
    }
    const bool bWarn = !bSealed && Counts[Robot] < Caps[Robot] && Beat[Robot] - Now <= 3.;
    if (bWarn != bNorthWarning || bNorthOpen != (Now < GateUntil))
    {
        bNorthWarning = bWarn;
        bNorthOpen = Now < GateUntil;
        GetOwner()->ForceNetUpdate();
    }
    const float Dt = FMath::Min(.125f, float(Now - LastMove));
    const bool bGroundStep = Dt >= .05f;
    if (bGroundStep) LastMove = Now;
    for (FUnit& Unit : Units)
    {
        auto* Body = Unit.Body.Get();
        const bool bGround = Unit.Kind == Robot || Unit.Kind == Louse;
        if (!Body || (bGround && !bGroundStep)) continue;
        APawn* Target = nullptr;
        double Best = TNumericLimits<double>::Max();
        for (APawn* Pawn : Living)
        {
            if (!IsValid(Pawn)) continue;
            const auto* HP = Pawn->FindComponentByClass<UJTSHealthComponent>();
            if (!HP || HP->IsDead()) continue;
            const double Score = Unit.Kind == Worm
                ? -FVector::DistSquared(GetOwner()->GetActorLocation(), Pawn->GetActorLocation())
                : FVector::DistSquared(Body->GetActorLocation(), Pawn->GetActorLocation());
            if (Score < Best) { Best = Score; Target = Pawn; }
        }
        if (!Target) continue;
        if (bGround) Pursue(Unit, *Target, Now, Dt, Phase);
        else Ambush(Unit, *Target, Now, Living, FreeDives);
    }
    RefreshWarnings();
}

void UJTSNoctisAdds::Pursue(FUnit& Unit, APawn& Target, double Now, float Dt, int32 Phase)
{
    auto* Body = Unit.Body.Get();
    const auto Frame = GetOwner()->GetActorTransform();
    const auto Up = GetOwner()->GetActorUpVector();
    const bool bBot = Unit.Kind == Robot;
    if (!bBot) Unit.Motion.Target = &Target;
    const double Scale = bBot ? (Phase >= 3 ? 1.23 : Phase == 2 ? 1.13 : 1.) : 1.;
    if (bBot && Unit.Move == EMove::Enter)
    {
        // The recessed pocket starts outside the interior's floor projection volume.
        const FVector End(-2670., Unit.Origin.Y, 0.);
        const double Alpha = FMath::Clamp(1. - (Unit.Until - Now) / 1.15, 0., 1.);
        Body->SetActorLocation(Frame.TransformPositionNoScale(FMath::Lerp(Unit.Origin, End, Alpha)));
        if (Alpha < 1.) return;
        Unit.Move = EMove::Hunt;
    }
    const FVector Start = Body->GetActorLocation();
    const FVector ToPawn = Target.GetActorLocation() - Start;
    const FVector Drive = FVector::VectorPlaneProject(ToPawn, Up);
    const double Reach = bBot ? 165. : 100.;
    Body->GetRootComponent()->ComponentVelocity = FVector::ZeroVector;
    const bool bInReach = Drive.SizeSquared() <= FMath::Square(Reach) && FMath::Abs(ToPawn.Dot(Up)) < (bBot ? 178. : 145.);
    if (bBot && Unit.Move == EMove::Windup)
    {
        if (Now < Unit.Until) return;
        Unit.Move = EMove::Recover;
        Unit.Until = Now + .4;
        if (bInReach) NoctisAdds::Strike(Target, 5.f, Body);
        return;
    }
    if (bInReach)
    {
        if (Now >= Unit.NextStrike)
        {
            Unit.NextStrike = Now + (bBot ? 1.9 : 1.5);
            if (!Drive.IsNearlyZero()) Body->SetActorRotation(FRotationMatrix::MakeFromZX(Up, Drive).ToQuat());
            if (bBot)
            {
                auto* Motion = Body->GetMarsRobot();
                Motion->State.Action = EJTSRobotAction::Poke;
                Motion->State.Started = Motion->Clock();
                Motion->State.Leg = 1 - Motion->State.Leg;
                Unit.Until = Now + Motion->Setup.Config().Poke.Windup;
                Unit.Move = EMove::Windup;
                Body->ForceNetUpdate();
            }
            else
            {
                Unit.Until = Now + .28;
                Unit.Move = EMove::Recover;
                Unit.Motion.Contact = Now;
                Unit.Motion.Reach = Drive.Size();
                Unit.Motion.bHit = true;
                Body->OnSettlementAttackStarted_Implementation();
                NoctisAdds::Strike(Target, 4.f, Body);
            }
        }
        return;
    }
    if (Unit.Move == EMove::Recover && Now < Unit.Until) return;
    Unit.Move = EMove::Hunt;
    if (!bBot && Body->State != EJTSForagerState::Walk) Body->SetState(EJTSForagerState::Walk, 0);
    FVector Direction = Drive.GetSafeNormal();
    for (const FUnit& Peer : Units)
    {
        if (&Peer == &Unit || !Peer.Body.IsValid() || (Peer.Kind != Robot && Peer.Kind != Louse)) continue;
        const FVector Apart = Start - Peer.Body->GetActorLocation();
        const double Spacing = bBot ? 116. : 63.;
        if (Apart.SizeSquared() < Spacing * Spacing)
            Direction += Apart.GetSafeNormal() * (1. - Apart.Size() / Spacing);
    }
    FVector Point, Heading;
    if (Body->Steering->Advance(Body->ActivePlanet.Get(), Start, Direction, float(Unit.Speed * Scale), Dt, Point, Heading))
    {
        Body->SetActorLocationAndRotation(Point, FRotationMatrix::MakeFromZX(Up, Heading).ToQuat());
        Body->GetRootComponent()->ComponentVelocity = (Point - Start) / Dt;
    }
}

void UJTSNoctisAdds::Ambush(FUnit& Unit, APawn& Target, double Now, const TArray<APawn*>& Living, int32& FreeDives)
{
    using namespace NoctisAdds;
    const auto Frame = GetOwner()->GetActorTransform();
    auto* Body = Unit.Body.Get();
    auto* Tactics = Body->CreatureTactics.Get();
    const bool bDive = Unit.Kind == Mantis;
    const auto Place = [&](const FVector& Pos) { Body->SetActorLocation(Frame.TransformPositionNoScale(Pos)); };
    if (Unit.Move == EMove::Enter)
    {
        if (bDive)
        {
            FVector Hover = Unit.Origin.GetSafeNormal2D() * 2130.;
            Hover.Z = 640.;
            Place(FMath::Lerp(Unit.Origin, Hover, FMath::Clamp(1. - (Unit.Until - Now) / .85, 0., 1.)));
        }
        if (Now < Unit.Until) return;
        Unit.Move = EMove::Hunt;
    }
    if (Unit.Move == EMove::Recover)
    {
        if (bDive)
        {
            const FVector Offset = Unit.Lock.GetSafeNormal2D(UE_SMALL_NUMBER, FVector::ForwardVector) * -470.;
            Place(Unit.Lock + (Offset + FVector(0, 0, 650)) * FMath::SmoothStep(Unit.Until - 2.5, Unit.Until - 1., Now));
        }
        if (Now < Unit.Until) return;
        Tactics->SetPosture(EJTSCreaturePosture::Rest, 0);
        Unit.Move = EMove::Hunt;
    }
    if (Unit.Move == EMove::Hunt)
    {
        if (bDive && FreeDives <= 0) return;
        Unit.Lock = Frame.InverseTransformPositionNoScale(Target.GetActorLocation());
        Unit.Lock.Z = 0;
        if (bDive)
        {
            --FreeDives;
            Unit.Origin = Frame.InverseTransformPositionNoScale(Body->GetActorLocation());
            Body->SetActorRotation(Frame.GetRotation() * (Unit.Lock - Unit.Origin).GetSafeNormal2D().Rotation().Quaternion());
        }
        else Unit.Origin = Frame.InverseTransformPositionNoScale(Body->GetActorLocation());
        Unit.Move = EMove::Lock;
        Unit.Until = Now + (bDive ? LockTime : BurrowTime);
        Unit.Motion.Origin = Unit.Origin;
        Unit.Motion.Lock = Unit.Lock;
        Unit.Motion.Contact = Unit.Until + (bDive ? DiveTime : 0.);
        Unit.Motion.bHit = false;
        if (bDive) Tactics->SetPosture(EJTSCreaturePosture::Warning, LockTime);
    }
    if (Unit.Move == EMove::Lock)
    {
        if (!bDive)
        {
            // Travel from a drain to the locked maintenance cover.
            const double T = FMath::Clamp(1. - (Unit.Until - Now) / BurrowTime, 0., 1.);
            Place(FMath::Lerp(Unit.Origin, Unit.Lock, T) - FVector(0., 0., 120. * FMath::Sin(UE_PI * T)));
        }
        if (Now < Unit.Until) return;
        Body->SetState(EJTSForagerState::Attack, bDive ? DiveTime : 2.8f);
        Tactics->SetPosture(EJTSCreaturePosture::Attack, bDive ? DiveTime : 2.8f);
        Unit.Move = EMove::Dive;
        if (bDive) Unit.Until += DiveTime;
    }
    if (bDive)
    {
        const double T = FMath::Clamp(1. - (Unit.Until - Now) / DiveTime, 0., 1.);
        Place(FMath::Lerp(Unit.Origin, Unit.Lock, T * T));
        if (Now < Unit.Until) return;
    }
    const double Radius = bDive ? DiveRadius : WormRadius;
    for (APawn* Pawn : Living)
    {
        if (!IsValid(Pawn)) continue;
        const FVector Offset = Frame.InverseTransformPositionNoScale(Pawn->GetActorLocation()) - Unit.Lock;
        if (Offset.SizeSquared2D() <= FMath::Square(Radius))
        {
            Unit.Motion.bHit = true;
            Strike(*Pawn, bDive ? 12.f : 10.f, Body);
        }
    }
    Unit.Move = EMove::Recover;
    Unit.Until = Now + (bDive ? 3.5 : 3.);
}

void UJTSNoctisAdds::RefreshWarnings()
{
    int32 Index = 0;
    bool bChanged = false;
    for (const FUnit& Unit : Units)
    {
        if (Unit.Kind == Robot || !Unit.Body.IsValid()) continue;
        if (!Motions.IsValidIndex(Index)) Motions.AddDefaulted();
        auto& Current = Motions[Index++];
        const auto& Next = Unit.Motion;
        if (Next.Id != Current.Id || Next.Contact != Current.Contact ||
            Next.Target != Current.Target || Next.bHit != Current.bHit)
        {
            Current = Next;
            bChanged = true;
        }
    }
    if (Motions.Num() != Index) { Motions.SetNum(Index); bChanged = true; }
    if (bChanged) GetOwner()->ForceNetUpdate();
}
