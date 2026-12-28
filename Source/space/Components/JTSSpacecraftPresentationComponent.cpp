// Copyright Epic Games, Inc. All Rights Reserved.

#include "space/Components/JTSSpacecraftPresentationComponent.h"
#include "space/Components/JTSSpacecraftLandingSupportComponent.h"

#include "Camera/CameraComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/World.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "space/Components/JTSCompressedSpaceComponent.h"
#include "space/Components/JTSSolarHeat.h"
#include "space/Components/JTSSpacecraftDurabilityComponent.h"
#include "space/Core/JTSGameState.h"
#include "space/Components/JTSSpacecraftFlightMovementComponent.h"
#include "space/Ships/JTSSpacecraftActor.h"
#include "space/Ships/JTSShipWeaponModule.h"
#include "space/Components/JTSShipArmamentComponent.h"
#include "space/World/JTSPlanetLandingTypes.h"
#include "space/World/JTSSpaceWorldManager.h"

UJTSSpacecraftPresentationComponent::UJTSSpacecraftPresentationComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	// Pose and plume scale are cosmetic. The movement component still owns the ship transform.
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
}

void UJTSSpacecraftPresentationComponent::BeginPlay()
{
	Super::BeginPlay();
	DiscoverRig();
	GearAlpha = GetDesiredGearAlpha();
	const float Eased = FMath::InterpEaseInOut(0.0f, 1.0f, GearAlpha, 2.0f);
	for (const FGearBinding& Leg : Gear)
	{
		ApplyGearPose(Leg, Eased);
	}
	EnsureHeadlights();
	UpdateCruiseMode(0.0f);
	const auto* Hull = GetOwner()->FindComponentByClass<UJTSSpacecraftDurabilityComponent>();
	// Initial replication can include a hit that predates this viewer.
	if (Hull) SeenImpact = Hull->GetImpact().Serial;
	SetPowerCut(Hull && Hull->bDisabled);
	const bool bCut = bWarpVisual || bPowerCut;
	SmoothedMainThrottle = bCut ? 0.f : GetCommandedMainThrottle();
	SmoothedLiftThrottle = bCut ? 0.f : GetCommandedLiftThrottle();
	for (FPlumeBinding& Plume : Plumes)
	{
		ApplyPlume(Plume, Plume.bIsMainNozzle ? SmoothedMainThrottle : SmoothedLiftThrottle);
	}
}

void UJTSSpacecraftPresentationComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UNiagaraComponent* Scorch = SolarScorch.Get())
	{
		Scorch->DeactivateImmediate();
		Scorch->DestroyComponent();
	}
	SolarScorch.Reset();
	if (UNiagaraComponent* Breakup = SolarBreakup.Get()) Breakup->DestroyComponent();
	SolarBreakup.Reset();
	if (UNiagaraComponent* Damage = HullDamage.Get()) Damage->DestroyComponent();
	HullDamage.Reset();
	if (UNiagaraComponent* FX = ImpactFX.Get()) FX->DestroyComponent();
	ImpactFX.Reset();
	if (UNiagaraComponent* const Stream = WarpSlipstream.Get())
	{
		Stream->DeactivateImmediate();
		Stream->DestroyComponent();
	}
	WarpSlipstream.Reset();
	bSlipstreamEmitting = false;
	if (UStaticMeshComponent* const Field = AntigravityField.Get())
	{
		Field->DestroyComponent();
	}
	AntigravityField.Reset();
	AntigravityFieldDynamicMaterial = nullptr;
	Super::EndPlay(EndPlayReason);
}

void UJTSSpacecraftPresentationComponent::TickComponent(
	float DeltaTime,
	ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	AActor* const Owner = GetOwner();
	if (bVaporized) return;
	if (!IsValid(Owner) || Owner->IsActorBeingDestroyed())
	{
		bRigReady = false;
		return;
	}
	if (!bRigReady)
	{
		DiscoverRig();
	}
	if (Headlights.Num() == 0)
	{
		EnsureHeadlights();
	}
	UpdateHeadlights();
	UpdateGear(DeltaTime);
	if (const auto* Support = Owner->FindComponentByClass<UJTSSpacecraftLandingSupportComponent>())
	{
		Support->ApplyContactPresentation(GearAlpha);
	}
	UpdateCruiseMode(DeltaTime);
	UpdateExhaust(DeltaTime);
}

UNiagaraComponent* UJTSSpacecraftPresentationComponent::GetHullEffect(
	TWeakObjectPtr<UNiagaraComponent>& Binding, UNiagaraSystem* System)
{
	UNiagaraComponent* FX = Binding.Get();
	if (!FX && System)
	{
		FX = NewObject<UNiagaraComponent>(GetOwner(), NAME_None, RF_Transient);
		FX->SetAutoActivate(false);
		FX->SetupAttachment(GetOwner()->GetRootComponent());
		FX->SetVisibleInRayTracing(false);
		FX->SetAsset(System);
		FX->RegisterComponent();
		Binding = FX;
	}
	return FX;
}

void UJTSSpacecraftPresentationComponent::UpdateHullDamage(float Damage, bool bDisabled)
{
	if (bVaporized || (!bDisabled && Damage < .20f))
	{
		if (HullDamage.IsValid() && HullDamage->IsActive()) HullDamage->DeactivateImmediate();
		return;
	}
	if (UNiagaraComponent* FX = GetHullEffect(HullDamage, HullDamageSystem))
	{
		FX->SetVariableFloat(TEXT("User.DamageAlpha"), Damage);
		FX->SetVariableFloat(TEXT("User.Disabled"), bDisabled ? 1.f : 0.f);
		if (!FX->IsActive()) FX->Activate(true);
	}
}

float UJTSSpacecraftPresentationComponent::UpdateImpact(const FJTSHullImpact& Hit, UStaticMeshComponent* Mesh)
{
	const double Now = GetWorld()->GetTimeSeconds();
	if (Hit.Serial != SeenImpact)
	{
		SeenImpact = Hit.Serial;
		if (SeenImpact)
		{
			ImpactStart = Now;
			ImpactAge = 0.f;
			ImpactStrength = .65f + .35f * FMath::Sqrt(FMath::Min(1.f, Hit.DamageFraction * 5.f));
			ImpactDir = Hit.ShipLocalHitDir.GetSafeNormal();
			ImpactPoint = Hit.LocalPoint;
			if (ImpactPoint.IsNearlyZero())
			{
				// Intersect a ray from the hull centre with the physical bounds, ignoring render padding.
				const FTransform Relative = Mesh->GetComponentTransform().GetRelativeTransform(GetOwner()->GetActorTransform());
				const auto Box = Mesh->CalcBounds(Relative);
				const FVector Extent = (Box.BoxExtent / FMath::Max(.001f, Mesh->BoundsScale)).ComponentMax(FVector(1.));
				ImpactPoint = Box.Origin + ImpactDir / (ImpactDir / Extent).GetAbsMax();
			}
			if (UNiagaraComponent* FX = GetHullEffect(ImpactFX, ImpactSystem))
			{
				FX->SetRelativeLocationAndRotation(ImpactPoint, ImpactDir.Rotation());
				FX->Activate(true);
			}
		}
	}
	if (ImpactAge >= .35f) return 0.f;
	ImpactAge = SeenImpact ? float(Now - ImpactStart) : 1.f;
	if (ImpactAge >= .35f)
	{
		if (ImpactFX.IsValid()) ImpactFX->DeactivateImmediate();
		if (SolarOverlayMID) SolarOverlayMID->SetScalarParameterValue(TEXT("ImpactAlpha"), 0.f);
		return 0.f;
	}
	return ImpactStrength * FMath::SmoothStep(0.f, .035f, ImpactAge)
		* (1.f - FMath::SmoothStep(.046f, .35f, ImpactAge));
}

FVector UJTSSpacecraftPresentationComponent::GetImpactShake(const FQuat& View) const
{
	if (!IsImpactShaking()) return FVector::ZeroVector;
	const FVector Side = View.UnrotateVector(GetOwner()->GetActorQuat().RotateVector(ImpactDir));
	const double Gain = ImpactStrength * FMath::Square(1.f - ImpactAge / .22f);
	const double Kick = FMath::Cos(ImpactAge * 80.);
	return Gain * FVector(-3. * Side.X * Kick, -9. * Side.Y * Kick + 2. * FMath::Sin(106. * ImpactAge),
		-(5. + 4. * Side.Z) * Kick);
}

void UJTSSpacecraftPresentationComponent::UpdateSolarBreakup(
	float Heat, const FVector& AntiSun, double Now, double MeltAge)
{
	UNiagaraComponent* FX = GetHullEffect(SolarBreakup, SolarBreakupSystem);
	if (!FX) return;

	// Modulate only the spall emitter. The coating and scorch keep their original heat curve.
	const double Pulse = FMath::Pow(FMath::Max(0., FMath::Sin(8.1 * Now + FMath::Sin(3.3 * Now))), 8.);
	const float Rate = MeltAge < 0. ? .78 + 1.65 * Pulse
		: 6. * (1. - FMath::SmoothStep(.12, .85, MeltAge));
	FX->SetVariableFloat(TEXT("User.HeatAlpha"), Heat);
	FX->SetVariableFloat(TEXT("User.DamageAlpha"), Rate);
	FX->SetVariableVec3(TEXT("User.AntiSunDir"), AntiSun);
	if (!FX->IsActive()) FX->Activate(true);
}

void UJTSSpacecraftPresentationComponent::UpdateSolarThermal(
	const UJTSCompressedSpaceComponent* Space, UStaticMeshComponent* HullMesh, UCameraComponent* Camera)
{
	if (GetWorld()->GetNetMode() == NM_DedicatedServer || !HullMesh || !Camera) return;

	const auto* State = GetWorld()->GetGameState<AJTSGameState>();
	const AActor* Core = Space ? Space->Star.Core.Get() : nullptr;
	AActor* Ship = GetOwner();
	const bool bMelt = State && State->GetSolarHeat().IsTerminal();
	const double Age = bMelt ? State->GetSolarHeat().SwallowSeconds(State->GetSynchronizedServerTimeSeconds()) : -1.;
	if (Age >= .72 && !bMountsShed)
	{
		// Mounted equipment lives on separate actors. Shed the fittings before the frame.
		TArray<AActor*> Mounts;
		Ship->GetAttachedActors(Mounts, true, true);
		bMountsShed = true;
		for (auto* Mount : Mounts)
			if (auto* Root = Mount->GetRootComponent()) Root->SetHiddenInGame(true, true);
	}
	if (Age >= .95 && !bVaporized)
	{
		// Leave the GPU particles alive to cool down independently of the solid silhouette.
		TInlineComponentArray<UStaticMeshComponent*> Parts(Ship);
		for (auto* Part : Parts) Part->SetHiddenInGame(true);
		TInlineComponentArray<USpotLightComponent*> Beams(Ship);
		for (auto* Beam : Beams) Beam->SetVisibility(false);
		bVaporized = true;
	}
	FVector ToSun = FVector::ZeroVector;
	double Radius = 0.;
	if (State && State->GetSolarHeat().Band != EJTSSolarBand::Safe && IsValid(Core))
	{
		// Use the same unprojected coordinates as the authoritative solar segment.
		Radius = Space->AuthoredRadius(Core);
		ToSun = Space->AuthoredCenter(Core) - (bMelt ? State->GetSolarHeat().HitPoint : Ship->GetActorLocation());
	}
	const double Distance = ToSun.Size();
	// Mounted weapons replicate independently and can arrive after envelope entry.
	auto Coat = [&](UStaticMeshComponent* Part, bool bEnable)
	{
		if (!Part || !Part->GetStaticMesh()) return;
		auto* Existing = Part->GetOverlayMaterial();
		if (bEnable && Part->IsVisible() && !Existing)
			Part->SetOverlayMaterial(SolarOverlayMID);
		else if (!bEnable && Existing == SolarOverlayMID)
			Part->SetOverlayMaterial(nullptr);
	};
	auto CoatMounts = [&](bool bEnable)
	{
		if (const auto* Arms = Ship->FindComponentByClass<UJTSShipArmamentComponent>())
			for (auto* Module : Arms->GetModules())
			{
				Coat(Module->Mount, bEnable);
				Coat(Module->Turret, bEnable);
				Coat(Module->Gun, bEnable);
			}
		NextMountCheck = GetWorld()->GetTimeSeconds() + .35;
	};
	auto SetArmorOverlay = [&](bool bEnable)
	{
		if (!SolarOverlayMID) return;
		TInlineComponentArray<UStaticMeshComponent*> Sections(Ship);
		for (UStaticMeshComponent* Section : Sections)
		{
			if (Section != HullMesh && !Section->ComponentHasTag(TEXT("SolarThermal"))) continue;
			Coat(Section, bEnable);
		}
	};
	const auto* Durability = Ship->FindComponentByClass<UJTSSpacecraftDurabilityComponent>();
	const bool bDisabled = Durability && Durability->bDisabled;
	const bool bBreakup = (bMelt || bDisabled) && Radius > 0. && Distance <= JTSSolarHeat::Scorch * Radius;
	if ((!bBreakup || Age >= 2.5) && SolarBreakup.IsValid() && SolarBreakup->IsActive())
		SolarBreakup->DeactivateImmediate();
	// Keep the camera flare through the loss of the solid hull, then hand over to Slate.
	const float Flare = FMath::SmoothStep(0., .84, Age) * (1. - FMath::SmoothStep(1.04, 2.14, Age));
	if (bVaporized && SolarShimmerMID)
	{
		SolarShimmerMID->SetScalarParameterValue(TEXT("SwallowAlpha"), Flare);
		Camera->AddOrUpdateBlendable(SolarShimmerMID, Flare > 0.f ? 1.f : 0.f);
		if (Flare <= 0.f) SolarShimmerMID = nullptr;
	}
	// Subtract before dividing so an exact 80% hull reaches the 0.20 threshold.
	const float Damage = Durability && Durability->MaximumHull > 0.f
		? FMath::Clamp((Durability->MaximumHull - Durability->Hull) / Durability->MaximumHull, 0.f, 1.f) : 0.f;
	UpdateHullDamage(Damage, bDisabled);
	const float Flash = UpdateImpact(Durability && !bMelt ? Durability->GetImpact() : FJTSHullImpact{}, HullMesh);

	// Irradiance alone drives heat, including the post-process shimmer.
	const double Flux = Radius > 0. && !bVaporized ? FMath::Square(Radius / FMath::Max(Radius, Distance)) : 0.;
	const float Warning = FMath::SmoothStep(JTSSolarHeat::WarningFlux, JTSSolarHeat::ScorchFlux, Flux);
	const float Scorch = FMath::SmoothStep(JTSSolarHeat::ScorchFlux, 1., Flux);
	const float Heat = .35f * Warning + .65f * Scorch;
	if (Heat <= 0.f && bSolarActive)
	{
		if (!bVaporized && SolarShimmerMID) Camera->AddOrUpdateBlendable(SolarShimmerMID, 0.f);
		if (UNiagaraComponent* FX = SolarScorch.Get())
		{
			FX->SetVariableFloat(TEXT("User.HeatAlpha"), 0.f);
			FX->DeactivateImmediate();
		}
		bSolarActive = false;
	}
	if (bVaporized || (Heat <= 0.f && Damage < .20f && !bDisabled && ImpactAge >= .35f))
	{
		if (bOverlayActive)
		{
			SetArmorOverlay(false);
			CoatMounts(false);
			bOverlayActive = false;
		}
		return;
	}
	const FVector SunDir = ToSun.GetSafeNormal();

	if (bBreakup)
		UpdateSolarBreakup(Heat, Ship->GetActorTransform().InverseTransformVectorNoScale(-SunDir),
			State->GetSynchronizedServerTimeSeconds(), Age);

	if (!SolarOverlayMID && SolarThermalOverlay)
	{
		SolarOverlayMID = UMaterialInstanceDynamic::Create(SolarThermalOverlay, this);
		SolarOverlayMID->SetFlags(RF_Transient);
	}
	if (SolarOverlayMID)
	{
		SolarOverlayMID->SetVectorParameterValue(TEXT("SunDirWS"), FLinearColor(SunDir));
		SolarOverlayMID->SetScalarParameterValue(TEXT("HeatAlpha"), Heat);
		SolarOverlayMID->SetScalarParameterValue(TEXT("DamageAlpha"), Damage);
		if (ImpactAge < .35f)
		{
			const FTransform Pose = Ship->GetActorTransform();
			SolarOverlayMID->SetVectorParameterValue(TEXT("ImpactDirWS"), FLinearColor(Pose.TransformVectorNoScale(ImpactDir)));
			SolarOverlayMID->SetVectorParameterValue(TEXT("ImpactOffsetWS"), FLinearColor(Pose.TransformVector(ImpactPoint)));
			SolarOverlayMID->SetScalarParameterValue(TEXT("ImpactAlpha"), Flash);
		}
		if (!bOverlayActive) SetArmorOverlay(true);
		if (!bOverlayActive || GetWorld()->GetTimeSeconds() >= NextMountCheck) CoatMounts(true);
		bOverlayActive = true;
	}
	if (Heat <= 0.f) return;
	if (!SolarShimmerMID && SolarHeatShimmer)
	{
		SolarShimmerMID = UMaterialInstanceDynamic::Create(SolarHeatShimmer, this);
		SolarShimmerMID->SetFlags(RF_Transient);
		// The parent defaults to zero distortion. UE blends the scalar by the camera weight.
		SolarShimmerMID->SetScalarParameterValue(TEXT("HeatAlpha"), 1.f);
	}
	if (SolarShimmerMID)
	{
		SolarShimmerMID->SetScalarParameterValue(TEXT("SwallowAlpha"), Flare);
		Camera->AddOrUpdateBlendable(SolarShimmerMID, Heat);
	}

	if (UNiagaraComponent* FX = GetHullEffect(SolarScorch, SolarScorchSystem))
	{
		FX->SetVariableFloat(TEXT("User.HeatAlpha"), Heat);
		FX->SetVariableFloat(TEXT("User.DamageAlpha"), 0.f);
		// Local simulation keeps the vents attached even at cruise velocity.
		FX->SetVariableVec3(TEXT("User.AntiSunDir"), Ship->GetActorTransform().InverseTransformVectorNoScale(-SunDir));
		if (!bSolarActive) FX->Activate(true);
	}
	bSolarActive = true;
}

void UJTSSpacecraftPresentationComponent::EnsureAntigravityField()
{
	AJTSSpacecraftActor* const Ship = Cast<AJTSSpacecraftActor>(GetOwner());
	if (!IsValid(Ship) || AntigravityField.IsValid()
		|| !IsValid(AntigravityFieldMesh) || !IsValid(AntigravityFieldMaterial))
	{
		return;
	}

	UStaticMeshComponent* Hull = nullptr;
	TInlineComponentArray<UStaticMeshComponent*> Meshes(Ship);
	for (UStaticMeshComponent* const Mesh : Meshes)
	{
		if (IsValid(Mesh) && Mesh->GetName().Contains(TEXT("SpacecraftMesh")))
		{
			Hull = Mesh;
			break;
		}
	}
	if (!IsValid(Hull) || !IsValid(Hull->GetStaticMesh()))
	{
		return;
	}

	UStaticMeshComponent* const Field = NewObject<UStaticMeshComponent>(Ship, TEXT("AntigravityField"));
	if (!IsValid(Field))
	{
		return;
	}
	Ship->AddInstanceComponent(Field);
	Field->SetupAttachment(Ship->GetRootComponent());
	Field->SetStaticMesh(AntigravityFieldMesh);
	Field->SetMaterial(0, AntigravityFieldMaterial);
	Field->SetMobility(EComponentMobility::Movable);
	Field->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Field->SetGenerateOverlapEvents(false);
	Field->SetCanEverAffectNavigation(false);
	Field->SetCastShadow(false);
	Field->SetVisibility(false);
	Field->SetTranslucentSortPriority(1);
	const FBoxSphereBounds HullBounds = Hull->GetStaticMesh()->GetBounds();
	const FTransform HullToRoot = Hull->GetRelativeTransform();
	const float MeshRadius = FMath::Max(AntigravityFieldMesh->GetBounds().BoxExtent.GetMax(), 1.0f);
	const float Radius = HullBounds.SphereRadius * HullToRoot.GetScale3D().GetAbsMax()
		+ FMath::Max(0.0f, AntigravityFieldPadding);
	Field->SetRelativeLocation(HullToRoot.TransformPosition(HullBounds.Origin));
	// Keep the translucent shell stationary. Growing it through the third-person camera
	// produces a full-screen shimmer when the camera lies near its surface.
	Field->SetRelativeScale3D(AntigravityFieldScaleOverride.GetMin() > 0.0
		? AntigravityFieldScaleOverride : FVector(Radius / MeshRadius));
	Field->RegisterComponent();
	AntigravityFieldDynamicMaterial = Field->CreateDynamicMaterialInstance(0, AntigravityFieldMaterial);
	AntigravityField = Field;
}

void UJTSSpacecraftPresentationComponent::UpdateCruiseMode(float DeltaTime)
{
	AJTSSpacecraftActor* const Ship = Cast<AJTSSpacecraftActor>(GetOwner());
	const AJTSSpaceWorldManager* const Manager = AJTSSpaceWorldManager::FindSpaceWorldManager(this);
	if (!IsValid(Ship))
	{
		return;
	}
	const bool bCruiseMode = IsValid(Manager) && Manager->IsCruisePresentationActive(Ship);
	bWarpVisual = Ship->ResolveWarpVisual(IsValid(Manager) ? Manager->CompressedSpace.Get() : nullptr, bCruiseMode);
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	const bool bReset = DeltaTime == 0.f || LastFieldTeleport != Ship->GetFlightTeleportSerial();
	float SpeedRatio = 0.f;
	if (const auto* Movement = Ship->GetFlightMovementComponent(); bWarpVisual && IsValid(Movement))
	{
		const auto Stats = Movement->GetEffectiveStats();
		const float CruiseSpeed = FMath::Max(1.f, Stats.MaxMoveSpeed * Stats.CruiseSpeedMultiplier);
		SpeedRatio = FMath::Clamp(float(Ship->GetFlightVelocity().Size()) / CruiseSpeed, 0.f, 1.f);
	}
	WarpSpeedAlpha = bReset ? SpeedRatio : FMath::FInterpTo(WarpSpeedAlpha, SpeedRatio, DeltaTime, 6.f);
	if (bReset)
	{
		LastFieldTeleport = Ship->GetFlightTeleportSerial();
		AntigravityFieldAlpha = bWarpVisual ? 1.f : 0.f;
	}
	if (!AntigravityField.IsValid())
	{
		EnsureAntigravityField();
	}

	const float Duration = FMath::Max(0.05f, AntigravityFieldDeployDuration);
	AntigravityFieldAlpha = FMath::FInterpConstantTo(AntigravityFieldAlpha,
		bWarpVisual ? 1.0f : 0.0f, DeltaTime, 1.0f / Duration);
	if (UStaticMeshComponent* const Field = AntigravityField.Get())
	{
		Field->SetVisibility(AntigravityFieldAlpha > KINDA_SMALL_NUMBER);
	}
	if (IsValid(AntigravityFieldDynamicMaterial))
	{
		AntigravityFieldDynamicMaterial->SetScalarParameterValue(TEXT("FieldAlpha"), AntigravityFieldAlpha);
		AntigravityFieldDynamicMaterial->SetScalarParameterValue(TEXT("WarpSpeedAlpha"), WarpSpeedAlpha);
		// The material already contains a travelling formation front and bright rim.
		// Drive that front instead of moving the mesh across the camera.
		AntigravityFieldDynamicMaterial->SetScalarParameterValue(TEXT("FieldFormation"),
			FMath::SmoothStep(0.0f, 1.0f, AntigravityFieldAlpha));
	}
	UpdateWarpSlipstream(bReset);
}

void UJTSSpacecraftPresentationComponent::UpdateWarpSlipstream(bool bReset)
{
	UNiagaraComponent* Stream = WarpSlipstream.Get();
	if (!Stream)
	{
		if (!bWarpVisual || !IsValid(WarpSlipstreamSystem))
		{
			return;
		}
		AActor* const Ship = GetOwner();
		Stream = NewObject<UNiagaraComponent>(Ship, NAME_None, RF_Transient);
		Stream->SetAutoActivate(false);
		Stream->SetAutoDestroy(false);
		Stream->SetupAttachment(Ship->GetRootComponent());
		Stream->SetRelativeTransform(FTransform::Identity);
		Stream->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Stream->SetGenerateOverlapEvents(false);
		Stream->SetCanEverAffectNavigation(false);
		Stream->SetAsset(WarpSlipstreamSystem);
		Stream->RegisterComponent();
		WarpSlipstream = Stream;
		bSlipstreamEmitting = false;
	}
	else if (bReset)
	{
		// Teleports must discard particles even if the previous burst was still draining.
		Stream->DeactivateImmediate();
		bSlipstreamEmitting = false;
	}
	Stream->SetVariableFloat(TEXT("User.WarpAlpha"), AntigravityFieldAlpha);
	Stream->SetVariableFloat(TEXT("User.SpeedRatio"), WarpSpeedAlpha);
	if (bWarpVisual != bSlipstreamEmitting)
	{
		bSlipstreamEmitting = bWarpVisual;
		if (bWarpVisual)
		{
			Stream->Activate(true);
		}
		else
		{
			Stream->Deactivate();
		}
	}
}

float UJTSSpacecraftPresentationComponent::GetGearDeployAlpha() const
{
	return GearAlpha;
}

void UJTSSpacecraftPresentationComponent::DiscoverRig()
{
	AActor* const Owner = GetOwner();
	if (!IsValid(Owner))
	{
		return;
	}

	ReleaseExhaustCores();
	Gear.Reset();
	Plumes.Reset();

	TInlineComponentArray<USceneComponent*> SceneComponents(Owner);
	for (USceneComponent* const Component : SceneComponents)
	{
		if (!IsValid(Component) || Component == Owner->GetRootComponent())
		{
			continue;
		}

		const FString Name = Component->GetName();
		if (Name.StartsWith(TEXT("Gear_")))
		{
			FGearBinding& Leg = Gear.AddDefaulted_GetRef();
			Leg.Component = Component;
			FString LegName = Name;
			if (LegName.EndsWith(TEXT("_Shin")))
			{
				Leg.bIsShin = true;
				LegName.LeftChopInline(5);
			}
			else if (LegName.EndsWith(TEXT("_Foot")))
			{
				Leg.bIsFoot = true;
				LegName.LeftChopInline(5);
			}
			Leg.LegName = FName(*LegName);
			const FName GearName(*Name);
			if (const FVector* const SavedLocation = CapturedGearLocation.Find(GearName))
			{
				Leg.DeployedLocation = *SavedLocation;
				Leg.DeployedRotation = CapturedGearRotation.FindChecked(GearName);
				Leg.DeployedScale = CapturedGearScale.FindChecked(GearName);
			}
			else
			{
				Leg.DeployedLocation = Component->GetRelativeLocation();
				Leg.DeployedRotation = Component->GetRelativeRotation();
				Leg.DeployedScale = Component->GetRelativeScale3D();
				CapturedGearLocation.Add(GearName, Leg.DeployedLocation);
				CapturedGearRotation.Add(GearName, Leg.DeployedRotation);
				CapturedGearScale.Add(GearName, Leg.DeployedScale);
			}
			if (UPrimitiveComponent* const Primitive = Cast<UPrimitiveComponent>(Component))
			{
				Primitive->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			}
		}
		else if (UStaticMeshComponent* const MeshComponent = Cast<UStaticMeshComponent>(Component))
		{
			const bool bMain = Name.StartsWith(TEXT("Plume_Main"));
			const bool bLift = Name.StartsWith(TEXT("Plume_Lift"));
			if (!bMain && !bLift)
			{
				continue;
			}

			FPlumeBinding& Plume = Plumes.AddDefaulted_GetRef();
			Plume.Component = MeshComponent;
			Plume.bIsMainNozzle = bMain;
			// Plume_Main is the centre bell. Plume_Main_L and Plume_Main_R are the outboard bells.
			Plume.bIsCentreBell = bMain && !Name.Contains(TEXT("_L")) && !Name.Contains(TEXT("_R"));
			// The centre bell of the rear row carries the thrust. The two outboard bells
			// are shorter so the cluster reads as one plume with a bright core.
			const float LengthScale = Plume.bIsCentreBell ? 1.18f : (bMain ? 0.86f : 1.0f);
			const float RadiusScale = Plume.bIsCentreBell ? 1.15f : 1.0f;
			Plume.Length = (bMain ? MainPlumeLength : LiftPlumeLength) * LengthScale;
			Plume.Radius = (bMain ? MainPlumeRadius : LiftPlumeRadius) * RadiusScale;
			MeshComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			MeshComponent->SetCastShadow(false);
			MeshComponent->SetVisibility(false);
			if (UMaterialInterface* const Material = MeshComponent->GetMaterial(0))
			{
				Plume.Material = MeshComponent->CreateDynamicMaterialInstance(0, Material);
			}
			EnsureExhaustCore(Plume);
		}
	}

	bRigReady = Gear.Num() > 0 || Plumes.Num() > 0;
}

void UJTSSpacecraftPresentationComponent::EnsureHeadlights()
{
	AJTSSpacecraftActor* const Ship = Cast<AJTSSpacecraftActor>(GetOwner());
	if (!IsValid(Ship) || Headlights.Num() > 0)
	{
		return;
	}
	const FLinearColor BeamColor(0.86f, 0.93f, 1.0f);
	const auto ConfigureBeam = [&](USpotLightComponent* Beam, USceneComponent* Anchor, const FVector& Offset)
	{
		Ship->AddInstanceComponent(Beam);
		Beam->SetupAttachment(Anchor);
		Beam->SetMobility(EComponentMobility::Movable);
		Beam->SetRelativeLocation(Offset);
		// Tilt down a little so the near ground is in the wash and the far
		// surface the pilot is flying toward still catches the edge.
		Beam->SetRelativeRotation(FRotator(-6.0f, 0.0f, 0.0f));
		Beam->SetIntensity(0.0f);
		Beam->SetAttenuationRadius(HeadlightRange);
		// Keep the spacecraft's two forward beam shapes and their existing fade.
		Beam->SetInnerConeAngle(14.0f);
		Beam->SetOuterConeAngle(48.0f);
		Beam->SetUseInverseSquaredFalloff(false);
		Beam->SetLightFalloffExponent(2.0f);
		Beam->SetSourceRadius(120.0f);
		Beam->SetSoftSourceRadius(240.0f);
		Beam->SetSpecularScale(0.0f);
		Beam->SetVolumetricScatteringIntensity(0.0f);
		Beam->InverseExposureBlend = 0.0f;
		Beam->SetLightColor(BeamColor);
		Beam->SetCastShadows(false);
		Beam->SetVisibility(false);
		Beam->RegisterComponent();
	};

	// Hulls with integrated light blades provide their own emitters and need no cube housings.
	for (UActorComponent* Part : Ship->GetComponentsByTag(USceneComponent::StaticClass(), TEXT("IntegratedHeadlight")))
	{
		auto* Beam = NewObject<USpotLightComponent>(Ship);
		ConfigureBeam(Beam, CastChecked<USceneComponent>(Part), FVector::ZeroVector);
		Headlights.AddDefaulted_GetRef().Beam = Beam;
	}
	if (!Headlights.IsEmpty()) return;

	UStaticMeshComponent* Hull = nullptr;
	{
		TInlineComponentArray<UStaticMeshComponent*> Meshes(Ship);
		for (UStaticMeshComponent* const Mesh : Meshes)
		{
			if (IsValid(Mesh) && Mesh->GetName().Contains(TEXT("SpacecraftMesh")))
			{
				Hull = Mesh;
				break;
			}
		}
	}
	if (!IsValid(Hull))
	{
		Hull = Ship->FindComponentByClass<UStaticMeshComponent>();
	}
	UStaticMesh* const Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UMaterialInterface* const ShapeMaterial = LoadObject<UMaterialInterface>(
		nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	if (!IsValid(Hull) || !IsValid(Hull->GetStaticMesh()) || !IsValid(Cube) || !IsValid(ShapeMaterial))
	{
		return;
	}

	// The live hull is the twin-fork ship. Each side hull ends in a flat nose
	// whose face centre, measured on the hull mesh, is (647, ±345, 19) cm.
	// The housing is centred a few centimetres proud of that face. A scaled
	// hull multiplies the local offset, so the pods stay on the same lips.
	// Kenney SpeederA is the old single-body mesh; its nose is the +X extreme
	// of the mesh bounds, split onto the two forward cheeks.
	const FBoxSphereBounds MeshBounds = Hull->GetStaticMesh()->GetBounds();
	const FVector BoundsOrigin = MeshBounds.Origin;
	const FVector BoundsExtent = MeshBounds.BoxExtent;
	const bool bTwinFork = BoundsExtent.X > 200.0f && BoundsExtent.Y > 200.0f;
	const FVector SideOffset = bTwinFork
		? FVector(660.0f, 345.0f, 19.0f)
		: FVector(BoundsOrigin.X + BoundsExtent.X * 0.92f, BoundsExtent.Y * 0.62f, BoundsOrigin.Z + BoundsExtent.Z * 0.35f);
	const FLinearColor HousingColor(0.035f, 0.038f, 0.042f, 1.0f);
	const FLinearColor UnlitLensColor(0.08f, 0.09f, 0.10f, 1.0f);
	// Engine cube is 100 cm. These scales are in the hull component's local
	// centimetres, so a blueprint mesh scale carries the housings with the hull.
	const FVector HousingScale = bTwinFork
		? FVector(0.16f, 0.55f, 0.28f)
		: FVector(0.05f, 0.12f, 0.055f);
	for (int32 Index = 0; Index < 2; ++Index)
	{
		const float Side = Index == 0 ? 1.0f : -1.0f;
		const FVector Pod(SideOffset.X, SideOffset.Y * Side, SideOffset.Z);

		UStaticMeshComponent* const Housing = NewObject<UStaticMeshComponent>(
			Ship, *FString::Printf(TEXT("HeadlightHousing_%s"), Side > 0.0f ? TEXT("R") : TEXT("L")));
		UStaticMeshComponent* const Lens = NewObject<UStaticMeshComponent>(
			Ship, *FString::Printf(TEXT("HeadlightLens_%s"), Side > 0.0f ? TEXT("R") : TEXT("L")));
		USpotLightComponent* const Beam = NewObject<USpotLightComponent>(
			Ship, *FString::Printf(TEXT("HeadlightBeam_%s"), Side > 0.0f ? TEXT("R") : TEXT("L")));
		if (!IsValid(Housing) || !IsValid(Lens) || !IsValid(Beam))
		{
			continue;
		}

		Ship->AddInstanceComponent(Housing);
		Housing->SetStaticMesh(Cube);
		Housing->SetMobility(EComponentMobility::Movable);
		Housing->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Housing->SetCastShadow(false);
		Housing->SetMaterial(0, ShapeMaterial);
		Housing->SetupAttachment(Hull);
		Housing->SetRelativeLocation(Pod);
		Housing->SetRelativeRotation(FRotator::ZeroRotator);
		Housing->SetRelativeScale3D(HousingScale);
		Housing->RegisterComponent();
		if (UMaterialInstanceDynamic* const HousingMaterial = Housing->CreateDynamicMaterialInstance(0, ShapeMaterial))
		{
			HousingMaterial->SetVectorParameterValue(TEXT("Color"), HousingColor);
			HousingMaterial->SetVectorParameterValue(TEXT("BaseColor"), HousingColor);
			HousingMaterial->SetVectorParameterValue(TEXT("EmissiveColor"), FLinearColor::Black);
		}

		Ship->AddInstanceComponent(Lens);
		Lens->SetStaticMesh(Cube);
		Lens->SetMobility(EComponentMobility::Movable);
		Lens->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Lens->SetCastShadow(false);
		Lens->SetupAttachment(Housing);
		// Sit the glowing face on the nose of the housing. Relative location is
		// in the housing's scaled space: half the 100 cm cube, plus a little proud.
		Lens->SetRelativeLocation(FVector(58.0f, 0.0f, 0.0f));
		Lens->SetRelativeRotation(FRotator::ZeroRotator);
		Lens->SetRelativeScale3D(FVector(0.08f, 0.78f, 0.62f));
		Lens->RegisterComponent();
		UMaterialInstanceDynamic* const LensMaterial = Lens->CreateDynamicMaterialInstance(0, ShapeMaterial);
		if (IsValid(LensMaterial))
		{
			LensMaterial->SetVectorParameterValue(TEXT("Color"), UnlitLensColor);
			LensMaterial->SetVectorParameterValue(TEXT("BaseColor"), UnlitLensColor);
			LensMaterial->SetVectorParameterValue(TEXT("EmissiveColor"), FLinearColor::Black);
		}

		ConfigureBeam(Beam, Housing, FVector(70.0f, 0.0f, 0.0f));

		FHeadlightBinding& Binding = Headlights.AddDefaulted_GetRef();
		Binding.Housing = Housing;
		Binding.Lens = Lens;
		Binding.Beam = Beam;
		Binding.LensMaterial = LensMaterial;
	}
}

void UJTSSpacecraftPresentationComponent::UpdateHeadlights()
{
	const AJTSSpacecraftActor* const Ship = Cast<AJTSSpacecraftActor>(GetOwner());
	const bool bLit = IsValid(Ship) && Ship->AreHeadlightsOn();
	const FLinearColor LensColor = bLit
		? FLinearColor(0.72f, 0.88f, 1.0f, 1.0f)
		: FLinearColor(0.08f, 0.09f, 0.10f, 1.0f);
	for (FHeadlightBinding& Binding : Headlights)
	{
		if (USpotLightComponent* const Beam = Binding.Beam.Get())
		{
			Beam->SetVisibility(bLit);
			// Each broad beam contributes to the same patch of terrain.
			Beam->SetIntensity(bLit ? HeadlightIntensity : 0.0f);
			Beam->SetAttenuationRadius(HeadlightRange);
			Beam->SetInnerConeAngle(14.0f);
			Beam->SetOuterConeAngle(48.0f);
		}
		if (IsValid(Binding.LensMaterial))
		{
			Binding.LensMaterial->SetVectorParameterValue(TEXT("Color"), LensColor);
			Binding.LensMaterial->SetVectorParameterValue(TEXT("BaseColor"), LensColor);
			Binding.LensMaterial->SetVectorParameterValue(
				TEXT("EmissiveColor"), bLit ? LensColor : FLinearColor::Black);
		}
	}
}

void UJTSSpacecraftPresentationComponent::ReleaseExhaustCores()
{
	for (FPlumeBinding& Plume : Plumes)
	{
		if (UStaticMeshComponent* const Core = Plume.Core.Get())
		{
			Core->DestroyComponent();
		}
		Plume.Core = nullptr;
		if (UStaticMeshComponent* const Halo = Plume.Halo.Get())
		{
			Halo->DestroyComponent();
		}
		Plume.Halo = nullptr;
	}
}

void UJTSSpacecraftPresentationComponent::EnsureExhaustCore(FPlumeBinding& Plume)
{
	UStaticMeshComponent* const PlumeMesh = Plume.Component.Get();
	if (!IsValid(PlumeMesh) || Plume.Core.IsValid())
	{
		return;
	}

	UStaticMeshComponent* const Core = NewObject<UStaticMeshComponent>(PlumeMesh, NAME_None);
	if (!IsValid(Core))
	{
		return;
	}

	Core->SetupAttachment(PlumeMesh);
	Core->SetStaticMesh(PlumeMesh->GetStaticMesh());
	Core->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Core->SetCastShadow(false);
	Core->SetVisibility(false);
	Core->SetRelativeLocation(FVector::ZeroVector);
	Core->SetRelativeRotation(FRotator::ZeroRotator);
	Core->SetRelativeScale3D(FVector(0.62f, 0.30f, 0.30f));
	Core->RegisterComponent();

	UMaterialInterface* const Source = IsValid(Plume.Material)
		? static_cast<UMaterialInterface*>(Plume.Material.Get())
		: PlumeMesh->GetMaterial(0);
	if (IsValid(Source))
	{
		Plume.CoreMaterial = Core->CreateDynamicMaterialInstance(0, Source);
		if (IsValid(Plume.CoreMaterial))
		{
			// Sheath keeps the nozzle colour. The core is the white-hot centre of the same plume.
			const FLinearColor HotCore = Plume.bIsMainNozzle
				? FLinearColor(0.82f, 0.96f, 1.0f, 1.0f)
				: FLinearColor(1.0f, 0.94f, 0.72f, 1.0f);
			Plume.CoreMaterial->SetVectorParameterValue(TEXT("Tint"), HotCore);
		}
	}

	// A short shock diamond sits at the lip so the plume reads as leaving the bell, not as a floating cone.
	UStaticMeshComponent* const Halo = NewObject<UStaticMeshComponent>(PlumeMesh, NAME_None);
	if (IsValid(Halo))
	{
		Halo->SetupAttachment(PlumeMesh);
		Halo->SetStaticMesh(PlumeMesh->GetStaticMesh());
		Halo->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Halo->SetCastShadow(false);
		Halo->SetVisibility(false);
		Halo->SetRelativeLocation(FVector::ZeroVector);
		Halo->SetRelativeRotation(FRotator::ZeroRotator);
		Halo->SetRelativeScale3D(FVector(0.16f, 1.35f, 1.35f));
		Halo->RegisterComponent();
		if (IsValid(Source))
		{
			Plume.HaloMaterial = Halo->CreateDynamicMaterialInstance(0, Source);
			if (IsValid(Plume.HaloMaterial))
			{
				const FLinearColor Lip = Plume.bIsMainNozzle
					? FLinearColor(0.55f, 0.86f, 1.0f, 1.0f)
					: FLinearColor(1.0f, 0.62f, 0.18f, 1.0f);
				Plume.HaloMaterial->SetVectorParameterValue(TEXT("Tint"), Lip);
			}
		}
		Plume.Halo = Halo;
	}

	Plume.Core = Core;
}

float UJTSSpacecraftPresentationComponent::GetDesiredGearAlpha() const
{
	const AJTSSpacecraftActor* const Ship = Cast<AJTSSpacecraftActor>(GetOwner());
	if (!IsValid(Ship))
	{
		return 1.0f;
	}
	// A launch-stage craft has no orbital flight world yet. Its default Flying state
	// must not retract the authored parked stance before the expedition enters space.
	if (!IsValid(AJTSSpaceWorldManager::FindSpaceWorldManager(Ship)))
	{
		return 1.0f;
	}

	// Touchdown and a parked ship keep the feet down. The fold starts as soon as
	// the pilot leaves the surface, and the feet come back out for the whole descent.
	switch (Ship->GetFlightState())
	{
	case EJTSSpacecraftFlightState::Landed:
	case EJTSSpacecraftFlightState::LandingRequest:
	case EJTSSpacecraftFlightState::LandingAssist:
		return 1.0f;
	case EJTSSpacecraftFlightState::Flying:
	default:
		return 0.0f;
	}
}

float UJTSSpacecraftPresentationComponent::GetCommandedMainThrottle() const
{
	const AJTSSpacecraftActor* const Ship = Cast<AJTSSpacecraftActor>(GetOwner());
	return IsValid(Ship) ? Ship->GetPresentationMainThrottle() : 0.0f;
}

float UJTSSpacecraftPresentationComponent::GetCommandedLiftThrottle() const
{
	const AJTSSpacecraftActor* const Ship = Cast<AJTSSpacecraftActor>(GetOwner());
	return IsValid(Ship) ? Ship->GetPresentationLiftThrottle() : 0.0f;
}

void UJTSSpacecraftPresentationComponent::ApplyGearPose(const FGearBinding& Leg, float Eased) const
{
	USceneComponent* const GearComponent = Leg.Component.Get();
	if (!IsValid(GearComponent))
	{
		return;
	}

	// Deployed alpha is 1. The retract runs in two beats across the landing window:
	// the shin slides home first, then the upper leg folds aft until the pad sits in the bay.
	const float Fold = 1.0f - FMath::Clamp(Eased, 0.0f, 1.0f);
	const float Slide = FMath::Clamp(Fold / 0.42f, 0.0f, 1.0f);
	const float Hinge = FMath::Clamp((Fold - 0.28f) / 0.72f, 0.0f, 1.0f);
	const float SlideEase = FMath::InterpEaseInOut(0.0f, 1.0f, Slide, 2.0f);
	const float HingeEase = FMath::InterpEaseInOut(0.0f, 1.0f, Hinge, 2.0f);

	// Pitch folds the knee out past the side hull. Roll swings it toward the centreline,
	// and a small yaw tucks the pad into the fork gap instead of leaving it under the skin.
	const float SideSign = Leg.DeployedLocation.Y >= 0.0f ? -1.0f : 1.0f;
	const float YawSign = Leg.DeployedLocation.X >= 0.0f ? 1.0f : -1.0f;

	FVector Location = Leg.DeployedLocation;
	FRotator Rotation = Leg.DeployedRotation;
	if (Leg.bIsShin)
	{
		// The shin component sits on the knee. Its mesh runs another 34cm down to the ankle,
		// so sliding the component 28cm back along its own up-axis nests that strut in the thigh.
		const FVector Down = Leg.DeployedRotation.RotateVector(FVector(0.0f, 0.0f, -1.0f));
		Location += Down * FMath::Lerp(0.0f, -GearShinRetractionTravel, SlideEase);
	}
	else if (Leg.bIsFoot)
	{
		// Fold the solid pad about its ankle before lifting the complete articulated leg.
		Rotation.Pitch += GearFootStowPitch * SlideEase;
	}
	else if (!Leg.bIsFoot)
	{
		Rotation.Pitch += GearFoldPitch * HingeEase;
		Rotation.Roll += SideSign * GearFoldRoll * HingeEase;
		Rotation.Yaw += YawSign * GearFoldYaw * HingeEase;
	}

	GearComponent->SetRelativeLocation(Location);
	GearComponent->SetRelativeRotation(Rotation);
	GearComponent->SetRelativeScale3D(Leg.DeployedScale);
	GearComponent->SetVisibility(true, true);
}

void UJTSSpacecraftPresentationComponent::UpdateGear(float DeltaTime)
{
	const float Desired = GetDesiredGearAlpha();
	const float Duration = FMath::Max(0.05f, Desired > GearAlpha ? GearDeploymentDuration : GearTransitionDuration);
	GearAlpha = FMath::FInterpConstantTo(GearAlpha, Desired, DeltaTime, 1.0f / Duration);

	for (const FGearBinding& Leg : Gear)
	{
		if (!Leg.Component.IsValid())
		{
			// A play session recompiled the ship out from under this tick. Drop the rig
			// and pick the new components up next frame instead of touching a freed one.
			bRigReady = false;
			Gear.Reset();
			return;
		}
	}

	const float Eased = FMath::InterpEaseInOut(0.0f, 1.0f, GearAlpha, 2.0f);
	for (const FGearBinding& Leg : Gear)
	{
		ApplyGearPose(Leg, Eased);
	}
}

void UJTSSpacecraftPresentationComponent::SetPowerCut(bool bCut)
{
	if (bCut == bPowerCut || GetNetMode() == NM_DedicatedServer) return;
	bPowerCut = bCut;
	if (!PoweredGlow || !UnpoweredHousing) return;
	if (bCut)
	{
		for (auto* Part : TInlineComponentArray<UStaticMeshComponent*>(GetOwner()))
		{
			if (!Part->IsVisible()) continue;
			for (int32 Slot = 0; Slot < Part->GetNumMaterials(); ++Slot)
			{
				if (Part->GetMaterial(Slot) != PoweredGlow) continue;
				UnlitSlots.Emplace(Part, Slot);
				Part->SetMaterial(Slot, UnpoweredHousing);
			}
		}
	}
	else
	{
		for (const auto& Slot : UnlitSlots)
			if (auto* Part = Slot.Key.Get(); Part && Part->GetMaterial(Slot.Value) == UnpoweredHousing)
				Part->SetMaterial(Slot.Value, PoweredGlow);
		UnlitSlots.Reset();
	}
}

void UJTSSpacecraftPresentationComponent::UpdateExhaust(float DeltaTime)
{
	const auto* Hull = GetOwner()->FindComponentByClass<UJTSSpacecraftDurabilityComponent>();
	const bool bCut = Hull && Hull->bDisabled;
	SetPowerCut(bCut);
	const float Response = FMath::Max(0.1f, ExhaustResponse);
	const float Blend = 1.0f - FMath::Exp(-Response * DeltaTime);
	SmoothedMainThrottle = bCut ? 0.f : FMath::Lerp(SmoothedMainThrottle,
		bWarpVisual ? 0.0f : GetCommandedMainThrottle(), Blend);
	SmoothedLiftThrottle = bCut ? 0.f : FMath::Lerp(SmoothedLiftThrottle,
		bWarpVisual ? 0.0f : GetCommandedLiftThrottle(), Blend);

	// A little lengthwise flicker keeps a held key from looking like a frozen cone.
	const float Flicker = 0.92f + 0.08f * FMath::Sin(GetWorld() != nullptr
		? GetWorld()->GetTimeSeconds() * 31.0f
		: 0.0f);

	for (FPlumeBinding& Plume : Plumes)
	{
		const float Strength = (Plume.bIsMainNozzle ? SmoothedMainThrottle : SmoothedLiftThrottle)
			* Flicker;
		ApplyPlume(Plume, Strength);
	}
}

void UJTSSpacecraftPresentationComponent::ApplyPlume(FPlumeBinding& Plume, float Strength)
{
	UStaticMeshComponent* const PlumeMesh = Plume.Component.Get();
	if (!IsValid(PlumeMesh))
	{
		bRigReady = false;
		return;
	}

	const float Clamped = FMath::Clamp(Strength, 0.0f, 1.2f);
	auto HideChild = [](UStaticMeshComponent* Child)
	{
		if (IsValid(Child))
		{
			Child->SetVisibility(false);
		}
	};
	if (Clamped <= 0.f || Clamped < ExhaustVisibleThreshold)
	{
		PlumeMesh->SetVisibility(false);
		HideChild(Plume.Core.Get());
		HideChild(Plume.Halo.Get());
		return;
	}

	PlumeMesh->SetVisibility(true);
	const float Width = FMath::Lerp(0.72f, 1.35f, FMath::Clamp(Clamped, 0.0f, 1.0f));
	PlumeMesh->SetRelativeScale3D(FVector(
		Plume.Length * Clamped,
		Plume.Radius * Width,
		Plume.Radius * Width));
	if (IsValid(Plume.Material))
	{
		Plume.Material->SetScalarParameterValue(TEXT("Strength"), Clamped);
	}

	if (UStaticMeshComponent* const Core = Plume.Core.Get())
	{
		// Hot core rides inside the sheath. Its scale is relative to the sheath, so throttle
		// still owns the overall length.
		Core->SetVisibility(true);
		const float CoreLength = FMath::Lerp(0.62f, 0.84f, FMath::Clamp(Clamped, 0.0f, 1.0f));
		Core->SetRelativeScale3D(FVector(CoreLength, 0.34f, 0.34f));
		if (IsValid(Plume.CoreMaterial))
		{
			Plume.CoreMaterial->SetScalarParameterValue(TEXT("Strength"), FMath::Clamp(Clamped * 1.2f, 0.0f, 1.2f));
		}
	}

	if (UStaticMeshComponent* const Halo = Plume.Halo.Get())
	{
		Halo->SetVisibility(true);
		const float HaloWidth = FMath::Lerp(1.05f, 1.85f, FMath::Clamp(Clamped, 0.0f, 1.0f));
		Halo->SetRelativeScale3D(FVector(0.14f, HaloWidth, HaloWidth));
		if (IsValid(Plume.HaloMaterial))
		{
			Plume.HaloMaterial->SetScalarParameterValue(TEXT("Strength"), FMath::Clamp(Clamped * 0.85f, 0.0f, 1.2f));
		}
	}
}
