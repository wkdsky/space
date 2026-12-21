#pragma once

#include "space/Core/JTSExpeditionTypes.h"

namespace JTSSolarHeat
{
	// All distances use the unprojected core radius, measured from its centre.
	inline constexpr double CruiseStop = 2.55;
	inline constexpr double Warning = 2.35;
	inline constexpr double Scorch = 2.00;
	inline constexpr double ScorchFlux = 1. / (Scorch * Scorch);
	inline constexpr double WarningFlux = 1. / (Warning * Warning);
	static_assert(CruiseStop > Warning && Warning > Scorch && Scorch > 1.);
	// Throttle only the automatic pilot. A manual escape always retains full control.
	double CruiseThrottle(const FVector& ToSun, const FVector& ToTarget, double Radius);
	FVector WreckAcceleration(const FVector& ToSun, double Radius, const FVector& Velocity);

	struct FSegment
	{
		EJTSSolarBand Band = EJTSSolarBand::Safe;
		double HullFraction = 0.;
		double HitAlpha = 1.;
		double EndRate = 0.;
	};

	// Positions are ship pivots relative to the captured (unprojected) stellar core.
	FSegment Evaluate(const FVector& Start, const FVector& End, double Radius, double Seconds, EJTSSolarBand Previous);
}
