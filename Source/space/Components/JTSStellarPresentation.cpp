#include "space/Components/JTSCompressedSpaceComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "space/World/Facility/JTSIndoorLightingView.h"
#include "Components/PointLightComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	double StellarEase(double Value, double Start, double End)
	{
		const double T = FMath::Clamp((Value - Start) / FMath::Max(End - Start, 1.e-8), 0., 1.);
		return T*T*T*(10. + T*(6.*T - 15.));
	}
}

double UJTSCompressedSpaceComponent::StellarScale(const FCapturedBody& Core, const FVector& Camera) const
{
	const double D = FVector::Dist(Camera, Core.Center);
	if (D <= 2 * Core.Radius || !Groups.IsValidIndex(Core.GroupIndex)) return 1;
	const double Range = FVector::Dist(NavigationPosition(Camera), Core.Navigation);
	const double NearSin = Core.Radius / D;
	const double FarSin = FMath::Clamp(DisplayRadiusKilometers(Core.Body.Get()) / FMath::Max(1., Range), 1.e-12, NearSin);
	// Spread the disc's growth over the inbound leg while preserving the
	// astronomical view at the innermost system and the real silhouette at 2R.
	const auto* InnermostSystem = LightSamples.FindByPredicate(
		[&Core](const FLightSample& Sample) { return Sample.Group != Core.GroupIndex; });
	const double Outer = Groups[Core.GroupIndex].Outer;
	const double Weight = StellarEase(D, 2 * Core.Radius,
		InnermostSystem ? FMath::Max(Outer, InnermostSystem->Distance) : Outer);
	return FMath::Exp(Weight * FMath::Loge(FarSin / NearSin));
}

void UJTSCompressedSpaceComponent::UpdateStellarView(const FVector& Camera, const AActor* Ship, double HorizontalFov, int32 Width)
{
	if (!IsValid(Star.Core) || LightSamples.IsEmpty() || GetWorld()->GetNetMode() == NM_DedicatedServer) return;
	const auto* Core = Find(Star.Core);
	if (!Core || !Groups.IsValidIndex(Core->GroupIndex)) return;
	const FVector Ray = Camera - Core->Center;
	const double D = Ray.Size();
	const auto& Shell = Groups[Core->GroupIndex];
	if (!LocalKey)
	{
		LocalKey = NewObject<UDirectionalLightComponent>(GetOwner(), NAME_None, RF_Transient);
		LocalKey->SetMobility(EComponentMobility::Movable);
		LocalKey->SetAtmosphereSunLight(false);
		LocalKey->SetCastShadows(true);
		LocalKey->SetUseTemperature(true);
		LocalKey->RegisterComponent();

		LocalFill = NewObject<UPointLightComponent>(GetOwner(), NAME_None, RF_Transient);
		LocalFill->SetMobility(EComponentMobility::Movable);
		LocalFill->SetIntensityUnits(ELightUnits::Candelas);
		LocalFill->SetCastShadows(false);
		LocalFill->SetSpecularScale(0);
		LocalFill->SetAttenuationRadius(4500);
		LocalFill->RegisterComponent();

		LocalExposure = NewObject<UPostProcessComponent>(GetOwner(), NAME_None, RF_Transient);
		LocalExposure->bUnbound = true;
		LocalExposure->Priority = 50;
		auto& PP = LocalExposure->Settings;
		PP.bOverride_AutoExposureMinBrightness = PP.bOverride_AutoExposureMaxBrightness = true;
		PP.AutoExposureMinBrightness = PP.AutoExposureMaxBrightness = 1;
		PP.bOverride_AutoExposureBias = true;
		PP.AutoExposureBias = Star.NearExposureEV;
		LocalExposure->RegisterComponent();

		TArray<AActor*> Actors;
		Star.Core->GetAttachedActors(Actors);
		Actors.Insert(Star.Core.Get(), 0);
		for (AActor* Actor : Actors)
		{
			auto* Mesh = Actor->FindComponentByClass<UStaticMeshComponent>();
			auto* Material = Mesh ? Mesh->GetMaterial(0) : nullptr;
			float Radiance;
			if (!Material || !Material->GetScalarParameterValue(FMaterialParameterInfo(Star.RadianceParameter), Radiance)) continue;
			Originals.Add(Material);
			Layers.Add({Mesh, Mesh->CreateDynamicMaterialInstance(0), Radiance});
		}
	}

	// Continuous radial baseline, with a local plateau in each disjoint system shell.
	FVector2D Light = LightSamples.Last().LuxKelvin;
	for (int32 I = 1; I < LightSamples.Num(); ++I)
	{
		const auto& A = LightSamples[I-1];
		const auto& B = LightSamples[I];
		if (D > B.Distance) continue;
		Light = FMath::Lerp(A.LuxKelvin, B.LuxKelvin, StellarEase(D, A.Distance, B.Distance));
		break;
	}
	for (const auto& Sample : LightSamples)
	{
		const auto& G = Groups[Sample.Group];
		const double Range = FVector::Dist(Camera, Captured[G.PrimaryIndex].Center);
		if (Range >= G.Outer) continue;
		Light = FMath::Lerp(Sample.LuxKelvin, Light, StellarEase(Range, G.Inner, G.Outer));
		break;
	}
	if (D > UE_SMALL_NUMBER) LocalKey->SetWorldRotation(Ray.Rotation());
	const bool bIndoor = FJTSIndoorLightingView::Find(GetWorld(), Camera) != nullptr;
	LocalKey->SetIntensity(bIndoor ? 0. : FMath::Max(double(Star.MinimumLux), Light.X));
	LocalKey->SetTemperature(Light.Y);
	const double Near = 1 - StellarEase(D, Core->Radius * 2, Shell.Outer);
	LocalKey->SetSpecularScale(1 - .55 * Near);
	LocalExposure->BlendWeight = Near;
	const bool bFill = !bIndoor && Near > 0 && IsValid(Ship) && FVector::DistSquared(Camera, Ship->GetActorLocation()) < FMath::Square(10000.);
	LocalFill->SetIntensity(bFill ? Star.ShipFillCandela * Near : 0.);
	if (bFill)
		LocalFill->SetWorldLocation(Ship->GetActorLocation() + Ship->GetActorUpVector() * 1300
			+ LocalKey->GetForwardVector() * 1100);

	// A single depth-tested silhouette at S. Its tangent disc and the physical sphere
	// project identically, so the handoff needs no second opaque draw or depth bias.
	const double Scale = StellarScale(*Core, Camera);
	const double Sine = FMath::Min(.999999, Core->Radius * Scale / FMath::Max(1., D));
	const double Angle = FMath::Asin(Sine);
	const double Disc = 1 - StellarEase(FMath::RadiansToDegrees(2*Angle), Star.DiscEndDegrees, Star.DiscStartDegrees);
	double Footprint = 1;
	if (Disc > 0 && Width > 0 && HorizontalFov > 0 && HorizontalFov < 180)
	{
		const double PixelRadius = .5 * Width * FMath::Tan(Angle) / FMath::Tan(FMath::DegreesToRadians(.5 * HorizontalFov));
		// Convolve subpixel sources with a one-pixel filter; conserve integrated HDR flux.
		Footprint = FMath::Sqrt(1 + Disc * .36 / FMath::Max(1.e-12, PixelRadius*PixelRadius));
	}
	Star.Core->SetActorScale3D(Core->Scale * (Scale * Footprint));
	for (const auto& Layer : Layers)
		if (auto* Material = Layer.Material.Get())
		{
			const bool bCore = Layer.Mesh.IsValid() && Layer.Mesh->GetOwner() == Star.Core;
			const double Profile = bCore ? 1. : 1. - .65 * Disc;
			Material->SetScalarParameterValue(Star.RadianceParameter, Layer.Radiance * Profile / (Footprint*Footprint));
		}
}

void UJTSCompressedSpaceComponent::RestoreStellarView()
{
	if (LocalKey)
	{
		if (IsValid(Star.Core))
			if (const auto* Core = Find(Star.Core)) Star.Core->SetActorScale3D(Core->Scale);
		for (int32 I = 0; I < Layers.Num(); ++I)
			if (auto* Mesh = Layers[I].Mesh.Get()) Mesh->SetMaterial(0, Originals[I]);
		Layers.Reset();
		Originals.Reset();
		LocalKey->DestroyComponent();
		LocalFill->DestroyComponent();
		LocalExposure->DestroyComponent();
		LocalKey = nullptr;
		LocalFill = nullptr;
		LocalExposure = nullptr;
	}
}
