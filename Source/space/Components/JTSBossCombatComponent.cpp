#include "space/Components/JTSBossCombatComponent.h"
#include "space/World/Facility/JTSInteriorZone.h"
#include "space/Components/JTSBossPhaseComponent.h"
#include "space/Components/JTSBossStasisCombatComponent.h"
#include "Camera/CameraShakeBase.h"
#include "space/Components/JTSBossEmergenceFeedbackComponent.h"
#include "Engine/World.h"
#include "Engine/OverlapResult.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "Math/RotationMatrix.h"
#include "space/Player/JTSCharacter.h"
#include "space/Characters/JTSPlanetBoss.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Components/JTSPlanetSurfaceSteeringComponent.h"
#include "space/World/JTSPlanetAnchor.h"

namespace
{
constexpr float SlamImpactReachFraction = .58f;
constexpr float ChargeContactOffset = 150.f;
}

UJTSBossCombatComponent::UJTSBossCombatComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}
double UJTSBossCombatComponent::Now() const
{
	if (const auto* GS = GetWorld()->GetGameState()) return GS->GetServerWorldTimeSeconds();
	return GetWorld()->GetTimeSeconds();
}
float UJTSBossCombatComponent::GetActionElapsed() const { return FMath::Max(0., Now() - ActionStart); }
float UJTSBossCombatComponent::GetActionDuration() const
{
	if (IsScripted() && Action != EJTSBossAction::Death) return ScriptedDuration;
	if (Action == EJTSBossAction::Emerge) return EmergenceDuration;
	if (Action == EJTSBossAction::Stagger) return ActiveStaggerSeconds;
	if (Action == EJTSBossAction::Phase2Transform) return UJTSBossStasisCombatComponent::TransformSeconds;
	if (Action == EJTSBossAction::Death)
		return GetOwner()->FindComponentByClass<UJTSBossStasisCombatComponent>()
			? UJTSBossStasisCombatComponent::DeathSeconds : 3.2f;
	if (const auto* Attack = Attacks.Find(Action))
		return Attack->Duration() + (Action == EJTSBossAction::LightningWhip && !SecondAim.IsZero()
			? UJTSBossStasisCombatComponent::FollowupDelay : 0.f);
	return 0;
}
bool UJTSBossCombatComponent::IsDamageable() const
{
	return IsDormant() || (bEncounterActive && Action != EJTSBossAction::Death
		&& (IsScripted() || bDormantIdle || Action != EJTSBossAction::Emerge || GetActionElapsed() >= EmergenceDuration * .8f));
}
bool UJTSBossCombatComponent::IsVulnerable() const
{
	if (Action == EJTSBossAction::Stagger) return true;
	const auto* Attack = Attacks.Find(Action);
	return Attack && GetActionElapsed() >= Attack->Windup + Attack->Active;
}
bool UJTSBossCombatComponent::IsLivingParticipant(const APawn* Pawn)
{
	const auto* Character = Cast<AJTSCharacter>(Pawn);
	return IsValid(Character) && !Character->IsBoarded() && !Character->GetHealthComponent()->IsDead();
}
bool UJTSBossCombatComponent::IsInEncounterArea(const FVector& Point, float FallbackRadius) const
{
	if (bArenaBound) return IsValid(ArenaZone) && ArenaZone->Contains(Point);
	return FVector::DistSquared(Point, GetOwner()->GetActorLocation()) <= FMath::Square(FallbackRadius);
}
float UJTSBossCombatComponent::GetArenaInset() const
{
	return FMath::Max(ArenaBodyInset, CastChecked<AJTSPlanetBoss>(GetOwner())->Steering->BodyRadius);
}
bool UJTSBossCombatComponent::IsInsideMovementBounds(const FVector& Point) const
{
	return !bArenaBound || (IsValid(ArenaZone) && ArenaZone->Contains(Point, GetArenaInset()));
}
bool UJTSBossCombatComponent::CanTarget(const APawn* Pawn) const
{
	if (!IsLivingParticipant(Pawn)) return false;
	const FVector Point = Pawn->GetActorLocation();
	return bArenaBound ? IsInEncounterArea(Point, 0)
		: FVector::DistSquared(Point, Home.GetLocation()) <= FMath::Square(LeashRadius);
}
void UJTSBossCombatComponent::Initialize(AJTSPlanetAnchor* InPlanet, AJTSInteriorZone* InArenaZone, bool bStartDormant)
{
	Boss = Cast<AJTSPlanetBoss>(GetOwner());
	if (!Boss.IsValid() || !Boss->HasAuthority() || !InPlanet) return;
	Stasis = Boss->FindComponentByClass<UJTSBossStasisCombatComponent>();
	Planet = InPlanet;
	ArenaZone = InArenaZone;
	bArenaBound = IsValid(ArenaZone);
	Home = Boss->GetActorTransform();
	bDormantIdle = bArenaBound && bStartDormant;
	if (bDormantIdle)
	{
		// Only the encounter's validated opening hit may remove this guard.
		Boss->Health->SetInvulnerable(true);
		BeginAction(EJTSBossAction::IdleDormant);
	}
	else Wake();
}
void UJTSBossCombatComponent::Wake()
{
	if (!GetOwner()->HasAuthority() || !Boss.IsValid() || !Planet || bEncounterActive || Boss->Health->IsDead()) return;
	bEncounterActive = true;
	Boss->Health->SetInvulnerable(false);
	LastUpdate = Now();
	BeginAction(EJTSBossAction::Emerge);
	GetWorld()->GetTimerManager().SetTimer(UpdateTimer, this, &ThisClass::Update, .04f, true);
}
void UJTSBossCombatComponent::PlayScriptedAction(EJTSBossAction Clip, double Start, float Seconds)
{
	if (!GetOwner()->HasAuthority() || !Boss.IsValid() || !bEncounterActive || Boss->Health->IsDead()) return;
	GetWorld()->GetTimerManager().ClearTimer(UpdateTimer);
	HitPlayers.Reset();
	Target.Reset();
	ScriptedDuration = Seconds;
	Action = Clip;
	ActionStart = Start;
	Boss->RefreshAction();
	Boss->ForceNetUpdate();
}
void UJTSBossCombatComponent::ResetCombat()
{
	if (!GetOwner()->HasAuthority() || !Boss.IsValid() || !bEncounterActive || Boss->Health->IsDead()) return;
	bEncounterActive = false;
	ScriptedDuration = 0;
	if (Stasis) Stasis->ClearEncounter();
	GetWorld()->GetTimerManager().ClearTimer(UpdateTimer);
	Boss->Health->SetInvulnerable(true);
	Target.Reset();
	ReadyAt.Reset();
	LastAttack = EJTSBossAction::Slam;
	RepeatCount = 0;
	LastRanged = EJTSBossAction::Idle;
	LastUpdate = NextDecision = NextStagger = 0;
	ActiveStaggerSeconds = StaggerDamage = TurnVelocity = 0;
	ComboCount = 0;
	Boss->Steering->ResetHeading();
	Boss->SetActorTransform(Home, false, nullptr, ETeleportType::TeleportPhysics);
	BeginAction(bDormantIdle ? EJTSBossAction::IdleDormant : EJTSBossAction::Idle);
}
void UJTSBossCombatComponent::OnPhaseChanged()
{
	if (!bEncounterActive) return;
	ReadyAt.Reset();
	ComboCount = 0;
	if (Stasis && Stasis->IsPhaseTwo())
	{
		TurnVelocity = 0;
		BeginAction(EJTSBossAction::Phase2Transform);
		return;
	}
	if (!Attacks.Contains(Action)) return;
	if (Action == EJTSBossAction::Leap)
		Boss->SetActorLocation(LastLeapGround, false, nullptr, ETeleportType::TeleportPhysics);
	NextDecision = Now() + .25;
	BeginAction(EJTSBossAction::Idle);
}
void UJTSBossCombatComponent::BeginAction(EJTSBossAction NewAction)
{
	if (NewAction == EJTSBossAction::Emerge || NewAction == EJTSBossAction::Death) Lure.Reset();
	bObservingBrood = false;
	Action = NewAction;
	ActionStart = Now();
	HitPlayers.Reset();
	bImpactApplied = false;
	PreviousPhase = -1;
	LastContact = FVector::ZeroVector;
	bTravelStopped = false;
	if (Boss.IsValid())
	{
		AttackOrigin = Boss->GetActorLocation();
		LastLeapGround = AttackOrigin;
		AttackForward = Boss->GetActorForwardVector();
		AttackAim = Target.IsValid() ? Target->GetActorLocation() : AttackOrigin + AttackForward * 350;
		if (bPhysicalMoveset && Action == EJTSBossAction::ClawSwipe)
			SecondAim = (AttackAim - AttackOrigin).GetSafeNormal();
		if (Stasis) SecondAim = Stasis->LockAttack(Action, Target.Get());
		if (Planet && NewAction == EJTSBossAction::Leap)
		{
			const FVector Up = AJTSInteriorZone::GetGameplayUp(*Planet, AttackOrigin);
			const FVector Offset = FVector::VectorPlaneProject(AttackAim - AttackOrigin, Up).GetClampedToMaxSize(bPhysicalMoveset ? Attacks.FindRef(NewAction).Reach : 1900.f);
			FVector Destination = AttackOrigin + Offset;
			if (IsValid(ArenaZone)) Destination = ArenaZone->ClampToBounds(Destination, GetArenaInset() + 1);
			FJTSPlanetSurfaceHit Hit;
			AttackAim = AJTSInteriorZone::ProjectGameplayGround(Planet, Destination, Hit) && IsInsideMovementBounds(Hit.ImpactPoint)
				? Hit.ImpactPoint : AttackOrigin;
		}
		Boss->RefreshAction();
		Boss->ForceNetUpdate();
	}
}
APawn* UJTSBossCombatComponent::FindTarget() const
{
	APawn* Best = nullptr;
	float Distance = FMath::Square(AggroRadius);
	if (!Boss.IsValid()) return nullptr;
	for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		auto* PC = It->Get();
		auto* Pawn = PC ? Cast<AJTSCharacter>(PC->GetPawn()) : nullptr;
		if (!CanTarget(Pawn)) continue;
		const float Candidate = FVector::DistSquared(Pawn->GetActorLocation(), Boss->GetActorLocation());
		if (Candidate < Distance) { Best = Pawn; Distance = Candidate; }
	}
	return Best;
}
float UJTSBossCombatComponent::Face(const FVector& Point, float Dt)
{
	if (!Boss.IsValid() || !Planet) return 0;
	FJTSPlanetSurfaceFrame Frame;
	if (!AJTSInteriorZone::GroundFrame(Planet, Boss->GetActorLocation(), Boss->GetActorForwardVector(), Frame)) return 0;
	const FVector Desired = FVector::VectorPlaneProject(Point - Boss->GetActorLocation(), Frame.Up).GetSafeNormal();
	if (Desired.IsNearlyZero()) return 0;
	// Local yaw on a sphere must never interpolate world Euler pitch or roll.
	const float Angle = FMath::RadiansToDegrees(FMath::Atan2(FVector::DotProduct(FVector::CrossProduct(Frame.Forward, Desired), Frame.Up), FVector::DotProduct(Frame.Forward, Desired)));
	const float DesiredSpeed = FMath::Sign(Angle) * FMath::Min(TurnSpeedDegrees, FMath::Sqrt(2 * TurnAccelerationDegrees * FMath::Abs(Angle)));
	TurnVelocity = FMath::FInterpConstantTo(TurnVelocity, DesiredSpeed, Dt, TurnAccelerationDegrees);
	const float Step = FMath::Clamp(TurnVelocity * Dt, -FMath::Abs(Angle), FMath::Abs(Angle));
	Boss->SetActorRotation(FRotationMatrix::MakeFromXZ(Frame.Forward.RotateAngleAxis(Step, Frame.Up), Frame.Up).ToQuat());
	return Angle - Step;
}
void UJTSBossCombatComponent::Move(const FVector& Direction, float Speed, float Dt)
{
	if (!Boss.IsValid() || !Planet) return;
	const bool bCharging = Action == EJTSBossAction::Charge;
	const FVector Origin = Boss->GetActorLocation();
	const FVector Step = FVector::VectorPlaneProject(Direction.GetSafeNormal() * Speed * Dt, AJTSInteriorZone::GetGameplayUp(*Planet, Origin));
	if (bCharging && !IsInsideMovementBounds(Origin + Step))
	{
		bTravelStopped = true;
		return;
	}
	FVector Ground, Heading;
	const bool bCanMove = bCharging
		? Boss->Steering->ConstrainDisplacement(Planet, Origin, Step, Ground, Heading)
		: Boss->Steering->Advance(Planet, Origin, Boss->GetActorForwardVector(), Speed, Dt, Ground, Heading);
	if (bCanMove)
	{
		// The steering component probes the walkable collision geometry for slopes and drops.
		if (IsInsideMovementBounds(Ground))
		{
			const FVector Up = AJTSInteriorZone::GetGameplayUp(*Planet, Ground);
			Boss->SetActorLocationAndRotation(Ground, FRotationMatrix::MakeFromZX(Up, Boss->GetActorForwardVector()).ToQuat());
		}
		else if (bCharging) bTravelStopped = true;
	}
	else if (bCharging && bStaggerOnChargeObstacle) HoldStagger(ChargeObstacleStaggerSeconds);
}
void UJTSBossCombatComponent::MoveLeap(float Progress)
{
	FJTSPlanetSurfaceHit Ground;
	if (!AJTSInteriorZone::ProjectGameplayGround(Planet, FMath::Lerp(AttackOrigin, AttackAim, Progress), Ground))
	{
		if (bArenaBound || bPhysicalMoveset)
		{
			bTravelStopped = true;
			Boss->SetActorLocation(LastLeapGround);
		}
		return;
	}
	const FVector Up = AJTSInteriorZone::GetGameplayUp(*Planet, Ground.ImpactPoint);
	const float Lift = bPhysicalMoveset ? 4 * Progress * (1 - Progress) : FMath::Sin(PI * Progress);
	const FVector Destination = Ground.ImpactPoint + Up * (Progress >= 1 ? 0 : Lift * LeapHeight);
	if (bArenaBound || bPhysicalMoveset)
	{
		const float Radius = Boss->Steering->BodyRadius;
		const float Clearance = Radius + Boss->Steering->BodyGroundClearance;
		const FVector Origin = Boss->GetActorLocation();
		FCollisionQueryParams Query(SCENE_QUERY_STAT(BossLeapTraversal), true, Boss.Get());
		Query.AddIgnoredActor(Planet->GetGameplaySurfaceActor());
		FHitResult Blocker;
		if ((bPhysicalMoveset && (!Boss->Steering->IsWalkable(Planet, Ground)
			|| FMath::Abs((Ground.ImpactPoint - LastLeapGround) | Up) >
				Boss->Steering->MaxStepHeight + FVector::VectorPlaneProject(Ground.ImpactPoint - LastLeapGround, Up).Size()
				* FMath::Tan(FMath::DegreesToRadians(Boss->Steering->MaxSlopeDegrees))))
			|| !IsInsideMovementBounds(Ground.ImpactPoint) || !IsInsideMovementBounds(Destination)
			|| GetWorld()->SweepSingleByObjectType(Blocker, Origin + AJTSInteriorZone::GetGameplayUp(*Planet, Origin) * Clearance,
				Destination + Up * Clearance, FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(Radius), Query))
		{
			bTravelStopped = true;
			Boss->SetActorLocation(LastLeapGround);
			return;
		}
	}
	LastLeapGround = Ground.ImpactPoint;
	const FVector LandingUp = bPhysicalMoveset
		? FMath::Lerp(Up, Ground.ImpactNormal, FMath::SmoothStep(.78f, 1.f, Progress)).GetSafeNormal() : Up;
	Boss->SetActorLocationAndRotation(Destination, FRotationMatrix::MakeFromZX(LandingUp, AttackForward).ToQuat());
}
void UJTSBossCombatComponent::ApproachLure(AActor* Source)
{
    if (!GetOwner()->HasAuthority() || !IsValid(Source) || HardSurfaceTag.IsNone() || !IsEncounterActive()
        || !IsInEncounterArea(Source->GetActorLocation(), AggroRadius)) return;
    Lure = Source;
    LureUntil = Now() + 8.;
}
void UJTSBossCombatComponent::HoldStagger(float Seconds)
{
	if (IsScripted()) return;
	if (!GetOwner()->HasAuthority() || !bEncounterActive || Boss->Health->IsDead()) return;
	ActiveStaggerSeconds = FMath::Max(.1f, Seconds);
	BeginAction(EJTSBossAction::Stagger);
}
void UJTSBossCombatComponent::InterruptBrood()
{
	if (!GetOwner()->HasAuthority() || !Stasis || Action != EJTSBossAction::BroodSpawn || !bEncounterActive) return;
	NextDecision = Now() + Stasis->GetPause();
	BeginAction(EJTSBossAction::Idle);
}
bool UJTSBossCombatComponent::IsLeftSwipe() const
{
	return bPhysicalMoveset && Action == EJTSBossAction::ClawSwipe && (SecondAim | GetOwner()->GetActorRightVector()) < 0;
}

EJTSBossAction UJTSBossCombatComponent::SelectPhysical(float Distance, float Front, float BodyRadius, double Time) const
{
	using A = EJTSBossAction;
	auto Ready = [&](A Move)
	{
		return Attacks.Contains(Move) && Time >= ReadyAt.FindRef(Move) && (LastAttack != Move || RepeatCount < 2);
	};
	if (Front >= .9f)
	{
		const bool Jump = Distance >= 800 && Distance <= 2000 && Ready(A::Leap);
		const bool Rush = Distance >= 700 && Distance <= 2200 && Ready(A::Charge);
		if (Jump && (!Rush || LastRanged == A::Charge || (LastRanged == A::Idle && Distance <= 1500))) return A::Leap;
		if (Rush) return A::Charge;
		if (Jump) return A::Leap;
	}
	if (Front < .82f && Front > -.33f && Ready(A::ClawSwipe))
	{
		const auto& Swipe = Attacks[A::ClawSwipe];
		if (FMath::Abs(Distance - Swipe.Reach) <= Swipe.Radius + BodyRadius) return A::ClawSwipe;
	}
	if (Front < .88f) return A::Walk;
	const bool Bite = Distance < 400 && Ready(A::Bite);
	const bool Sweep = Ready(A::Sweep) && FMath::Abs(Distance - Attacks[A::Sweep].Reach) <= Attacks[A::Sweep].Radius + BodyRadius;
	const FVector2D TargetPoint(Distance * Front, Distance * FMath::Sqrt(FMath::Max(0.f, 1 - Front * Front)));
	const bool Slam = Ready(A::Slam) && FMath::Min((TargetPoint - SlamRight).Size(),
		(TargetPoint - FVector2D(SlamLeft.X, -SlamLeft.Y)).Size()) <= Attacks[A::Slam].Radius + BodyRadius;
	if (Bite && (Distance < 260 || LastAttack == A::Sweep) && LastAttack != A::Bite) return A::Bite;
	if (Slam && LastAttack != A::Slam) return A::Slam;
	if (Sweep && LastAttack != A::Sweep) return A::Sweep;
	if (Bite) return A::Bite;
	if (Slam) return A::Slam;
	return Sweep ? A::Sweep : A::Walk;
}

void UJTSBossCombatComponent::ChooseAttack(APawn* Pawn)
{
	const FVector Delta = FVector::VectorPlaneProject(Pawn->GetActorLocation() - Boss->GetActorLocation(), Boss->GetActorUpVector());
	const float Distance = Delta.Size();
	if (Stasis)
	{
		const auto Next = Stasis->SelectAttack(*Pawn, ReadyAt, Now());
		if (const auto* Attack = Attacks.Find(Next))
		{
			ReadyAt.Add(Next, Now() + Attack->Cooldown);
			BeginAction(Next);
		}
		else if (Action != Next) BeginAction(Next);
		return;
	}
	const float Front = FVector::DotProduct(Delta.GetSafeNormal(), Boss->GetActorForwardVector());
	if (bPhysicalMoveset)
	{
		const auto Next = SelectPhysical(Distance, Front, Pawn->GetSimpleCollisionRadius(), Now());
		if (Next == EJTSBossAction::Walk)
		{
			if (Action != Next) BeginAction(Next);
			return;
		}
		RepeatCount = LastAttack == Next ? RepeatCount + 1 : 1;
		LastAttack = Next;
		if (Next == EJTSBossAction::Leap || Next == EJTSBossAction::Charge) LastRanged = Next;
		++ComboCount;
		ReadyAt.Add(Next, Now() + Attacks[Next].Cooldown);
		BeginAction(Next);
		return;
	}
	auto Ready = [&](EJTSBossAction A) { return Attacks.Contains(A) && Now() >= ReadyAt.FindRef(A); };
	EJTSBossAction Next = EJTSBossAction::Walk;
	if (Distance > 850 && Front > .85f)
	{
		if (Distance > 1150 && LastAttack == EJTSBossAction::Charge && Ready(EJTSBossAction::Leap)) Next = EJTSBossAction::Leap;
		else if (Ready(EJTSBossAction::Charge)) Next = EJTSBossAction::Charge;
		else if (Ready(EJTSBossAction::Leap)) Next = EJTSBossAction::Leap;
	}
	const auto* Slam = Attacks.Find(EJTSBossAction::Slam);
	const auto* Sweep = Attacks.Find(EJTSBossAction::Sweep);
	const float BodyRadius = Pawn->GetSimpleCollisionRadius();
	const bool bCanSlam = Slam && Ready(EJTSBossAction::Slam) && Front > .45f && Distance <= Slam->Reach * .58f + Slam->Radius + BodyRadius - 5;
	const bool bCanSweep = Sweep && Ready(EJTSBossAction::Sweep) && Front > -.15f && Distance <= Sweep->Reach + BodyRadius - 5;
	if (bCanSlam || bCanSweep)
	{
		if (bCanSweep && (Front < .7f || LastAttack == EJTSBossAction::Slam || !bCanSlam)) Next = EJTSBossAction::Sweep;
		else if (bCanSlam) Next = EJTSBossAction::Slam;
	}
	if (Next == EJTSBossAction::Walk)
	{
		if (bDormantIdle && Distance <= 320) Next = EJTSBossAction::Idle;
		if (Action != Next) BeginAction(Next);
		return;
	}
	LastAttack = Next;
	++ComboCount;
	ReadyAt.Add(Next, Now() + Attacks[Next].Cooldown);
	BeginAction(Next);
}
void UJTSBossCombatComponent::ApplyAttack(float Phase, const FVector& PreviousLocation)
{
	const auto* Attack = Attacks.Find(Action);
	if (!Attack || !Boss.IsValid() || !Planet) return;
	if (bPhysicalMoveset)
	{
		ApplyPhysical(Phase, PreviousLocation, *Attack);
		return;
	}
	const FVector Origin = Boss->GetActorLocation();
	const FVector Up = AJTSInteriorZone::GetGameplayUp(*Planet, Origin);
	for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		auto* PC = It->Get();
		auto* Pawn = PC ? Cast<AJTSCharacter>(PC->GetPawn()) : nullptr;
		if (!IsLivingParticipant(Pawn) || HitPlayers.Contains(Pawn)) continue;
		const FVector Point = Pawn->GetActorLocation();
		if (bArenaBound && !IsInEncounterArea(Point, 0)) continue;
		const FVector Delta = FVector::VectorPlaneProject(Point - Origin, Up);
		const float Height = FMath::Abs(FVector::DotProduct(Point - Origin, Up));
		const float BodyRadius = Pawn->GetSimpleCollisionRadius();
		bool bHit = false;
		if (Action == EJTSBossAction::Charge)
			bHit = Height < 230 && FMath::PointDistToSegment(Point - Up * FVector::DotProduct(Point - Origin, Up), PreviousLocation + AttackForward * ChargeContactOffset, Origin + AttackForward * ChargeContactOffset) <= Attack->Radius + BodyRadius;
		else if (Action == EJTSBossAction::Leap)
			bHit = Height < 220 && Delta.Size() <= Attack->Radius + BodyRadius;
		else if (Action == EJTSBossAction::Slam)
			bHit = Height < 240 && (Delta - AttackForward * Attack->Reach * SlamImpactReachFraction).Size() <= Attack->Radius + BodyRadius;
		else if (Action == EJTSBossAction::Sweep)
		{
			const FVector SweepHeading = AttackForward.RotateAngleAxis(FMath::Lerp(-Attack->ArcDegrees * .5f, Attack->ArcDegrees * .5f, Phase), Up);
			bHit = Height < 240 && Delta.Size() <= Attack->Reach + BodyRadius && FVector::DotProduct(Delta.GetSafeNormal(), SweepHeading) > .80f;
		}
		if (!bHit) continue;
		FCollisionQueryParams Query(SCENE_QUERY_STAT(BossAttackVisibility), false, Boss.Get());
		Query.AddIgnoredActor(Pawn);
		FHitResult Blocker;
		if (GetWorld()->LineTraceSingleByChannel(Blocker, Origin + Up * 100, Point, ECC_Visibility, Query)) continue;
		HitPlayers.Add(Pawn);
		UGameplayStatics::ApplyDamage(Pawn, Attack->Damage, nullptr, Boss.Get(), nullptr);
	}
}
void UJTSBossCombatComponent::MulticastContact_Implementation(EJTSBossAction Move, FVector_NetQuantize10 Center,
	FVector_NetQuantizeNormal Normal, float Radius, bool bFirst)
{
	if (GetNetMode() == NM_DedicatedServer || !bPhysicalMoveset || Action != Move) return;
	if (auto* Feedback = GetOwner()->FindComponentByClass<UJTSBossEmergenceFeedbackComponent>())
		Feedback->EmitContact(Center, Normal, Radius, bFirst);
}

void UJTSBossCombatComponent::ApplyPhysical(float Phase, const FVector& PreviousLocation, const FJTSBossAttack& Attack)
{
	using A = EJTSBossAction;
	const FVector Origin = Boss->GetActorLocation();
	const FVector Up = Planet->GetRadialUpVector(Origin);
	const FVector Forward = FVector::VectorPlaneProject(AttackForward, Up).GetSafeNormal();
	const FVector Right = Up ^ Forward;
	const bool Arc = Action == A::Sweep || Action == A::ClawSwipe;
	// The ground sample used for damage is also the source sent to observers. No second client clock or trace.
	auto Contact = [&](const FVector& Sample, bool bFirst, bool bTrail)
	{
		FJTSPlanetSurfaceHit Ground;
		if (!Planet->ProjectPointToSurface(Sample, Ground)) return;
		const FVector End = Ground.ImpactPoint;
		const FVector Start = bTrail && !LastContact.IsZero() ? LastContact : End;
		LastContact = End;
		if (Arc || Action == A::Charge || PreviousPhase < 0)
		{
			MulticastContact(Action, End, Ground.ImpactNormal, Attack.Radius, bFirst);
#if !UE_BUILD_SHIPPING
			if (FParse::Param(FCommandLine::Get(), TEXT("BossContactAudit")))
				UE_LOG(LogTemp, Display, TEXT("ContactHit %d %.4f %.4f %s %.1f"), int32(Action), ActionStart, GetActionElapsed(), *End.ToString(), Attack.Radius);
#endif
		}
		for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
		{
			auto* PC = It->Get();
			auto* Pawn = PC ? Cast<AJTSCharacter>(PC->GetPawn()) : nullptr;
			if (!IsLivingParticipant(Pawn) || HitPlayers.Contains(Pawn)) continue;
			const FVector Point = Pawn->GetActorLocation();
			if (bArenaBound && !IsInEncounterArea(Point, 0)) continue;
			const FVector Closest = FMath::ClosestPointOnSegment(Point, Start, End);
			const FVector Delta = Point - Closest;
			if (FMath::Abs(Delta | Up) > (Action == A::Bite ? 165.f : 220.f)
				|| FVector::VectorPlaneProject(Delta, Up).Size() > Attack.Radius + Pawn->GetSimpleCollisionRadius()) continue;
			FCollisionQueryParams Query(SCENE_QUERY_STAT(BossContactVisibility), false, Boss.Get());
			Query.AddIgnoredActor(Pawn);
			if (GetWorld()->LineTraceTestByChannel(Origin + Up * 100, Point, ECC_Visibility, Query)) continue;
			HitPlayers.Add(Pawn);
			UGameplayStatics::ApplyDamage(Pawn, Attack.Damage, nullptr, Boss.Get(), nullptr);
		}
	};
	if (Arc)
	{
		// Include both endpoints even when a timer update spans several animation samples.
		const int32 Steps = FMath::Max(1, FMath::CeilToInt(Attack.ArcDegrees / 8.f));
		const int32 First = PreviousPhase < 0 ? 0 : FMath::FloorToInt(PreviousPhase * Steps) + 1;
		for (int32 I = First; I <= FMath::FloorToInt(Phase * Steps); ++I)
		{
			const float Degrees = Attack.ArcDegrees * I / Steps;
			const float Yaw = Action == A::Sweep ? Degrees - Attack.ArcDegrees * .5f
				: (IsLeftSwipe() ? -1 : 1) * (SwipeStartDegrees + Degrees);
			Contact(Origin + Forward.RotateAngleAxis(Yaw, Up) * Attack.Reach, I == 0, I > 0);
		}
	}
	else if (Action == A::Charge)
	{
		if (PreviousPhase < 0) Contact(PreviousLocation + Forward * ChargeContact, true, false);
		Contact(Origin + Forward * ChargeContact, false, true);
	}
	else
	{
		if (Action == A::Slam)
		{
			Contact(Origin + Forward * SlamLeft.X + Right * SlamLeft.Y, true, false);
			Contact(Origin + Forward * SlamRight.X + Right * SlamRight.Y, false, false);
		}
		else Contact(Action == A::Bite ? Origin + Forward * Attack.Reach : Origin, true, false);
	}
	PreviousPhase = Phase;
}

void UJTSBossCombatComponent::Update()
{
	if (!bEncounterActive || !Boss.IsValid() || !Planet || Boss->Health->IsDead()) return;
	const double Time = Now();
	const float Dt = FMath::Clamp(float(Time - LastUpdate), .001f, .12f);
	LastUpdate = Time;
	const float Elapsed = GetActionElapsed();
	if (Stasis)
	{
		Stasis->UpdateHazards(Time);
		if (Action == EJTSBossAction::Phase2Transform)
		{
			if (Elapsed >= GetActionDuration())
			{
				NextDecision = Time;
				BeginAction(EJTSBossAction::Idle);
			}
			return;
		}
		if (const auto* Attack = Attacks.Find(Action))
		{
			const auto Previous = Action;
			Stasis->AdvanceAttack(Action, *Attack, Elapsed);
			if (Action == Previous && Elapsed >= GetActionDuration())
			{
				if (Action == EJTSBossAction::BroodSpawn)
				{
					BeginAction(EJTSBossAction::Idle);
					bObservingBrood = true;
					NextDecision = Time + Stasis->BroodObservation;
					return;
				}
				// Count the animation recovery as part of the party's breathing room.
				NextDecision = Time + (Stasis->IsMelee(Action) ? .16f / (Stasis->IsPhaseTwo() ? 1.2f : 1.f)
					: FMath::Max(0.f, Stasis->GetPause() - Attack->Recovery));
				BeginAction(EJTSBossAction::Idle);
			}
			return;
		}
	}
	if (Action == EJTSBossAction::Emerge || Action == EJTSBossAction::Stagger)
	{
		if (Elapsed >= GetActionDuration())
		{
			BeginAction(EJTSBossAction::Idle);
			NextDecision = Time + (Stasis ? .28f : AttackPause);
		}
		return;
	}
    if (Action == EJTSBossAction::Slam && !bImpactApplied && Attacks.Contains(Action) && Elapsed >= Attacks[Action].Windup)
    {
        bImpactApplied = true;
        const auto* Phases = Boss->FindComponentByClass<UJTSBossPhaseComponent>();
        if (Phases && Phases->Phases.IsValidIndex(Phases->PhaseIndex))
        {
            const auto Shake = Phases->Phases[Phases->PhaseIndex].SlamImpactShake;
            if (Shake) UGameplayStatics::PlayWorldCameraShake(this, Shake, Boss->GetActorLocation(), 0, AggroRadius);
        }
    }
    if (!HardSurfaceTag.IsNone() && (Action == EJTSBossAction::Charge || Action == EJTSBossAction::Slam)
        && Attacks.Contains(Action) && Elapsed >= Attacks[Action].Windup && Elapsed <= Attacks[Action].Windup + Attacks[Action].Active)
    {
        const FJTSBossAttack& Attack = Attacks[Action];
        const float Reach = Action == EJTSBossAction::Slam ? Attack.Reach * SlamImpactReachFraction : ChargeContactOffset;
        const FVector Center = Boss->GetActorLocation() + AttackForward * Reach;
        TArray<FOverlapResult> Contacts;
        FCollisionObjectQueryParams Surfaces(ECC_WorldStatic);
        Surfaces.AddObjectTypesToQuery(ECC_WorldDynamic);
        GetWorld()->OverlapMultiByObjectType(Contacts, Center, FQuat::Identity, Surfaces,
            FCollisionShape::MakeSphere(FMath::Max(1.f, Attack.Radius)),
            FCollisionQueryParams(SCENE_QUERY_STAT(BossGroundImpact), true, Boss.Get()));
        if (Contacts.ContainsByPredicate([this](const FOverlapResult& Contact)
            { return Contact.GetActor() && Contact.GetActor()->ActorHasTag(HardSurfaceTag); }))
        {
            Lure.Reset();
            HoldStagger(ChargeObstacleStaggerSeconds);
            return;
        }
    }
	if (const auto* Attack = Attacks.Find(Action))
	{
		if (Elapsed < Attack->Windup)
		{
			if (!bPhysicalMoveset && Elapsed < Attack->Windup * .65f && CanTarget(Target.Get())) Face(Target->GetActorLocation(), Dt);
			AttackForward = Boss->GetActorForwardVector();
		}
		else
		{
			const FVector Previous = Boss->GetActorLocation();
			const float Phase = FMath::Clamp((Elapsed - Attack->Windup) / FMath::Max(.05f, Attack->Active), 0.f, 1.f);
			if (Action == EJTSBossAction::Leap && !bImpactApplied)
			{
				if (!bTravelStopped) MoveLeap(Phase);
				if (bPhysicalMoveset && bTravelStopped) { HoldStagger(StaggerSeconds); return; }
				if (Phase >= 1) { if (!bTravelStopped) ApplyAttack(1, Previous); bImpactApplied = true; }
			}
			else if (!bTravelStopped && (bPhysicalMoveset ? PreviousPhase < 1 : Elapsed <= Attack->Windup + Attack->Active))
			{
				if (Action == EJTSBossAction::Charge)
				{
					const float TravelTime = bPhysicalMoveset ? (Phase - FMath::Max(0.f, PreviousPhase)) * Attack->Active : Dt;
					if (TravelTime > 0) Move(AttackForward, ChargeSpeed, TravelTime);
					if (bPhysicalMoveset && Action != EJTSBossAction::Charge) return;
				}
				ApplyAttack(Phase, Previous);
			}
		}
		if (Elapsed >= Attack->Duration())
		{
			Target = FindTarget();
			const bool bCombo = Target.IsValid() && ComboCount < 2 && FVector::DistSquared(Target->GetActorLocation(), Boss->GetActorLocation()) < FMath::Square(650.f);
			BeginAction(EJTSBossAction::Idle);
			NextDecision = Time + (bCombo ? .25 : AttackPause);
			if (!bCombo) ComboCount = 0;
		}
		return;
	}
	if (bObservingBrood && Time < NextDecision) return;
    if (Lure.IsValid() && Time < LureUntil)
    {
        if (Time < NextDecision) return;
        const FVector Point = Lure->GetActorLocation();
        const float Angle = Face(Point, Dt);
        if (FMath::Abs(Angle) < 12 && Attacks.Contains(EJTSBossAction::Charge))
        {
            Target.Reset();
            BeginAction(EJTSBossAction::Charge);
        }
        return;
    }
	Target = Stasis ? Stasis->SelectTarget(ReadyAt, Time, Target.Get()) : FindTarget();
	if (!Target.IsValid())
	{
		ComboCount = 0;
		if (FVector::DistSquared(Home.GetLocation(), Boss->GetActorLocation()) > FMath::Square(150.f))
		{
			const float Angle = Face(Home.GetLocation(), Dt);
			if (FMath::Abs(Angle) > 20)
			{
				const auto Turn = Angle > 0 ? EJTSBossAction::TurnRight : EJTSBossAction::TurnLeft;
				if (Action != Turn) BeginAction(Turn);
				return;
			}
			if (Action != EJTSBossAction::Walk) BeginAction(EJTSBossAction::Walk);
			Move(Home.GetLocation() - Boss->GetActorLocation(), WalkSpeed, Dt);
		}
		else if (Action != EJTSBossAction::Idle) BeginAction(EJTSBossAction::Idle);
		return;
	}
	if (bPhysicalMoveset)
	{
		const FVector Delta = FVector::VectorPlaneProject(Target->GetActorLocation() - Boss->GetActorLocation(), Boss->GetActorUpVector());
		if (SelectPhysical(Delta.Size(), Delta.GetSafeNormal() | Boss->GetActorForwardVector(),
			Target->GetSimpleCollisionRadius(), Time) == EJTSBossAction::ClawSwipe)
		{
			if (Time >= NextDecision) ChooseAttack(Target.Get());
			return;
		}
	}
	// Decide on the exposed flank before Face turns that information into a frontal attack.
	if (Stasis && Stasis->CanSwipe(*Target.Get(), ReadyAt, Time))
	{
		if (Time >= NextDecision) ChooseAttack(Target.Get());
		return;
	}
	const float Angle = Face(Target->GetActorLocation(), Dt);
	const bool bTurning = Action == EJTSBossAction::TurnLeft || Action == EJTSBossAction::TurnRight;
	// The charge follows the facing locked at the start of the windup.
	const float FacingTolerance = Stasis ? 4.f : (bTurning ? 7.f : bPhysicalMoveset ? 6.f : 25.f);
	if (FMath::Abs(Angle) > FacingTolerance)
	{
		const auto Turn = Angle > 0 ? EJTSBossAction::TurnRight : EJTSBossAction::TurnLeft;
		if (Action != Turn) BeginAction(Turn);
		return;
	}
	if (bTurning) BeginAction(EJTSBossAction::Idle);
	if (Time < NextDecision)
	{
		if (Stasis && FVector::DistSquared(Target->GetActorLocation(), Boss->GetActorLocation()) > FMath::Square(1100.f))
		{
			if (Action != EJTSBossAction::Walk) BeginAction(EJTSBossAction::Walk);
			Move(Target->GetActorLocation() - Boss->GetActorLocation(), WalkSpeed, Dt);
		}
		return;
	}
	ChooseAttack(Target.Get());
	if (Action == EJTSBossAction::Walk)
	{
		const float Distance = FVector::Dist(Target->GetActorLocation(), Boss->GetActorLocation());
		if (Distance > 320) Move(Target->GetActorLocation() - Boss->GetActorLocation(), WalkSpeed, Dt);
	}
}
void UJTSBossCombatComponent::ReactToDamage(float Damage)
{
	if (!GetOwner()->HasAuthority() || !bEncounterActive || Boss->Health->IsDead() || StaggerThreshold <= 0) return;
	StaggerDamage += Damage;
	if (StaggerDamage >= StaggerThreshold && Now() >= NextStagger && (Action == EJTSBossAction::Idle || Action == EJTSBossAction::Walk || Action == EJTSBossAction::TurnLeft || Action == EJTSBossAction::TurnRight || IsVulnerable()))
	{
		StaggerDamage = 0;
		NextStagger = Now() + 7;
		HoldStagger(StaggerSeconds);
	}
}
void UJTSBossCombatComponent::Die()
{
	if (!GetOwner()->HasAuthority()) return;
	GetWorld()->GetTimerManager().ClearTimer(UpdateTimer);
	if (Stasis) Stasis->ClearEncounter();
	BeginAction(EJTSBossAction::Death);
}
void UJTSBossCombatComponent::OnRep_Action()
{
	Boss = Cast<AJTSPlanetBoss>(GetOwner());
	if (Boss.IsValid()) Boss->RefreshAction();
}
void UJTSBossCombatComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UJTSBossCombatComponent, Action);
	DOREPLIFETIME(UJTSBossCombatComponent, ActionStart);
	DOREPLIFETIME(UJTSBossCombatComponent, AttackAim);
	DOREPLIFETIME(UJTSBossCombatComponent, SecondAim);
	DOREPLIFETIME(UJTSBossCombatComponent, Planet);
	DOREPLIFETIME(UJTSBossCombatComponent, ArenaZone);
	DOREPLIFETIME(UJTSBossCombatComponent, bArenaBound);
	DOREPLIFETIME(UJTSBossCombatComponent, bDormantIdle);
	DOREPLIFETIME(UJTSBossCombatComponent, bEncounterActive);
	DOREPLIFETIME(UJTSBossCombatComponent, ActiveStaggerSeconds);
	DOREPLIFETIME(UJTSBossCombatComponent, ScriptedDuration);
}
void UJTSBossCombatComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(UpdateTimer);
	}
	Super::EndPlay(Reason);
}
