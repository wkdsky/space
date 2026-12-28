#include "space/Planets/Moon/JTSMoonTactics.h"
#include "space/Systems/JTSPlanetEnemySubsystem.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Components/JTSMirrorDefenseComponent.h"
#include "space/Components/JTSColonyDefenseComponent.h"
#include "space/Components/JTSPlanetSurfaceSteeringComponent.h"
#include "space/World/JTSPlanetAnchor.h"
#include "Engine/World.h"

void FJTSMoonTactics::Register()
{
	Host = C.GetWorld()->GetSubsystem<UJTSPlanetEnemySubsystem>();
	NextSense = C.GetWorld()->GetTimeSeconds()+FMath::FRandRange(0.f,.45f);
}

void FJTSMoonTactics::Unregister()
{
	if (Host.IsValid()) Host->LunarGrid.Remove(C);
	Host.Reset();
	C.MoonTarget = nullptr;
	Focus.Reset();
}

void FJTSMoonTactics::Publish()
{
	if (Host.IsValid()) Host->LunarGrid.Publish(C);
}

float FJTSMoonTactics::Radius() const
{
	if (Role==R::Skimmer && C.LifeStage==EJTSCreatureLifeStage::Juvenile) return 20;
	return Role==R::Worker ? 25 : Role==R::Riftlip ? 33 : Role==R::Soldier ? 36 : 34;
}

FVector FJTSMoonTactics::Separate(FVector Ground)
{
	if (!Host.IsValid()) return Ground;
	const FVector Request = Host->LunarGrid.Correct(C,Ground);
	if (Request.Equals(Ground,.25)) return Ground;
	FVector Point, Axis;
	if (C.Steering->ConstrainDisplacement(C.ActivePlanet.Get(),C.GetActorLocation(),Request-C.GetActorLocation(),Point,Axis))
		return Point;
	return C.GetActorLocation();
}

void FJTSMoonTactics::ServiceBody(double Now)
{
	if (!Host.IsValid() || C.State==S::Hidden || C.State==S::Burrow || Now<NextBody) return;
	NextBody = Now + .095;
	const FVector Here = C.GetActorLocation();
	const FVector Next = Separate(Here);
	if (!Here.Equals(Next,.25)) C.SetActorLocation(Next);
	Publish();
	if (C.State==S::Flee && Role==R::Skimmer) Trail(Now);
}

void FJTSMoonTactics::Trail(double Now)
{
	if (Now < NextTrail) return;
	NextTrail = Now + .17;
	C.MulticastContact(EJTSMoonContact::Dust);
}

bool FJTSMoonTactics::Blinded() const { return BlindUntil>C.GetWorld()->GetTimeSeconds(); }

void FJTSMoonTactics::ClearFocus()
{
	Focus.Reset();
	C.MoonTarget = nullptr;
	if (Host.IsValid()) Host->LunarGrid.Release(C);
	Seat = INDEX_NONE;
}

void FJTSMoonTactics::Recall()
{
	bGuarded = bLoaded = false;
	Source.Reset();
	Quarry.Reset();
	PatrolEnd = 0;
	ClearFocus();
}

bool FJTSMoonTactics::CanPatrol() const
{
	return C.HasAuthority() && C.IsAlive() && !OnPatrol() && !C.bEntranceDefense && !C.bExitingEntrance
		&& !C.bReturningFromFeeding && !C.bColonySheltered && !bLoaded && !Focus.IsValid()
		&& C.LifeStage!=EJTSCreatureLifeStage::Juvenile && !C.bMirrorRetaliation
		&& (C.State==S::Walk || C.State==S::Idle || C.State==S::Feed || C.State==S::Forage || C.State==S::Bask);
}

void FJTSMoonTactics::Patrol(FVector Relay, double Deadline, int32 Lane, AJTSPlanetSurfaceCreature* Prey)
{
	Recall();
	Quarry = Prey;
	PatrolEnd = Deadline;
	LaneIndex = Lane;
	Rendezvous = Relay;
	if (!C.bExitingEntrance) Play(S::Walk,10);
}

void FJTSMoonTactics::Flash(AJTSPlanetSurfaceCreature& Animal, double Now)
{
	auto& Other = *Animal.MoonTactics();
	++Host->LunarGrid.Rays;
	if (Other.ImmuneUntil>Now || !C.MirrorDefense->AimAtPredator(&Animal)) return;
	Other.BlindUntil = Now+.85;
	Other.ImmuneUntil = Now+Host->LunarRelations.FlashImmunity;
	Other.ClearFocus();
	Other.Play(S::Hit,.85f);
	NextFlash = Now+4;
	Play(S::Reflect,.55f);
	C.MulticastContact(EJTSMoonContact::Glare);
	UE_LOG(LogTemp,Log,TEXT("MoonFlash %.3f %s blinded %s"),Now,*C.GetName(),*Animal.GetName());
}

void FJTSMoonTactics::WildHit(AJTSPlanetSurfaceCreature& Animal)
{
	if (!Host.IsValid() || !C.HasAuthority() || !Animal.MoonTactics() || !Animal.IsAlive()) return;
	const auto& Rule = Host->LunarRelations;
	const bool Soldier = Animal.MoonRole==R::Soldier;
	const float Scale = Role==R::Skimmer ? Rule.PulseVsAnt : Role==R::Riftlip ?
		(Soldier ? Rule.BiteVsSoldier : Rule.BiteVsWorker) : Role==R::Worker ? Rule.WorkerVsMirror : Rule.SoldierVsMirror;
	const float Actual = Animal.Health->ApplyDamage(Strike().Damage*Scale,nullptr,&C,Role==R::Riftlip);
	UE_LOG(LogTemp,Log,TEXT("MoonHit %.3f %s -> %s damage=%.2f hp=%.2f"),C.GetWorld()->GetTimeSeconds(),
		*C.GetName(),*Animal.GetName(),Actual,Animal.Health->GetHealth());
}

void FJTSMoonTactics::Pulse()
{
	TArray<AJTSPlanetSurfaceCreature*> Group;
	Host->LunarGrid.Nearby(C,Strike().Range+15,Group);
	C.MulticastContact(EJTSMoonContact::Pulse);
	for (auto* A : Group)
	{
		if ((A->MoonRole!=R::Worker && A->MoonRole!=R::Soldier) || !CanHit(A,Strike().Range,true)) continue;
		WildHit(*A);
		if (!A->IsAlive()) continue;
		auto* T = A->MoonTactics();
		T->ClearFocus();
		T->Displace((A->GetActorLocation()-C.GetActorLocation()).GetSafeNormal()*(A->MoonRole==R::Worker ? 90 : 50));
		if (!T->Impulse(460)) T->Play(S::Stagger,.8f);
	}
}

bool FJTSMoonTactics::Hunt(double Now, float Dt)
{
	if (!Host.IsValid() || C.State==S::Flee || C.bMirrorRetaliation || C.LifeStage==EJTSCreatureLifeStage::Juvenile) return false;
	const bool Ant = Role==R::Worker || Role==R::Soldier;
	auto& Grid = Host->LunarGrid;
	const auto& Rules = Host->LunarRelations;
	const FVector Here = C.GetActorLocation();
	auto Arc = [&](FVector P){ return C.ActivePlanet->ApproximateSurfaceArcDistance(Here,P); };
	auto Walk = [&](FVector Goal, float Speed)
	{
		if (C.State!=S::Walk) Play(S::Walk,10);
		C.MoveTowards(Goal,Speed,Dt);
		return true;
	};
	if (Role==R::Riftlip && C.Aggressor.IsValid() && Now<Until) { ClearFocus(); return false; }
	if (OnPatrol() && (Now>=PatrolEnd || (Ant && (!Quarry.IsValid() || !Quarry->IsAlive()
		|| Quarry->Activity()==S::Hidden || Quarry->Activity()==S::Flee || !Quarry->MoonTactics()->OnPatrol()))))
	{
		Recall();
		if (Ant && C.RefugeActor.IsValid())
		{
			if (auto* Tower=C.RefugeActor->FindComponentByClass<UJTSColonyDefenseComponent>())
				C.RecallToColony(Tower->EntranceFor(&C));
		}
		else Play(S::Flee,15);
		return true;
	}
	if (Role==R::Skimmer && OnPatrol() && C.FindThreat() && C.State!=S::Reflect)
	{
		Recall();
		Play(S::Flee,15);
		return true;
	}
	if (!Focus.IsValid() && Now>=NextSense && Now>=C.NextAttack)
	{
		NextSense = Now + (OnPatrol() ? .16 : .45);
		if (Ant)
		{
			if (OnPatrol() && Arc(Quarry->GetActorLocation())<365) Engage(Quarry.Get());
		}
		else
		{
			TArray<AJTSPlanetSurfaceCreature*> Group;
			Grid.Nearby(C,Role==R::Skimmer ? 125 : FMath::Min(400.f,Rules.AmbushRadius),Group);
			// Face a real nearby threat. Heavier guards are preferred at equal range.
			double Best=DBL_MAX;
			AJTSPlanetSurfaceCreature* Choice=nullptr;
			for (auto* A : Group)
			{
				if ((A->MoonRole!=R::Worker && A->MoonRole!=R::Soldier) || A->bEntranceDefense || A->bExitingEntrance) continue;
				const float Weight = A->MoonRole==R::Worker ? Rules.AntPriority : Rules.SoldierPriority;
				if (Weight<=0) continue;
				const double Score = FVector::DistSquared(Here,A->GetActorLocation())/Weight;
				if (Score < Best) { Best=Score; Choice=A; }
			}
			if (Choice) Engage(Choice);
		}
	}
	if (C.State==S::Reflect && Now<C.StateEnd && NextFlash>Now) return true;
	if (auto* A=Cast<AJTSPlanetSurfaceCreature>(Focus.Get()))
	{
		const FVector Delta = A->GetActorLocation()-Here;
		if (Now>=Until || Arc(ChaseStart)>Rules.ChaseArc || !CanHit(A,400,true))
		{
			ClearFocus();
			C.MirrorDefense->StopReflection();
			if (!Ant) { PatrolEnd=0; Play(S::Flee,15); return true; }
		}
		else
		{
			Face(Delta);
			if (Role==R::Skimmer && Now>=NextFlash)
			{
				Flash(*A,Now);
				if (NextFlash>Now) return true;
			}
			const float Reach = Role==R::Soldier ? 210 : Role==R::Riftlip ? 170 : C.AttackReach;
			if (Delta.Size() <= Reach && Now>=C.NextAttack) BeginStrike(A);
			else if (Role==R::Skimmer) { ClearFocus(); PatrolEnd=0; Play(S::Flee,15); }
			else
			{
				const FVector Side = C.GetActorRightVector()*(LaneIndex==0 ? -1 : 1);
				return Walk(A->GetActorLocation() + Side*(Role==R::Worker ? 39 : 0),330);
			}
			return true;
		}
	}
	if (!OnPatrol()) return false;
	if (Ant)
	{
		const FVector Goal = Arc(Rendezvous)<420 ? Quarry->GetActorLocation() : Rendezvous;
		const FVector Side = FVector::CrossProduct(C.GetActorUpVector(),Goal-Here).GetSafeNormal();
		if (Arc(Goal)<95 && Now<C.NextAttack)
		{
			Face(Goal-Here);
			if (C.State!=S::Guard && C.State!=S::Idle) Play(Role==R::Soldier ? S::Guard : S::Idle,.2f);
			return true;
		}
		return Walk(Goal + Side*(LaneIndex==2 ? 0 : LaneIndex==0 ? -57 : 57),Role==R::Worker ? 355 : 352);
	}
	if (Arc(Rendezvous)>40) return Walk(Rendezvous,300);
	if (C.State!=S::Forage) Play(S::Forage,8);
	return true;
}
