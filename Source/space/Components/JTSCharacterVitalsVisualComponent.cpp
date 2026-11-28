#include "space/Components/JTSCharacterVitalsVisualComponent.h"

#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"
#include "space/Components/JTSCharacterVitalsComponent.h"
#include "space/Player/JTSCharacter.h"

UJTSCharacterVitalsVisualComponent::UJTSCharacterVitalsVisualComponent()
{
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	SegmentMesh = Cylinder.Object;
}

void UJTSCharacterVitalsVisualComponent::BeginPlay()
{
	Super::BeginPlay();
	if (GetNetMode() == NM_DedicatedServer) return;
	auto* Character = CastChecked<AJTSCharacter>(GetOwner());
	BuildStrip(SatietySegments, FLinearColor(0.74f, 0.25f, 0.065f));
	BuildStrip(HydrationSegments, FLinearColor(0.075f, 0.47f, 0.78f));
	Character->GetVitalsComponent()->OnVitalsChanged.AddUObject(this, &ThisClass::ApplyFill);
	RefreshAttachment();
}

void UJTSCharacterVitalsVisualComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	CastChecked<AJTSCharacter>(GetOwner())->GetVitalsComponent()->OnVitalsChanged.RemoveAll(this);
	Super::EndPlay(Reason);
}

void UJTSCharacterVitalsVisualComponent::BuildStrip(TArray<TObjectPtr<UStaticMeshComponent>>& Segments, const FLinearColor& Color)
{
	UMaterialInterface* BaseMaterial = StripMaterial ? StripMaterial.Get() : UMaterial::GetDefaultMaterial(MD_Surface);
	auto* Material = UMaterialInstanceDynamic::Create(BaseMaterial, this);
	if (Material) Material->SetVectorParameterValue(TEXT("EmissiveColor"), Color);

	for (int32 Index = 0; Index < SegmentsPerStrip; ++Index)
	{
		auto* Segment = NewObject<UStaticMeshComponent>(GetOwner());
		GetOwner()->AddInstanceComponent(Segment);
		Segment->SetupAttachment(CastChecked<AJTSCharacter>(GetOwner())->GetCapsuleComponent());
		Segment->SetMobility(EComponentMobility::Movable);
		Segment->SetStaticMesh(SegmentMesh);
		if (Material) Segment->SetMaterial(0, Material);
		Segment->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Segment->SetGenerateOverlapEvents(false);
		Segment->SetCanEverAffectNavigation(false);
		Segment->SetCastShadow(false);
		Segment->SetAffectDynamicIndirectLighting(false);
		Segment->SetAffectDistanceFieldLighting(false);
		Segment->SetVisibleInRayTracing(false);
		Segment->SetEmissiveLightSource(false);
		Segment->SetVisibility(false);
		Segment->RegisterComponent();
		Segments.Add(Segment);
	}
}

void UJTSCharacterVitalsVisualComponent::RefreshAttachment()
{
	LayoutStrip(SatietySegments, true);
	LayoutStrip(HydrationSegments, false);
	RefreshVisibility();
}

void UJTSCharacterVitalsVisualComponent::LayoutStrip(const TArray<TObjectPtr<UStaticMeshComponent>>& Segments, bool bSatiety)
{
	if (Segments.IsEmpty()) return;
	auto* Character = CastChecked<AJTSCharacter>(GetOwner());
	auto* Mesh = Character->GetMesh();
	auto* Capsule = Character->GetCapsuleComponent();
	USceneComponent* Parent = Capsule;
	FName Bone;
	FTransform BoneReference = FTransform::Identity;
	const float Radius = Capsule->GetUnscaledCapsuleRadius();
	const float HalfHeight = Capsule->GetUnscaledCapsuleHalfHeight();
	const float Side = bSatiety ? -1.0f : 1.0f;
	FVector Waist(-Radius * 0.92f, Side * Radius * 0.32f, 0.0f);
	FVector Shoulder(-Radius * 0.78f, Side * Radius * 0.64f, HalfHeight * 0.51f);
	FVector Back = -FVector::ForwardVector;
	if (const auto* Asset = Mesh->GetSkeletalMeshAsset())
	{
		const FReferenceSkeleton& Skeleton = Asset->GetRefSkeleton();
		Bone = TEXT("Torso");
		int32 BoneIndex = Skeleton.FindBoneIndex(Bone);
		if (BoneIndex == INDEX_NONE)
		{
			Bone = TEXT("Chest");
			BoneIndex = Skeleton.FindBoneIndex(Bone);
		}
		if (BoneIndex != INDEX_NONE)
		{
			Parent = Mesh;
			Back = Mesh->GetRelativeTransform().InverseTransformVectorNoScale(Back);
			BoneReference = Skeleton.GetBoneAbsoluteTransform(BoneIndex);
			if (Asset == BackLayoutMesh)
			{
				Waist = LeftWaist;
				Shoulder = LeftShoulder;
				if (!bSatiety)
				{
					Waist.X *= -1.0f;
					Shoulder.X *= -1.0f;
				}
			}
			else
			{
				const FTransform MeshToCapsule = Mesh->GetRelativeTransform();
				Waist = MeshToCapsule.InverseTransformPosition(FVector(-Radius * 0.58f, Side * Radius * 0.27f, 0.0f));
				Shoulder = MeshToCapsule.InverseTransformPosition(FVector(-Radius * 0.58f, Side * Radius * 0.51f, HalfHeight * 0.51f));
			}
		}
		else Bone = NAME_None;
	}

	const FVector Path = Shoulder - Waist;
	// Bow away from the upper back between the authored waist and shoulder endpoints.
	const FVector Bow = FVector::VectorPlaneProject(Back, Path.GetSafeNormal()).GetSafeNormal() * Path.Size() * 0.065;
	for (int32 Index = 0; Index < Segments.Num(); ++Index)
	{
		const double T = (Index + 0.5) / SegmentsPerStrip;
		const FVector Position = FMath::Lerp(Waist, Shoulder, T) + Bow * (4.0 * T * (1.0 - T));
		const FVector Tangent = Path + Bow * (4.0 * (1.0 - 2.0 * T));
		const FQuat Rotation = FQuat::FindBetweenNormals(FVector::UpVector, Tangent.GetSafeNormal());
		const double SegmentLength = Tangent.Size() / SegmentsPerStrip;
		const double Width = FMath::Lerp(2.0, 3.0, T);
		const FTransform Pose(Rotation, Position, FVector(Width, 1.5, SegmentLength * 1.18) / 100.0);
		Segments[Index]->AttachToComponent(Parent, FAttachmentTransformRules::KeepRelativeTransform, Bone);
		Segments[Index]->SetRelativeTransform(Pose.GetRelativeTransform(BoneReference));
	}
}

void UJTSCharacterVitalsVisualComponent::RefreshVisibility()
{
	const auto* Vitals = CastChecked<AJTSCharacter>(GetOwner())->GetVitalsComponent();
	ApplyFill(Vitals->GetSatiety(), Vitals->GetHydration());
}

void UJTSCharacterVitalsVisualComponent::ApplyFill(float Satiety, float Hydration)
{
	const auto* Character = CastChecked<AJTSCharacter>(GetOwner());
	const bool bOwnerNoSee = Character->GetMesh()->bOwnerNoSee;
	const bool bShow = !Character->IsBoarded() && Character->GetMesh()->IsVisible();
	const auto ApplyStrip = [bShow, bOwnerNoSee](const TArray<TObjectPtr<UStaticMeshComponent>>& Segments, float Value)
	{
		const int32 LitCount = FMath::CeilToInt(Value * SegmentsPerStrip / 100.0f);
		for (int32 Index = 0; Index < Segments.Num(); ++Index)
		{
			if (Segments[Index]->bOwnerNoSee != bOwnerNoSee) Segments[Index]->SetOwnerNoSee(bOwnerNoSee);
			Segments[Index]->SetVisibility(bShow && Index < LitCount);
		}
	};
	ApplyStrip(SatietySegments, Satiety);
	ApplyStrip(HydrationSegments, Hydration);
}

const UStaticMeshComponent* UJTSCharacterVitalsVisualComponent::GetSegment(bool bSatiety, int32 IndexFromWaist) const
{
	const auto& Segments = bSatiety ? SatietySegments : HydrationSegments;
	return Segments.IsValidIndex(IndexFromWaist) ? Segments[IndexFromWaist].Get() : nullptr;
}
