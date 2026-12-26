#include "space/World/JTSNoctisComponent.h"
#include "space/World/JTSNestBossEncounter.h"
#include "space/Characters/JTSPlanetBoss.h"
#include "space/Components/JTSBossPhaseComponent.h"
#include "space/Components/JTSHealthComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/Character.h"
#include "Kismet/GameplayStatics.h"
#include "Math/RotationMatrix.h"

namespace NoctisBattle
{
using Move = ENocAction;
constexpr double FirstFront = 1.35;
constexpr double RingGap = 1.65;
constexpr double Inner = 750.;
constexpr double Outer = 2950.;
constexpr double Speed = 1200.;
constexpr double HalfWidth = 65.;
constexpr double Travel = (Outer - Inner) / Speed;

TConstArrayView<Move> Sequence(int32 Phase)
{
	static constexpr Move First[] = {Move::Press, Move::Low, Move::Open};
	static constexpr Move Rush[] = {Move::Flood, Move::Open, Move::Press, Move::High,
		Move::Open, Move::Press, Move::Low, Move::Open};
	static constexpr Move Last[] = {Move::Wave, Move::Press, Move::Second, Move::Open,
		Move::Double, Move::Press, Move::Second, Move::Open};
	if (Phase == 3) return Last;
	if (Phase == 2) return Rush;
	return First;
}

FVector Feet(APawn* Pawn, const FTransform& Frame)
{
	FVector Point = Frame.InverseTransformPosition(Pawn->GetActorLocation());
	if (const auto* Player = Cast<ACharacter>(Pawn))
		Point.Z -= Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	return Point;
}

// Clip both ends of the observed motion segment to the lifetime of this front,
// then to -HalfWidth <= player radius - front radius <= HalfWidth.
// Height is interpolated only over that overlap, never over the entire frame.
bool Intersects(const FVector& From, const FVector& To, double T0, double T1, int32 Index)
{
	const double Launch = FirstFront + Index * RingGap;
	const double A = FMath::Max(T0, Launch);
	const double B = FMath::Min(T1, Launch + Travel);
	if (A > B) return false;
	const double U = T1 > T0 ? (A - T0) / (T1 - T0) : 1.;
	const double V = T1 > T0 ? (B - T0) / (T1 - T0) : 1.;
	const double R0 = From.Size2D(), R1 = To.Size2D();
	const double D0 = FMath::Lerp(R0, R1, U) - UJTSNoctisComponent::RingRadius(A, Index);
	const double D1 = FMath::Lerp(R0, R1, V) - UJTSNoctisComponent::RingRadius(B, Index);
	if (FMath::Min(D0, D1) > HalfWidth || FMath::Max(D0, D1) < -HalfWidth) return false;
	double In = 0., Out = 1.;
	if (!FMath::IsNearlyEqual(D0, D1))
	{
		const double L = (-HalfWidth - D0) / (D1 - D0);
		const double H = ( HalfWidth - D0) / (D1 - D0);
		In = FMath::Max(0., FMath::Min(L, H));
		Out = FMath::Min(1., FMath::Max(L, H));
	}
	const double Z0 = FMath::Lerp(From.Z, To.Z, U);
	const double Z1 = FMath::Lerp(From.Z, To.Z, V);
	return FMath::Min(FMath::Lerp(Z0, Z1, In), FMath::Lerp(Z0, Z1, Out)) <= 40.;
}
}

double UJTSNoctisComponent::RingRadius(double Elapsed, int32 Index)
{
	using namespace NoctisBattle;
	const double Launch = FirstFront + Index * RingGap;
	return Elapsed < Launch || Elapsed > Launch + Travel ? -1. :
		FMath::Min(Outer, Inner + Speed * (Elapsed - Launch));
}

bool UJTSNoctisComponent::ArmorClosed() const
{
	return Phase < 3 && Action != ENocAction::Shift && Action != ENocAction::Open && Action != ENocAction::Clamp;
}

void UJTSNoctisComponent::StartBattle(int32 Players)
{
	auto* Unit = CastChecked<AJTSNestBossEncounter>(GetOwner())->ActiveBoss.Get();
	if (!GetOwner()->HasAuthority() || !IsValid(Unit)) return;
	Phase = 1;
	bPreferFar = false;
	Cursor = 0;
	Target.Reset();
	LastFeet.Reset();
	LastStep = Now();
	Unit->Health->SetMaxHealth(12000.f + 6600.f * FMath::Clamp(Players - 1, 0, 3), true);
	Unit->Health->FinalDamageFilter.BindUObject(this, &ThisClass::FilterDamage);
	Unit->FindComponentByClass<UJTSBossPhaseComponent>()->SetScriptedPhase(0);
	BeginMove(ENocAction::Wake, LastStep);
}

float UJTSNoctisComponent::FilterDamage(float Damage) const
{
	const auto* Unit = CastChecked<AJTSNestBossEncounter>(GetOwner())->ActiveBoss.Get();
	if (!IsValid(Unit) || Action == ENocAction::Idle) return 0;
	if (bFinishing) return Unit->Health->GetHealth();
	if (Action == ENocAction::Drop) return 0;
	const float MaxHP = Unit->Health->GetMaxHealth();
	const float Value = bApplyingEMP ? MaxHP * .025f : Damage * (ArmorClosed() ? .35f : 1.f);
	return bFurnaceReady ? FMath::Min(Value, FMath::Max(0.f, Unit->Health->GetHealth() - MaxHP * .25f)) : Value;
}

void UJTSNoctisComponent::EMPHit(APawn* Sender)
{
	auto* Unit = CastChecked<AJTSNestBossEncounter>(GetOwner())->ActiveBoss.Get();
	if (!GetOwner()->HasAuthority() || !IsValid(Unit) || Action == ENocAction::Idle
		|| Action == ENocAction::Wake || Action == ENocAction::Drop) return;
	TGuardValue<bool> Guard(bApplyingEMP, true);
	Unit->Health->ApplyDamage(Unit->Health->GetMaxHealth() * .025f,
		IsValid(Sender) ? Sender->GetController() : nullptr, Sender, true);
}

void UJTSNoctisComponent::UpdateThreshold()
{
	auto* Unit = CastChecked<AJTSNestBossEncounter>(GetOwner())->ActiveBoss.Get();
	if (!IsValid(Unit) || Unit->Health->IsDead() || Action == ENocAction::Idle || Action == ENocAction::Drop) return;
	const float Ratio = Unit->Health->GetHealthNormalized();
	const int32 Next = Ratio <= .35f ? 3 : Ratio <= .7f ? 2 : 1;
	const bool bDrop = bFurnaceReady && Ratio <= .25f;
	if (!bDrop && Phase >= Next) return;

	Phase = Next;
	Cursor = 0;
	Target.Reset();
	Unit->FindComponentByClass<UJTSBossPhaseComponent>()->SetScriptedPhase(Phase - 1);
	BeginMove(bDrop ? ENocAction::Drop : ENocAction::Shift, Now());
	if (bDrop) ClearAdds();
}

void UJTSNoctisComponent::AdvanceMove(double Start)
{
	const auto Pattern = NoctisBattle::Sequence(Phase);
	const ENocAction Next = Pattern[Cursor];
	Cursor = (Cursor + 1) % Pattern.Num();
	BeginMove(Next == ENocAction::Flood && bDry ? ENocAction::Aim : Next, Start);
}

AActor* UJTSNoctisComponent::NearbyAnvil(FVector Point) const
{
	const FTransform Frame = ArenaFrame();
	for (int32 I = 0; I < 2; ++I)
	{
		AActor* Pad = Anvil(I);
		if (IsValid(Pad) && FVector::DistSquared2D(Frame.InverseTransformPosition(Point),
			Frame.InverseTransformPosition(Pad->GetActorLocation())) <= 280. * 280.) return Pad;
	}
	return nullptr;
}

ENocAction UJTSNoctisComponent::SelectStrike(ENocAction Move, double Range, bool bAtAnvil)
{
	using M = ENocAction;
	if (Move == M::Low || Move == M::High) return Range < 1850. ? M::Low : M::High;
	// A player baiting the press onto either clamp must still get a physical strike.
	if (bAtAnvil || Range < 1450.) return Move;
	if (Move == M::Press) return M::Volley;
	if (Move == M::Second) return M::FollowUp;
	return Move;
}

void UJTSNoctisComponent::BeginMove(ENocAction Move, double Start)
{
	using M = ENocAction;
	using Clip = EJTSBossAction;
	auto* Unit = CastChecked<AJTSNestBossEncounter>(GetOwner())->ActiveBoss.Get();
	if (Move == M::Press || Move == M::Second || Move == M::Aim || Move == M::Low || Move == M::High)
	{
		const FTransform Frame = ArenaFrame();
		Focus = Frame.GetLocation();
		auto Candidates = Living();
		if (Move == M::Second && Candidates.Num() > 1) Candidates.Remove(Target.Get());
		const bool bFar = Move == M::Press && bPreferFar;
		if (Move == M::Press) bPreferFar = !bPreferFar;
		double Best = TNumericLimits<double>::Max();
		Target.Reset();
		for (APawn* Pawn : Candidates)
		{
			const FVector Local = NoctisBattle::Feet(Pawn, Frame);
			const double Score = bFar ? -Local.SizeSquared2D() : Local.SizeSquared2D();
			if (Score >= Best) continue;
			Best = Score;
			Target = Pawn;
			Focus = Frame.TransformPosition(FVector(Local.X, Local.Y, 0));
			SweepStart = FMath::Atan2(Local.Y, Local.X) - UE_HALF_PI;
		}
		if (Target.IsValid())
			Move = SelectStrike(Move, Frame.InverseTransformPosition(Focus).Size2D(), NearbyAnvil(Focus) != nullptr);
	}
	Action = Move;
	ActionStart = Start;
	++ActionId;
	for (auto& Set : Struck) Set.Reset();
	TrackTime = 0;
	double Duration = 0.;
	Clip Animation = Clip::Idle;
	switch (Action)
	{
	case M::Wake: Duration = 3.6; Animation = Clip::Emerge; break;
	case M::Shift: Duration = Phase == 2 ? 1.6 : 1.2; Animation = Clip::Charge; break;
	case M::Press:
		Duration = Phase == 1 ? 2.35 : Phase == 2 ? 1.95 : 1.65;
		TrackTime = Phase == 1 ? 1.23f : Phase == 2 ? .98f : .79f;
		Animation = Clip::Slam;
		break;
	case M::Volley: case M::FollowUp:
		Duration = Move == M::FollowUp ? 1.12 : Phase == 1 ? 1.85 : Phase == 2 ? 1.6 : 1.4;
		TrackTime = float(Duration - (Move == M::FollowUp ? .74 : .86));
		Animation = Clip::CryoBlast;
		break;
	case M::Second: Duration = 1.34; Animation = Clip::Slam; break;
	case M::Aim: Duration = 2.6; TrackTime = 1.44f; Animation = Clip::Slam; break;
	case M::Open: Duration = Phase == 1 ? 1.85 : Phase == 2 ? 1.45 : 1.1; break;
	case M::Clamp: Duration = Phase == 1 ? 6. : Phase == 2 ? 4.5 : 3.2; Animation = Clip::Stagger; break;
	case M::Low: case M::High: Duration = (Phase == 1 ? 2.1 : 1.72) + 2.6; Animation = Clip::Sweep; break;
	case M::Flood: Duration = 3.1; Animation = Clip::Charge; break;
	case M::Current: Duration = .35; Animation = Clip::Slam; break;
	case M::Double: case M::Wave:
		Duration = NoctisBattle::FirstFront + (Action == M::Double ? NoctisBattle::RingGap : 0.) + NoctisBattle::Travel;
		Animation = Clip::Slam;
		break;
	case M::Drop: Duration = 3.2; Animation = Clip::Stagger; break;
	default: return;
	}
	ActionEnd = Start + Duration;
	// The slam ends at contact. Let the shock front travel independently of the arms.
	const double ClipDuration = Action == M::Wave || Action == M::Double ? NoctisBattle::FirstFront : Duration;
	Unit->Combat->PlayScriptedAction(Animation, Start, static_cast<float>(ClipDuration));
	GetOwner()->ForceNetUpdate();
}

void UJTSNoctisComponent::StepBattle()
{
	using M = ENocAction;
	if (!GetOwner()->HasAuthority() || Action == M::Idle) return;
	auto* Unit = CastChecked<AJTSNestBossEncounter>(GetOwner())->ActiveBoss.Get();
	if (!IsValid(Unit) || Unit->Health->IsDead()) return;

	const double Time = Now();
	const FTransform Frame = ArenaFrame();
	const TArray<APawn*> Players = Living();
	const auto At = [&](APawn* Pawn, double T)
	{
		const FVector End = NoctisBattle::Feet(Pawn, Frame);
		const FVector* Old = LastFeet.Find(Pawn);
		if (!Old || Time <= LastStep) return End;
		return FMath::Lerp(*Old, End, FMath::Clamp((T - LastStep) / (Time - LastStep), 0., 1.));
	};

	// Use exact timeline boundaries even on a hitch. Each move owns two fresh hit sets.
	for (int32 Segment = 0; Segment < 8 && Action != M::Idle; ++Segment)
	{
		if (Action == M::Drop)
		{
			if (Time >= ActionEnd)
			{
				TGuardValue<bool> Guard(bFinishing, true);
				Unit->Health->ApplyDamage(Unit->Health->GetMaxHealth(), nullptr, GetOwner(), true);
			}
			return;
		}
		const int32 Id = ActionId;
		const double A = FMath::Max(LastStep, ActionStart);
		const double B = FMath::Min(Time, ActionEnd);
		if (B < A)
		{
			// A previously exhausted hitch budget must keep advancing the timeline.
			if (Time >= ActionEnd) { AdvanceMove(ActionEnd); continue; }
			break;
		}
		const bool bDone = B >= ActionEnd;
		const double Repeat = ActionStart + NoctisBattle::RingGap;
		if (Action == M::Double && A < Repeat && B >= Repeat)
			Unit->Combat->PlayScriptedAction(EJTSBossAction::Slam, Repeat, float(NoctisBattle::FirstFront));
		const bool bStrike = IsVolley(Action) || Action == M::Press || Action == M::Second || Action == M::Aim;
		const double Lock = ActionStart + TrackTime;
		if (TrackTime > 0 && A < Lock)
		{
			if (!Players.Contains(Target.Get())) Target = Players.IsEmpty() ? nullptr : Players[0];
			if (Target.IsValid())
			{
				const FVector Position = At(Target.Get(), FMath::Min(Lock, B));
				Focus = Frame.TransformPosition(FVector(Position.X, Position.Y, 0));
				if (B >= Lock) GetOwner()->ForceNetUpdate();
			}
		}
		if ((bStrike || Action == M::Low || Action == M::High) && !Focus.Equals(Frame.GetLocation(), 1.))
		{
			const FVector Up = Frame.GetUnitAxis(EAxis::Z);
			const FQuat Facing = FRotationMatrix::MakeFromZX(Up, Focus - Frame.GetLocation()).ToQuat();
			Unit->SetActorRotation(FMath::QInterpConstantTo(Unit->GetActorQuat(), Facing, B - A, 4.5));
		}
		for (APawn* Pawn : Players)
		{
			if (!UJTSBossCombatComponent::IsLivingParticipant(Pawn)) continue;
			const FVector Before = At(Pawn, A);
			const FVector After = At(Pawn, B);
			const auto Hit = [&](float Amount, int32 Ring = 0)
			{
				if (Id != ActionId || Struck[Ring].Contains(Pawn)) return;
				Struck[Ring].Add(Pawn);
				if (Action == M::Current)
				{
					if (auto* Pool = Pawn->FindComponentByClass<UJTSHealthComponent>())
						Pool->ApplyUnblockableDamage(Amount, Unit);
				}
				else UGameplayStatics::ApplyDamage(Pawn, Amount, nullptr, Unit, nullptr);
			};
			if (bStrike && bDone)
			{
				const double Radius = StrikeRadius(Action);
				if (FVector::DistSquared2D(After, Frame.InverseTransformPosition(Focus)) <= Radius * Radius) Hit(IsVolley(Action) ? 15 : 22);
			}
			else if ((Action == M::Low || Action == M::High) && B >= ActionEnd - 2.6)
			{
				const double R = After.Size2D();
				if (Action == M::Low ? R > 1950. : R < 1750.) continue;
				const double Angle0 = FMath::Max(0., A - (ActionEnd - 2.6)) * UE_DOUBLE_PI / 2.6;
				const double Angle1 = (B - (ActionEnd - 2.6)) * UE_DOUBLE_PI / 2.6;
				const double Offset = FMath::Atan2(After.Y, After.X) - SweepStart - .5 * (Angle0 + Angle1);
				if (FMath::Abs(FMath::UnwindRadians(Offset)) <= .14 + .5 * (Angle1 - Angle0)) Hit(14);
			}
			else if (Action == M::Current && FMath::Min(Before.Z, After.Z) <= 35.) Hit(26);
			else if (Action == M::Wave || Action == M::Double)
			{
				const int32 Count = Action == M::Double ? 2 : 1;
				for (int32 Ring = 0; Ring < Count && Id == ActionId; ++Ring)
					if (NoctisBattle::Intersects(Before, After, A - ActionStart, B - ActionStart, Ring))
						Hit(23, Ring);
			}
			// A damage reaction may have synchronously committed a swap, victory or drop.
			if (Id != ActionId || Action == M::Idle || !IsValid(Unit) || Unit->Health->IsDead()) return;
		}
		if (!bDone) break;

		if (bStrike)
		{
			AActor* ClampAt = Action == M::Aim || IsVolley(Action) ? nullptr : NearbyAnvil(Focus);
			Impact(Focus, false, IsVolley(Action));
			if (ClampAt)
			{
				Impact(ClampAt->GetActorLocation(), true, false);
				const auto Pattern = NoctisBattle::Sequence(Phase);
				while (Pattern[Cursor] != M::Open) Cursor = (Cursor + 1) % Pattern.Num();
				Cursor = (Cursor + 1) % Pattern.Num();
				BeginMove(M::Clamp, ActionEnd);
				continue;
			}
		}
		// Phase three already has a second strike in its pattern. Earlier phases
		// spend the second beat on a fresh lock only if the first was a cannon shot.
		if (Action == M::Volley && Phase < 3) BeginMove(M::Second, ActionEnd);
		else if (Action == M::Flood) BeginMove(M::Current, ActionEnd);
		else AdvanceMove(ActionEnd);
	}
	LastStep = Time;
	LastFeet.Reset();
	for (APawn* Pawn : Players)
		if (IsValid(Pawn)) LastFeet.Add(Pawn, NoctisBattle::Feet(Pawn, Frame));
}
