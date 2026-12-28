#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/Components/JTSLouseBehavior.h"
#include "space/Systems/JTSPlanetEnemySubsystem.h"
#include "space/Planets/Moon/JTSMoonTactics.h"
#include "space/Components/JTSCreatureTacticsComponent.h"
#include "space/World/Facility/JTSInteriorZone.h"
#include "space/Items/JTSWorldPickupActor.h"
#include "space/Components/JTSDiscoveryComponent.h"
#include "space/Components/JTSCorpseMeshComponent.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Items/JTSItemDefinitionLibrary.h"
#include "space/Player/JTSCharacter.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "ProfilingDebugging/CsvProfiler.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Components/JTSExperienceRewardComponent.h"
#include "space/Components/JTSMirrorDefenseComponent.h"
#include "space/Components/JTSNestBlockadeComponent.h"
#include "space/Components/JTSColonyDefenseComponent.h"
#include "space/Components/JTSPlanetSurfaceSteeringComponent.h"
#include "space/Components/JTSMarsRobotMotionComponent.h"
#include "space/Components/JTSMarsRobotCombatComponent.h"
#include "space/World/JTSPlanetAnchor.h"
#include "space/Planets/Mars/JTSDustDevil.h"
#include "space/World/JTSPlanetEcologyHabitat.h"

AJTSPlanetSurfaceCreature::AJTSPlanetSurfaceCreature()
{
	CreatureTactics = CreateDefaultSubobject<UJTSCreatureTacticsComponent>(TEXT("Tactics"));
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	bReplicates = true;
	SetReplicateMovement(true);
	SetNetUpdateFrequency(20);
	Body = CreateDefaultSubobject<USphereComponent>(TEXT("Body"));
	SetRootComponent(Body);
	Body->InitSphereRadius(30);
	Body->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Body->SetCollisionObjectType(ECC_WorldDynamic);
	Body->SetCollisionResponseToAllChannels(ECR_Ignore);
	Body->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	Body->SetGenerateOverlapEvents(false);
	Body->SetCanEverAffectNavigation(false);
	Mesh = CreateDefaultSubobject<UJTSReflectorSkeletalMeshComponent>(TEXT("CreatureMesh"));
	Mesh->SetupAttachment(Body);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->AddTickPrerequisiteActor(this);
	CombatBody = CreateDefaultSubobject<UBoxComponent>(TEXT("CombatBody"));
	CombatBody->SetupAttachment(Mesh);
	CombatBody->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	CombatBody->SetCollisionObjectType(ECC_WorldDynamic);
	CombatBody->SetCollisionResponseToAllChannels(ECR_Ignore);
	CombatBody->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	CombatBody->SetGenerateOverlapEvents(false);
	CombatBody->SetCanEverAffectNavigation(false);
	Health = CreateDefaultSubobject<UJTSHealthComponent>(TEXT("Health"));
	ExperienceReward = CreateDefaultSubobject<UJTSExperienceRewardComponent>(TEXT("ExperienceReward"));
	Steering = CreateDefaultSubobject<UJTSPlanetSurfaceSteeringComponent>(TEXT("SurfaceSteering"));
	MirrorDefense = CreateDefaultSubobject<UJTSMirrorDefenseComponent>(TEXT("MirrorDefense"));
	MirrorDefense->AddTickPrerequisiteActor(this);
}

void AJTSPlanetSurfaceCreature::BeginPlay()
{
	Super::BeginPlay();
    if (HasAuthority() && ActorHasTag(TEXT("BioLouseYoung"))) LifeStage=EJTSCreatureLifeStage::Juvenile;
	Mesh->SetRelativeScale3D(Mesh->GetRelativeScale3D() * BodyScale);
	Body->SetSphereRadius(Body->GetUnscaledSphereRadius() * BodyScale);
	if (!CombatBodyBone.IsNone() && Mesh->GetSkeletalMeshAsset())
	{
		const FReferenceSkeleton& Skeleton = Mesh->GetSkeletalMeshAsset()->GetRefSkeleton();
		const int32 Bone = Skeleton.FindBoneIndex(CombatBodyBone);
		if (Bone != INDEX_NONE)
		{
			FTransform ReferenceBone = Skeleton.GetRefBonePose()[Bone];
			for (int32 Parent = Skeleton.GetParentIndex(Bone); Parent != INDEX_NONE; Parent = Skeleton.GetParentIndex(Parent))
				ReferenceBone *= Skeleton.GetRefBonePose()[Parent];
			CombatBody->AttachToComponent(Mesh, FAttachmentTransformRules::KeepRelativeTransform, CombatBodyBone);
			CombatBody->SetRelativeTransform(FTransform(CombatBodyCenter).GetRelativeTransform(ReferenceBone));
			CombatBody->SetBoxExtent(CombatBodyHalfExtent);
			Body->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
			// The authoritative body must follow the same pose even without a rendered viewport.
			Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
			Mesh->bEnableUpdateRateOptimizations = false;
		}
	}
	SetActorTickEnabled(!HasAuthority());
	OnRep_State();
	if (HasAuthority())
	{
		Health->SetMaxHealth(Health->GetMaxHealth(), true);
		Health->OnDamaged.AddDynamic(this, &ThisClass::OnDamaged);
		Health->OnDeath.AddDynamic(this, &ThisClass::OnDied);
	}
}

void AJTSPlanetSurfaceCreature::EndPlay(const EEndPlayReason::Type Reason)
{
	if (HasAuthority())
		if (auto* Mouth = Cast<AJTSPlanetEcologyHabitat>(RefugeActor.Get())) Mouth->Blockade->UnregisterResident(this, true);
	if (Lunar) Lunar->Unregister();
	GetWorldTimerManager().ClearTimer(BehaviorTimer);
	Super::EndPlay(Reason);
}

UJTSMarsRobotMotionComponent* AJTSPlanetSurfaceCreature::InstallMarsRobot(const FJTSRobotSetup& Setup)
{
	if (!HasAuthority() || !Setup.Planet || MarsRobot) return nullptr;
	auto* Motion = NewObject<UJTSMarsRobotMotionComponent>(this);
	Motion->SetIsReplicated(true);
	Motion->Initialize(Setup);
	Motion->RegisterComponent();
	ForceNetUpdate();
	return Motion;
}

bool AJTSPlanetSurfaceCreature::InitializeForSettlement_Implementation(AJTSPlanetAnchor* Planet, FVector HomeLocation, FVector GroundLocation)
{
	if (!HasAuthority() || !IsValid(Planet) || MarsRobot) return false;
	if (auto* Profile = CreatureTactics->RobotProfile.Get())
	{
		FJTSRobotSetup Setup;
		Setup.Planet = Planet;
		Setup.Tier = CreatureTactics->RobotTier;
		Setup.Profile = Profile;
		Setup.Beam = Profile->Beam;
		Setup.Warning = Profile->Warning;
		Setup.Burning = Profile->Burning;
		auto* Motion = InstallMarsRobot(Setup);
		if (!Motion) return false;
		ActivePlanet = Planet;
		Motion->Combat->SetRoute({GroundLocation}, GetActorForwardVector(), false);
		return true;
	}
	FJTSPlanetSurfaceHit SpawnSurface;
	if (!CreatureTactics->bAquaticPatrol
		&& (!AJTSInteriorZone::ProjectGameplayGround(Planet, GroundLocation, SpawnSurface) || !Steering->IsWalkable(Planet, SpawnSurface))) return false;
	if (FJTSMoonTactics::Enabled(MoonRole, Planet->GetPlanetId()))
	{
		const auto* Host = GetWorld()->GetSubsystem<UJTSPlanetEnemySubsystem>();
		if (!Host || Host->HasMassDriver(this)) return false;
	}
	if (Lunar) { Lunar->Unregister(); Lunar.Reset(); }
	ActivePlanet = Planet;
	if (FJTSMoonTactics::Enabled(MoonRole, Planet->GetPlanetId()))
		Lunar = MakeShared<FJTSMoonTactics>(*this, MoonRole);
	if (Lunar) Lunar->Register();
	Home = bDefendsNest ? HomeLocation : GroundLocation;
	Refuge = HomeLocation;
	Goal = GroundLocation;
	LastUpdate = GetWorld()->GetTimeSeconds();
	SetState(EJTSForagerState::Emerge, 0);
	GetWorldTimerManager().SetTimer(BehaviorTimer, this, &ThisClass::UpdateBehavior, 0.05f, true, FMath::FRandRange(0.02f, 0.1f));
	return true;
}

void AJTSPlanetSurfaceCreature::SetHabitat(AJTSPlanetEcologyHabitat* InHabitat, const FVector& RefugeLocation)
{
	if (!HasAuthority()) return;
	Habitat = InHabitat;
	RefugeActor = InHabitat ? InHabitat->FindRefugeActor(RefugeLocation) : nullptr;
	if (auto* Mouth = Cast<AJTSPlanetEcologyHabitat>(RefugeActor.Get()); Mouth && !Mouth->Blockade->TryRegisterResident(this))
	{
		Destroy();
		return;
	}
	Refuge = RefugeActor.IsValid() ? AJTSPlanetEcologyHabitat::GetRefugeSurfaceLocation(RefugeActor.Get()) : RefugeLocation;
	if (!bDefendsNest) Home = Refuge;
	if (!bDefendsNest && RefugeActor.IsValid() && State == EJTSForagerState::Emerge && ActivePlanet.IsValid()
		&& (!InHabitat || !InHabitat->bStationaryFeeding))
	{
		FJTSPlanetSurfaceFrame Frame;
		if (AJTSInteriorZone::GroundFrame(ActivePlanet.Get(), Refuge, RefugeActor->GetActorForwardVector(), Frame))
			SetActorLocationAndRotation(Frame.Location, Frame.Transform.GetRotation(), false);
	}
}

void AJTSPlanetSurfaceCreature::SetFeedingTarget(AActor* Target)
{
	if (!HasAuthority() || !IsValid(Target) || !ActivePlanet.IsValid()) return;
	if (FeedingTarget.IsValid()) FeedingTarget->OnDestroyed.RemoveDynamic(this, &ThisClass::OnFeedingTargetDestroyed);
	FeedingTarget = Target;
	FeedingTarget->OnDestroyed.AddDynamic(this, &ThisClass::OnFeedingTargetDestroyed);
	bReturningFromFeeding = false;
	FJTSPlanetSurfaceFrame Frame;
	if (AJTSInteriorZone::GroundFrame(ActivePlanet.Get(), GetActorLocation(), Target->GetActorLocation() - GetActorLocation(), Frame))
		SetActorRotation(Frame.Transform.GetRotation());
	SetState(EJTSForagerState::Feed, FMath::FRandRange(4.0f, 9.0f));
}

void AJTSPlanetSurfaceCreature::OnFeedingTargetDestroyed(AActor* Target)
{
	if (!HasAuthority() || Health->IsDead()) return;
	FeedingTarget.Reset();
	bReturningFromFeeding = true;
	SetState(EJTSForagerState::Flee, 20);
}

void AJTSPlanetSurfaceCreature::SetState(EJTSForagerState NewState, float Duration)
{
	const bool bChanged = State != NewState;
	State = NewState;
	if (Lunar)
	{
		MoonActionStart = GetWorld()->GetTimeSeconds();
		MoonTarget = Lunar->Target();
		Lunar->Publish();
	}
	const TObjectPtr<UAnimSequence>* Clip = Animations.Find(State);
	const float* ConfiguredRate = AnimationPlayRates.Find(State);
	const float Rate = ConfiguredRate ? FMath::Max(0.1f, *ConfiguredRate) : 1.0f;
	StateEnd = GetWorld()->GetTimeSeconds() + (Duration > 0 ? Duration : (Clip && *Clip ? (*Clip)->GetPlayLength() / Rate : 0.8f));
	Body->ComponentVelocity = FVector::ZeroVector;
	MovementSpeed = 0;
	if (HasAuthority()) SetActorTickEnabled(false);
	if (bChanged) OnRep_State();
	ForceNetUpdate();
}

void AJTSPlanetSurfaceCreature::OnRep_State()
{
	if (MarsRobot)
	{
		if (State != EJTSForagerState::Dead) return;
		MarsRobot->StopForSalvage();
	}
	const bool bUnderground = State == EJTSForagerState::Hidden;
	Mesh->SetVisibility(!bUnderground);
	// Never skip authoritative bone transforms for exposed colliders or reflectors.
	// Hidden residents have neither a visible pose nor an active combat volume.
	const bool bCosmeticLoop = CombatBodyBone.IsNone() && !MirrorDefense->bEnabled
		&& (State == EJTSForagerState::Walk || State == EJTSForagerState::Idle || State == EJTSForagerState::Feed);
	if (bUnderground || bCosmeticLoop)
		Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
	else if (!CombatBodyBone.IsNone() || MirrorDefense->bEnabled || State == EJTSForagerState::Dead)
		Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	else
		Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPose;
	Body->SetCollisionEnabled(bUnderground ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryOnly);
	if(State==EJTSForagerState::Dead) { Body->SetCollisionResponseToAllChannels(ECR_Ignore); Body->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block); }
	CombatBody->SetCollisionEnabled(!CombatBodyBone.IsNone() && CombatBody->GetAttachSocketName() == CombatBodyBone
		&& !bUnderground && State != EJTSForagerState::Dead ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
	const EJTSForagerState AnimationState = State == EJTSForagerState::MirrorRetract || State == EJTSForagerState::MirrorPause
		? EJTSForagerState::Reflect : State;
	if (const TObjectPtr<UAnimSequence>* Clip = Animations.Find(AnimationState); Clip && *Clip)
	{
		const bool bLoop = State == EJTSForagerState::Idle || State == EJTSForagerState::Walk
			|| State == EJTSForagerState::Feed || State == EJTSForagerState::Flee || State == EJTSForagerState::Reflect
			|| State == EJTSForagerState::MirrorRetract || State == EJTSForagerState::MirrorPause
			|| State == EJTSForagerState::Carry || State == EJTSForagerState::Guard || State == EJTSForagerState::Warn;
		Mesh->PlayAnimation(*Clip, bLoop);
		const float* Rate = AnimationPlayRates.Find(AnimationState);
		Mesh->SetPlayRate(Rate ? FMath::Max(0.1f, *Rate) : 1.0f);
		if(State==EJTSForagerState::Dead)
		{
			FTimerHandle FreezePose;
			GetWorldTimerManager().SetTimer(FreezePose,FTimerDelegate::CreateWeakLambda(this,[this]()
			{ Mesh->bPauseAnims=true; Mesh->VisibilityBasedAnimTickOption=EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered; }),
				(*Clip)->GetPlayLength()/FMath::Max(.1f,Mesh->GetPlayRate())+.1f,false);
		}
	}
	if (MoonRole != EJTSMoonRole::None) PresentMoonActivity();
    if (auto* T=FindComponentByClass<UJTSCreatureTacticsComponent>()) T->RefreshPresentation();
}

APawn* AJTSPlanetSurfaceCreature::FindThreat() const
{
	APawn* Closest = nullptr;
	double Distance = FMath::Square(bDefendsNest ? LeashRadius : StartleDistance);
	for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		APawn* Player = It->IsValid() ? It->Get()->GetPawn() : nullptr;
		if (!IsValid(Player) || !Player->IsPlayerControlled()) continue;
		if (const auto* PlayerHealth = Player->FindComponentByClass<UJTSHealthComponent>(); PlayerHealth && PlayerHealth->IsDead()) continue;
		if (bDefendsNest && FVector::DistSquared(Player->GetActorLocation(), Home) > FMath::Square(LeashRadius)) continue;
		const double Candidate = FVector::DistSquared(Player->GetActorLocation(), GetActorLocation());
		if (Candidate < Distance) { Distance = Candidate; Closest = Player; }
	}
	return Closest;
}

bool AJTSPlanetSurfaceCreature::MoveTowards(const FVector& Destination, float Speed, float DeltaSeconds)
{
	const bool bBlockedAtSameGoal = bMovementBlocked && MovementGoal.Equals(Destination, 1.f);
	MovementGoal = Destination;
	MovementSpeed = Speed;
	SetActorTickEnabled(true);
	return !bBlockedAtSameGoal;
}

bool AJTSPlanetSurfaceCreature::AdvanceMovement(const FVector& Destination, float Speed, float DeltaSeconds)
{
	AJTSPlanetAnchor* Planet = ActivePlanet.Get();
	if (!Planet) return false;
	const FVector Previous = GetActorLocation();
	const auto* Tactics = FindComponentByClass<UJTSCreatureTacticsComponent>();
	const bool bGridBUG = Tactics && Tactics->Tactic == EJTSCreatureTactic::GridBUG;
	const bool bFollowLane = bGridBUG && Tactics->Posture == EJTSCreaturePosture::Rest;
	const int32 Steps = FMath::Clamp(FMath::CeilToInt(DeltaSeconds / 0.05f), 1, 16);
	const float StepTime = DeltaSeconds / Steps;
	for (int32 Step = 0; Step < Steps; ++Step)
	{
		FVector Ground = FVector::ZeroVector;
		FVector Heading = FVector::ZeroVector;
		const FVector Offset = Destination - GetActorLocation();
		const FVector Tangent = FVector::VectorPlaneProject(Offset, AJTSInteriorZone::GetGameplayUp(*Planet, GetActorLocation()));
		const float Remaining = Tangent.Size();
		if (Remaining < 2) break;
		// Slow down while turning into a nearby destination instead of orbiting it at full run speed.
		const float ArrivalSpeed = FMath::Min3(Speed, Remaining * Steering->HeadingResponse * 0.5f, Remaining / StepTime);
		// Follow the surveyed corridor center through floor seams before trying an avoidance turn.
		const bool bAdvancedOnLane = bFollowLane && Steering->ConstrainDisplacement(Planet, GetActorLocation(),
			Tangent * (ArrivalSpeed * StepTime / Remaining), Ground, Heading);
		if (!bAdvancedOnLane && !Steering->Advance(Planet, GetActorLocation(), Offset, ArrivalSpeed, StepTime, Ground, Heading)) return false;
		// A species cannot wander out of its authored illumination or activity boundary.
		if (Habitat.IsValid() && !bReturningFromFeeding && !bEntranceDefense && !(Lunar && (State == EJTSForagerState::Flee || Lunar->OnPatrol())) && !Habitat->ContainsPoint(Ground, Planet)) return false;
		if (Tactics && !Tactics->AllowsMovementAt(Ground)) return false;
		if (Lunar) Ground = Lunar->Separate(Ground);
		FJTSPlanetSurfaceFrame Frame;
		if (!AJTSInteriorZone::GroundFrame(Planet, Ground, Heading, Frame)) return false;
		if (bGridBUG)
		{
			FJTSPlanetSurfaceHit Floor;
			if (AJTSInteriorZone::ProjectFloor(Planet, Ground, Floor))
				Frame.Transform.SetRotation(FRotationMatrix::MakeFromZX(Floor.ImpactNormal, Heading).ToQuat());
		}
		const FQuat Rotation = FQuat::Slerp(GetActorQuat(), Frame.Transform.GetRotation(), FMath::Clamp(StepTime * 9.0f, 0.0f, 1.0f));
		SetActorLocationAndRotation(Ground, Rotation, false);
		if (Lunar) Lunar->Publish();
	}
	Body->ComponentVelocity = (GetActorLocation() - Previous) / FMath::Max(DeltaSeconds, 0.001f);
	return true;
}

void AJTSPlanetSurfaceCreature::ChooseNextActivity()
{
	AJTSPlanetAnchor* Planet = ActivePlanet.Get();
	if (!Planet) return;
	FJTSPlanetSurfaceHit Hit;
	if (Habitat.IsValid() && !Habitat->FoodPoints.IsEmpty() && FMath::FRand() < 0.6f)
	{
		AActor* Food = Habitat->FoodPoints[FMath::RandRange(0, Habitat->FoodPoints.Num() - 1)];
		if (IsValid(Food) && Planet->ApproximateSurfaceArcDistance(Home, Food->GetActorLocation()) <= RoamRadius)
		{
			Goal = Food->GetActorLocation();
			SetState(EJTSForagerState::Walk, 25);
			return;
		}
	}
	if (FMath::FRand() < 0.3f) { SetState(EJTSForagerState::Idle, FMath::FRandRange(2.0f, 6.0f)); return; }
	for (int32 Attempt = 0; Attempt < 12; ++Attempt)
	{
		if (Planet->RandomPointInSurfaceCap(Planet->GetRadialUpVector(Home), RoamRadius, Hit)
			&& (!Habitat.IsValid() || Habitat->ContainsPoint(Hit.ImpactPoint, Planet)))
		{
			Goal = Hit.ImpactPoint;
			SetState(EJTSForagerState::Walk, FMath::FRandRange(5.0f, 18.0f));
			return;
		}
	}
	SetState(EJTSForagerState::Idle, 3);
}

bool AJTSPlanetSurfaceCreature::BelongsToRefuge(const AJTSPlanetEcologyHabitat* RefugeOwner) const
{
	return RefugeActor.Get() == RefugeOwner || Habitat.Get() == RefugeOwner;
}
bool AJTSPlanetSurfaceCreature::IsAlive() const { return Health && !Health->IsDead(); }
void AJTSPlanetSurfaceCreature::GetMirrorThreatArea(FVector& Origin, float& Radius) const
{
	const bool bNestAlarm = bEntranceDefense && !bReturningFromDefense;
	Origin = bNestAlarm ? EntranceDefenseOrigin : GetActorLocation();
	Radius = bNestAlarm ? EntranceDefenseLeash : LeashRadius;
}
void AJTSPlanetSurfaceCreature::BeginEntranceEmergence(const FTransform& MouthPose, const FVector& ExitPoint)
{
	if (!HasAuthority()) return;
	bTemporaryEntranceDefender = true;
	bExitingEntrance = true;
	EntranceExitPoint = ExitPoint;
	SetActorLocationAndRotation(MouthPose.GetLocation(), MouthPose.GetRotation(), false);
	SetState(EJTSForagerState::Emerge, 0);
}
void AJTSPlanetSurfaceCreature::ShelterInColony()
{
	if (!HasAuthority() || !IsAlive()) return;
	bColonyResident = bColonySheltered = true;
	bEntranceDefense = bExitingEntrance = bTemporaryEntranceDefender = false;
	SetState(EJTSForagerState::Hidden, 0);
}
void AJTSPlanetSurfaceCreature::LeaveColony(const FTransform& MouthPose, const FVector& ExitPoint)
{
	if (!HasAuthority() || !IsInsideColony()) return;
	bColonySheltered = false;
	bReturningFromDefense = bDestroyAfterDefense = false;
	BeginEntranceEmergence(MouthPose, ExitPoint);
	bTemporaryEntranceDefender = false;
}
void AJTSPlanetSurfaceCreature::RecallToColony(const FVector& Entrance)
{
	if (!HasAuthority() || !IsAlive()) return;
	if (Lunar) Lunar->Recall();
	if (bColonySheltered)
	{
		if (bEntranceDefense && bReturningFromDefense) EntranceDefenseOrigin = Entrance;
		return;
	}
	bColonySheltered = true;
	bEntranceDefense = bReturningFromDefense = true;
	bExitingEntrance = bDestroyAfterDefense = bTemporaryEntranceDefender = false;
	EntranceDefenseOrigin = Entrance;
	EntranceDefenseTarget.Reset(); Aggressor.Reset();
	DefenseReturnAfter = GetWorld()->GetTimeSeconds();
	SetState(EJTSForagerState::Walk, 30);
}
void AJTSPlanetSurfaceCreature::DefendEntrance(APawn* Target, const FVector& Origin, float Leash, int32 Slot, int32 CohortSize)
{
	if (!HasAuthority() || !IsAlive() || !IsValid(Target)) return;
	if (FVector::DistSquared(Target->GetActorLocation(), Origin) > FMath::Square(Leash)) return;
	if (const auto* TargetHealth = Target->FindComponentByClass<UJTSHealthComponent>(); TargetHealth && TargetHealth->IsDead()) return;
	EntranceDefenseTarget = Target; EntranceDefenseOrigin = Origin; EntranceDefenseLeash = Leash;
	DefenseSlot = Slot;
	DefenseCohortSize = FMath::Max(1, CohortSize);
	if (bReturningFromDefense && GetWorld()->GetTimeSeconds() < DefenseReturnAfter) return;
	bReturningFromDefense = false;
	if (!bEntranceDefense)
	{
		if (Lunar) Lunar->Recall();
		MirrorAggressors.Reset();
		bMirrorRetaliation = false;
		Aggressor.Reset();
		EntranceDefenseForward = GetActorForwardVector();
		MirrorGuardBlockedTime = 0;
		MirrorDefense->ReleaseGuardStation();
		bEntranceDefense = true;
		SetState(State == EJTSForagerState::Hidden || bTemporaryEntranceDefender ? EJTSForagerState::Emerge : EJTSForagerState::Walk, 0);
	}
	if (bExitingEntrance) MoveTowards(EntranceExitPoint, FleeSpeed, 0);
}
void AJTSPlanetSurfaceCreature::ReturnFromEntranceDefense(bool bEntranceDestroyed)
{
	if (!HasAuthority() || !bEntranceDefense || !IsAlive()) return;
	if (bReturningFromDefense) { bDestroyAfterDefense |= bEntranceDestroyed; return; }
	MirrorDefense->StopReflection();
	MirrorDefense->ReleaseGuardStation();
	EntranceDefenseTarget.Reset(); Aggressor.Reset();
	bReturningFromDefense = true;
	if (bColonyResident) bColonySheltered = true;
	bExitingEntrance = false;
	bDestroyAfterDefense = bEntranceDestroyed || bTemporaryEntranceDefender;
	DefenseReturnAfter = GetWorld()->GetTimeSeconds();
	if (MirrorDefense->bEnabled)
	{
		DefenseReturnAfter += MirrorDefense->RetractSeconds + MirrorDefense->SurfacePauseSeconds;
		SetState(EJTSForagerState::MirrorRetract, MirrorDefense->RetractSeconds);
	}
	else SetState(EJTSForagerState::Walk, 30);
}

APawn* AJTSPlanetSurfaceCreature::FindMirrorAggressor()
{
	// Damage creates individual threat. Proximity alone can never recreate a forgotten target.
	MirrorAggressors.RemoveAll([this](const auto& Candidate)
	{
		const APawn* Pawn = Candidate.Get();
		if (!Pawn || FVector::DistSquared(Pawn->GetActorLocation(), GetActorLocation()) > FMath::Square(LeashRadius)) return true;
		const auto* TargetHealth = Pawn->FindComponentByClass<UJTSHealthComponent>();
		return TargetHealth && TargetHealth->IsDead();
	});
	APawn* Closest = nullptr;
	double Best = TNumericLimits<double>::Max();
	for (const auto& Candidate : MirrorAggressors)
	{
		const double Distance = FVector::DistSquared(Candidate->GetActorLocation(), GetActorLocation());
		if (Distance < Best) { Best = Distance; Closest = Candidate.Get(); }
	}
	return Closest;
}

bool AJTSPlanetSurfaceCreature::UpdateMirrorPosture(double Now, APawn* Target)
{
	if (State == EJTSForagerState::Reflect)
	{
		// Reflection has no duration limit. Only losing the provoked target begins retraction.
		if (IsValid(Target)) { MirrorDefense->AimAt(Target); return true; }
		MirrorDefense->StopReflection();
		SetState(EJTSForagerState::MirrorRetract, MirrorDefense->RetractSeconds);
		return true;
	}
	if (State == EJTSForagerState::MirrorRetract)
	{
		if (Now >= StateEnd) SetState(EJTSForagerState::MirrorPause, MirrorDefense->SurfacePauseSeconds);
		return true;
	}
	if (State == EJTSForagerState::MirrorPause) return Now < StateEnd;
	return false;
}
bool AJTSPlanetSurfaceCreature::UpdateEntranceDefense(double Now, float Dt)
{
	if (!bEntranceDefense) return false;
	auto* Mouth = Cast<AJTSPlanetEcologyHabitat>(RefugeActor.Get());
	const bool bEntranceDestroyed = (Mouth && Mouth->IsEntranceBlocked()) || (Habitat.IsValid() && Habitat->IsEntranceBlocked());
	APawn* Target = EntranceDefenseTarget.Get();
	const auto* TargetHealth = Target ? Target->FindComponentByClass<UJTSHealthComponent>() : nullptr;
	if (!Target || (TargetHealth && TargetHealth->IsDead())
		|| FVector::DistSquared(Target->GetActorLocation(), EntranceDefenseOrigin) > FMath::Square(EntranceDefenseLeash))
	{
		// Another actual nest attacker can retain the alarm when the selected
		// target leaves. Do not insert a false recovery window between players.
		Target = Mouth ? Mouth->Blockade->FindDefenseAggressor() : nullptr;
		if (Target) EntranceDefenseTarget = Target;
		else ReturnFromEntranceDefense(bEntranceDestroyed);
	}
	if (bReturningFromDefense || !EntranceDefenseTarget.IsValid())
	{
		if (MirrorDefense->bEnabled && Now < DefenseReturnAfter)
		{
			UpdateMirrorPosture(Now, nullptr);
			return true;
		}
		if (State != EJTSForagerState::Walk) SetState(EJTSForagerState::Walk, 30);
		if (ActivePlanet->ApproximateSurfaceArcDistance(GetActorLocation(), EntranceDefenseOrigin) < RefugeEntryDistance)
		{
			bEntranceDefense = false;
			if (bDestroyAfterDefense)
			{
				if (Mouth && !Mouth->IsEntranceBlocked())
					Mouth->Blockade->UnregisterResident(this, false);
				Destroy();
			}
			else SetState(EJTSForagerState::Burrow, 0);
		}
		else MoveTowards(EntranceDefenseOrigin, FleeSpeed, Dt);
		return true;
	}
	if (bExitingEntrance)
	{
		// The emergence clip and forward travel happen together, so successive animals clear the lip.
		MoveTowards(EntranceExitPoint, FleeSpeed, Dt);
		if (ActivePlanet->ApproximateSurfaceArcDistance(GetActorLocation(), EntranceExitPoint) > 25) return true;
		bExitingEntrance = false;
		SetState(EJTSForagerState::Flee, 20);
	}
	if (Lunar && Lunar->Defend(EntranceDefenseTarget.Get(), Now, Dt)) return true;
	if ((State == EJTSForagerState::Emerge || State == EJTSForagerState::Hit || State == EJTSForagerState::Attack) && Now < StateEnd) return true;
	Target = EntranceDefenseTarget.Get();
	if (MirrorDefense->bEnabled)
	{
		FVector GuardPoint;
		if (!MirrorDefense->FindGuardStation(ActivePlanet.Get(), EntranceDefenseOrigin, EntranceDefenseForward, DefenseSlot, GuardPoint))
		{
			MirrorDefense->StopReflection();
			return true;
		}
		if (ActivePlanet->ApproximateSurfaceArcDistance(GetActorLocation(), GuardPoint) > 20)
		{
			MirrorDefense->StopReflection();
			if (State != EJTSForagerState::Flee) SetState(EJTSForagerState::Flee, 20);
			MoveTowards(GuardPoint, FleeSpeed, Dt);
			MirrorGuardBlockedTime = bMovementBlocked ? MirrorGuardBlockedTime + Dt : 0.f;
			if (MirrorGuardBlockedTime > 1.5f) { MirrorDefense->RejectGuardStation(); MirrorGuardBlockedTime = 0; }
		}
		else
		{
			Body->ComponentVelocity = FVector::ZeroVector;
			if (State != EJTSForagerState::Reflect) SetState(EJTSForagerState::Reflect, 0);
			MirrorDefense->AimAt(Target);
		}
		return true;
	}
	UpdateMeleePursuit(Target, Now, Dt, DefenseSlot, DefenseCohortSize);
	return true;
}

void AJTSPlanetSurfaceCreature::UpdateMeleePursuit(APawn* Target, double Now, float Dt, int32 Slot, int32 CohortSize)
{
	FJTSPlanetSurfaceHit Surface;
	if (!Target || !AJTSInteriorZone::ProjectGameplayGround(ActivePlanet.Get(), Target->GetActorLocation(), Surface)) return;
	// The actual mesh surface and capsule height both matter, especially in deep craters.
	const bool bInReach = FVector::DistSquared(GetActorLocation(), Surface.ImpactPoint) < FMath::Square(AttackReach)
		&& FVector::DistSquared(GetActorLocation(), Target->GetActorLocation()) < FMath::Square(AttackReach + Target->GetSimpleCollisionHalfHeight());
	if (bInReach)
	{
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(ColonyAttack), true, this);
		Params.AddIgnoredActor(Target);
		const FVector AttackOrigin = Mesh->GetComponentLocation() + GetActorUpVector() * FMath::Max(8.f, 35.f * BodyScale);
		if (!GetWorld()->LineTraceSingleByChannel(Hit, AttackOrigin, Target->GetActorLocation(), ECC_Visibility, Params))
		{
			FJTSPlanetSurfaceFrame Frame;
			if (AJTSInteriorZone::GroundFrame(ActivePlanet.Get(), GetActorLocation(), Surface.ImpactPoint - GetActorLocation(), Frame))
				SetActorRotation(Frame.Transform.GetRotation());
			if (Lunar) return; // Lunar strikes own their entire contact window.
			if (Now >= NextAttack)
			{
				UGameplayStatics::ApplyDamage(Target, AttackDamage, nullptr, this, nullptr);
				NextAttack = Now + AttackInterval;
				SetState(EJTSForagerState::Attack, 0);
			}
			return;
		}
	}
	const FVector Up = AJTSInteriorZone::GetGameplayUp(*ActivePlanet, Surface.ImpactPoint);
	FVector Forward, Right; Up.FindBestAxisVectors(Forward, Right);
	const float Angle = (Slot % FMath::Max(1, CohortSize)) * 2 * PI / FMath::Max(1, CohortSize);
	FJTSPlanetSurfaceHit Approach;
	const FVector Offset = (Forward * FMath::Cos(Angle) + Right * FMath::Sin(Angle)) * AttackReach * 0.7f;
	const FVector GoalPoint = AJTSInteriorZone::ProjectGameplayGround(ActivePlanet.Get(), Surface.ImpactPoint + Offset, Approach) ? Approach.ImpactPoint : Surface.ImpactPoint;
	// Attack as soon as contact is valid; a moving target must never require an exact formation slot.
	if (State != EJTSForagerState::Walk) SetState(EJTSForagerState::Walk, 20);
	MoveTowards(GoalPoint, FleeSpeed, Dt);
}

bool AJTSPlanetSurfaceCreature::CanBeCarriedByWind(const AJTSPlanetAnchor* Planet) const
{
    return ActivePlanet.Get()==Planet && IsAlive() && !IsHidden() && !bWindCarried && !IsInsideColony()
        && State!=EJTSForagerState::Hidden && State!=EJTSForagerState::Burrow
        && GetWorld()->GetTimeSeconds()>=WindImmuneUntil;
}

void AJTSPlanetSurfaceCreature::SetWindCarried(bool bCarried,float ImmunitySeconds)
{
    bWindCarried=bCarried;
    MovementSpeed=0;
    LastUpdate=GetWorld()->GetTimeSeconds();
    if (!bCarried) WindImmuneUntil=LastUpdate+ImmunitySeconds;
}

void AJTSPlanetSurfaceCreature::UpdateBehavior()
{
	CSV_SCOPED_TIMING_STAT_EXCLUSIVE_CONDITIONAL(MoonBehavior, Lunar.IsValid());
    if (bWindCarried) return;
	if (!HasAuthority() || !ActivePlanet.IsValid() || Health->IsDead()) return;
	const double Now = GetWorld()->GetTimeSeconds();
	// Nearby movement and combat advance separately on every server frame.
	const float Dt = FMath::Max(static_cast<float>(Now - LastUpdate), 0.001f);
	LastUpdate = Now;
	MovementSpeed = 0;
	Body->ComponentVelocity = FVector::ZeroVector;
	SetActorTickEnabled(false);
	if (IsHidden()) return;
	if (Lunar) Lunar->ServiceBody(Now);
    if (auto* Louse=FindComponentByClass<UJTSLouseBehavior>())
    {
        const FVector Start=GetActorLocation();
        Louse->Advance(Dt);
        // Reuse the replicated gait state. Quiet supports fidget without running in place.
        const double Speed=FVector::Distance(Start,GetActorLocation())/Dt;
        const auto Posture=Speed>(State==EJTSForagerState::Walk ? 14. : 30.)
            ? EJTSForagerState::Walk : EJTSForagerState::Idle;
        if (!Health->IsDead() && State!=Posture) SetState(Posture,0);
        return;
    }
    if (auto* T=FindComponentByClass<UJTSCreatureTacticsComponent>(); T && T->Update(ActivePlanet.Get(),Dt)) return;
	if (bColonySheltered && !bEntranceDefense)
	{
		if (State == EJTSForagerState::Burrow && Now >= StateEnd) SetState(EJTSForagerState::Hidden, 0);
		return;
	}
	if (bColonyResident && bExitingEntrance && !bEntranceDefense)
	{
		MoveTowards(EntranceExitPoint, FleeSpeed, Dt);
		if (ActivePlanet->ApproximateSurfaceArcDistance(GetActorLocation(), EntranceExitPoint) <= 20)
		{
			bExitingEntrance = false;
			SetState(EJTSForagerState::Idle, 0.2f);
		}
		return;
	}
	if (UpdateEntranceDefense(Now, Dt)) return;
	if (Lunar && Lunar->UpdateCombat(Now, Dt)) return;
	if (MirrorDefense->bEnabled && bMirrorRetaliation)
	{
		APawn* Target = FindMirrorAggressor();
		Aggressor = Target;
		if (Target)
		{
			if (State == EJTSForagerState::Hit && Now < StateEnd) return;
			FVector Separate;
			if (MirrorDefense->FindSeparationGoal(ActivePlanet.Get(), Separate))
			{
				MirrorDefense->StopReflection();
				if (State != EJTSForagerState::Flee) SetState(EJTSForagerState::Flee, 20);
				MoveTowards(Separate, WalkSpeed, Dt);
				return;
			}
			if (State != EJTSForagerState::Reflect) SetState(EJTSForagerState::Reflect, 0);
			MirrorDefense->AimAt(Target);
			return;
		}
		if (UpdateMirrorPosture(Now, nullptr)) return;
		bMirrorRetaliation = false;
		SetState(EJTSForagerState::Flee, 20);
	}
	MirrorDefense->StopReflection();
	if (Habitat.IsValid() && !bDefendsNest)
	{
		const UJTSHealthComponent* RefugeHealth = RefugeActor.IsValid() ? RefugeActor->FindComponentByClass<UJTSHealthComponent>() : nullptr;
		const auto* Mouth = Cast<AJTSPlanetEcologyHabitat>(RefugeActor.Get());
		if (!RefugeActor.IsValid() || (RefugeHealth && RefugeHealth->IsDead()) || (Mouth && !Mouth->IsRefugeAvailable()))
		{
			RefugeActor = Habitat->FindRefugeActor(GetActorLocation());
			if (RefugeActor.IsValid())
			{
				Refuge = AJTSPlanetEcologyHabitat::GetRefugeSurfaceLocation(RefugeActor.Get()); Home = Refuge;
				if (State == EJTSForagerState::Hidden || State == EJTSForagerState::Burrow)
				{
					FJTSPlanetSurfaceFrame Frame;
					if (AJTSInteriorZone::GroundFrame(ActivePlanet.Get(), Refuge, RefugeActor->GetActorForwardVector(), Frame))
						SetActorLocationAndRotation(Frame.Location, Frame.Transform.GetRotation(), false);
					SetState(EJTSForagerState::Emerge, 0);
				}
			}
			else if (State == EJTSForagerState::Hidden || State == EJTSForagerState::Burrow || State == EJTSForagerState::Flee)
				SetState(EJTSForagerState::Idle, 1);
		}
		else
		{
			Refuge = AJTSPlanetEcologyHabitat::GetRefugeSurfaceLocation(RefugeActor.Get()); Home = Refuge;
		}
	}
	const bool bEnded = Now >= StateEnd;
	if (State == EJTSForagerState::Burrow) { if (bEnded) SetState(EJTSForagerState::Hidden, FMath::FRandRange(12.0f, 28.0f)); return; }
	if (State == EJTSForagerState::Hidden) { if (!bReturningFromFeeding && bEnded && !FindThreat()) SetState(EJTSForagerState::Emerge, 0); return; }
	if (Lunar && Lunar->UpdateActivity(Now, Dt)) return;
	if (State == EJTSForagerState::Startle || State == EJTSForagerState::Hit)
	{
		if (bEnded) SetState((bDefendsNest || (bRetaliates && Aggressor.IsValid())) ? EJTSForagerState::Idle : EJTSForagerState::Flee, 15);
		return;
	}
	if (State == EJTSForagerState::Emerge)
	{
		if (!bEnded) return;
		// Move out of the physical opening after emerging, then roam around that refuge.
		if (ActivePlanet->ApproximateSurfaceArcDistance(GetActorLocation(), Refuge) < RefugeEntryDistance * 1.5f)
		{
			const FVector Up = AJTSInteriorZone::GetGameplayUp(*ActivePlanet, GetActorLocation());
			FVector Outward = FVector::VectorPlaneProject(GetActorLocation() - Refuge, Up).GetSafeNormal();
			if (Outward.IsNearlyZero()) Outward = GetActorForwardVector();
			const float Angles[] = {0, 45, -45, 90, -90, 135, -135, 180};
			for (const float Distance : {220.0f, 140.0f, 80.0f}) for (const float Angle : Angles)
			{
				const FVector Direction = FQuat(Up, FMath::DegreesToRadians(Angle)).RotateVector(Outward);
				FVector Exit, ExitHeading;
				if (!Steering->ConstrainDisplacement(ActivePlanet.Get(), GetActorLocation(), Direction * Distance, Exit, ExitHeading)
					|| (Habitat.IsValid() && !Habitat->ContainsPoint(Exit, ActivePlanet.Get()))
					|| ActivePlanet->ApproximateSurfaceArcDistance(Exit, Refuge) < RefugeEntryDistance * 1.6f) continue;
				Goal = Exit;
				SetState(EJTSForagerState::Walk, Distance / FMath::Max(WalkSpeed, 1.0f) + 5);
				return;
			}
		}
		SetState(EJTSForagerState::Idle, 0.5f);
		return;
	}
	if (State == EJTSForagerState::Attack)
	{
		if (bEnded) SetState(EJTSForagerState::Idle, 0.5f);
		return;
	}
	if (State == EJTSForagerState::Flee)
	{
		if ((!Habitat.IsValid() || RefugeActor.IsValid()) && ActivePlanet->ApproximateSurfaceArcDistance(GetActorLocation(), Refuge) < RefugeEntryDistance)
		{
			SetState(EJTSForagerState::Burrow, 0);
		}
		else if (!MoveTowards(Refuge, FleeSpeed, Dt) && bEnded) SetState(EJTSForagerState::Idle, 2);
		return;
	}
	APawn* Threat = bColonyResident ? nullptr : FindThreat();
	if (bRetaliates && Aggressor.IsValid() && FVector::DistSquared(Aggressor->GetActorLocation(), AggressionOrigin) < FMath::Square(LeashRadius)) Threat = Aggressor.Get();
	if (Threat)
	{
		if (bDefendsNest || (bRetaliates && Threat == Aggressor.Get()))
		{
			UpdateMeleePursuit(Threat, Now, Dt);
		}
		else SetState(EJTSForagerState::Startle, 0);
		return;
	}
	Aggressor.Reset();
	if (bReturningFromFeeding)
	{
		if (RefugeActor.IsValid()) SetState(EJTSForagerState::Flee, 20);
		return;
	}
	if (FeedingTarget.IsValid())
	{
		// Only a visual activity: no resource, health or inventory mutation.
		if (State != EJTSForagerState::Feed && State != EJTSForagerState::Idle)
			SetFeedingTarget(FeedingTarget.Get());
		else if (bEnded)
			SetState(State == EJTSForagerState::Feed ? EJTSForagerState::Idle : EJTSForagerState::Feed,
				State == EJTSForagerState::Feed ? FMath::FRandRange(1.0f, 3.0f) : FMath::FRandRange(4.0f, 9.0f));
		return;
	}
	if (bDefendsNest && FVector::DistSquared(GetActorLocation(), Home) > FMath::Square(HomeArrivalDistance))
	{
		if (State != EJTSForagerState::Walk) SetState(EJTSForagerState::Walk, 10);
		MoveTowards(Home, WalkSpeed, Dt);
		return;
	}
	if (bDefendsNest)
	{
		if (bRepairsRefuge && Habitat.IsValid() && IsValid(Habitat->MaintenanceTarget))
		{
			if (auto* TargetHealth = Habitat->MaintenanceTarget->FindComponentByClass<UJTSHealthComponent>(); TargetHealth && !TargetHealth->IsDead())
			{
				TargetHealth->Heal(Dt * 1.5f);
				if (State != EJTSForagerState::Feed) SetState(EJTSForagerState::Feed, 4);
			}
		}
		else if (State != EJTSForagerState::Idle) SetState(EJTSForagerState::Idle, 4);
		return;
	}
	if (State == EJTSForagerState::Walk)
	{
		if (ActivePlanet->ApproximateSurfaceArcDistance(GetActorLocation(), Goal) < 45)
		{
			bool bAtFood = false;
			if (Habitat.IsValid()) for (const AActor* Food : Habitat->FoodPoints)
				if (IsValid(Food) && FVector::DistSquared(Goal, Food->GetActorLocation()) < FMath::Square(100.0f)) bAtFood = true;
			SetState(bAtFood ? EJTSForagerState::Feed : EJTSForagerState::Idle, FMath::FRandRange(3.0f, 7.0f));
		}
		else if (bEnded) SetState(EJTSForagerState::Idle, 1);
		else
		{
			// Only ordinary roaming can use the existing decision cadence. Keep the
			// same steering, swept collision and bounded movement substeps.
			bool bDistant = !WasRecentlyRendered(0.25f) && !bEntranceDefense && !bMirrorRetaliation;
			for (auto It = GetWorld()->GetPlayerControllerIterator(); bDistant && It; ++It)
			{
				APlayerController* Viewer = It->Get();
				if (!Viewer) continue;
				for (AActor* Observer : {static_cast<AActor*>(Viewer->GetPawn()), Viewer->GetViewTarget()})
				{
					if (IsValid(Observer) && FVector::DistSquared(GetActorLocation(), Observer->GetActorLocation()) < FMath::Square(6000.0))
					{
						bDistant = false;
						break;
					}
				}
			}
			if (bDistant)
			{
				MovementGoal = Goal;
				bMovementBlocked = !AdvanceMovement(Goal, WalkSpeed, Dt);
				if (bMovementBlocked) SetState(EJTSForagerState::Idle, 1);
			}
			else if (!MoveTowards(Goal, WalkSpeed, Dt)) SetState(EJTSForagerState::Idle, 1);
		}
	}
	else if (bEnded) ChooseNextActivity();
}

void AJTSPlanetSurfaceCreature::OnDamaged(float Current, float Maximum, float Damage, AActor* Causer)
{
	if (!HasAuthority() || MarsRobot) return;
	if (Lunar && Damage > 0) MulticastContact(EJTSMoonContact::Impact);
	if (Lunar && Lunar->Damaged(Causer, Damage)) return;
	if (Health->IsDead()) return;
	APawn* Pawn = Cast<APawn>(Causer);
	if (!Pawn && IsValid(Causer)) Pawn = Causer->GetInstigator();
	if (bColonyResident && RefugeActor.IsValid())
		if (auto* Colony = RefugeActor->FindComponentByClass<UJTSColonyDefenseComponent>()) Colony->RaiseAlarm(Pawn);
	if (MirrorDefense->bEnabled)
	{
		// An active nest alarm owns the larger, mouth-centred leash. A new hit after
		// that alarm ended starts a fresh, smaller, creature-centred retaliation.
		if (Pawn && (!bEntranceDefense || bReturningFromDefense))
		{
			MirrorAggressors.AddUnique(Pawn);
			bMirrorRetaliation = true;
			bEntranceDefense = false;
			bReturningFromDefense = false;
			MirrorDefense->ReleaseGuardStation();
		}
		if (State == EJTSForagerState::Reflect) return;
	}
	MirrorDefense->StopReflection();
	Aggressor = Pawn;
	AggressionOrigin = GetActorLocation();
	SetState(EJTSForagerState::Hit, 0);
}

void AJTSPlanetSurfaceCreature::OnDied(AController* InstigatorController, AActor* Causer)
{
	if (!HasAuthority()) return;
	if (MarsRobot && (!MarsRobot->Combat || !MarsRobot->Combat->HasRoute()))
	{
		SetActorTickEnabled(false);
		SetActorEnableCollision(false);
		return; // The mine records the kill and salvages the machine.
	}
	if (CreatureTactics->Tactic == EJTSCreatureTactic::GlowMite)
	{
		CreatureTactics->BurstMite(true);
		return;
	}
	if (auto* Tactics = FindComponentByClass<UJTSCreatureTacticsComponent>(); Tactics && Tactics->DisperseFlock()) return;
	MirrorDefense->StopReflection();
	if (auto* Mouth = Cast<AJTSPlanetEcologyHabitat>(RefugeActor.Get())) Mouth->Blockade->UnregisterResident(this, true);
	GetWorldTimerManager().ClearTimer(BehaviorTimer);
	if (Lunar) Lunar->Unregister();
	SetState(EJTSForagerState::Dead, 0);
	if (Lunar && Cast<AJTSPlanetSurfaceCreature>(Causer))
	{
		SetLifeSpan(4.f);
		return;
	}
	CorpseSample=UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::MoonAntCorpse,1);
	CorpseSample.SpecimenId=SpecimenId;
	CorpseSample.CreatureLifeStage = LifeStage;
	const auto* Visual = CreatureTactics->GetScannableBody();
	float Span = (Visual ? Visual : Mesh.Get())->Bounds.BoxExtent.GetMax() * 2.f;
	// Measure the curled pose in its own frame. The live bounds still include the emergence animation.
	if (CreatureTactics->Tactic == EJTSCreatureTactic::BurrowBite)
	{
		const auto* Discovery = UJTSDiscoveryComponent::Find(this);
		const auto* Catalog = Discovery ? Discovery->GetCatalog() : nullptr;
		const auto* Entry = Catalog ? Catalog->Find(CorpseSample.ItemId, SpecimenId) : nullptr;
		if (Entry && Entry->bHasCreatureLifeStages && !Entry->bSeparateCorpseParts)
		{
			const auto Parts = UJTSCorpseMeshComponent::GetPartBounds(*Entry, GetWorld());
			if (Parts.Num() == 1)
				Span = (Parts[0].GetSize() * GetActorScale3D().GetAbs()).GetMax();
		}
	}
	UJTSDiscoveryComponent::StampPickup(this,CorpseSample,Span,0);
	MovementSpeed=0;
	// Preserve the authored pose for a long trip back to the ship.
	SetLifeSpan(FMath::Max(60.f,CorpseRetentionSeconds)); ForceNetUpdate();
}

bool AJTSPlanetSurfaceCreature::CanReceiveMeleeHit_Implementation(APawn* AttackingPawn) const { return !Health->IsDead() && State != EJTSForagerState::Hidden; }
void AJTSPlanetSurfaceCreature::ReceiveMeleeHit_Implementation(APawn* Pawn, EJTSMeleeAttackType Type)
{
    const auto* T=FindComponentByClass<UJTSCreatureTacticsComponent>();
    const float Multiplier = MarsRobot ? MarsRobot->DamageScale() : (T ? T->DamageMultiplier() : 1.f);
    if (HasAuthority() && CanReceiveMeleeHit_Implementation(Pawn)) Health->ApplyDamage((Type==EJTSMeleeAttackType::Punch?10:24)*Multiplier,Pawn?Pawn->GetController():nullptr,Pawn);
}
float AJTSPlanetSurfaceCreature::TakeDamage(float Damage,const FDamageEvent& Event,AController* Controller,AActor* Causer)
{
    const auto* T=FindComponentByClass<UJTSCreatureTacticsComponent>();
    return Super::TakeDamage(Damage*(MarsRobot ? MarsRobot->DamageScale() : (T?T->DamageMultiplier():1)),Event,Controller,Causer);
}
FText AJTSPlanetSurfaceCreature::GetMeleeTargetDisplayName_Implementation() const
{
	return UJTSDiscoveryComponent::CreatureName(this, SpecimenId, LifeStage, State == EJTSForagerState::Dead);
}
FText AJTSPlanetSurfaceCreature::GetMeleeTargetPrompt_Implementation(APawn* Pawn) const { return FText::FromString(TEXT("攻击")); }
FVector AJTSPlanetSurfaceCreature::GetMeleeTargetAnchorWorldLocation_Implementation() const
{
	return CombatBody->IsQueryCollisionEnabled() ? CombatBody->Bounds.Origin : GetActorLocation() + GetActorUpVector() * 20;
}
void AJTSPlanetSurfaceCreature::OnSettlementAttackStarted_Implementation() { if (HasAuthority() && !MirrorDefense->bEnabled) SetState(EJTSForagerState::Attack, 0); }
void AJTSPlanetSurfaceCreature::OnSettlementForceImpact_Implementation(FVector Direction, float Speed) {
	if (!HasAuthority() || Health->IsDead()) return;
	if (Lunar && Lunar->Impulse(Speed)) return;
	SetState(EJTSForagerState::Hit, 0);
}

void AJTSPlanetSurfaceCreature::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (Cast<AJTSDustDevil>(GetAttachParentActor()))
	{
		// While carried, attachment replication owns the pose on each client.
		MotionBuffer.Reset();
		return;
	}
	if (HasAuthority() && MovementSpeed > 0 && IsAlive())
		bMovementBlocked = !AdvanceMovement(MovementGoal, MovementSpeed, DeltaSeconds);
	FVector Location; FQuat Rotation;
	if (!HasAuthority() && MotionBuffer.Sample(GetWorld()->GetTimeSeconds(), 0.1f, Location, Rotation)) SetActorLocationAndRotation(Location, Rotation, false);
	if (MarsRobot && IsAlive()) MarsRobot->Advance(DeltaSeconds);
}

void AJTSPlanetSurfaceCreature::OnRep_ReplicatedMovement()
{
	if (HasAuthority() || !GetWorld()) { Super::OnRep_ReplicatedMovement(); return; }
	const FRepMovement& Snapshot = GetReplicatedMovement();
	MotionBuffer.Push(GetWorld()->GetTimeSeconds(), FRepMovement::RebaseOntoLocalOrigin(Snapshot.Location, this), Snapshot.Rotation.Quaternion(), Snapshot.LinearVelocity);
}

void AJTSPlanetSurfaceCreature::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AJTSPlanetSurfaceCreature, State);
	DOREPLIFETIME(AJTSPlanetSurfaceCreature, MoonTarget);
	DOREPLIFETIME(AJTSPlanetSurfaceCreature, MoonActionStart);
	DOREPLIFETIME(AJTSPlanetSurfaceCreature, CorpseSample);
	DOREPLIFETIME(AJTSPlanetSurfaceCreature, LifeStage);
}

bool AJTSPlanetSurfaceCreature::CanInteract_Implementation(APawn* Pawn) const
{
	return IsValid(Pawn) && State==EJTSForagerState::Dead && !bCorpseCollected && !CorpseSample.IsEmpty()
		&& Pawn->GetWorld()==GetWorld()
		&& FVector::DistSquared(Pawn->GetActorLocation(),GetCorpseInteractionLocation())<=FMath::Square(350.f);
}
FVector AJTSPlanetSurfaceCreature::GetCorpseInteractionLocation() const
{
	const auto* Visual = CreatureTactics->GetScannableBody();
	return (Visual ? Visual : Mesh.Get())->Bounds.Origin;
}

FText AJTSPlanetSurfaceCreature::GetInteractionLabel_Implementation() const
{
	return UJTSDiscoveryComponent::CreatureName(this, SpecimenId, LifeStage, State == EJTSForagerState::Dead);
}

bool AJTSPlanetSurfaceCreature::GetHandScanSample(FJTSItemInstance& OutSample, const UPrimitiveComponent*& OutVisual) const
{
	OutVisual = nullptr;
	if (SpecimenId.IsNone() || IsHidden() || State == EJTSForagerState::Hidden || bCorpseCollected)
	{
		return false;
	}
	if (const auto* Tactics = FindComponentByClass<UJTSCreatureTacticsComponent>()) OutVisual = Tactics->GetScannableBody();
	if (!OutVisual && Mesh->IsVisible() && Mesh->GetSkeletalMeshAsset()) OutVisual = Mesh;
	if (!OutVisual) return false;
	if (!CorpseSample.IsEmpty())
	{
		OutSample = CorpseSample;
		return true;
	}
	if (!IsAlive()) return false;
	OutSample = {};
	OutSample.ItemId = EJTSItemId::MoonAntCorpse;
	OutSample.StackCount = 1;
	OutSample.SpecimenId = SpecimenId;
	OutSample.CreatureLifeStage = LifeStage;
	return true;
}

AJTSWorldPickupActor* AJTSPlanetSurfaceCreature::ReleaseCorpseForAnalysis(const FTransform& GroundFrame)
{
	if(!HasAuthority() || State!=EJTSForagerState::Dead || bCorpseCollected || CorpseSample.IsEmpty() || !Mesh->bPauseAnims) return nullptr;
	const FVector Up=GroundFrame.GetUnitAxis(EAxis::Z);
	const FVector Ground=GetActorLocation()-Up*FVector::DotProduct(GetActorLocation()-GroundFrame.GetLocation(),Up);
	const FTransform Pose(GetActorRotation(),Ground);
	auto* Pickup=GetWorld()->SpawnActorDeferred<AJTSWorldPickupActor>(AJTSWorldPickupActor::StaticClass(),Pose,nullptr,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if(!Pickup) return nullptr;
	Pickup->InitializeItemInstance(CorpseSample); Pickup->FinishSpawning(Pose);
	if(auto* Planet=ActivePlanet.Get()) Pickup->PlaceOnPlanetSurface(Planet,Ground,GetActorForwardVector());
	else Pickup->AdjustToGround(Ground);
	Pickup->SetLifeSpan(FMath::Max(60.f,GetLifeSpan()));
	bCorpseCollected=true; Destroy(); return Pickup;
}
FText AJTSPlanetSurfaceCreature::GetInteractionPrompt_Implementation(APawn* Pawn) const
{
	return CanInteract_Implementation(Pawn)?FText::FromString(TEXT("[E] 携带样本")):FText::GetEmpty();
}
void AJTSPlanetSurfaceCreature::Interact_Implementation(APawn* Pawn)
{
	if(!HasAuthority() || !CanInteract_Implementation(Pawn)) return;
	const auto* H=Pawn->FindComponentByClass<UJTSHealthComponent>(); if(H && H->IsDead()) return;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(CorpseCollection),false,Pawn);
	FHitResult Hit;
	const FVector Target=GetCorpseInteractionLocation();
	if(GetWorld()->LineTraceSingleByChannel(Hit,Pawn->GetPawnViewLocation(),Target,ECC_Visibility,Query)
		&& Hit.GetActor()!=this && FVector::DistSquared(Hit.ImpactPoint,Target)>FMath::Square(18.f)) return;
	auto* I=Pawn->FindComponentByClass<UJTSInventoryComponent>();
	if(!I || !I->CanAddItemInstance(CorpseSample)) return;
	bCorpseCollected=true; int32 Remaining=0;
	if(!I->TryAddItem(CorpseSample,Remaining) || Remaining!=0) { bCorpseCollected=false; return; }
	if(auto* D=UJTSDiscoveryComponent::Find(this)) D->ObservePickup(CorpseSample);
	if(auto* C=Cast<AJTSCharacter>(Pawn)) C->TryDepositCarriedResourcesToNearbySpacecraft();
	Destroy();
}
