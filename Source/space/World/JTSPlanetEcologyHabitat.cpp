#include "space/World/JTSPlanetEcologyHabitat.h"
#include "Engine/GameInstance.h"
#include "space/Systems/JTSExpeditionSubsystem.h"
#include "space/World/Facility/JTSInteriorZone.h"
#include "space/Components/JTSDiscoveryComponent.h"
#include "space/Components/JTSColonyDefenseComponent.h"
#include "Components/StaticMeshComponent.h"
#include "space/Components/JTSNestBlockadeComponent.h"
#include "space/Components/JTSMiningImpactComponent.h"
#include "Math/RotationMatrix.h"
#include "Components/BoxComponent.h"
#include "GameFramework/Pawn.h"
#include "Net/UnrealNetwork.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Components/JTSStellarTargetComponent.h"
#include "space/Components/JTSPlanetSurfaceScatterComponent.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/World/JTSPlanetAnchor.h"
#include "space/World/JTSPlanetSurfaceAttachment.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"

AJTSPlanetEcologyHabitat::AJTSPlanetEcologyHabitat()
{
	Blockade = CreateDefaultSubobject<UJTSNestBlockadeComponent>(TEXT("Blockade"));
	SurfaceScatter = CreateDefaultSubobject<UJTSPlanetSurfaceScatterComponent>(TEXT("SurfaceScatter"));
	RefugeMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RefugeMesh"));
	RefugeMesh->ComponentTags.Add(TEXT("MiningSurface"));
	MiningImpact = CreateDefaultSubobject<UJTSMiningImpactComponent>(TEXT("MiningImpact"));
	RefugeMesh->SetupAttachment(GetRootComponent());
	RefugeMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	RefugeMesh->SetCanEverAffectNavigation(false);
	EntranceBlocker = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("EntranceBlocker"));
	EntranceBlocker->SetupAttachment(RefugeMesh);
	EntranceBlocker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	EntranceBlocker->SetCanEverAffectNavigation(false);
	EntranceBlocker->SetVisibility(false);
	bMaintainPopulation = false;
	bReplicates = true;
	EntranceHealth = CreateDefaultSubobject<UJTSHealthComponent>(TEXT("EntranceHealth"));
	WeaponTarget = CreateDefaultSubobject<UJTSStellarTargetComponent>(TEXT("WeaponTarget"));
	EntranceTarget = CreateDefaultSubobject<UBoxComponent>(TEXT("EntranceTarget"));
	EntranceTarget->ComponentTags.Add(TEXT("InteractionProxy"));
	EntranceTarget->SetupAttachment(RefugeMesh);
	EntranceTarget->SetCollisionObjectType(ECC_WorldDynamic);
	EntranceTarget->SetCollisionResponseToAllChannels(ECR_Ignore);
	EntranceTarget->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	EntranceTarget->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	EntranceTarget->SetGenerateOverlapEvents(false);
	EntranceTarget->SetCanEverAffectNavigation(false);
}

void AJTSPlanetEcologyHabitat::BeginPlay()
{
	Super::BeginPlay();
	SetCanBeDamaged(bDestructibleEntrance || bCanBlockEntrance);
	// Weapon damage must not kill the legacy health component and disable pickaxe targeting.
	if (HasAuthority()) EntranceHealth->SetInvulnerable(bCanBlockEntrance);
	RefugeMesh->SetCastShadow(false);
	RefugeMesh->SetCollisionObjectType(ECC_WorldDynamic);
	RefugeMesh->SetCollisionResponseToAllChannels(ECR_Ignore);
	RefugeMesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	RefugeMesh->SetCollisionResponseToChannel(ECC_Pawn, bCanBlockEntrance ? ECR_Block : ECR_Ignore);
	RefugeMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if ((bDestructibleEntrance || bCanBlockEntrance) && RefugeMesh->GetStaticMesh())
	{
		FBox Bounds = RefugeMesh->GetStaticMesh()->GetBounds().GetBox();
		if (RefugeCutVolume) Bounds += RefugeCutVolume->GetBounds().GetBox();
		EntranceTarget->SetRelativeLocation(Bounds.GetCenter());
		EntranceTarget->SetBoxExtent(Bounds.GetExtent().ComponentMax(FVector(10)));
		EntranceTarget->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	}
	if (HasAuthority()) EntranceHealth->OnDeath.AddDynamic(this, &ThisClass::OnEntranceDestroyed);
	if (HasAuthority()) Blockade->RestorePersistentState();
	ApplyCollapsed();
}

void AJTSPlanetEcologyHabitat::ApplyCollapsed()
{
	RefugeMesh->SetVisibility(!bCollapsed && !bEntranceManaged && !bEntrancePlacementRejected);
	EntranceBlocker->SetVisibility(bCollapsed && (bCanBlockEntrance ? bRubbleVisible : bDestructibleEntrance && EntranceBlocker->GetStaticMesh()));
	// The private presentation mesh also supplies the authored small entrance's pawn collision.
	RefugeMesh->SetCollisionResponseToChannel(ECC_Pawn, bCanBlockEntrance ? ECR_Block : ECR_Ignore);
	RefugeMesh->SetCollisionEnabled(bCanBlockEntrance && !bCollapsed && !bEntrancePlacementRejected
		? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
	EntranceBlocker->SetCollisionObjectType(ECC_WorldDynamic);
	EntranceBlocker->SetCollisionResponseToAllChannels(ECR_Ignore);
	EntranceBlocker->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	EntranceBlocker->SetCollisionEnabled(bCollapsed && bCanBlockEntrance && bRubbleVisible
		? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
	if (bCollapsed || bEntrancePlacementRejected) EntranceTarget->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (bCollapsed && HasAuthority() && IsValid(EntranceAttachment)) EntranceAttachment->Destroy();
}

bool AJTSPlanetEcologyHabitat::CanInteract_Implementation(APawn* Pawn) const { return false; }

FVector AJTSPlanetEcologyHabitat::GetInteractionAnchorWorldLocation() const
{
	return RefugeMesh->GetComponentTransform().TransformPosition(EntranceInteractionOffset);
}

FText AJTSPlanetEcologyHabitat::GetInteractionPrompt_Implementation(APawn* Pawn) const { return FText::GetEmpty(); }
float AJTSPlanetEcologyHabitat::GetInteractionHoldDuration_Implementation(APawn* Pawn) const { return 0; }
bool AJTSPlanetEcologyHabitat::CanExecuteInteraction_Implementation(APawn* Pawn) const { return false; }
float AJTSPlanetEcologyHabitat::GetSharedInteractionProgress_Implementation() const { return 0; }
void AJTSPlanetEcologyHabitat::SetInteractionHeld_Implementation(APawn* Pawn, bool bHeld) {}
void AJTSPlanetEcologyHabitat::Interact_Implementation(APawn* Pawn) {}
AActor* AJTSPlanetEcologyHabitat::GetEntranceAttachment() const { return EntranceAttachment; }
void AJTSPlanetEcologyHabitat::ReleaseEntranceAttachment()
{
	if (IsValid(EntranceAttachment)) EntranceAttachment->Destroy();
	EntranceAttachment = nullptr; bEntranceManaged = false; bEntrancePlacementRejected = false;
	ApplyCollapsed();
}
void AJTSPlanetEcologyHabitat::CommitEntranceBlockade(bool bAnimate)
{
	if (!HasAuthority() || !bCanBlockEntrance || bCollapsed) return;
	bCollapsed = true; bRubbleVisible = !bAnimate;
	SetInitialPopulation(0); ApplyCollapsed(); ForceNetUpdate();
}
void AJTSPlanetEcologyHabitat::ShowBlockedRubble()
{
	if (!HasAuthority()) return;
	bRubbleVisible = true; ApplyCollapsed(); ForceNetUpdate();
}
void AJTSPlanetEcologyHabitat::Deactivate()
{
	Blockade->ResetTransientState();
	Super::Deactivate();
}
AActor* AJTSPlanetEcologyHabitat::SpawnSettlementEnemy(const FTransform& Pose, const FVector& Ground)
{
	if (auto* Mouth = Cast<AJTSPlanetEcologyHabitat>(FindRefugeActor(Ground)); Mouth && !Mouth->Blockade->CanReleaseResident()) return nullptr;
	return Super::SpawnSettlementEnemy(Pose, Ground);
}

AJTSPlanetSurfaceCreature* AJTSPlanetEcologyHabitat::SpawnEntranceDefender(int32 Index)
{
	if (!HasAuthority() || bCollapsed || !EcologyPlanet.IsValid()) return nullptr;
	const FTransform MouthPose = RefugeMesh->GetComponentTransform();
	const FVector Heading = MouthPose.TransformVectorNoScale(EntranceExitOffset - EntranceEmergenceOffset).GetSafeNormal();
	// Small alternate lanes share one opening. The cohort is released over time, not stacked at its centre.
	const FVector Lane(0, ((Index % 3) - 1) * 9.0f, 0);
	FJTSPlanetSurfaceFrame Frame;
	FJTSPlanetSurfaceFrame Exit;
	if (!AJTSInteriorZone::GroundFrame(EcologyPlanet.Get(), MouthPose.TransformPosition(EntranceEmergenceOffset + Lane), Heading, Frame)
		|| !AJTSInteriorZone::GroundFrame(EcologyPlanet.Get(), MouthPose.TransformPosition(EntranceExitOffset + Lane), Heading, Exit)) return nullptr;
	if (auto* Creature = Cast<AJTSPlanetSurfaceCreature>(SpawnSettlementEnemy(Frame.Transform, Frame.Location)))
	{
		// ConfigureSpawnedEnemy assigns the refuge and can move ordinary residents. Set the actual mouth pose afterwards.
		Creature->BeginEntranceEmergence(Frame.Transform, Exit.Location);
		return Creature;
	}
	return nullptr;
}

AJTSPlanetSurfaceAttachment* AJTSPlanetEcologyHabitat::CreateEntranceAttachment(AJTSPlanetAnchor* Planet)
{
	if (!HasAuthority() || bCollapsed || !Planet || !RefugeMesh->GetStaticMesh() || IsValid(EntranceAttachment)) return nullptr;
	bEntrancePlacementRejected = false;
	FJTSPlanetSurfaceHit Hit;
	if (!AJTSInteriorZone::ProjectGameplayGround(Planet, RefugeMesh->GetComponentLocation(), Hit) || !(AJTSInteriorZone::FindAt(GetWorld(),Hit.ImpactPoint) || Planet->IsSurfacePlacementAllowed(Hit)))
	{
		bEntrancePlacementRejected = true;
		ApplyCollapsed();
		ForceNetUpdate();
		return nullptr;
	}
	FActorSpawnParameters Params; Params.Owner = Planet; Params.OverrideLevel = GetLevel();
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const FTransform Pose = RefugeMesh->GetComponentTransform();
	EntranceAttachment = GetWorld()->SpawnActor<AJTSPlanetSurfaceAttachment>(AJTSPlanetSurfaceAttachment::StaticClass(), Pose, Params);
	if (!EntranceAttachment) return nullptr;
	bEntranceManaged = true;
	// A sealed, above-ground tunnel keeps its volume; only cut-backed legacy patches are warped per vertex.
	EntranceAttachment->Initialize(RefugeMesh->GetStaticMesh(), Planet, Pose, RefugeCutVolume != nullptr, true, 0, false, RefugeCutVolume);
	EntranceAttachment->AttachToActor(this, FAttachmentTransformRules::KeepWorldTransform);
	RefugeMesh->SetVisibility(false);
	ForceNetUpdate();
	return EntranceAttachment;
}

void AJTSPlanetEcologyHabitat::RestoreDestroyedEntrance()
{
    if (!HasAuthority() || !bDestructibleEntrance || bCanBlockEntrance) return;
    bCollapsed=true; SetInitialPopulation(0); ApplyCollapsed(); ForceNetUpdate();
}
void AJTSPlanetEcologyHabitat::OnEntranceDestroyed(AController* InstigatorController, AActor* Causer)
{
	if (!HasAuthority() || !bDestructibleEntrance || bCanBlockEntrance) return;
	bCollapsed = true;
	SetInitialPopulation(0);
    if (auto* GI=GetGameInstance()) GI->GetSubsystem<UJTSExpeditionSubsystem>()->MarkEntranceBlocked(Blockade->PersistentEntranceId);
	ApplyCollapsed();
	ForceNetUpdate();
}

bool AJTSPlanetEcologyHabitat::CanReceiveMeleeHit_Implementation(APawn* Pawn) const
{
	if (!bCanBlockEntrance) return bDestructibleEntrance && !bCollapsed;
	const auto* Health = IsValid(Pawn) ? Pawn->FindComponentByClass<UJTSHealthComponent>() : nullptr;
	return IsValid(Pawn) && Pawn->GetWorld() == GetWorld() && (!Health || !Health->IsDead())
		&& (bCanBlockEntrance || bDestructibleEntrance) && !bCollapsed && !bEntrancePlacementRejected
		&& RefugeMesh->GetStaticMesh();
}
void AJTSPlanetEcologyHabitat::ReceiveMeleeHit_Implementation(APawn* Pawn, EJTSMeleeAttackType Type)
{
	if (!HasAuthority() || !CanReceiveMeleeHit_Implementation(Pawn) || BlocksDamage_Implementation(Pawn)) return;
	if (bCanBlockEntrance)
	{
		Blockade->ApplyWeaponDamage(Type == EJTSMeleeAttackType::Punch ? 8.f : 20.f, Pawn);
		return;
	}
	EntranceHealth->ApplyDamage(Type == EJTSMeleeAttackType::Punch ? 8 : 20, Pawn ? Pawn->GetController() : nullptr, Pawn);
}
FName AJTSPlanetEcologyHabitat::GetRequiredSpecimen() const
{
	if(!RequiredAnalyzedSpecimen.IsNone()) return RequiredAnalyzedSpecimen;
	// Existing level-authored entrances inherit the identity of their configured resident class.
	// No level instance or concrete species reference belongs in native code.
	if(bCanBlockEntrance || bDestructibleEntrance)
		if(const auto* Resident=EnemyClass?Cast<AJTSPlanetSurfaceCreature>(EnemyClass->GetDefaultObject()):nullptr) return Resident->GetSpecimenId();
	return NAME_None;
}
bool AJTSPlanetEcologyHabitat::IsSpeciesAnalyzed() const
{
    if (!bRequiresSpecimenAnalysis) return true;
	// This is an explicit research prerequisite even outside SpaceWorld test fixtures;
	// the general Earth resource bypass must never unlock an unidentified alien nest.
	const auto* D=UJTSDiscoveryComponent::Find(this);
	const FName Species=GetRequiredSpecimen();
	return Species.IsNone() || (D && D->Knows(EJTSItemId::MoonAntCorpse,Species));
}
bool AJTSPlanetEcologyHabitat::BlocksAttackInitiation_Implementation(APawn*) const
{ return false; }
bool AJTSPlanetEcologyHabitat::BlocksDamage_Implementation(APawn*) const
{ return bCollapsed || bEntrancePlacementRejected || !(bCanBlockEntrance || bDestructibleEntrance) || !IsSpeciesAnalyzed(); }
float AJTSPlanetEcologyHabitat::TakeDamage(float Damage,const FDamageEvent& Event,AController* Controller,AActor* Causer)
{
	if (!HasAuthority() || BlocksDamage_Implementation(nullptr) || !FMath::IsFinite(Damage) || Damage <= 0) return 0;
	if (bCanBlockEntrance)
	{
		APawn* Pawn = nullptr;
		if (Controller) Pawn = Controller->GetPawn();
		else Pawn = Cast<APawn>(Causer);
		if (!Pawn && Causer) Pawn = Causer->GetInstigator();
		return Blockade->ApplyWeaponDamage(Damage, Pawn) ? Damage : 0;
	}
	return Super::TakeDamage(Damage,Event,Controller,Causer);
}
FText AJTSPlanetEcologyHabitat::GetMeleeTargetDisplayName_Implementation() const
{
	const FName Species=GetRequiredSpecimen();
	if(Species.IsNone()) return FText::FromString(TEXT("巢穴"));
	const FText Name=IsSpeciesAnalyzed()?UJTSDiscoveryComponent::DisplayName(this,EJTSItemId::MoonAntCorpse,Species):FText::FromString(TEXT("???"));
	const FText NestName = FText::Format(FText::FromString(TEXT("{0}的巢")),Name);
	return !BlocksDamage_Implementation(nullptr)
		? FText::Format(FText::FromString(TEXT("{0}（可破坏）")), NestName) : NestName;
}
FText AJTSPlanetEcologyHabitat::GetMeleeTargetPrompt_Implementation(APawn* Pawn) const
{
	if(!IsSpeciesAnalyzed()) return FText::FromString(TEXT("先将其生物样本带到飞船扫描区分析"));
	return FText::FromString(TEXT("[左键] 攻击"));
}
FVector AJTSPlanetEcologyHabitat::GetMeleeTargetAnchorWorldLocation_Implementation() const { return GetInteractionAnchorWorldLocation(); }
void AJTSPlanetEcologyHabitat::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AJTSPlanetEcologyHabitat, bEntranceManaged);
	DOREPLIFETIME(AJTSPlanetEcologyHabitat, bEntrancePlacementRejected);
	DOREPLIFETIME(AJTSPlanetEcologyHabitat, bCollapsed);
	DOREPLIFETIME(AJTSPlanetEcologyHabitat, bRubbleVisible);
}

float AJTSPlanetEcologyHabitat::NormalizedDistance(FVector Point, const AJTSPlanetAnchor* Planet) const
{
	const FVector Up = Planet->GetRadialUpVector(GetActorLocation());
	const FVector Radial = Planet->GetRadialUpVector(Point);
	FVector Forward = FVector::VectorPlaneProject(GetActorForwardVector(), Up).GetSafeNormal();
	if (Forward.IsNearlyZero()) Forward = FVector::VectorPlaneProject(GetActorRightVector(), Up).GetSafeNormal();
	const FVector Right = FVector::CrossProduct(Up, Forward).GetSafeNormal();
	const FVector Tangent = FVector::VectorPlaneProject(Radial, Up).GetSafeNormal();
	const double Angle = FMath::Atan2(FVector::DotProduct(Tangent, Right), FVector::DotProduct(Tangent, Forward));
	const double Warp = 1 + 0.11 * FMath::Sin(3 * Angle + BoundaryPhase) + 0.065 * FMath::Sin(5 * Angle - BoundaryPhase);
	const double Ellipse = FMath::Sqrt(FMath::Square(FMath::Cos(Angle)) + FMath::Square(FMath::Sin(Angle) / FMath::Clamp(MinorAxisRatio, 0.3f, 1.0f)));
	return Planet->ApproximateSurfaceArcDistance(GetActorLocation(), Point) * Ellipse / Warp;
}

bool AJTSPlanetEcologyHabitat::ContainsPoint(FVector Point, const AJTSPlanetAnchor* Planet, bool bCoreOnly) const
{
	if (!IsValid(Planet)) return false;
	if (Planet->ApproximateSurfaceArcDistance(GetActorLocation(), Point) > SpawnRadius) return false;
	if (LightPreference != EJTSHabitatLight::Any && IsValid(SunLight))
	{
		const double SunDot = FVector::DotProduct(Planet->GetRadialUpVector(Point), -SunLight->GetActorForwardVector());
		if (LightPreference == EJTSHabitatLight::Sunlit && SunDot < TerminatorMargin) return false;
		if (LightPreference == EJTSHabitatLight::Shadow && SunDot > -TerminatorMargin) return false;
	}
	return NormalizedDistance(Point, Planet) <= (bCoreOnly ? CoreRadius : SpawnRadius);
}

bool AJTSPlanetEcologyHabitat::AcceptSpawnPoint_Implementation(FVector Point, AJTSPlanetAnchor* Planet) const
{
	if (bCollapsed || (bStationaryFeeding && !FoodPoints.ContainsByPredicate(
		[](const auto& Food) { return IsValid(Food) && !Food->IsActorBeingDestroyed(); }))) return false;
	if (!ContainsPoint(Point, Planet)) return false;
	FJTSPlanetSurfaceHit Hit;
	if (!AJTSInteriorZone::ProjectGameplayGround(Planet, Point, Hit) || !(AJTSInteriorZone::FindAt(GetWorld(),Hit.ImpactPoint) || Planet->IsSurfacePlacementAllowed(Hit))) return false;
	if (bRequireRefuge && !FindRefugeActor(Point)) return false;
	const float Distance = NormalizedDistance(Point, Planet);
	// The shared template also validates its marker: this exact point is not a fringe sample.
	if (Distance < 1) return true;
	return bFringeOnly ? Distance > CoreRadius : Distance <= CoreRadius;
}

void AJTSPlanetEcologyHabitat::ActivateEcology(AJTSPlanetAnchor* Planet, AActor* Controller)
{
	if (!HasAuthority() || !Planet) return;
	Blockade->RestorePersistentState();
	if (bCollapsed || FMath::FRand() >= ExpeditionChance) return;
	EcologyPlanet = Planet;
	Activate(Planet, Controller);
}

FVector AJTSPlanetEcologyHabitat::FindRefuge(FVector Point) const
{
	const AActor* Refuge = FindRefugeActor(Point);
	return Refuge ? GetRefugeSurfaceLocation(Refuge) : GetSettlementLocation();
}

FVector AJTSPlanetEcologyHabitat::GetSettlementLocation() const { return RefugeMesh->GetStaticMesh() ? RefugeMesh->GetComponentLocation() : GetActorLocation(); }

FVector AJTSPlanetEcologyHabitat::GetRefugeSurfaceLocation(const AActor* Refuge)
{
	if (const auto* Habitat = Cast<AJTSPlanetEcologyHabitat>(Refuge)) return Habitat->GetSettlementLocation();
	return IsValid(Refuge) ? Refuge->GetActorLocation() : FVector::ZeroVector;
}

AActor* AJTSPlanetEcologyHabitat::FindRefugeActor(FVector Point) const
{
	AActor* Result = nullptr;
	double Best = TNumericLimits<double>::Max();
	auto Consider = [&](AActor* Refuge)
	{
		if (!IsValid(Refuge)) return;
		if (const auto* Mouth = Cast<AJTSPlanetEcologyHabitat>(Refuge))
			if (Mouth->bCollapsed || !Mouth->RefugeMesh->GetStaticMesh() || Mouth->EnemyClass != EnemyClass
				|| (Mouth->RefugeCutVolume && (!IsValid(Mouth->EntranceAttachment) || !Mouth->EntranceAttachment->IsRefugeUsable()))) return;
		if (const auto* Attachment = Cast<AJTSPlanetSurfaceAttachment>(Refuge); Attachment && !Attachment->IsRefugeUsable()) return;
		if (const auto* Health = Refuge->FindComponentByClass<UJTSHealthComponent>(); Health && Health->IsDead()) return;
		if (EcologyPlanet.IsValid())
		{
			FJTSPlanetSurfaceHit Hit;
			if (!AJTSInteriorZone::ProjectGameplayGround(EcologyPlanet.Get(), GetRefugeSurfaceLocation(Refuge), Hit) || !(AJTSInteriorZone::FindAt(GetWorld(),Hit.ImpactPoint) || EcologyPlanet->IsSurfacePlacementAllowed(Hit))) return;
		}
		if (!bStationaryFeeding && EcologyPlanet.IsValid() && !ContainsPoint(GetRefugeSurfaceLocation(Refuge), EcologyPlanet.Get())) return;
		const double Distance = FVector::DistSquared(Point, GetRefugeSurfaceLocation(Refuge));
		if (Distance < Best) { Best = Distance; Result = Refuge; }
	};
	TSet<const AJTSPlanetEcologyHabitat*> Visited;
	TFunction<void(const AJTSPlanetEcologyHabitat*)> Visit = [&](const AJTSPlanetEcologyHabitat* Provider)
	{
		if (!IsValid(Provider) || Provider->bCollapsed || Visited.Contains(Provider)) return;
		Visited.Add(Provider);
		// Providers may contain residents of several species. Only their own species' refuges are eligible.
		if (Provider->EnemyClass == EnemyClass)
			for (AActor* Refuge : Provider->Refuges) Consider(Refuge);
		for (const AJTSPlanetEcologyHabitat* Child : Provider->RefugeProviders) Visit(Child);
	};
	Visit(this);
	return Result;
}

void AJTSPlanetEcologyHabitat::ConfigureSpawnedEnemy_Implementation(AActor* Enemy)
{
	if (auto* Creature = Cast<AJTSPlanetSurfaceCreature>(Enemy))
	{
		Creature->SetHabitat(this, FindRefuge(Creature->GetActorLocation()));
		if (Creature->IsActorBeingDestroyed()) return;
		if (AActor* Refuge = FindRefugeActor(Creature->GetActorLocation()))
			if (auto* Colony = Refuge->FindComponentByClass<UJTSColonyDefenseComponent>()) Colony->RegisterResident(Creature, this);
		if (bStationaryFeeding && !FoodPoints.IsEmpty()) Creature->SetFeedingTarget(FoodPoints[0]);
	}
}
