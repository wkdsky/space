#include "space/Components/JTSHandScannerComponent.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameStateBase.h"
#include "Math/RotationMatrix.h"
#include "Net/UnrealNetwork.h"
#include "ProceduralMeshComponent.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/Components/JTSCorpseMeshComponent.h"
#include "space/Components/JTSDiscoveryComponent.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Components/JTSRangedWeaponComponent.h"
#include "space/Components/JTSWeaponVisualComponent.h"
#include "space/Items/JTSItemDefinition.h"
#include "space/Items/JTSItemDefinitionLibrary.h"
#include "space/Items/JTSWorldPickupActor.h"
#include "space/Planets/Mars/JTSWormInfestation.h"
#include "space/Player/JTSCharacter.h"
#include "space/Systems/JTSWorldPickupRegistrySubsystem.h"
#include "space/World/JTSSurfacePlacementBounds.h"

#define LOCTEXT_NAMESPACE "JTSHandScanner"

namespace
{
constexpr double FeedbackSeconds = 1.8;
constexpr double GatherInterval = .08;
constexpr float BeamPitchThickness = .55f;

FVector2D ScanAngles(const FVector& Local)
{
	return FVector2D(FMath::RadiansToDegrees(FMath::Atan2(Local.Y, Local.X)),
		FMath::RadiansToDegrees(FMath::Atan2(Local.Z, Local.Size2D())));
}

double ProjectedHalfExtent(const UPrimitiveComponent* Visual, const FVector& Center, const FVector& Axis, const FVector& Fallback)
{
	FJTSSurfaceVisualProjectionBounds Bounds;
	if (JTSSurfacePlacementBounds::AccumulateVisualProjectionBounds(Visual, Center, Axis, Bounds))
	{
		return .5 * (Bounds.HighestProjectionFromRoot - Bounds.LowestProjectionFromRoot);
	}
	return FVector::DotProduct(Axis.GetAbs(), Fallback);
}

struct FScanTarget
{
	FJTSItemInstance Sample;
	FVector Center;
	FVector Extent;
	const UPrimitiveComponent* Visual = nullptr;
	bool bCreature = false;
};

bool ReadScanTarget(const AActor* Actor, FScanTarget& Out)
{
	if (const auto* Pickup = Cast<AJTSWorldPickupActor>(Actor); Pickup && Pickup->IsAvailableForAnalysis())
	{
		Out.Sample = Pickup->GetItemInstance();
		Out.Center = Pickup->GetInteractionTargetWorldLocation();
		Out.Extent = Pickup->GetVisualBoundsExtent();
		const auto* Corpse = Pickup->FindComponentByClass<UJTSCorpseMeshComponent>();
		Out.Visual = Corpse && Corpse->IsVisible() ? static_cast<const UPrimitiveComponent*>(Corpse)
			: Pickup->FindComponentByClass<UStaticMeshComponent>();
		return true;
	}
	if (const auto* Creature = Cast<AJTSPlanetSurfaceCreature>(Actor))
		Out.bCreature = Creature->GetHandScanSample(Out.Sample, Out.Visual);
	else if (const auto* Clinger = Cast<AJTSWormInfestation>(Actor))
		Out.bCreature = Clinger->GetHandScanSample(Out.Sample, Out.Visual);
	if (Out.bCreature)
	{
		Out.Center = Out.Visual->Bounds.Origin;
		Out.Extent = Out.Visual->Bounds.BoxExtent;
		return true;
	}
	return false;
}

double ScanRayAcross(const FVector& Point, float HalfWidth, float HalfYaw)
{
	// Invert the same fan used to draw the beam: each ray fans out from its own spot on the emitter.
	if (FMath::Abs(Point.Y) > HalfWidth + Point.X * FMath::Tan(HalfYaw)) return 2.;
	double Low = 0., High = 1.;
	for (int32 Iteration = 0; Iteration < 10; ++Iteration)
	{
		const double Mid = (Low + High) * .5;
		if (Mid * HalfWidth + Point.X * FMath::Tan(Mid * HalfYaw) < FMath::Abs(Point.Y)) Low = Mid;
		else High = Mid;
	}
	return FMath::Sign(Point.Y) * (Low + High) * .5;
}
}

UJTSHandScannerComponent::UJTSHandScannerComponent()
{
	SetIsReplicatedByDefault(true);
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
}

void UJTSHandScannerComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UJTSHandScannerComponent, Scan);
	DOREPLIFETIME_CONDITION(UJTSHandScannerComponent, LastScanResults, COND_OwnerOnly);
}

double UJTSHandScannerComponent::ServerTime() const
{
	const UWorld* World = GetWorld();
	if (!World) return 0.;
	const AGameStateBase* State = World->GetGameState();
	return State ? State->GetServerWorldTimeSeconds() : World->GetTimeSeconds();
}

bool UJTSHandScannerComponent::CanUseScanner() const
{
	const AJTSCharacter* Character = Cast<AJTSCharacter>(GetOwner());
	return Character && Character->CanUseCombatInput() && !Character->GetHealthComponent()->IsDead()
		&& Character->GetCharacterMovement()->IsMovingOnGround()
		&& Character->GetInventoryComponent()->GetActiveItemId() == EJTSItemId::PortableCommunicator;
}

bool UJTSHandScannerComponent::CanScan() const
{
	if (!CanUseScanner()) return false;
	const auto* View = GetOwner()->FindComponentByClass<UJTSRangedWeaponComponent>();
	return View && View->IsAiming();
}

void UJTSHandScannerComponent::RequestScan()
{
	const AJTSCharacter* Character = Cast<AJTSCharacter>(GetOwner());
	if (Character && Character->IsLocallyControlled() && CanScan() && !IsScanning())
	{
		if (const auto* View = Character->FindComponentByClass<UJTSRangedWeaponComponent>())
		{
			FVector Offset, Direction;
			View->GetViewIntent(Offset, Direction);
			ServerRequestScan(Offset, Direction);
		}
	}
}

void UJTSHandScannerComponent::ServerRequestScan_Implementation(FVector_NetQuantize10 EyeOffset, FVector_NetQuantizeNormal Direction)
{
	const double Now = ServerTime();
	if (Now < NextRequestAt || IsScanning() || !CanScan()) return;
	NextRequestAt = Now + .25;

	const auto* Character = CastChecked<AJTSCharacter>(GetOwner());
	auto* View = Character->FindComponentByClass<UJTSRangedWeaponComponent>();
	if (!View || !View->AcceptViewIntent(EyeOffset, Direction) || !UJTSDiscoveryComponent::Find(this)) return;

	CommunicatorInstance = Character->GetInventoryComponent()->GetActiveItem().InstanceId;
	Candidates.Reset();
	LastScanResults.Reset();
	Scan = {};
	Scan.StartedAt = Now;
	Scan.FinishesAt = Now + ScanSeconds;
	Scan.Aim = Direction;
	LastSampleAt = Now;
	LastSampleDirection = Direction;
	LastSampleOrigin = Character->GetPawnViewLocation();
	OnRep_Scan();
	GetOwner()->ForceNetUpdate();
}

void UJTSHandScannerComponent::ServerCancelScan_Implementation()
{
	if (IsScanning()) FinishScan(false);
}

float UJTSHandScannerComponent::GetProgress() const
{
	return IsScanning()
		? FMath::Clamp(static_cast<float>((ServerTime() - Scan.StartedAt) / (Scan.FinishesAt - Scan.StartedAt)), 0.f, 1.f)
		: 0.f;
}

float UJTSHandScannerComponent::SweepPitch(float Progress) const
{
	return FMath::Lerp(TopPitchDegrees, BottomPitchDegrees, Progress);
}

FText UJTSHandScannerComponent::GetFeedback() const
{
	if (IsScanning())
	{
		return FText::Format(LOCTEXT("Progress", "扫描中 {0}%"), FText::AsNumber(FMath::FloorToInt(GetProgress() * 100.f)));
	}
	if (Scan.FeedbackUntil <= ServerTime()) return FText::GetEmpty();
	if (Scan.bInterrupted) return LOCTEXT("Interrupted", "扫描中断");
	if (Scan.IdentifiedCount == 0 && Scan.IncompleteCount == 0) return LOCTEXT("NoTarget", "未识别到目标");
	if (Scan.IdentifiedCount == 0) return LOCTEXT("Incomplete", "未扫完整 · 对准目标后重试");
	if (Scan.IncompleteCount == 0)
	{
		return FText::Format(LOCTEXT("Discovered", "已识别 {0} 件"), FText::AsNumber(Scan.IdentifiedCount));
	}
	return FText::Format(LOCTEXT("Mixed", "已识别 {0} 件 · {1} 件未扫完整"),
		FText::AsNumber(Scan.IdentifiedCount), FText::AsNumber(Scan.IncompleteCount));
}

FVector UJTSHandScannerComponent::GetAimPoint(FVector& Camera, const FVector& Direction) const
{
	const auto* Character = CastChecked<AJTSCharacter>(GetOwner());
	const FVector Eye = Character->GetPawnViewLocation();
	FCollisionQueryParams Visibility(SCENE_QUERY_STAT(HandScanView), true, Character);
	const double EyeDepth = FMath::Max(0., FVector::DotProduct(Eye - Camera, Direction));
	FHitResult Hit;
	const FVector End = Camera + Direction * (EyeDepth + RangeCm);
	const auto ResolveHit = [](const FHitResult& Trace)
	{
		FScanTarget Target;
		// Aim at the visible body rather than its larger carry or interaction collider.
		const auto* Creature = Cast<AJTSPlanetSurfaceCreature>(Trace.GetActor());
		return Creature && ReadScanTarget(Creature, Target) ? Target.Center : FVector(Trace.ImpactPoint);
	};
	if (!GetWorld()->LineTraceSingleByChannel(Hit, Camera, End, ECC_Visibility, Visibility)) return End;
	if (Hit.Distance >= EyeDepth || EyeDepth < 30.) return ResolveHit(Hit);

	// A third-person orbit can see a wall beside or behind the character before the grip can reach it.
	Camera = Eye;
	const FVector EyeEnd = Eye + Direction * RangeCm;
	return GetWorld()->LineTraceSingleByChannel(Hit, Eye, EyeEnd, ECC_Visibility, Visibility) ? ResolveHit(Hit) : EyeEnd;
}

bool UJTSHandScannerComponent::BuildSweepFrame(FSweepFrame& Frame) const
{
	const auto* Character = CastChecked<AJTSCharacter>(GetOwner());
	const auto* View = Character->FindComponentByClass<UJTSRangedWeaponComponent>();
	if (!View || !View->GetCameraRay(Frame.Camera, Frame.CameraDirection)) return false;
	const FVector Eye = Character->GetPawnViewLocation();
	const FVector Up = Character->GetActorUpVector();
	const auto* Held = Character->FindComponentByClass<UJTSWeaponVisualComponent>();
	FTransform PhysicalEmitter;
	const bool bHasEmitter = Held && Held->GetHandScanEmitter(PhysicalEmitter, Frame.EmitterHalfWidth);
	const FVector Origin = bHasEmitter ? PhysicalEmitter.GetLocation() : Eye + Character->GetActorRightVector() * 18. - Up * 32.;

	FVector BeamDirection = Scan.Aim;
	if (Character->HasAuthority() || Character->IsLocallyControlled())
	{
		BeamDirection = (GetAimPoint(Frame.Camera, Frame.CameraDirection) - Origin).GetSafeNormal();
		// A close wall cannot point the emitter back through the player's hand.
		if (FVector::DotProduct(BeamDirection, Frame.CameraDirection) <= 0.1) BeamDirection = Frame.CameraDirection;
	}
	Frame.Beam = FTransform(FRotationMatrix::MakeFromXZ(BeamDirection, Up).ToQuat(), Origin);
	return true;
}

void UJTSHandScannerComponent::GatherCandidates(const FSweepFrame& Frame)
{
	const auto* Character = CastChecked<AJTSCharacter>(GetOwner());
	const auto* Discovery = UJTSDiscoveryComponent::Find(this);
	if (Character->IsLocallyControlled()) VisibleScanTargets.Reset();
	const auto Gather = [&](AActor* Actor)
	{
		FScanTarget Target;
		if (!IsValid(Actor) || !ReadScanTarget(Actor, Target)) return;
		const bool bCreature = Target.bCreature;
		if (bCreature ? Discovery && Discovery->Knows(Target.Sample.ItemId, Target.Sample.SpecimenId)
			: UJTSDiscoveryComponent::IsKnown(this, Target.Sample)) return;
		const FVector Local = Frame.Beam.InverseTransformPositionNoScale(Target.Center);
		const double Radius = Target.Extent.Size();
		const double Distance = Local.Size();
		if (Local.X <= -Radius || Distance > RangeCm + Radius) return;
		const double Margin = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(
			(Radius + Frame.EmitterHalfWidth) / FMath::Max(1., Distance), 0., 1.)));
		const FVector2D Angles = ScanAngles(Local);
		if (FMath::Abs(Angles.X) > HalfYawDegrees + Margin || Angles.Y > TopPitchDegrees + Margin
			|| Angles.Y < BottomPitchDegrees - Margin) return;

		if (Character->IsLocallyControlled())
		{
			FCollisionQueryParams Visibility(SCENE_QUERY_STAT(HandScanPreview), true, Character);
			Visibility.AddIgnoredActor(Actor);
			if (!GetWorld()->LineTraceTestByChannel(Frame.Camera, Target.Center, ECC_Visibility, Visibility))
			{
				VisibleScanTargets.Add(Actor);
			}
		}
		if (!Character->HasAuthority()) return;
		const FGuid Id = Target.Sample.InstanceId;
		if (Candidates.ContainsByPredicate([&](const FCandidate& Candidate)
			{ return Candidate.Target.Get() == Actor && Candidate.InstanceId == Id; })) return;

		FCandidate& Candidate = Candidates.AddDefaulted_GetRef();
		Candidate.Target = Actor;
		Candidate.InstanceId = Id;
		Candidate.LocalCenter = Actor->GetActorTransform().InverseTransformPosition(Target.Center);

		// Rigid pickups need near-full coverage. Sample the core of an animated creature since
		// its extremities move independently and a floor-hugging body has empty space around it.
		const FVector ToSample = (Target.Center - Frame.Beam.GetLocation()).GetSafeNormal();
		const FMatrix Section = FRotationMatrix::MakeFromZX(Character->GetActorUpVector(), ToSample);
		const FVector Right = Section.GetUnitAxis(EAxis::Y);
		const FVector Up = Section.GetUnitAxis(EAxis::Z);
		const double Core = bCreature ? .67 : 1.;
		const double HalfWidth = Core * ProjectedHalfExtent(Target.Visual, Target.Center, Right, Target.Extent);
		const double HalfHeight = Core * ProjectedHalfExtent(Target.Visual, Target.Center, Up, Target.Extent);
		const int32 Grid = bCreature ? 3 : SamplesPerAxis;
		for (int32 Row = 0; Row < Grid; ++Row)
		{
			for (int32 Column = 0; Column < Grid; ++Column)
			{
				const double U = 2. * (Column + .5) / Grid - 1.;
				const double V = 2. * (Row + .5) / Grid - 1.;
				const FVector Point = Target.Center + Right * (U * HalfWidth) + Up * (V * HalfHeight);
				Candidate.LocalSamples.Add(Actor->GetActorTransform().InverseTransformPosition(Point));
			}
		}
	};
	if (auto* Registry = GetWorld()->GetSubsystem<UJTSWorldPickupRegistrySubsystem>())
	{
		TArray<AJTSWorldPickupActor*> Pickups;
		Registry->GetRegisteredPickups(Pickups);
		for (auto* Pickup : Pickups) Gather(Pickup);
	}
	for (auto* Creature : TActorRange<AJTSPlanetSurfaceCreature>(GetWorld())) Gather(Creature);
	for (auto* Clinger : TActorRange<AJTSWormInfestation>(GetWorld())) Gather(Clinger);
}

void UJTSHandScannerComponent::SampleSweep(const FSweepFrame& Frame, float FromPitch, float ToPitch)
{
	for (FCandidate& Candidate : Candidates)
	{
		const AActor* Actor = Candidate.Target.Get();
		FScanTarget Target;
		if (!IsValid(Actor) || !ReadScanTarget(Actor, Target) || Target.Sample.InstanceId != Candidate.InstanceId
			|| Candidate.Covered == (1u << Candidate.LocalSamples.Num()) - 1u) continue;

		FCollisionQueryParams Visibility(SCENE_QUERY_STAT(HandScanCoverage), true, GetOwner());
		Visibility.AddIgnoredActor(Actor);
		const FTransform& ActorTransform = Actor->GetActorTransform();
		const FVector BodyMotion = Target.bCreature
			? Target.Center - ActorTransform.TransformPosition(Candidate.LocalCenter) : FVector::ZeroVector;
		for (int32 Index = 0; Index < Candidate.LocalSamples.Num(); ++Index)
		{
			const uint32 Bit = 1u << Index;
			if (Candidate.Covered & Bit) continue;
			const FVector Point = ActorTransform.TransformPosition(Candidate.LocalSamples[Index]) + BodyMotion;
			const FVector Local = Frame.Beam.InverseTransformPositionNoScale(Point);
			if (Local.X <= 0.) continue;
			const double Across = ScanRayAcross(Local, Frame.EmitterHalfWidth, FMath::DegreesToRadians(HalfYawDegrees));
			if (FMath::Abs(Across) > 1.) continue;
			const FVector Start(0., Frame.EmitterHalfWidth * Across, 0.);
			const FVector Ray = Local - Start;
			const double Pitch = ScanAngles(Ray).Y;
			if (Pitch > FromPitch + BeamPitchThickness || Pitch < ToPitch - BeamPitchThickness) continue;

			const FVector Emitter = Frame.Beam.TransformPositionNoScale(Start);
			if (Ray.SizeSquared() > FMath::Square(RangeCm)
				|| GetWorld()->LineTraceTestByChannel(Emitter, Point, ECC_Visibility, Visibility)
				|| GetWorld()->LineTraceTestByChannel(Frame.Camera, Point, ECC_Visibility, Visibility)) continue;
			Candidate.Covered |= Bit;
		}
	}
}

void UJTSHandScannerComponent::FinishScan(bool bCompleted)
{
	UJTSDiscoveryComponent* Discovery = UJTSDiscoveryComponent::Find(this);
	Scan = {};
	Scan.FeedbackUntil = ServerTime() + FeedbackSeconds;
	Scan.bInterrupted = !bCompleted;

	TSet<TPair<EJTSItemId, FName>> IdentifiedTypes;
	for (const FCandidate& Candidate : Candidates)
	{
		AActor* Actor = Candidate.Target.Get();
		FScanTarget Target;
		if (!IsValid(Actor) || !ReadScanTarget(Actor, Target) || Target.Sample.InstanceId != Candidate.InstanceId) continue;
		const bool bCreature = Target.bCreature;
		const int32 Covered = FMath::CountBits(Candidate.Covered);
		const bool bIdentified = bCompleted && Discovery && Covered >= (bCreature ? 5 : MinimumCoveredSamples);
		FJTSHandScanResult& Result = LastScanResults.AddDefaulted_GetRef();
		Result.Pickup = Cast<AJTSWorldPickupActor>(Actor);
		Result.Creature = Cast<AJTSPlanetSurfaceCreature>(Actor);
		Result.Coverage = float(Covered) / Candidate.LocalSamples.Num();
		Result.bIdentified = bIdentified;
		if (!bIdentified)
		{
			++Scan.IncompleteCount;
			continue;
		}
		IdentifiedTypes.Add({Target.Sample.ItemId, Target.Sample.SpecimenId});
		if (Result.Pickup) Result.Pickup->SetNeedsHandScan(false);
		UJTSDiscoveryComponent::StampPickup(Actor, Target.Sample, Target.Extent.GetMax() * 2., Target.Sample.SampleVisualVariant);
		Discovery->Analyze(Target.Sample);
		++Scan.IdentifiedCount;
	}

	for (const FJTSHandScanResult& Result : LastScanResults)
	{
		if (Result.bIdentified || !IsValid(Result.Pickup)) continue;
		const FJTSItemInstance Item = Result.Pickup->GetItemInstance();
		if (!Item.IsBiologicalCorpse() && IdentifiedTypes.Contains({Item.ItemId, Item.SpecimenId})) Result.Pickup->SetNeedsHandScan(true);
	}

	Candidates.Reset();
	OnRep_Scan();
	GetOwner()->ForceNetUpdate();
}

void UJTSHandScannerComponent::OnRep_Scan()
{
	SetComponentTickEnabled(IsScanning());
	if (!IsScanning())
	{
		bSentLocalCancel = false;
		NextGatherAt = 0.;
		VisibleScanTargets.Reset();
		if (Projection) Projection->ClearAllMeshSections();
	}
}

void UJTSHandScannerComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
	Super::TickComponent(DeltaTime, TickType, TickFunction);
	const auto* Character = CastChecked<AJTSCharacter>(GetOwner());
	const bool bControlsScanner = Character->HasAuthority() || Character->IsLocallyControlled();
	if ((bControlsScanner && !CanScan()) || (Character->HasAuthority()
		&& Character->GetInventoryComponent()->GetActiveItem().InstanceId != CommunicatorInstance))
	{
		if (Character->HasAuthority()) FinishScan(false);
		else if (Character->IsLocallyControlled() && !bSentLocalCancel)
		{
			bSentLocalCancel = true;
			if (Projection) Projection->ClearAllMeshSections();
			ServerCancelScan();
		}
		return;
	}
	const double Now = ServerTime();
	FSweepFrame Frame;
	if (!BuildSweepFrame(Frame))
	{
		if (Character->HasAuthority() && Now >= Scan.FinishesAt) FinishScan(false);
		return;
	}
	if (Now >= NextGatherAt && bControlsScanner)
	{
		GatherCandidates(Frame);
		NextGatherAt = Now + GatherInterval;
	}

	if (Character->HasAuthority())
	{
		const FVector BeamDirection = Frame.Beam.GetUnitAxis(EAxis::X);
		Scan.Aim = BeamDirection;
		double FromTime = LastSampleAt;
		const FVector Origin = Frame.Beam.GetLocation();
		if (Now - LastSampleAt > .05 &&
			(FVector::DotProduct(BeamDirection, LastSampleDirection) < .999 || FVector::DistSquared(Origin, LastSampleOrigin) > 25.))
		{
			// Do not award an unobserved pitch interval after a hitch and a change in aim.
			FromTime = Now - .05;
		}
		const float FromProgress = FMath::Clamp(float((FromTime - Scan.StartedAt) / ScanSeconds), 0.f, 1.f);
		SampleSweep(Frame, SweepPitch(FromProgress), SweepPitch(GetProgress()));
		LastSampleAt = Now;
		LastSampleDirection = BeamDirection;
		LastSampleOrigin = Origin;
		if (Now >= Scan.FinishesAt)
		{
			FinishScan(true);
			return;
		}
	}
	if (GetNetMode() != NM_DedicatedServer) UpdateProjection(Frame);
}

void UJTSHandScannerComponent::UpdateProjection(const FSweepFrame& Frame)
{
	if (Frame.EmitterHalfWidth <= 0.f)
	{
		if (Projection) Projection->ClearAllMeshSections();
		return;
	}
	const auto* Definition = UJTSItemDefinitionLibrary::GetItemDefinition(this, EJTSItemId::PortableCommunicator);
	if (!Definition || !Definition->HandScanProjectionMaterial) return;
	if (!Projection)
	{
		Projection = NewObject<UProceduralMeshComponent>(GetOwner());
		Projection->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Projection->SetCastShadow(false);
		Projection->RegisterComponent();
		Projection->SetMaterial(0, Definition->HandScanProjectionMaterial);
	}

	const FVector Origin = Frame.Beam.GetLocation();
	Projection->SetWorldLocation(Origin);
	const FVector Up = Frame.Beam.GetUnitAxis(EAxis::Z);
	const float Progress = GetProgress();
	const float Envelope = FMath::Min(1.f, FMath::Min(Progress * 18.f, (1.f - Progress) * 18.f));
	const float Pitch = SweepPitch(Progress);
	TArray<FVector> Vertices;
	TArray<int32> Triangles;
	TArray<FVector2D> UVs;
	TArray<FLinearColor> Colors;
	const auto Quad = [&](const FVector& A, const FVector& B, const FVector& C, const FVector& D, float Alpha)
	{
		const int32 First = Vertices.Num();
		Vertices.Append({A, B, C, D});
		Triangles.Append({First, First + 1, First + 2, First + 2, First + 1, First + 3});
		UVs.Append({{0, 0}, {1, 0}, {0, 1}, {1, 1}});
		for (int32 Index = 0; Index < 4; ++Index)
		{
			Colors.Emplace(.06f, .52f, .60f, Alpha * Envelope);
		}
	};
	const auto Line = [&](const FVector& A, const FVector& B, const FVector& Width, float Alpha)
	{
		Quad(A - Width, A + Width, B - Width, B + Width, Alpha);
	};

	constexpr int32 RayCount = 19;
	FCollisionQueryParams Visibility(SCENE_QUERY_STAT(HandScanProjection), true, GetOwner());
	FVector PreviousStart = FVector::ZeroVector;
	FVector PreviousEnd = FVector::ZeroVector;
	double PreviousDepth = 0.;
	for (int32 Ray = 0; Ray < RayCount; ++Ray)
	{
		const float Across = 2.f * Ray / (RayCount - 1) - 1.f;
		const FVector Start = Frame.Beam.GetUnitAxis(EAxis::Y) * (Frame.EmitterHalfWidth * Across);
		const FVector Direction = Frame.Beam.TransformVectorNoScale(FRotator(Pitch, Across * HalfYawDegrees, 0.f).Vector());
		const FVector FarEnd = Start + Direction * RangeCm;
		FHitResult Hit;
		const bool bBlocked = GetWorld()->LineTraceSingleByChannel(Hit, Origin + Start, Origin + FarEnd, ECC_Visibility, Visibility);
		const FVector End = bBlocked ? Hit.ImpactPoint + Hit.ImpactNormal * .7 - Origin : FarEnd;
		const double Depth = bBlocked ? Hit.Distance : RangeCm;
		Line(Start, End, Up * .22, .22f);
		Line(Start, End, Frame.Beam.GetUnitAxis(EAxis::Y) * .14, .16f);
		if (Ray > 0 && FMath::Abs(PreviousDepth - Depth) < 32.)
		{
			Quad(PreviousStart, Start, PreviousEnd, End, .027f);
			Line(PreviousEnd, End, Up * .30, .36f);
		}
		PreviousStart = Start;
		PreviousEnd = End;
		PreviousDepth = Depth;
	}
	Projection->CreateMeshSection_LinearColor(0, Vertices, Triangles, {}, UVs, Colors, {}, false);
}

void UJTSHandScannerComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (Projection) Projection->DestroyComponent();
	Super::EndPlay(EndPlayReason);
}

#undef LOCTEXT_NAMESPACE
