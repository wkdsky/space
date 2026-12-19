#include "space/Components/JTSBossStasisCombatComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "space/Characters/JTSPlanetBoss.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/Components/JTSBossPhaseComponent.h"
#include "space/Components/JTSBossStasisPresentationComponent.h"
#include "space/Components/JTSCreatureTacticsComponent.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Components/JTSPlanetSurfaceSteeringComponent.h"
#include "space/Player/JTSCharacter.h"
#include "space/Player/JTSCharacterMovementComponent.h"
#include "space/World/Facility/JTSInteriorZone.h"
#include "space/World/JTSPlanetAnchor.h"

namespace
{
using EAction = EJTSBossAction;

bool ClearPath(AActor& Source, AJTSCharacter& Player, const FVector& From)
{
	FCollisionQueryParams Params(SCENE_QUERY_STAT(StasisImpact), false, &Source);
	Params.AddIgnoredActor(&Player);
	Params.AddIgnoredActor(Source.GetOwner());
	return !Source.GetWorld()->LineTraceTestByObjectType(From, Player.GetActorLocation(),
		FCollisionObjectQueryParams(ECC_WorldStatic), Params);
}

FVector OnPlane(const FVector& Point, const FVector& Origin, const FVector& Up)
{
	return Origin + FVector::VectorPlaneProject(Point - Origin, Up);
}
}

bool FJTSStasisHazard::Covers(const FVector& Ground) const
{
	const FVector Axis = End - Start;
	const double Along = FVector::DotProduct(Ground - Start, Axis);
	return Along >= 0 && Along <= Axis.SizeSquared()
		&& FMath::PointDistToSegment(Ground, Start, End) <= HalfWidth;
}

UJTSBossStasisCombatComponent::UJTSBossStasisCombatComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

TArray<AJTSCharacter*, TInlineAllocator<4>> UJTSBossStasisCombatComponent::Participants() const
{
	TArray<AJTSCharacter*, TInlineAllocator<4>> Players;
	const auto* Combat = CastChecked<AJTSPlanetBoss>(GetOwner())->Combat.Get();
	for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		auto* Player = It->Get() ? Cast<AJTSCharacter>(It->Get()->GetPawn()) : nullptr;
		if (UJTSBossCombatComponent::IsLivingParticipant(Player) && Combat->IsInEncounterArea(Player->GetActorLocation(), 0))
			Players.Add(Player);
	}
	return Players;
}

float UJTSBossStasisCombatComponent::GetPause() const
{
	return FMath::Max(1.f, 1.8f - .2f * Participants().Num()) / (IsPhaseTwo() ? 1.2f : 1.f);
}

FVector UJTSBossStasisCombatComponent::LockAttack(EJTSBossAction Action, APawn* Primary)
{
	ImpactCount = 0;
	InterruptDamage = Travel = LastActiveTime = 0;
	bStopped = false;
	Charged.Reset();
	SweepContacts.Reset();
	if (Action == EAction::BroodSpawn)
	{
		Mites.RemoveAll([](const auto& M) { return !M.IsValid(); });
		const int32 Crew = Participants().Num();
		BroodCount = FMath::Min3(Crew + 1, 4, FMath::Min(Crew + 3, 6) - Mites.Num());
		NextHatch = 0;
	}
	// Only pillar staggers carry a contact point in the replicated action payload.
	if (Action == EAction::Stagger) return PendingPillarHit;
	if (Action == EAction::Phase2Transform)
	{
		LastTarget.Reset();
		// Match the one-shot shatter cue instead of quantizing to the combat update interval.
		GetWorld()->GetTimerManager().SetTimer(RuptureTimer, this, &ThisClass::RuptureRing, RuptureSeconds, false);
	}
	if (CastChecked<AJTSPlanetBoss>(GetOwner())->Combat->Attacks.Contains(Action))
	{
		LastTarget = Primary;
		Pressure.Remove(Primary);
	}
	if (Action == EAction::ClawSwipe && Primary)
	{
		// Replicate the committed side independently of subsequent target movement.
		const FVector Right = GetOwner()->GetActorRightVector();
		return ((Primary->GetActorLocation() - GetOwner()->GetActorLocation()) | Right) < 0 ? -Right : Right;
	}
	if (Action == EAction::AnchorSlingshot && Primary)
	{
		InterruptThreshold = AnchorThreshold(Participants().Num());
		SlingDistance = FVector::VectorPlaneProject(Primary->GetActorLocation() - GetOwner()->GetActorLocation(),
			GetOwner()->GetActorUpVector()).Size();
		return PendingAnchor;
	}
	if (Action == EAction::LightningWhip && Primary)
	{
		auto Others = Participants();
		Others.Remove(Cast<AJTSCharacter>(Primary));
		if (!Others.IsEmpty()) return Others[FMath::RandHelper(Others.Num())]->GetActorLocation();
	}
	return FVector::ZeroVector;
}

void UJTSBossStasisCombatComponent::AdvanceAttack(EJTSBossAction Action, const FJTSBossAttack& Attack, float Elapsed)
{
	if (!GetOwner()->HasAuthority() || Elapsed < Attack.Windup) return;
	const auto* Combat = CastChecked<AJTSPlanetBoss>(GetOwner())->Combat.Get();
	const float Time = Elapsed - Attack.Windup;
	if (Action == EAction::ChainVortex)
	{
		if (LastActiveTime < Attack.Active) Vortex(Attack, FMath::Min(Time, Attack.Active));
		return;
	}
	if (Action == EAction::BroodSpawn)
	{
		// Advance at most one socket per update. A hitch never releases several mites together.
		if (Time < Attack.Active && ImpactCount < BroodCount && Time >= NextHatch)
		{
			SpawnMite();
			++ImpactCount;
			NextHatch = FMath::Max(ImpactCount * HatchInterval, Time + HatchInterval - .04f);
		}
		return;
	}
	if (Action == EAction::CrossCombo)
	{
		Combo(Attack, Time);
		return;
	}
	if (Action == EAction::Charge || Action == EAction::AnchorSlingshot)
	{
		if (!bStopped)
		{
			const bool bSling = Action == EAction::AnchorSlingshot;
			Charge(Attack, FMath::Min(Time, Attack.Active), bSling);
			if (bSling && (bStopped || Time >= Attack.Active)) FinishSling(Attack);
		}
		return;
	}
	if (ImpactCount == 0)
	{
		++ImpactCount;
		if (Action == EAction::CrystalRain) LaunchCrystals(Attack);
		else Impact(Action, Attack, Combat->GetAttackAim());
	}
	if (Action == EAction::LightningWhip && ImpactCount == 1 && !Combat->GetSecondAim().IsZero()
		&& Elapsed >= Attack.Windup + FollowupDelay)
	{
		++ImpactCount;
		Impact(Action, Attack, Combat->GetSecondAim());
	}
}

float UJTSBossStasisCombatComponent::BodyScale() const
{
	return CastChecked<AJTSPlanetBoss>(GetOwner())->Mesh->GetComponentScale().X;
}

void UJTSBossStasisCombatComponent::RuptureRing()
{
	auto* Boss = CastChecked<AJTSPlanetBoss>(GetOwner());
	if (!Boss->HasAuthority() || Boss->Combat->GetAction() != EAction::Phase2Transform) return;
	const FVector Waist = Boss->Mesh->GetSocketLocation(WaistSocket);
	const FVector Up = Boss->GetActorUpVector();
	const FVector Center = OnPlane(Waist, Boss->GetActorLocation(), Up);
	const double Now = GetWorld()->GetTimeSeconds();
	for (auto* Player : Participants())
	{
		const FVector Point = Player->GetActorLocation();
		const FVector Out = FVector::VectorPlaneProject(Point - Center, Up);
		if (Out.SizeSquared() > FMath::Square(RuptureRadius()) || FMath::Abs((Point - Center) | Up) > 240 * BodyScale()
			|| !ClearPath(*Boss, *Player, Waist)) continue;
		UGameplayStatics::ApplyDamage(Player, RuptureDamage, nullptr, Boss, nullptr);
		Player->GetCharacterMovement()->AddImpulse(Out.GetSafeNormal(UE_SMALL_NUMBER, Boss->GetActorForwardVector()) * 740 + Up * 315, true);
		FrostUntil.Add(Player, Now + FrostSeconds);
	}
	UpdateHazards(Now);
}

void UJTSBossStasisCombatComponent::Impact(EJTSBossAction Action, const FJTSBossAttack& Attack, const FVector& Aim)
{
	auto* Boss = CastChecked<AJTSPlanetBoss>(GetOwner());
	const FVector Up = Boss->GetActorUpVector();
	const FVector Origin = Boss->GetActorLocation();
	const FVector Center = Action == EAction::CryoBlast
		? OnPlane(Boss->Mesh->GetSocketLocation(WaistSocket), Origin, Up) : Origin;
	const FVector Forward = FVector::VectorPlaneProject(Aim - Origin, Up).GetSafeNormal(UE_SMALL_NUMBER, Boss->GetActorForwardVector());
	if (Action == EAction::LightningWhip)
	{
		auto& Crack = Hazards.AddDefaulted_GetRef();
		Crack.Start = Origin;
		Crack.End = Origin + Forward * Attack.Reach;
		Crack.HalfWidth = Attack.Radius;
		Crack.Expires = GetWorld()->GetTimeSeconds() + CrackSeconds;
		OnRep_Hazards();
		Boss->ForceNetUpdate();
	}
	for (AJTSCharacter* Player : Participants())
	{
		const FVector Point = Player->GetActorLocation();
		const FVector Ground = OnPlane(Point, Center, Up);
		const FVector Delta = Ground - Center;
		if (FMath::Abs((Point - Center) | Up) > 240 * BodyScale() || Delta.Size() > Attack.Reach + Attack.Radius) continue;
		bool bHit = false;
		if (IsMelee(Action))
			bHit = InMeleeShape(Action, Attack, Delta | Boss->GetActorForwardVector(),
				Delta | (Action == EAction::Bite ? Boss->GetActorRightVector() : Boss->Combat->GetSecondAim()));
		else if (Action == EAction::ScissorSweep)
			bHit = Delta.Size() >= Attack.Radius && Delta.Size() <= Attack.Reach
				&& (Delta.GetSafeNormal() | Boss->GetActorForwardVector()) >= FMath::Cos(FMath::DegreesToRadians(Attack.ArcDegrees * .5f));
		else if (Action == EAction::LightningWhip) bHit = Hazards.Last().Covers(Ground);
		else if (Action == EAction::CryoBlast) bHit = Delta.Size() <= Attack.Reach;
		if (!bHit || !ClearPath(*Boss, *Player, Center + Up * (125 * BodyScale()))) continue;
		UGameplayStatics::ApplyDamage(Player, Attack.Damage, nullptr, Boss, nullptr);
		if (Action == EAction::Bite)
		{
			Player->GetCharacterMovement()->AddImpulse(Boss->GetActorForwardVector() * 740 + Up * 265, true);
			MulticastBiteImpact(Player);
		}
		else if (Action == EAction::ClawSwipe)
		{
			const FVector Out = Delta.GetSafeNormal();
			const double Sign = (Boss->Combat->GetSecondAim() | Boss->GetActorRightVector()) < 0 ? -1. : 1.;
			Player->GetCharacterMovement()->AddImpulse((Up ^ Out) * (Sign * 640) + Out * 320 + Up * 215, true);
		}
		else if (Action == EAction::ScissorSweep)
			Player->GetCharacterMovement()->AddImpulse(Delta.GetSafeNormal() * 265 + Up * 65, true);
		if (Action == EAction::CryoBlast)
			FrostUntil.Add(Player, GetWorld()->GetTimeSeconds() + FrostSeconds);
	}
	UpdateHazards(GetWorld()->GetTimeSeconds());
}

void UJTSBossStasisCombatComponent::Charge(const FJTSBossAttack& Attack, float ActiveTime, bool bSling)
{
	auto* Boss = CastChecked<AJTSPlanetBoss>(GetOwner());
	auto* Combat = Boss->Combat.Get();
	const FVector Start = Boss->GetActorLocation();
	const FVector Up = Boss->GetActorUpVector();
	const FVector Forward = Boss->GetActorForwardVector();
	const float Limit = bSling ? FMath::Min(SlingDistance, Attack.Reach) : Attack.Reach;
	const float Step = FMath::Min(Limit, Combat->ChargeSpeed * ActiveTime) - Travel;
	if (Step <= 0) return;
	const FVector Lead = Forward * (210 * BodyScale());
	const FVector Nose = Start + Lead + Up * (155 * BodyScale());
	// The boss root is a scene component. Sweep the leading body before moving it, even for a long frame.
	FHitResult Blocker;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(StasisCharge), false, Boss);
	Query.AddIgnoredActor(Combat->GetPlanet()->GetGameplaySurfaceActor());
	bool bBlocked = GetWorld()->SweepSingleByObjectType(Blocker, Nose, Nose + Forward * Step,
		FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(Attack.Radius), Query);
	// The broad flank may touch a column before the narrower leading cap does.
	const float Radius = Boss->Steering->BodyRadius;
	const FVector Body = Start + Up * (Radius + Boss->Steering->BodyGroundClearance);
	FHitResult Flank;
	if (GetWorld()->SweepSingleByObjectType(Flank, Body, Body + Forward * Step, FQuat::Identity,
		FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(Radius), Query)
		&& (!bBlocked || Flank.Distance < Blocker.Distance))
	{
		Blocker = Flank;
		bBlocked = true;
	}
	const float Allowed = bBlocked ? FMath::Max(0.f, Blocker.Distance - 1.f) : Step;
	FVector End = Start, Heading;
	if (Allowed > 0 && (!Combat->IsInsideMovementBounds(Start + Forward * Allowed)
		|| !Boss->Steering->ConstrainDisplacement(Combat->GetPlanet(), Start, Forward * Allowed, End, Heading)))
	{
		bStopped = true;
		return;
	}
	Travel += Allowed;
	Boss->SetActorLocation(End);
	for (AJTSCharacter* Player : Participants())
	{
		if (Charged.Contains(Player)) continue;
		const FVector P = Player->GetActorLocation();
		if (FMath::Abs((P - Start) | Up) > 240 * BodyScale()
			|| FMath::PointDistToSegment(OnPlane(P, Start, Up), Start + Lead, End + Lead)
				> Attack.Radius + Player->GetSimpleCollisionRadius() || !ClearPath(*Boss, *Player, End + Up * (120 * BodyScale()))) continue;
		Charged.Add(Player);
		UGameplayStatics::ApplyDamage(Player, Attack.Damage, nullptr, Boss, nullptr);
		// Throw the player off the charge line so the moving body cannot pin them against a pillar.
		const FVector Side = Boss->GetActorRightVector();
		const float Outward = ((P - Start) | Side) < 0 ? -1.f : 1.f;
		Player->GetCharacterMovement()->AddImpulse(Forward * 370 + Side * (Outward * 520) + Up * 440, true);
	}
	bStopped = bBlocked || Travel >= Limit - .01f;
	if (!bSling && bBlocked && Blocker.GetActor() && Blocker.GetActor()->ActorHasTag(PillarTag))
	{
		TGuardValue<FVector> Contact(PendingPillarHit, Blocker.ImpactPoint);
		Combat->HoldStagger(Combat->ChargeObstacleStaggerSeconds);
	}
}

void UJTSBossStasisCombatComponent::MulticastShellHit_Implementation(FVector_NetQuantize10 Offset,
	FVector_NetQuantizeNormal Direction, double Start)
{
	if (GetNetMode() == NM_DedicatedServer) return;
	if (auto* View = GetOwner()->FindComponentByClass<UJTSBossStasisPresentationComponent>())
		View->ShowShellHit(Offset, Direction, Start);
}

void UJTSBossStasisCombatComponent::HitPart(FName Bone, float AppliedDamage, const APawn* Attacker,
	const FHitResult* Hit, FVector Direction)
{
	if (!GetOwner()->HasAuthority()) return;
	if (Attacker && AppliedDamage > 0)
	{
		const double Now = GetWorld()->GetTimeSeconds();
		auto& Entry = Pressure.FindOrAdd(Attacker);
		Entry.Damage = FMath::Min(100.f, AppliedDamage + Entry.Damage * FMath::Max(0., 1. - (Now - Entry.Time) / 5.));
		Entry.Time = Now;
	}
	auto* Boss = CastChecked<AJTSPlanetBoss>(GetOwner());
	const auto Action = Boss->Combat->GetAction();
	if (Action == EAction::Stagger && Hit && Cast<AJTSCharacter>(Attacker) && !Bone.IsNone()
		&& AppliedDamage > 0 && !Direction.IsNearlyZero() && GetWorld()->GetTimeSeconds() >= NextShellHit)
	{
		NextShellHit = GetWorld()->GetTimeSeconds() + .2;
		MulticastShellHit(Hit->ImpactPoint - Boss->GetActorLocation(), Direction.GetSafeNormal(), Boss->Combat->GetActionStart());
	}
	const auto* Attack = Boss->Combat->Attacks.Find(Action);
	if (!Attack || AppliedDamage <= 0 || Boss->Health->IsDead()) return;
	const float Elapsed = Boss->Combat->GetActionElapsed();
	if (Action == EAction::BroodSpawn && Bone.ToString().StartsWith(TEXT("Brood"))
		&& ImpactCount < BroodCount && Elapsed < Attack->Windup + Attack->Active)
	{
		InterruptDamage += AppliedDamage;
		if (InterruptDamage >= BroodInterruptDamage) Boss->Combat->InterruptBrood();
	}
	if (Action == EAction::AnchorSlingshot && Elapsed < Attack->Windup && !Bone.IsNone() && Bone == Boss->Mesh->GetSocketBoneName(WaistSocket))
	{
		InterruptDamage += AppliedDamage;
		if (InterruptDamage > InterruptThreshold) Boss->Combat->HoldStagger(5.f);
	}
}

void UJTSBossStasisCombatComponent::SpawnMite()
{
	auto* Boss = CastChecked<AJTSPlanetBoss>(GetOwner());
	const int32 Crew = Participants().Num();
	if (!Crew || !MiteClass || PouchSockets.IsEmpty() || Mites.Num() >= FMath::Min(Crew + 3, 6)) return;
	const FName Socket = PouchSockets[SocketIndex++ % PouchSockets.Num()];
	if (!Boss->Mesh->DoesSocketExist(Socket)) return;
	const FVector Start = Boss->Mesh->GetSocketLocation(Socket);
	const FVector Up = Boss->GetActorUpVector(), Right = Boss->GetActorRightVector();
	const float Side = ((Start - Boss->GetActorLocation()) | Right) > 0 ? 1.f : -1.f;
	const FVector Out = (Boss->GetActorForwardVector() + Right * (Side * .7f)).GetSafeNormal();
	FActorSpawnParameters Params;
	Params.Owner = Boss;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* Mite = GetWorld()->SpawnActor<AJTSPlanetSurfaceCreature>(MiteClass, Start, FRotationMatrix::MakeFromXZ(Out, Up).Rotator(), Params);
	if (!Mite) return;
	if (!IJTSPlanetSettlementEnemy::Execute_InitializeForSettlement(Mite, Boss->Combat->GetPlanet(), Start, Start))
	{
		Mite->Destroy();
		return;
	}
	Mite->FindComponentByClass<UJTSCreatureTacticsComponent>()->ReleaseMite((Out * 235 + Up * 48) * FMath::Sqrt(BodyScale()));
	Mites.Add(Mite);
	MulticastHatch(Socket);
}

void UJTSBossStasisCombatComponent::MulticastHatch_Implementation(FName Socket)
{
	if (auto* View = GetOwner()->FindComponentByClass<UJTSBossStasisPresentationComponent>())
		View->ShowHatch(Socket);
}

void UJTSBossStasisCombatComponent::MiteBurst(AJTSPlanetSurfaceCreature* Source, bool bKilled, float Radius, float Damage)
{
	if (!GetOwner()->HasAuthority() || !Source || !Mites.Remove(Source)) return;
	const FVector Point = Source->GetActorLocation();
	FJTSPlanetSurfaceHit Floor;
	const auto* Boss = CastChecked<AJTSPlanetBoss>(GetOwner());
	const FVector Ground = AJTSInteriorZone::ProjectFloor(Boss->Combat->GetPlanet(), Point, Floor) ? Floor.ImpactPoint : Point;
	if (bKilled) Cleanse(Ground, Radius);
	else for (AJTSCharacter* Player : Participants())
	{
		const FVector Feet = Player->GetActorLocation() - Player->GetActorUpVector() * Player->GetSimpleCollisionHalfHeight();
		if (FVector::DistSquared(Point, Feet) <= FMath::Square(Radius)
			&& ClearPath(*Source, *Player, Point + Source->GetActorUpVector() * 18))
			UGameplayStatics::ApplyDamage(Player, Damage, nullptr, Source, nullptr);
	}
	MulticastPulse(Ground, Radius, bKilled);
}

void UJTSBossStasisCombatComponent::Cleanse(const FVector& Point, float Radius)
{
	const double Now = GetWorld()->GetTimeSeconds();
	if (Crystals.RemoveAll([&](const auto& C)
		{ return Now >= C.ImpactTime && FVector::DistSquared(Point, C.Ground) <= FMath::Square(Radius); }))
		OnRep_Crystals();
	// Clip just the part of each fissure in the pulse. Both surviving ends keep the original expiry.
	for (int32 I = Hazards.Num() - 1; I >= 0; --I)
	{
		const auto H = Hazards[I];
		const FVector Axis = (H.End - H.Start).GetSafeNormal();
		const double Along = (Point - H.Start) | Axis;
		const double ChordSq = FMath::Square(Radius) - (Point - H.Start - Axis * Along).SizeSquared();
		if (ChordSq <= 0) continue;
		const double HalfChord = FMath::Sqrt(ChordSq);
		const double Length = (H.End - H.Start).Size();
		if (Along + HalfChord <= 0 || Along - HalfChord >= Length) continue;
		Hazards.RemoveAtSwap(I);
		if (Along - HalfChord > 1) Hazards.Add_GetRef(H).End = H.Start + Axis * (Along - HalfChord);
		if (Along + HalfChord < Length - 1) Hazards.Add_GetRef(H).Start = H.Start + Axis * (Along + HalfChord);
	}
	OnRep_Hazards();
	GetOwner()->ForceNetUpdate();
	UpdateHazards(GetWorld()->GetTimeSeconds());
}

void UJTSBossStasisCombatComponent::UpdateHazards(double Now)
{
	if (!GetOwner()->HasAuthority() || (Hazards.IsEmpty() && Crystals.IsEmpty() && FrostUntil.IsEmpty() && Slowed.IsEmpty())) return;
	if (Crystals.RemoveAll([Now](const auto& C) { return Now >= C.ImpactTime + FogSeconds; }))
	{
		OnRep_Crystals();
		GetOwner()->ForceNetUpdate();
	}
	if (Hazards.RemoveAll([Now](const auto& H) { return H.Expires <= Now; }))
	{
		OnRep_Hazards();
		GetOwner()->ForceNetUpdate();
	}
	const FVector Up = GetOwner()->GetActorUpVector();
	const auto Players = Participants();
	for (auto It = FrostUntil.CreateIterator(); It; ++It)
		if (It.Value() <= Now || !Players.Contains(It.Key().Get())) It.RemoveCurrent();
	TSet<TWeakObjectPtr<AJTSCharacter>> Active;
	for (auto* Player : Players)
	{
		const FVector Feet = Player->GetActorLocation() - Up * Player->GetSimpleCollisionHalfHeight();
		// Overlapping pools share one poison cadence and never inherit the electric slow.
		if (Now >= NextPoison.FindRef(Player) && Crystals.ContainsByPredicate([&](const auto& C)
			{ return Now >= C.ImpactTime && FVector::DistSquared(Feet, C.Ground) <= FMath::Square(C.Radius); }))
		{
			NextPoison.Add(Player, Now + .25);
			UGameplayStatics::ApplyDamage(Player, FogDPS * .25f, nullptr, GetOwner(), nullptr);
		}
		const bool bShock = Hazards.ContainsByPredicate([&](const auto& H)
		{
			return FMath::Abs((Feet - H.Start) | Up) < 35 && H.Covers(OnPlane(Feet, H.Start, Up));
		});
		const bool bFrost = FrostUntil.Contains(Player);
		if (!bShock && !bFrost) continue;
		Active.Add(Player);
		auto* Movement = CastChecked<UJTSCharacterMovementComponent>(Player->GetCharacterMovement());
		Movement->SetEncounterSpeedScale(1.f - FMath::Max(bShock ? .25f : 0.f, bFrost ? FrostSlow : 0.f));
		if (bShock && Now >= NextShock.FindRef(Player))
		{
			NextShock.Add(Player, Now + .25);
			UGameplayStatics::ApplyDamage(Player, CrackDPS * .25f, nullptr, GetOwner(), nullptr);
		}
	}
	for (const auto& Player : Slowed)
		if (Player.IsValid() && !Active.Contains(Player))
			CastChecked<UJTSCharacterMovementComponent>(Player->GetCharacterMovement())->SetEncounterSpeedScale(1.f);
	Slowed = MoveTemp(Active);
}

void UJTSBossStasisCombatComponent::ClearEncounter()
{
	if (!GetOwner()->HasAuthority()) return;
	for (const auto& M : Mites) if (M.IsValid()) M->Destroy();
	GetWorld()->GetTimerManager().ClearTimer(RuptureTimer);
	Mites.Reset();
	Crystals.Reset();
	NextPoison.Reset();
	OnRep_Crystals();
	Hazards.Reset();
	FrostUntil.Reset();
	NextShock.Reset();
	SocketIndex = 0;
	NextShellHit = 0;
	Pressure.Reset();
	LastTarget.Reset();
	for (const auto& Player : Slowed)
		if (Player.IsValid()) CastChecked<UJTSCharacterMovementComponent>(Player->GetCharacterMovement())->SetEncounterSpeedScale(1.f);
	Slowed.Reset();
	OnRep_Hazards();
}

void UJTSBossStasisCombatComponent::OnRep_Hazards()
{
	if (auto* View = GetOwner()->FindComponentByClass<UJTSBossStasisPresentationComponent>())
		View->ShowCracks(Hazards);
}

void UJTSBossStasisCombatComponent::MulticastPulse_Implementation(FVector Ground, float Radius, bool bCleanse)
{
	if (auto* View = GetOwner()->FindComponentByClass<UJTSBossStasisPresentationComponent>())
		View->ShowPulse(Ground, Radius, bCleanse);
}

void UJTSBossStasisCombatComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UJTSBossStasisCombatComponent, Hazards);
	DOREPLIFETIME(UJTSBossStasisCombatComponent, Crystals);
	DOREPLIFETIME(UJTSBossStasisCombatComponent, CollarOrigin);
	DOREPLIFETIME(UJTSBossStasisCombatComponent, CollarLanding);
	DOREPLIFETIME(UJTSBossStasisCombatComponent, bCollarDetached);
}

void UJTSBossStasisCombatComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Reason == EEndPlayReason::Destroyed) ClearEncounter();
	Super::EndPlay(Reason);
}
