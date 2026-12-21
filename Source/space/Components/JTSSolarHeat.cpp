#include "space/Components/JTSSolarHeat.h"
#include "space/Components/JTSSpacecraftDurabilityComponent.h"
#include "space/Components/JTSCompressedSpaceComponent.h"
#include "space/Core/JTSGameState.h"
#include "space/Modes/JTSSpaceWorldGameMode.h"
#include "space/Ships/JTSSpacecraftActor.h"
#include "space/World/JTSSpaceWorldManager.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"

namespace JTSSolarHeat
{
	double CruiseThrottle(const FVector& ToSun, const FVector& ToTarget, double Radius)
	{
		if (Radius <= 0. || FVector::DotProduct(ToTarget, ToSun) <= 0.) return 1.;
		// A destination on the far side can also send a straight route through the corona.
		const FVector Closest = FMath::ClosestPointOnSegment(ToSun, FVector::ZeroVector, ToTarget);
		if (FVector::DistSquared(Closest, ToSun) > FMath::Square(Warning * Radius)) return 1.;
		const double Clearance = ToSun.Size() / Radius - CruiseStop;
		if (Clearance <= 0.) return 0.;
		// Finish the approach at low thrust instead of creeping asymptotically.
		return FMath::Lerp(.22, 1., FMath::SmoothStep(0., .30, Clearance));
	}

	FVector WreckAcceleration(const FVector& ToSun, double Radius, const FVector& Velocity)
	{
		const double Distance = ToSun.Size();
		if (Radius <= 0. || Distance > Scorch * Radius || Distance <= UE_SMALL_NUMBER)
			return FVector::ZeroVector;

		// Scale gravity in radii/s². Only tangential momentum leaks into the corona.
		const FVector Inward = ToSun / Distance;
		const double Flux = FMath::Square(Radius / FMath::Max(Radius, Distance));
		const FVector Tangent = Velocity - Inward * FVector::DotProduct(Inward, Velocity);
		return (Inward * (.0026 * Radius) - Tangent * .057) * Flux;
	}

	constexpr double Hysteresis = .02;

	static double Rate(double R)
	{
		// Match the inverse-square irradiance driving hull glow. Damage starts at the
		// overheat boundary and rises continuously from 1.5% to 12% of max hull/s.
		const double Flux = 1. / FMath::Square(FMath::Max(1., R));
		return FMath::Lerp(.015, .12, FMath::Clamp((Flux - ScorchFlux) / (1. - ScorchFlux), 0., 1.));
	}

	FSegment Evaluate(const FVector& Start, const FVector& End, double Radius, double Seconds, EJTSSolarBand Previous)
	{
		FSegment Out;
		const FVector D = End - Start;
		const double Length2 = D.SizeSquared();
		const double Closest = Length2 > 0. ? -FVector::DotProduct(Start, D) / Length2 : 0.;
		const double MinR = (Start + D * FMath::Clamp(Closest, 0., 1.)).Size() / Radius;
		const double R = End.Size() / Radius;
		// Keep hysteresis only on the outer warning. Overheat means active damage.
		if (MinR <= 1.)
		{
			Out.Band = EJTSSolarBand::Melt;
			Out.HitAlpha = 0.;
			if (Start.SizeSquared() > Radius * Radius && Length2 > 0.)
			{
				const double Perp2 = (Start + D * Closest).SizeSquared();
				const double Half = FMath::Sqrt(FMath::Max(0., Radius * Radius - Perp2) / Length2);
				Out.HitAlpha = FMath::Clamp(Closest - Half, 0., 1.);
			}
			return Out;
		}
		if (R <= Scorch)
			Out.Band = EJTSSolarBand::Scorch;
		else if ((Previous != EJTSSolarBand::Safe || MinR <= Warning) && R <= Warning + Hysteresis)
			Out.Band = EJTSSolarBand::Warning;
		if (MinR > Scorch) return Out;

		Out.EndRate = R <= Scorch ? Rate(R) : 0.;
		if (Length2 == 0.)
		{
			Out.HullFraction = Seconds * Out.EndRate;
			return Out;
		}

		// Clip both ends, including a grazing pass whose two endpoints are safe.
		const double Perp2 = (Start + D * Closest).SizeSquared();
		const double Half = FMath::Sqrt(FMath::Max(0., FMath::Square(Scorch * Radius) - Perp2) / Length2);
		const double Begin = FMath::Clamp(Closest - Half, 0., 1.);
		const double Finish = FMath::Clamp(Closest + Half, Begin, 1.);
		// Four-point Gauss-Legendre on each monotone half of the irradiance curve.
		auto Integrate = [&](double Lo, double Hi)
		{
			const double Mid = (Lo + Hi) * .5, Width = (Hi - Lo) * .5;
			auto Pair = [&](double X)
			{
				return Rate((Start + D * (Mid + X * Width)).Size() / Radius)
					+ Rate((Start + D * (Mid - X * Width)).Size() / Radius);
			};
			return Width * (.347854845137454 * Pair(.861136311594053) + .652145154862546 * Pair(.339981043584856));
		};
		const double Split = FMath::Clamp(Closest, Begin, Finish);
		Out.HullFraction = Seconds * (Integrate(Begin, Split) + Integrate(Split, Finish));
		return Out;
	}
}

void UJTSSpacecraftDurabilityComponent::ProcessSolarSegment(const FVector& Start, double Seconds, double Remaining)
{
	auto* Ship = Cast<AJTSSpacecraftActor>(GetOwner());
	if (!Ship || !Ship->HasAuthority()) return;
	auto* State = GetWorld()->GetGameState<AJTSGameState>();
	if (!State || State->GetActiveSpacecraft() != Ship || State->GetSolarHeat().IsTerminal()) return;
	const FVector End = Ship->GetActorLocation();
	const double Now = State->GetSynchronizedServerTimeSeconds() - Remaining;

	// A stationary ship reuses the rate of its last endpoint until the next batch.
	if (Start == End && LastSolarPosition.IsSet() && LastSolarPosition.GetValue() == Start
		&& Now < NextSolarSample && SolarBatchSeconds + Seconds < .2
		&& (bDisabled || PendingSolarDamage + LastSolarRate * MaximumHull * Seconds < Hull))
	{
		if (!bDisabled) PendingSolarDamage += LastSolarRate * MaximumHull * Seconds;
		SolarBatchSeconds += Seconds;
		return;
	}
	const auto* Manager = AJTSSpaceWorldManager::FindSpaceWorldManager(this);
	const auto* Space = Manager ? Manager->CompressedSpace.Get() : nullptr;
	AActor* Core = Space ? Space->Star.Core.Get() : nullptr;
	if (!IsValid(Core)) return;
	const double Radius = Space->AuthoredRadius(Core);
	if (Radius <= 0.) return;
	const FVector Center = Space->AuthoredCenter(Core);
	const auto Previous = State->GetSolarHeat().Band;
	LastSolarPosition = End;
	NextSolarSample = Now + .2;
	LastSolarRate = 0.;
	if (Previous == EJTSSolarBand::Safe && PendingSolarDamage == 0.
		&& (Start - Center).GetAbsMax() > Radius * JTSSolarHeat::Warning + (End - Start).GetAbsMax())
	{
		SolarBatchSeconds = 0.;
		return;
	}

	const auto Sample = JTSSolarHeat::Evaluate(Start - Center, End - Center, Radius, Seconds, Previous);
	if (Sample.Band == EJTSSolarBand::Melt)
	{
		if (auto* Mode = GetWorld()->GetAuthGameMode<AJTSSpaceWorldGameMode>())
		{
			Mode->HandleSolarMelt(Ship, State->GetExpeditionId(), FMath::Max(0., Now - Seconds * (1. - Sample.HitAlpha)),
				FMath::Lerp(Start, End, Sample.HitAlpha));
		}
		return;
	}
	State->PublishSolarHeat(Sample.Band, Now);
	if (bDisabled)
	{
		PendingSolarDamage = SolarBatchSeconds = 0.;
		return;
	}

	LastSolarRate = Sample.EndRate;
	PendingSolarDamage += MaximumHull * Sample.HullFraction;
	SolarBatchSeconds += Seconds;
	const bool bEnteringHeat = Sample.EndRate > 0. && Previous != EJTSSolarBand::Scorch;
	const bool bFlush = bEnteringHeat || SolarBatchSeconds >= .2 || Sample.EndRate == 0. || PendingSolarDamage >= Hull;
	if (bFlush)
	{
		const float Damage = static_cast<float>(PendingSolarDamage);
		PendingSolarDamage = SolarBatchSeconds = 0.;
		if (Damage > 0.) UGameplayStatics::ApplyDamage(Ship, Damage, nullptr, Core, nullptr);
	}
	if (Sample.EndRate > 0. && (bFlush || Previous != EJTSSolarBand::Scorch || EstimatedSurvivalSeconds <= 0.f))
		EstimatedSurvivalSeconds = Hull / FMath::Max(.001, MaximumHull * Sample.EndRate);
	else if (Sample.EndRate == 0. && (Previous == EJTSSolarBand::Scorch || Sample.HullFraction > 0.))
		EstimatedSurvivalSeconds = 0.f;
}
