#include "space/Components/JTSHandScannerComponent.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameStateBase.h"
#include "Math/RotationMatrix.h"
#include "Net/UnrealNetwork.h"
#include "ProceduralMeshComponent.h"
#include "space/Components/JTSCorpseMeshComponent.h"
#include "space/Components/JTSDiscoveryComponent.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Components/JTSRangedWeaponComponent.h"
#include "space/Components/JTSWeaponVisualComponent.h"
#include "space/Items/JTSItemDefinition.h"
#include "space/Items/JTSItemDefinitionLibrary.h"
#include "space/Items/JTSWorldPickupActor.h"
#include "space/Player/JTSCharacter.h"
#include "space/Systems/JTSWorldPickupRegistrySubsystem.h"
#include "space/World/JTSSurfacePlacementBounds.h"

#define LOCTEXT_NAMESPACE "JTSHandScanner"

namespace
{
constexpr double FeedbackSeconds = 1.8;
constexpr double GatherInterval = .08;
constexpr float AimConvergenceCm = 180.f;
constexpr float BeamPitchThickness = .3f;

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

bool UJTSHandScannerComponent::CanScan() const
{
	const AJTSCharacter* Character = Cast<AJTSCharacter>(GetOwner());
	return Character && Character->CanUseCombatInput() && !Character->GetHealthComponent()->IsDead()
		&& Character->GetCharacterMovement()->IsMovingOnGround()
		&& Character->GetInventoryComponent()->GetActiveItemId() == EJTSItemId::PortableCommunicator;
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
	if (Scan.IdentifiedCount == 0) return LOCTEXT("Incomplete", "未扫完整");
	if (Scan.IncompleteCount == 0)
	{
		return FText::Format(LOCTEXT("Discovered", "已识别 {0} 件"), FText::AsNumber(Scan.IdentifiedCount));
	}
	return FText::Format(LOCTEXT("Mixed", "已识别 {0} 件 · {1} 件未扫完整"),
		FText::AsNumber(Scan.IdentifiedCount), FText::AsNumber(Scan.IncompleteCount));
}

bool UJTSHandScannerComponent::BuildSweepFrame(FSweepFrame& Frame) const
{
	const auto* Character = CastChecked<AJTSCharacter>(GetOwner());
	const auto* View = Character->FindComponentByClass<UJTSRangedWeaponComponent>();
	if (!View || !View->GetCameraRay(Frame.Camera, Frame.CameraDirection)) return false;

	const FVector Eye = Character->GetPawnViewLocation();
	const FVector Up = Character->GetActorUpVector();
	FCollisionQueryParams Visibility(SCENE_QUERY_STAT(HandScanView), true, Character);
	if (!Character->HasAuthority() && !Character->IsLocallyControlled())
	{
		Frame.CameraDirection = Scan.Aim;
	}
	else if (GetWorld()->LineTraceTestByChannel(Eye, Frame.Camera, ECC_Visibility, Visibility))
	{
		Frame.Camera = Eye;
	}

	FTransform PhysicalEmitter;
	const auto* Held = Character->FindComponentByClass<UJTSWeaponVisualComponent>();
	const bool bHasEmitter = Held && Held->GetHandScanEmitter(PhysicalEmitter, Frame.EmitterHalfWidth);
	const FVector Origin = bHasEmitter ? PhysicalEmitter.GetLocation()
		: Eye + Character->GetActorRightVector() * 18. - Up * 32.;
	const double EyeDepth = FMath::Max(0., FVector::DotProduct(Eye - Frame.Camera, Frame.CameraDirection));
	const FVector AimPoint = Frame.Camera + Frame.CameraDirection * (EyeDepth + AimConvergenceCm);
	const FQuat Rotation = FRotationMatrix::MakeFromXZ((AimPoint - Origin).GetSafeNormal(), Up).ToQuat();
	Frame.Beam = FTransform(Rotation, Origin);
	Frame.EmitterRow = bHasEmitter ? PhysicalEmitter.GetUnitAxis(EAxis::Y) : Frame.Beam.GetUnitAxis(EAxis::Y);
	return true;
}

void UJTSHandScannerComponent::FindNearbyPickups(const FSweepFrame& Frame, TArray<AJTSWorldPickupActor*>& OutPickups) const
{
	auto* Registry = GetWorld()->GetSubsystem<UJTSWorldPickupRegistrySubsystem>();
	if (!Registry) return;
	Registry->GetRegisteredPickups(OutPickups);
	OutPickups.RemoveAllSwap([&](const AJTSWorldPickupActor* Pickup)
	{
		if (!IsValid(Pickup) || !Pickup->IsAvailableForAnalysis()
			|| UJTSDiscoveryComponent::IsKnown(this, Pickup->GetItemInstance())) return true;

		const FVector Local = Frame.Beam.InverseTransformPositionNoScale(Pickup->GetInteractionTargetWorldLocation());
		const double Radius = Pickup->GetVisualBoundsExtent().Size();
		const double Distance = Local.Size();
		if (Local.X < -Radius || Distance > RangeCm + Radius) return true;
		const double Margin = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Radius / FMath::Max(1., Distance), 0., 1.)));
		const FVector2D Angles = ScanAngles(Local);
		return FMath::Abs(Angles.X) > HalfYawDegrees + Margin || Angles.Y > TopPitchDegrees + Margin
			|| Angles.Y < BottomPitchDegrees - Margin;
	}, EAllowShrinking::No);
}

void UJTSHandScannerComponent::GatherCandidates(const FSweepFrame& Frame)
{
	TArray<AJTSWorldPickupActor*> Pickups;
	FindNearbyPickups(Frame, Pickups);
	const auto* Character = CastChecked<AJTSCharacter>(GetOwner());
	if (Character->IsLocallyControlled()) VisibleScanPickups.Reset();
	for (AJTSWorldPickupActor* Pickup : Pickups)
	{
		const FVector Center = Pickup->GetInteractionTargetWorldLocation();
		if (Character->IsLocallyControlled())
		{
			FCollisionQueryParams Visibility(SCENE_QUERY_STAT(HandScanPreview), true, Character);
			Visibility.AddIgnoredActor(Pickup);
			if (!GetWorld()->LineTraceTestByChannel(Frame.Camera, Center, ECC_Visibility, Visibility))
			{
				VisibleScanPickups.Add(Pickup);
			}
		}
		if (!Character->HasAuthority()) continue;
		const FGuid Id = Pickup->GetItemInstance().InstanceId;
		if (Candidates.ContainsByPredicate([&](const FCandidate& Candidate)
			{ return Candidate.Pickup.Get() == Pickup && Candidate.InstanceId == Id; })) continue;

		FCandidate& Candidate = Candidates.AddDefaulted_GetRef();
		Candidate.Pickup = Pickup;
		Candidate.InstanceId = Id;

		// Keep an even five-by-five grid across the visible bounds. Attach its points to the
		// pickup so translating or rotating a sample mid-sweep cannot award the same point twice.
		const FVector ToSample = (Center - Frame.Beam.GetLocation()).GetSafeNormal();
		const FMatrix Section = FRotationMatrix::MakeFromZX(Character->GetActorUpVector(), ToSample);
		const FVector Right = Section.GetUnitAxis(EAxis::Y);
		const FVector Up = Section.GetUnitAxis(EAxis::Z);
		const UPrimitiveComponent* Visual = Pickup->FindComponentByClass<UStaticMeshComponent>();
		if (const auto* Corpse = Pickup->FindComponentByClass<UJTSCorpseMeshComponent>(); Corpse && Corpse->IsVisible())
		{
			Visual = Corpse;
		}
		const FVector Extent = Pickup->GetVisualBoundsExtent();
		const double HalfWidth = ProjectedHalfExtent(Visual, Center, Right, Extent);
		const double HalfHeight = ProjectedHalfExtent(Visual, Center, Up, Extent);
		for (int32 Row = 0; Row < SamplesPerAxis; ++Row)
		{
			for (int32 Column = 0; Column < SamplesPerAxis; ++Column)
			{
				const double U = 2. * (Column + .5) / SamplesPerAxis - 1.;
				const double V = 2. * (Row + .5) / SamplesPerAxis - 1.;
				const FVector Point = Center + Right * (U * HalfWidth) + Up * (V * HalfHeight);
				Candidate.LocalSamples.Add(Pickup->GetActorTransform().InverseTransformPosition(Point));
			}
		}
	}
}

void UJTSHandScannerComponent::SampleSweep(const FSweepFrame& Frame, float FromPitch, float ToPitch)
{
	const FVector Origin = Frame.Beam.GetLocation();
	for (FCandidate& Candidate : Candidates)
	{
		const AJTSWorldPickupActor* Pickup = Candidate.Pickup.Get();
		if (!IsValid(Pickup) || !Pickup->IsAvailableForAnalysis() || Pickup->GetItemInstance().InstanceId != Candidate.InstanceId
			|| Candidate.Covered == (1u << SampleCount) - 1u) continue;

		FCollisionQueryParams Visibility(SCENE_QUERY_STAT(HandScanCoverage), true, GetOwner());
		Visibility.AddIgnoredActor(Pickup);
		for (int32 Index = 0; Index < Candidate.LocalSamples.Num(); ++Index)
		{
			const uint32 Bit = 1u << Index;
			if (Candidate.Covered & Bit) continue;
			const FVector Point = Pickup->GetActorTransform().TransformPosition(Candidate.LocalSamples[Index]);
			const FVector Local = Frame.Beam.InverseTransformPositionNoScale(Point);
			const FVector2D Angles = ScanAngles(Local);
			if (Local.X <= 0. || FMath::Abs(Angles.X) > HalfYawDegrees
				|| Angles.Y > FromPitch + BeamPitchThickness || Angles.Y < ToPitch - BeamPitchThickness) continue;

			const FVector Emitter = Origin + Frame.EmitterRow * (Frame.EmitterHalfWidth * Angles.X / HalfYawDegrees);
			if (FVector::DistSquared(Emitter, Point) > FMath::Square(RangeCm)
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

	TSet<TPair<EJTSItemId, FName>> IdentifiedTypes;
	for (const FCandidate& Candidate : Candidates)
	{
		AJTSWorldPickupActor* Pickup = Candidate.Pickup.Get();
		if (!IsValid(Pickup) || !Pickup->IsAvailableForAnalysis()) continue;
		const FJTSItemInstance Item = Pickup->GetItemInstance();
		if (Item.InstanceId != Candidate.InstanceId) continue;
		const int32 Covered = FMath::CountBits(Candidate.Covered);
		const bool bIdentified = bCompleted && Discovery && Covered >= MinimumCoveredSamples;
		FJTSHandScanResult& Result = LastScanResults.AddDefaulted_GetRef();
		Result.Pickup = Pickup;
		Result.Coverage = float(Covered) / SampleCount;
		Result.bIdentified = bIdentified;
		if (bIdentified) IdentifiedTypes.Add({Item.ItemId, Item.SpecimenId});
	}

	for (const FJTSHandScanResult& Result : LastScanResults)
	{
		AJTSWorldPickupActor* Pickup = Result.Pickup;
		FJTSItemInstance Item = Pickup->GetItemInstance();
		if (Result.bIdentified)
		{
			Pickup->SetNeedsHandScan(false);
			UJTSDiscoveryComponent::StampPickup(Pickup, Item, Pickup->GetVisualBoundsExtent().GetMax() * 2., Item.SampleVisualVariant);
			Discovery->Analyze(Item);
			++Scan.IdentifiedCount;
		}
		else
		{
			// Knowledge is shared by type. An incomplete sample of the same type keeps
			// its own unknown label until a later sweep covers it.
			if (IdentifiedTypes.Contains({Item.ItemId, Item.SpecimenId})) Pickup->SetNeedsHandScan(true);
			++Scan.IncompleteCount;
		}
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
		VisibleScanPickups.Reset();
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
		Scan.Aim = Frame.CameraDirection;
		double FromTime = LastSampleAt;
		const FVector Origin = Frame.Beam.GetLocation();
		if (Now - LastSampleAt > .05 &&
			(FVector::DotProduct(Frame.CameraDirection, LastSampleDirection) < .999 || FVector::DistSquared(Origin, LastSampleOrigin) > 25.))
		{
			// Do not award an unobserved pitch interval after a hitch and a change in aim.
			FromTime = Now - .05;
		}
		const float FromProgress = FMath::Clamp(float((FromTime - Scan.StartedAt) / ScanSeconds), 0.f, 1.f);
		SampleSweep(Frame, SweepPitch(FromProgress), SweepPitch(GetProgress()));
		LastSampleAt = Now;
		LastSampleDirection = Frame.CameraDirection;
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
		const FVector Start = Frame.EmitterRow * (Frame.EmitterHalfWidth * Across);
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
