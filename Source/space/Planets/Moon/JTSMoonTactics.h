#pragma once
#include "space/Characters/JTSPlanetSurfaceCreature.h"

struct FJTSMoonStrike
{
	float Lead, Active, Recovery, Damage, Range, Push;
	float Duration() const { return Lead + Active + Recovery; }
	bool Open(float Age) const { return Age >= Lead && Age < Lead + Active; }
};

// Server-only strategy, driven by the settlement's existing behavior clock.
// The ecology director may supply a bounded encounter, never a player RPC.
struct FJTSMoonTactics
{
	using S = EJTSForagerState;
	using R = EJTSMoonRole;
	AJTSPlanetSurfaceCreature& C;
	const R Role;
	FJTSMoonTactics(AJTSPlanetSurfaceCreature& Owner, R InRole) : C(Owner), Role(InRole) {}
	static bool Enabled(R InRole, FName Planet) { return InRole != R::None && Planet == TEXT("Moon"); }
	FJTSMoonStrike Strike() const;
	bool Engage(AJTSPlanetSurfaceCreature* Other);
	AActor* Target() const { return Focus.Get(); }
	bool Vulnerable() const { return C.State == S::Stagger || C.State == S::Recover; }
	bool IsLoaded() const { return bLoaded; }
	bool IsStriking() const;
	float Age() const;
	bool Defend(APawn* Pawn, double Now, float Dt);
	bool UpdateCombat(double Now, float Dt);
	bool UpdateActivity(double Now, float Dt);
	bool Damaged(AActor* Causer, float Damage);
	float Armor(AActor* Causer, AController* Instigator) const;
	bool Impulse(float Speed);
	void Recall();
	void Register();
	void Unregister();
	void Publish();
	void ServiceBody(double Now);
	FVector Separate(FVector Ground);
	float Radius() const;
	bool OnPatrol() const { return PatrolEnd > 0; }
	bool CanPatrol() const;
	void Patrol(FVector Relay, double Deadline, int32 Lane, AJTSPlanetSurfaceCreature* Prey);
	bool Blinded() const;
	friend struct FJTSMoonCrowd;
	void ReceiveMeal(AJTSPlanetSurfaceCreature* Worker);

private:
	TWeakObjectPtr<class UJTSPlanetEnemySubsystem> Host;
	TWeakObjectPtr<AJTSPlanetSurfaceCreature> Quarry;
	FVector Rendezvous = FVector::ZeroVector, ChaseStart = FVector::ZeroVector;
	double PatrolEnd = 0, NextSense = 0, NextFlash = 0, ImmuneUntil = 0, NextBody = 0;
	int32 LaneIndex = 0, Seat = INDEX_NONE;
	bool bWildStrike = false;
	void ClearFocus();
	bool Hunt(double Now, float Dt);
	void Flash(AJTSPlanetSurfaceCreature& Animal, double Now);
	void Pulse();
	void WildHit(AJTSPlanetSurfaceCreature& Animal);
	void Trail(double Now);
	double NextTrail = 0;
	TWeakObjectPtr<AActor> Focus, Source;
	FVector Heading = FVector::ZeroVector, Destination = FVector::ZeroVector;
	double Started = 0, Until = 0, LastFlank = -10, NextTurn = 0, NextIdle = 0, BlindUntil = 0;
	bool bSpent = false, bLoaded = false, bGuarded = false;
	int32 Cycle = 0;
	void Play(S State, float Duration = 0);
	void Face(FVector Direction, float Alpha = 1);
	bool Turn(FVector To, double Now);
	bool CanHit(AActor* Victim, float Range, bool bRadial = false) const;
	void BeginStrike(AActor* Victim);
	bool AdvanceStrike(double Now, float Dt);
	void Displace(FVector Delta);
	void Gather(double Now, float Dt);
	void Graze(double Now, float Dt);
};
