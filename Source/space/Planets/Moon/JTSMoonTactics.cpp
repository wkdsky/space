#include "space/Planets/Moon/JTSMoonTactics.h"
#include "space/Components/JTSColonyDefenseComponent.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Components/JTSMirrorDefenseComponent.h"
#include "space/Components/JTSPlanetSurfaceSteeringComponent.h"
#include "space/World/JTSPlanetAnchor.h"
#include "space/World/JTSPlanetEcologyHabitat.h"
#include "space/Systems/JTSPlanetEnemySubsystem.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/GameStateBase.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"

FJTSMoonStrike FJTSMoonTactics::Strike() const
{
	// Seconds from clip start. ChargeWindup and CrackDash precede these windows.
	switch (Role)
	{
	case R::Skimmer: return {.38f,.16f,.46f,C.AttackDamage, C.AttackReach, 460};
	case R::Riftlip: return {.40f,.15f,.65f,C.AttackDamage, C.AttackReach, 0};
	case R::Worker: return {.30f,.12f,.38f,C.AttackDamage, C.AttackReach, 0};
	case R::Soldier: return {0,.40f,0,C.AttackDamage, C.AttackReach, 195};
	default: return {};
	}
}

float FJTSMoonTactics::Age() const { return float(C.GetWorld()->GetTimeSeconds() - Started); }
bool FJTSMoonTactics::IsStriking() const
{
	return C.State == S::Attack || C.State == S::ChargeWindup || C.State == S::Charge
		|| C.State == S::ClampHold || C.State == S::CrackDash || C.State == S::ClingBite;
}

void FJTSMoonTactics::Play(S State, float Duration)
{
	Started = C.GetWorld()->GetTimeSeconds();
	C.SetState(State, Duration);
}

void FJTSMoonTactics::Face(FVector Direction, float Alpha)
{
	const FVector Up = C.ActivePlanet->GetRadialUpVector(C.GetActorLocation());
	if (FVector::VectorPlaneProject(Direction, Up).IsNearlyZero()) return;
	const auto Rotation = FRotationMatrix::MakeFromZX(Up, Direction).ToQuat();
	C.SetActorRotation(FQuat::Slerp(C.GetActorQuat(), Rotation, FMath::Min(1.f, Alpha)));
}

void FJTSMoonTactics::Displace(FVector Delta)
{
	FVector Point, Axis;
	if (C.Steering->ConstrainDisplacement(C.ActivePlanet.Get(), C.GetActorLocation(), Delta, Point, Axis))
	{
		C.SetActorLocation(Separate(Point));
		Publish();
	}
}

bool FJTSMoonTactics::CanHit(AActor* Victim, float Range, bool bRadial) const
{
	if (!IsValid(Victim) || Victim->IsHidden() || Victim->GetWorld() != C.GetWorld()) return false;
	const auto* HP = Victim->FindComponentByClass<UJTSHealthComponent>();
	if (HP && HP->IsDead()) return false;
	if (const auto* Animal = Cast<AJTSPlanetSurfaceCreature>(Victim))
		if (Animal->ActivePlanet != C.ActivePlanet || !Animal->CanReceiveMeleeHit_Implementation(nullptr)) return false;
	const FVector Offset = Victim->GetActorLocation() - C.GetActorLocation();
	const FVector Up = C.ActivePlanet->GetRadialUpVector(C.GetActorLocation());
	const FVector Flat = FVector::VectorPlaneProject(Offset, Up);
	if (Flat.Size() > Range || FMath::Abs(Offset | Up) > Victim->GetSimpleCollisionHalfHeight() + 45) return false;
	if (!bRadial && Flat.Size() > 22 && (Flat.GetSafeNormal() | Heading) < .55) return false;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(MoonContact), true, &C);
	Query.AddIgnoredActor(Victim);
	if (Host.IsValid()) ++Host->LunarGrid.Rays;
	return !C.GetWorld()->LineTraceTestByChannel(C.GetActorLocation() + Up * 18,
		Victim->GetActorLocation() + Up * (Victim->IsA<APawn>() ? 0 : 12), ECC_Visibility, Query);
}

void FJTSMoonTactics::BeginStrike(AActor* Victim)
{
	Focus = Victim;
	bWildStrike = Victim->IsA<AJTSPlanetSurfaceCreature>();
	Face(Victim->GetActorLocation() - C.GetActorLocation());
	Heading = C.GetActorForwardVector();
	bSpent = false;
	C.MirrorDefense->StopReflection();
	if (Role == R::Soldier) Play(S::ChargeWindup, .8f);
	else if (Role == R::Riftlip) Play(S::CrackDash, .35f);
	else Play(S::Attack, Strike().Duration());
	C.NextAttack = Started + FMath::Max(C.AttackInterval, Strike().Duration() + .3f);
}

bool FJTSMoonTactics::AdvanceStrike(double Now, float Dt)
{
	if (!IsStriking()) return false;
	const auto Spec = Strike();
	auto* Victim = Focus.Get();
	const float Elapsed = Age();
	const bool End = Now >= C.StateEnd;
	const bool Dash = C.State == S::CrackDash;
	const bool Charge = C.State == S::Charge;
	if (IsValid(Victim) && !(C.State == S::ClingBite && Elapsed >= .82f) && (Dash || Charge || C.State == S::ChargeWindup || C.State == S::ClingBite || C.State == S::ClampHold))
	{
		Face(Victim->GetActorLocation()-C.GetActorLocation());
		Heading = C.GetActorForwardVector();
	}
	if (Dash || Charge) Trail(Now);
	if (C.State == S::ChargeWindup)
	{
		if (End)
		{
			if (CanHit(Victim,350,true)) Play(S::Charge, Spec.Active);
			else { ClearFocus(); Play(S::Recover,.85f); }
		}
		return true;
	}
	if (C.State == S::ClampHold)
	{
		if (CanHit(Victim, Spec.Range + 70))
		{
			Displace(Heading * FMath::Min(Dt,.06f) * 130);
			if (auto* Character = Cast<ACharacter>(Victim))
				Character->LaunchCharacter(Heading * 105, true, true);
		}
		if (End) { ClearFocus(); Play(S::Recover, .85f); }
		return true;
	}
	// Stop at the crowd envelope. The last few centimetres are an articulated reach,
	// never a teleport through the other animal or a relaxation of separation.
	const auto* Prey = bWildStrike ? Cast<AJTSPlanetSurfaceCreature>(Victim) : nullptr;
	const float BiteStop = Prey && Prey->Lunar ? .985f * (Radius() + Prey->Lunar->Radius()) : 45.f;
	const float BiteLimit = Prey ? FMath::Min(Spec.Range, BiteStop + 3.f) : Spec.Range;
	if ((Dash || Charge) && !End)
	{
		const float Step = FMath::Min(Dt,.05f);
		if (Dash && Prey)
		{
			const double Gap = ((Prey->GetActorLocation()-C.GetActorLocation()) | Heading) - BiteStop;
			if (Gap > .25) Displace(Heading * FMath::Min(Gap, double(Step*860)));
		}
		else if (!CanHit(Victim, Dash ? BiteStop : Spec.Range))
			Displace(Heading * (Step * (Dash ? 860 : 960)));
		if (Dash)
		{
			return true;
		}
	}
	if (Dash && End)
	{
		if (CanHit(Victim,BiteLimit))
		{
			if (auto* Ant = Cast<AJTSPlanetSurfaceCreature>(Victim); Ant && Ant->MoonTactics())
			{
				Ant->Lunar->ClearFocus();
				Ant->Lunar->Play(S::Hit,Spec.Lead+Spec.Active);
			}
			Play(S::ClingBite,Spec.Duration());
		}
		else { ClearFocus(); Play(S::Flee,12); }
		return true;
	}
	if (Role == R::Skimmer && bWildStrike && !bSpent && Spec.Open(Elapsed))
	{
		bSpent = true;
		Pulse();
	}
	if (!bSpent && Spec.Open(Elapsed) && CanHit(Victim, Role == R::Riftlip ? BiteLimit : Spec.Range, Role == R::Skimmer))
	{
		bSpent = true; // Consume before damage callbacks (alarms and deaths can re-enter).
		C.MulticastContact(Role == R::Skimmer ? EJTSMoonContact::Pulse : EJTSMoonContact::Dust);
		const FVector Push = Heading * Spec.Push + C.GetActorUpVector() * (Spec.Push * .18);
		if (auto* Animal = Cast<AJTSPlanetSurfaceCreature>(Victim)) WildHit(*Animal);
		else UGameplayStatics::ApplyDamage(Victim, Spec.Damage, nullptr, &C, nullptr);
		if (Spec.Push > 0)
		{
			if (auto* Character = Cast<ACharacter>(Focus.Get())) Character->LaunchCharacter(Push, false, false);
			if (auto* Animal = Cast<AJTSPlanetSurfaceCreature>(Focus.Get()); Animal && Animal->Lunar && Animal->IsAlive())
			{
				Animal->Lunar->Displace(Heading * Spec.Push * .17);
				Animal->Lunar->Impulse(Spec.Push);
			}
		}
		if (Charge) { Play(S::ClampHold, .55f); return true; }
	}
	if (C.State == S::ClingBite && Elapsed >= .82f)
	{
		const float Ease = FMath::SmoothStep(.82f, 1.12f, Elapsed);
		if (!End) Displace(-Heading * (FMath::Min(.06f,Dt)*88.f*(1.f-Ease)));
		Face(C.Refuge-C.GetActorLocation(), Ease*Dt*6);
	}
	else if (C.State == S::ClingBite && bSpent && Elapsed < .82f && CanHit(Victim, Spec.Range + 45))
	{
		const FVector Delta = Victim->GetActorLocation() - C.GetActorLocation();
		if (auto* Character = Cast<ACharacter>(Victim))
			Character->LaunchCharacter(-Heading * 42, true, true);
		Displace((FVector::VectorPlaneProject(Delta,C.GetActorUpVector()) - Heading * 40).GetClampedToMaxSize(Dt * 380));
	}
	if (!End) return true;
	if (Charge) { ClearFocus(); Play(S::Recover, .85f); }
	else if (Role == R::Riftlip)
	{
		ClearFocus();
		C.Aggressor.Reset();
		Play(S::Flee, 12);
	}
	else if (Role == R::Skimmer && !C.bEntranceDefense)
	{
		C.bMirrorRetaliation = false;
		C.MirrorAggressors.Reset();
		ClearFocus();
		PatrolEnd = 0;
		Play(S::Flee, 15);
	}
	else { ClearFocus(); Play(S::Idle,.15f); }
	return true;
}

bool FJTSMoonTactics::Engage(AJTSPlanetSurfaceCreature* Other)
{
	if (!C.HasAuthority() || !C.IsAlive() || IsStriking() || C.bEntranceDefense || C.bColonySheltered
		|| C.State == S::Burrow || C.State == S::Hidden || C.State == S::Stagger || C.State == S::Recover
		|| C.LifeStage == EJTSCreatureLifeStage::Juvenile
		|| !IsValid(Other) || Other == &C || !Other->Lunar || Other->MoonRole == Role
		|| !CanHit(Other, 400, true)) return false;
	const double Now = C.GetWorld()->GetTimeSeconds();
	if (!Host.IsValid() || Now < BlindUntil || Now < C.NextAttack || Other->Activity()==S::Burrow
		|| Other->bEntranceDefense || C.State==S::FlipRecover || C.State==S::Flee || C.State==S::Emerge) return false;
	const bool Ant = Role==R::Worker || Role==R::Soldier;
	const bool OtherAnt = Other->MoonRole==R::Worker || Other->MoonRole==R::Soldier;
	if (Ant ? Other->MoonRole!=R::Skimmer : !OtherAnt) return false;
	if (Other->LifeStage==EJTSCreatureLifeStage::Juvenile || Other->bColonySheltered) return false;
	const auto& Rules = Host->LunarRelations;
	Seat = Host->LunarGrid.Reserve(C,Other,Ant ? Rules.Encirclement : 1,1);
	if (Seat==INDEX_NONE) return false;
	Focus = Other;
	ChaseStart = C.GetActorLocation();
	C.MoonTarget = Other;
	Until = Now + Rules.LostSeconds;
	return true;
}

bool FJTSMoonTactics::Defend(APawn* Pawn, double Now, float Dt)
{
	if (!Pawn) return false;
	if (UpdateCombat(Now, Dt)) return true;
	if (Role == R::Skimmer) return false; // keep guard station reservations
	if (Role == R::Soldier && !bGuarded)
	{
		bGuarded = true;
		Face(Pawn->GetActorLocation() - C.GetActorLocation());
		Play(S::Guard,.65f);
		return true;
	}
	if (C.State == S::Guard && Now < C.StateEnd) return true;
	if (Now >= C.NextAttack && CanHit(Pawn, Role == R::Soldier ? 345.f : C.AttackReach, true))
	{
		BeginStrike(Pawn);
		return true;
	}
	return false;
}

bool FJTSMoonTactics::UpdateCombat(double Now, float Dt)
{
	if (Now < BlindUntil) return true;
	if (C.State == S::Hidden || C.State == S::Burrow || C.State == S::Emerge || C.bReturningFromFeeding) return false;
	if (C.State == S::Stagger || C.State == S::Recover || C.State == S::FlipRecover || C.State == S::Hit)
	{
		if (Now < C.StateEnd) return true;
		Play(S::Idle,.1f);
	}
	if (AdvanceStrike(Now,Dt)) return true;
	if (!C.bEntranceDefense && Hunt(Now,Dt)) return true;
	if (Role == R::Skimmer && C.LifeStage != EJTSCreatureLifeStage::Juvenile)
	{
		APawn* Pawn = C.bEntranceDefense ? C.EntranceDefenseTarget.Get() : C.FindMirrorAggressor();
		if (!Pawn && C.State == S::Flee && (C.bMovementBlocked || FVector::Dist(C.GetActorLocation(),C.Refuge) < 115))
			Pawn = C.FindThreat();
		if (Pawn && Now >= C.NextAttack && CanHit(Pawn,C.AttackReach,true))
		{
			if (C.State != S::Reflect)
			{
				Play(S::Reflect,.55f);
				C.MirrorDefense->AimAt(Pawn);
				C.MulticastContact(EJTSMoonContact::Glare);
			}
			else if (Age() >= .55f) BeginStrike(Pawn);
			else C.MirrorDefense->AimAt(Pawn);
			return true;
		}
	}
	if (Role != R::Riftlip || C.State == S::Flee) return false;
	APawn* Pawn = C.Aggressor.Get();
	const bool Provoked = Pawn && Now < Until;
	if (!Provoked) { C.Aggressor.Reset(); Pawn = C.FindThreat(); }
	if (!Pawn || !CanHit(Pawn,Provoked ? 360 : C.StartleDistance,true))
	{
		if (C.State == S::Warn || Provoked) { C.Aggressor.Reset(); Play(S::Flee,12); return true; }
		return false;
	}
	Face(Pawn->GetActorLocation() - C.GetActorLocation(), .4f);
	if (Now >= C.NextAttack && (Provoked || CanHit(Pawn,160,true))) BeginStrike(Pawn);
	else if (C.State != S::Warn) Play(S::Warn,2);
	return true;
}

// Evaluate on fresh clip transforms, before sockets update. Keep locomotion, cargo
// and the actor collision origin independent of short attack and recoil accents.
void AJTSPlanetSurfaceCreature::ApplyMoonStrikePose(TArray<FTransform>& Pose) const
{
	using S = EJTSForagerState;
	using R = EJTSMoonRole;
	if (!GetWorld() || !Mesh || Pose.IsEmpty() || (HasAuthority() && !Lunar)) return;
	const double Now = GetWorld()->GetTimeSeconds();
	const float HitAge = float(Now-LastMoonImpact);
	const bool Hit = HitAge >= 0 && HitAge < .32f;
	if (!Hit && State != S::Attack && State != S::ClingBite && State != S::ChargeWindup &&
		State != S::Charge && State != S::ClampHold && State != S::Recover && State != S::Dead) return;
	const auto* GS = GetWorld()->GetGameState();
	const float T = FMath::Max(0.f,float((GS ? GS->GetServerWorldTimeSeconds() : Now)-MoonActionStart));
	auto Beat = [T](float A, float B, float C, float D)
	{
		return FMath::SmoothStep(A,B,T)*(1-FMath::SmoothStep(C,D,T));
	};
	float X=0, Z=0, Pitch=0, Roll=0;
	if (MoonRole == R::Riftlip && State == S::ClingBite)
	{
		const float Load = Beat(0,.18f,.2f,.36f);
		const float Bite = Beat(.21f,.39f,.55f,.94f);
		// The longer soldier has a larger crowd radius than a worker.
		const auto* Prey = Cast<AJTSPlanetSurfaceCreature>(MoonTarget);
		const float Reach = Prey ? FMath::Clamp(float(FVector::Dist(GetActorLocation(),Prey->GetActorLocation()))-37.f,10.f,29.f) : 12.f;
		X = Reach*Bite-3*Load;
		Pitch = 4*Load-2*Bite;
		Z = Bite;
	}
	if (MoonRole == R::Worker && State == S::Attack)
	{
		const float Back = Beat(0,.15f,.17f,.28f), Jab = Beat(.18f,.30f,.37f,.63f);
		X = 7*Jab-3*Back;
		Pitch = 9*Back-7*Jab;
		Roll = 6*Beat(.32f,.48f,.51f,.78f);
		Z = 1.2f*Jab;
	}
	if (MoonRole == R::Soldier)
	{
		if (State == S::ChargeWindup) { X=-4*Beat(0,.52f,.62f,.8f); Pitch=-6*Beat(0,.5f,.65f,.8f); }
		if (State == S::Charge) { X=6*Beat(0,.08f,.35f,.42f); Pitch=-5*Beat(0,.08f,.35f,.42f); }
		if (State == S::ClampHold) { X=6+4*Beat(0,.1f,.14f,.32f)-6*FMath::SmoothStep(.21f,.55f,T); Pitch=-8*Beat(0,.08f,.19f,.5f); }
		if (State == S::Recover) { Roll=10*Beat(0,.16f,.21f,.65f); Pitch=7*Beat(0,.13f,.24f,.58f); }
	}
	if (UsesLunarMirror())
	{
		if (State == S::Attack) Z = -2*Beat(.08f,.28f,.3f,.38f)+3*Beat(.32f,.39f,.41f,.59f);
		if (State == S::Dead) { Roll=21*Beat(0,.15f,.18f,.42f); Z=4*Beat(0,.14f,.17f,.35f); }
	}
	if (Hit)
	{
		const float Recoil = FMath::SmoothStep(0.f,.085f,HitAge)*(1-FMath::SmoothStep(.085f,.32f,HitAge));
		X -= 5*Recoil;
		Z += 3*Recoil;
		Pitch += (UsesLunarMirror() ? 4 : 16)*Recoil;
		Roll += 9*Recoil;
	}
	if (X==0 && Z==0 && Pitch==0 && Roll==0) return;
	const FQuat Rotation = FRotator(Pitch,0,Roll).Quaternion();
	const FVector Offset = FVector(X,0,Z)/Mesh->GetComponentScale().GetAbs().ComponentMax(FVector(.01));
	const FVector Pivot = Pose[0].GetLocation();
	for (auto& Bone : Pose)
	{
		Bone.SetLocation(Pivot + Rotation.RotateVector(Bone.GetLocation()-Pivot) + Offset);
		Bone.SetRotation(Rotation*Bone.GetRotation());
	}
}
