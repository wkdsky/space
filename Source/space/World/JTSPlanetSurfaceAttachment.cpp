#include "space/World/JTSPlanetSurfaceAttachment.h"
#include "space/World/JTSPlanetEcologyHabitat.h"
#include "space/Components/JTSDiscoveryComponent.h"
#include "space/Items/JTSItemDefinitionLibrary.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/BoxComponent.h"
#include "GameFramework/Pawn.h"
#include "Engine/StaticMesh.h"
#include "KismetProceduralMeshLibrary.h"
#include "ProceduralMeshComponent.h"
#include "Net/UnrealNetwork.h"
#include "space/World/JTSPlanetAnchor.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Components/JTSPlanetSurfaceCutComponent.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Items/JTSItemDefinition.h"
#include "space/Player/JTSCharacter.h"

namespace
{
	// Smooth the projected surface across coincident vertices, but accumulate texture
	// directions per render vertex so UV seams and mirrored islands remain separate.
	void BuildPatchTangents(const TArray<FVector>& Points, const TArray<int32>& Indices,
		const TArray<FVector2D>& UVs, TArray<FVector>& Normals, TArray<FProcMeshTangent>& Tangents)
	{
		if (UVs.Num() != Points.Num())
		{
			UKismetProceduralMeshLibrary::CalculateTangentsForMesh(Points, Indices, UVs, Normals, Tangents);
			return;
		}

		TMap<FVector, int32> Shared;
		Shared.Reserve(Points.Num());
		TArray<int32> Group;
		Group.Reserve(Points.Num());
		for (int32 I = 0; I < Points.Num(); ++I)
			Group.Add(Shared.FindOrAdd(Points[I], I));

		struct FBasis { FVector U, V, Normal; };
		TArray<FBasis> Sum;
		Sum.AddZeroed(Points.Num());
		for (int32 I = 0; I + 2 < Indices.Num(); I += 3)
		{
			const int32 A = Indices[I], B = Indices[I+1], C = Indices[I+2];
			const FVector AB = Points[B] - Points[A], AC = Points[C] - Points[A];
			const FVector Normal = (AC ^ AB).GetSafeNormal();
			const FVector2D S = UVs[B] - UVs[A], T = UVs[C] - UVs[A];
			const double Sign = (S.X * T.Y < S.Y * T.X) ? -1.0 : 1.0;
			const FVector U = (AB * T.Y - AC * S.Y).GetSafeNormal() * Sign;
			const FVector V = (AC * S.X - AB * T.X).GetSafeNormal() * Sign;
			for (int32 Corner : {A, B, C})
			{
				Sum[Group[Corner]].Normal += Normal;
				Sum[Corner].U += U;
				Sum[Corner].V += V;
			}
		}
		for (int32 I = 0; I < Points.Num(); ++I)
		{
			const FVector N = Sum[Group[I]].Normal.GetSafeNormal();
			if (N.IsNearlyZero()) continue;
			Normals[I] = N;
			const FVector U = FVector::VectorPlaneProject(Sum[I].U, N).GetSafeNormal();
			if (!U.IsNearlyZero()) Tangents[I] = FProcMeshTangent(U, ((N ^ U) | Sum[I].V) < 0.0);
		}
	}
}

AJTSPlanetSurfaceAttachment::AJTSPlanetSurfaceAttachment()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	SetReplicateMovement(true);
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("AttachmentRoot")));
	SolidMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SolidAttachment"));
	SolidMesh->SetupAttachment(GetRootComponent());
	SolidMesh->SetCollisionProfileName(TEXT("NoCollision"));
	SolidMesh->SetCanEverAffectNavigation(false);
	SurfacePatch = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("ConformingAttachment"));
	SurfacePatch->SetupAttachment(GetRootComponent());
	SurfacePatch->SetCollisionProfileName(TEXT("NoCollision"));
	SurfacePatch->SetCanEverAffectNavigation(false);
	Health = CreateDefaultSubobject<UJTSHealthComponent>(TEXT("Health"));
	DamageTarget = CreateDefaultSubobject<UBoxComponent>(TEXT("DamageTarget"));
	DamageTarget->SetupAttachment(GetRootComponent());
	DamageTarget->SetCollisionObjectType(ECC_WorldDynamic);
	DamageTarget->SetCollisionResponseToAllChannels(ECR_Ignore);
	DamageTarget->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	DamageTarget->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	DamageTarget->SetGenerateOverlapEvents(false);
	DamageTarget->SetCanEverAffectNavigation(false);
}
void AJTSPlanetSurfaceAttachment::Initialize(UStaticMesh* Mesh, AJTSPlanetAnchor* Planet,
	const FTransform& Transform, bool bConform, bool bCastShadow, float SurfaceOffset, bool bDestructible, UStaticMesh* CutVolume,
	UJTSItemDefinition* ResourceItem, int32 ResourceUnits)
{
	if (!HasAuthority()) return;
	Appearance.Mesh = Mesh; Appearance.Planet = Planet; Appearance.Transform = Transform;
	Appearance.bConform = bConform; Appearance.bCastShadow = bCastShadow; Appearance.SurfaceOffset = SurfaceOffset;
	Appearance.bDestructible = bDestructible;
	Appearance.CutVolume = CutVolume;
	Appearance.ResourceItem = ResourceItem;
	Appearance.ResourceUnits = FMath::Max(1, ResourceUnits);
	bAlwaysRelevant = CutVolume != nullptr;
	SetOwner(Planet); Tags.AddUnique(TEXT("PlanetSurfaceContent")); ApplyAppearance();
}
void AJTSPlanetSurfaceAttachment::BeginPlay()
{
	Super::BeginPlay();
	GetRootComponent()->TransformUpdated.AddUObject(this, &ThisClass::OnAttachmentTransformUpdated);
	if (HasAuthority()) Health->OnDeath.AddDynamic(this, &ThisClass::OnAttachmentDepleted);
	ApplyAppearance();
}
void AJTSPlanetSurfaceAttachment::EndPlay(const EEndPlayReason::Type Reason)
{
	if (IsValid(Appearance.Planet) && Appearance.Planet->SurfaceCuts)
	{
		Appearance.Planet->SurfaceCuts->OnCutsRebuilt.RemoveAll(this);
		Appearance.Planet->SurfaceCuts->RemoveCut(this);
	}
	Super::EndPlay(Reason);
}
bool AJTSPlanetSurfaceAttachment::IsRefugeUsable() const
{
	return !Health->IsDead() && (!Appearance.CutVolume || (IsValid(Appearance.Planet) && Appearance.Planet->SurfaceCuts->IsCutApplied(this)));
}
void AJTSPlanetSurfaceAttachment::UpdateCutVisibility()
{
	const bool bUsable = IsRefugeUsable();
	SolidMesh->SetVisibility(bUsable && !Appearance.bConform);
	SurfacePatch->SetVisibility(bUsable && Appearance.bConform);
	DamageTarget->SetCollisionEnabled(bUsable && (Appearance.bDestructible || Appearance.ResourceItem) ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
}
void AJTSPlanetSurfaceAttachment::OnAttachmentTransformUpdated(USceneComponent* Component, EUpdateTransformFlags Flags, ETeleportType Teleport)
{
	if (!bApplyingAppearance && Appearance.CutVolume && IsValid(Appearance.Planet))
	{
		Appearance.Transform = GetActorTransform();
		ApplyAppearance();
	}
}
void AJTSPlanetSurfaceAttachment::ApplyAppearance()
{
	if (!Appearance.Mesh || !Appearance.Planet) return;
	TGuardValue<bool> Applying(bApplyingAppearance, true);
	SetActorTransform(Appearance.Transform);
	SolidMesh->SetCastShadow(Appearance.bCastShadow); SurfacePatch->SetCastShadow(Appearance.bCastShadow);
	SolidMesh->SetStaticMesh(Appearance.Mesh);
	SolidMesh->SetVisibility(!Appearance.bConform); SurfacePatch->SetVisibility(Appearance.bConform);
	SurfacePatch->ClearAllMeshSections();
	SetCanBeDamaged(Appearance.bDestructible);
	const FBoxSphereBounds Bounds = Appearance.Mesh->GetBounds();
	DamageTarget->SetRelativeLocation(Bounds.Origin);
	DamageTarget->SetBoxExtent(Bounds.BoxExtent.ComponentMax(FVector(10)));
	DamageTarget->SetCollisionEnabled(Appearance.bDestructible ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
	if (Appearance.CutVolume)
	{
		Appearance.Planet->SurfaceCuts->OnCutsRebuilt.RemoveAll(this);
		Appearance.Planet->SurfaceCuts->OnCutsRebuilt.AddUObject(this, &ThisClass::UpdateCutVisibility);
		Appearance.Planet->SurfaceCuts->RegisterCut(this, Appearance.CutVolume, GetActorTransform());
	}
	UpdateCutVisibility();
	if (!Appearance.bConform || GetNetMode() == NM_DedicatedServer) return;
	FJTSPlanetSurfaceHit Anchor; double Lift = 0;
	if (Appearance.CutVolume && Appearance.Planet->SurfaceCuts->ProjectOriginalSurface(GetActorLocation(), Anchor))
		Lift = FVector::DotProduct(GetActorLocation() - Anchor.ImpactPoint, Anchor.ImpactNormal);
	// Project a private patch copy. Neither the reusable source asset nor the planet is modified.
	const FTransform Pose = GetActorTransform();
	struct FSupport { FVector Point, Normal; };
	TMap<FVector2D, FSupport> Supports;
	for (int32 Section = 0; Section < Appearance.Mesh->GetNumSections(0); ++Section)
	{
		TArray<FVector> Vertices, Normals; TArray<int32> Triangles;
		TArray<FVector2D> UVs; TArray<FProcMeshTangent> Tangents;
		UKismetProceduralMeshLibrary::GetSectionFromStaticMesh(Appearance.Mesh, 0, Section, Vertices, Triangles, Normals, UVs, Tangents);
		bool bValid = !Vertices.IsEmpty();
		for (int32 I = 0; I < Vertices.Num(); ++I)
		{
			// UV splits, stacked layers and material sections often have the same footprint.
			const FVector2D XY(Vertices[I].X, Vertices[I].Y);
			const FSupport* Support = Supports.Find(XY);
			if (!Support)
			{
				FJTSPlanetSurfaceHit Hit;
				const FVector Point = Pose.TransformPosition(FVector(XY, 0));
				if (!Appearance.Planet->SurfaceCuts->ProjectOriginalSurface(Point, Hit) && !Appearance.Planet->ProjectPointToSurface(Point, Hit)) { bValid = false; break; }
				Support = &Supports.Add(XY, FSupport{Hit.ImpactPoint, Hit.ImpactNormal});
			}
			const float Height = Vertices[I].Z * Pose.GetScale3D().Z;
			Vertices[I] = Pose.InverseTransformPosition(Support->Point + Support->Normal * (Height + Appearance.SurfaceOffset + Lift));
		}
		if (!bValid) continue;
		BuildPatchTangents(Vertices, Triangles, UVs, Normals, Tangents);
		SurfacePatch->CreateMeshSection_LinearColor(Section, Vertices, Triangles, Normals, UVs, TArray<FLinearColor>(), Tangents, false);
		SurfacePatch->SetMaterial(Section, Appearance.Mesh->GetMaterial(Section));
	}
}

bool AJTSPlanetSurfaceAttachment::CanReceiveMeleeHit_Implementation(APawn* Pawn) const
{
	if (const auto* Nest=Cast<AJTSPlanetEcologyHabitat>(GetAttachParentActor())) return Nest->CanReceiveMeleeHit_Implementation(Pawn);
	if(BlocksAttackInitiation_Implementation(Pawn)) return false;
	return Appearance.bDestructible && !Health->IsDead();
}

void AJTSPlanetSurfaceAttachment::ReceiveMeleeHit_Implementation(APawn* Pawn, EJTSMeleeAttackType Type)
{
	if (auto* Nest=Cast<AJTSPlanetEcologyHabitat>(GetAttachParentActor())) { Nest->ReceiveMeleeHit_Implementation(Pawn,Type); return; }
	if (HasAuthority() && CanReceiveMeleeHit_Implementation(Pawn))
		Health->ApplyDamage(Type == EJTSMeleeAttackType::Punch ? 8 : 20, Pawn ? Pawn->GetController() : nullptr, Pawn);
}

bool AJTSPlanetSurfaceAttachment::BlocksAttackInitiation_Implementation(APawn* Pawn) const
{
	const auto* Nest=Cast<AJTSPlanetEcologyHabitat>(GetAttachParentActor());
	return Nest && Nest->BlocksAttackInitiation_Implementation(Pawn);
}
float AJTSPlanetSurfaceAttachment::TakeDamage(float Damage,const FDamageEvent& Event,AController* Controller,AActor* Causer)
{
	if (auto* Nest=Cast<AJTSPlanetEcologyHabitat>(GetAttachParentActor())) return Nest->TakeDamage(Damage,Event,Controller,Causer);
	return BlocksAttackInitiation_Implementation(nullptr)?0:Super::TakeDamage(Damage,Event,Controller,Causer);
}
bool AJTSPlanetSurfaceAttachment::BlocksDamage_Implementation(APawn* Pawn) const
{
	const auto* Nest=Cast<AJTSPlanetEcologyHabitat>(GetAttachParentActor());
	return Nest && Nest->BlocksDamage_Implementation(Pawn);
}
FText AJTSPlanetSurfaceAttachment::GetMeleeTargetDisplayName_Implementation() const
{
	if(const auto* Nest=Cast<AJTSPlanetEcologyHabitat>(GetAttachParentActor())) return Nest->GetMeleeTargetDisplayName_Implementation();
	return FText::FromString(TEXT("地表构件"));
}
FText AJTSPlanetSurfaceAttachment::GetMeleeTargetPrompt_Implementation(APawn* Pawn) const
{
	if(const auto* Nest=Cast<AJTSPlanetEcologyHabitat>(GetAttachParentActor())) return Nest->GetMeleeTargetPrompt_Implementation(Pawn);
	return FText::FromString(TEXT("摧毁"));
}
FVector AJTSPlanetSurfaceAttachment::GetMeleeTargetAnchorWorldLocation_Implementation() const { return DamageTarget->GetComponentLocation(); }

void AJTSPlanetSurfaceAttachment::OnAttachmentDepleted(AController* InstigatorController, AActor* Causer)
{
	if (HasAuthority() && Appearance.bDestructible) Destroy();
}

bool AJTSPlanetSurfaceAttachment::CanInteract_Implementation(APawn* Pawn) const
{
	return IsValid(Pawn) && Pawn->GetWorld() == GetWorld() && Appearance.ResourceItem && !bResourceConsumed
		&& !IsActorBeingDestroyed() && IsRefugeUsable();
}
FText AJTSPlanetSurfaceAttachment::GetInteractionDisplayName() const
{
	return Appearance.ResourceItem ? UJTSDiscoveryComponent::DisplayName(this,Appearance.ResourceItem->ItemId) : FText::GetEmpty();
}
FVector AJTSPlanetSurfaceAttachment::GetInteractionAnchorWorldLocation() const
{
	const FVector Up = IsValid(Appearance.Planet) ? Appearance.Planet->GetRadialUpVector(GetActorLocation()) : GetActorUpVector();
	return DamageTarget->GetComponentLocation() + Up * (DamageTarget->GetUnscaledBoxExtent().Z * GetActorScale3D().Z + 22.0f);
}
FText AJTSPlanetSurfaceAttachment::GetInteractionPrompt_Implementation(APawn* Pawn) const
{
	if (!CanInteract_Implementation(Pawn)) return FText::GetEmpty();
	const auto* Inventory = Pawn->FindComponentByClass<UJTSInventoryComponent>();
	if (Inventory && !Inventory->CanAddItem(Appearance.ResourceItem->ItemId, Appearance.ResourceUnits))
		return FText::FromString(TEXT("背包已满"));
	return FText::FromString(TEXT("[E] 拾取"));
}
void AJTSPlanetSurfaceAttachment::Interact_Implementation(APawn* Pawn)
{
	if (!HasAuthority() || !CanInteract_Implementation(Pawn) || !Pawn->HasAuthority()) return;
	const auto* PawnHealth = Pawn->FindComponentByClass<UJTSHealthComponent>();
	if (PawnHealth && PawnHealth->IsDead()) return;
	const FVector Target = DamageTarget->GetComponentLocation();
	if (FVector::DistSquared(Pawn->GetPawnViewLocation(), Target) > FMath::Square(400.0f)) return;
	FHitResult Hit;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(SurfaceResourceInteraction), false, Pawn);
	if (GetWorld()->LineTraceSingleByChannel(Hit, Pawn->GetPawnViewLocation(), Target, ECC_Visibility, Query)
		&& Hit.GetActor() != this) return;
	auto* Inventory = Pawn->FindComponentByClass<UJTSInventoryComponent>();
	if (!Inventory || !Inventory->CanAddItem(Appearance.ResourceItem->ItemId, Appearance.ResourceUnits)) return;
	bResourceConsumed = true;
	FJTSItemInstance Sample=UJTSItemDefinitionLibrary::MakeInstance(Appearance.ResourceItem->ItemId,Appearance.ResourceUnits);
	UJTSDiscoveryComponent::StampPickup(this,Sample,GetComponentsBoundingBox(true).GetSize().GetMax(),0);
	int32 Remaining=0;
	if (!Inventory->TryAddItem(Sample,Remaining) || Remaining!=0) { bResourceConsumed = false; return; }
	if(auto* Discovery=UJTSDiscoveryComponent::Find(this)) Discovery->ObservePickup(Sample);
	if (auto* Character = Cast<AJTSCharacter>(Pawn)) Character->TryDepositCarriedResourcesToNearbySpacecraft();
	Destroy();
}
void AJTSPlanetSurfaceAttachment::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(AJTSPlanetSurfaceAttachment, Appearance, COND_InitialOnly);
}
