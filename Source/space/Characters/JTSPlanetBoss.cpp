#include "space/Characters/JTSPlanetBoss.h"
#include "space/Components/JTSBossPhaseComponent.h"
#include "space/Components/JTSBossStasisPresentationComponent.h"
#include "space/Components/JTSBossStasisCombatComponent.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Components/BoxComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Components/JTSExperienceRewardComponent.h"
#include "space/Components/JTSBossEmergenceFeedbackComponent.h"
#include "space/Components/JTSBossDeathPresentationComponent.h"
#include "space/Components/JTSPlanetSurfaceSteeringComponent.h"
#include "space/UI/JTSBossHealthWidget.h"
#include "space/Components/JTSDiscoveryComponent.h"
#include "space/Components/JTSCorpseMeshComponent.h"
#include "space/Items/JTSWorldPickupActor.h"
#include "space/World/Facility/JTSInteriorZone.h"
#include "space/World/JTSPlanetAnchor.h"
#include "space/World/JTSNestBossEncounter.h"
#include "space/World/JTSNoctisComponent.h"
#include "EngineUtils.h"
#include "TimerManager.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Items/JTSItemDefinitionLibrary.h"
#include "space/Player/JTSCharacter.h"
#include "Net/UnrealNetwork.h"

AJTSPlanetBoss::AJTSPlanetBoss()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	bReplicates = true;
	SetReplicateMovement(true);
	SetNetUpdateFrequency(30);
	SetNetCullDistanceSquared(FMath::Square(30000.f));
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	Mesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("BossMesh"));
	Mesh->SetupAttachment(RootComponent);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	Mesh->bEnableUpdateRateOptimizations = false;
	PhaseComponent = CreateDefaultSubobject<UJTSBossPhaseComponent>(TEXT("Phases"));
	Health = CreateDefaultSubobject<UJTSHealthComponent>(TEXT("Health"));
	CreateDefaultSubobject<UJTSExperienceRewardComponent>(TEXT("ExperienceReward"))->bBossReward = true;
	Combat = CreateDefaultSubobject<UJTSBossCombatComponent>(TEXT("Combat"));
	EmergenceFeedback = CreateDefaultSubobject<UJTSBossEmergenceFeedbackComponent>(TEXT("EmergenceFeedback"));
	DeathPresentation = CreateDefaultSubobject<UJTSBossDeathPresentationComponent>(TEXT("DeathPresentation"));
	Steering = CreateDefaultSubobject<UJTSPlanetSurfaceSteeringComponent>(TEXT("SurfaceSteering"));
	Steering->BodyRadius = 115;
	Steering->BodyGroundClearance = 55;
	Steering->ProbeDistance = 100;
	Steering->MaxSlopeDegrees = 48;
}

void AJTSPlanetBoss::BeginPlay()
{
	Super::BeginPlay();
	SetActorTickEnabled(!HasAuthority());
	if (const USkeletalMesh* Asset = Mesh->GetSkeletalMeshAsset())
	{
		const auto& Skeleton = Asset->GetRefSkeleton();
		const bool bStasis = FindComponentByClass<UJTSBossStasisCombatComponent>() != nullptr;
		for (int32 Index = 0; Index < HitZones.Num(); ++Index)
		{
			const auto& Zone = HitZones[Index];
			const int32 Bone = Skeleton.FindBoneIndex(Zone.Bone);
			if (Bone == INDEX_NONE) continue;
			FTransform Reference = Skeleton.GetRefBonePose()[Bone];
			for (int32 Parent = Skeleton.GetParentIndex(Bone); Parent != INDEX_NONE; Parent = Skeleton.GetParentIndex(Parent))
				Reference *= Skeleton.GetRefBonePose()[Parent];
			auto* Box = NewObject<UBoxComponent>(this, *FString::Printf(TEXT("BossHit_%d"), Index));
			if (bStasis)
			{
				// Each peer constructs the same numbered zones. Moving armor is never a walkable platform.
				Box->SetNetAddressable();
				Box->CanCharacterStepUpOn = ECB_No;
				Box->SetWalkableSlopeOverride(FWalkableSlopeOverride(WalkableSlope_Unwalkable, 0));
			}
			Box->SetupAttachment(Mesh, Zone.Bone);
			Box->SetRelativeTransform(FTransform(Zone.Center).GetRelativeTransform(Reference));
			Box->SetBoxExtent(Zone.HalfExtent);
			Box->SetCollisionObjectType(ECC_WorldDynamic);
			Box->SetCollisionResponseToAllChannels(ECR_Ignore);
			Box->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
			Box->SetCollisionResponseToChannel(ECC_Pawn, Zone.bBlocksMovement ? ECR_Block : ECR_Ignore);
			Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
			Box->SetGenerateOverlapEvents(false);
			Box->SetCanEverAffectNavigation(false);
			Box->ComponentTags.Add(*FString::FromInt(Index));
			Box->RegisterComponent();
			DamageBodies.Add(Box);
		}
	}
	if (HasAuthority())
	{
		Health->OnDeath.AddDynamic(this, &ThisClass::OnDied);
		Health->OnDamaged.AddDynamic(this, &ThisClass::OnDamaged);
	}
	RefreshAction();
	if (GetNetMode() != NM_DedicatedServer && GetGameInstance())
		for (ULocalPlayer* Local : GetGameInstance()->GetLocalPlayers())
			if (APlayerController* PC = Local->GetPlayerController(GetWorld()))
			{
				auto* Hud = CreateWidget<UJTSBossHealthWidget>(PC);
				Hud->SetBoss(this);
				Hud->AddToPlayerScreen(12);
				HudWidgets.Add(Hud);
			}
}

void AJTSPlanetBoss::InitializeOnPlanet(AJTSPlanetAnchor* Planet, AJTSInteriorZone* ArenaZone, bool bStartDormant)
{
	if (!HasAuthority() || !Planet || Combat->GetPlanet()) return;
	BaseHealth = Health->GetMaxHealth();
	RefreshPartyHealth();
	Combat->Initialize(Planet, ArenaZone, bStartDormant);
	PhaseComponent->ResetPhases();
}

void AJTSPlanetBoss::RefreshPartyHealth()
{
	if (!HasAuthority() || BaseHealth <= 0 || Combat->IsEncounterActive() || Health->IsDead()) return;
	int32 Players = 0;
	for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
		if (It->Get() && It->Get()->GetPawn()) ++Players;
	const float Maximum = BaseHealth + ExtraPlayerHealth * FMath::Clamp(Players - 1, 0, 3);
	if (Maximum != Health->GetMaxHealth() || Maximum != Health->GetHealth())
		Health->SetMaxHealth(Maximum, true);
}

void AJTSPlanetBoss::ResetEncounter()
{
	if (!HasAuthority() || Health->IsDead() || !Combat->IsEncounterActive()) return;
	Combat->ResetCombat();
	PhaseComponent->ResetPhases();
	Health->RestoreAuthoritativeHealth(Health->GetMaxHealth());
	ForceNetUpdate();
}

bool AJTSPlanetBoss::ShouldShowHealthBar(const APawn* LocalPawn) const
{
	return Combat->IsEncounterActive() && (Combat->UsesDormantIdle() || Combat->GetAction() != EJTSBossAction::Emerge)
		&& Combat->GetAction() != EJTSBossAction::Death && !Health->IsDead()
		&& UJTSBossCombatComponent::IsLivingParticipant(LocalPawn)
		&& Combat->IsInEncounterArea(LocalPawn->GetActorLocation(), HudRange);
}

float AJTSPlanetBoss::TakeDamage(float Damage, const FDamageEvent& Event, AController* EventInstigator, AActor* Causer)
{
	if (!HasAuthority() || Health->IsDead() || !Combat->IsDamageable() || !FMath::IsFinite(Damage) || Damage <= 0) return 0;
	const APawn* Attacker = EventInstigator ? EventInstigator->GetPawn().Get() : Cast<APawn>(Causer);
	if (Attacker && Combat->GetArenaZone() && !Combat->IsInEncounterArea(Attacker->GetActorLocation(), 0)) return 0;
	if (Combat->IsDormant())
	{
		auto* Encounter = Cast<AJTSNestBossEncounter>(GetOwner());
		if (!Encounter || !Encounter->TryWakeFromHit(this, Attacker)) return 0;
	}
	if (Combat->IsScripted())
	{
		TOptional<FVector> Point;
		if (Event.IsOfType(FPointDamageEvent::ClassID))
			Point = static_cast<const FPointDamageEvent&>(Event).HitInfo.ImpactPoint;
		TGuardValue<TOptional<FVector>> Guard(ScriptedImpact, Point);
		// The final damage filter owns armor and thresholds, including bypass hits.
		return Super::TakeDamage(Damage, Event, EventInstigator, Causer);
	}
    if (auto* P=FindComponentByClass<UJTSBossPhaseComponent>()) { if (!P->AllowsDamageFrom(Causer)) return 0; P->DamageArmor(Damage); }
	float Multiplier = 1;
	FName HitBone;
	const UPrimitiveComponent* HitComponent = nullptr;
	const auto* Point = Event.IsOfType(FPointDamageEvent::ClassID) ? &static_cast<const FPointDamageEvent&>(Event) : nullptr;
	if (Point) HitComponent = Point->HitInfo.GetComponent();
	const UBoxComponent* ContactBox = nullptr;
	// Melee's authoritative contact already validates reach/occlusion. Resolve the nearest moving part.
	float Best = TNumericLimits<float>::Max();
	for (const UBoxComponent* Box : DamageBodies)
	{
		if (!Box || Box->ComponentTags.IsEmpty()) continue;
		const int32 Index = FCString::Atoi(*Box->ComponentTags[0].ToString());
		if (!HitZones.IsValidIndex(Index)) continue;
		float Distance = 0;
		if (HitComponent) { if (HitComponent != Box) continue; }
		else if (Causer)
		{
			const FVector Local = Box->GetComponentTransform().InverseTransformPosition(Causer->GetActorLocation() + Causer->GetActorUpVector() * 50);
			Distance = (Local.GetAbs() - Box->GetUnscaledBoxExtent()).ComponentMax(FVector::ZeroVector).SizeSquared();
		}
		if (Distance < Best) { Best = Distance; ContactBox = Box; Multiplier = HitZones[Index].DamageMultiplier; HitBone = HitZones[Index].Bone; }
	}
    const auto* Phase=FindComponentByClass<UJTSBossPhaseComponent>();
    if (Combat->IsVulnerable() && (!Phase || Phase->Phases.IsEmpty())) Multiplier *= 1.35f;
	auto* Stasis = FindComponentByClass<UJTSBossStasisCombatComponent>();
	if (Phase && !Stasis) Multiplier *= Phase->GetDamageMultiplier();
	const float Before = Health->GetHealth();
	const float Incoming = Stasis ? Stasis->ResolveDamage(Damage, Multiplier, HitBone) : Damage * Multiplier;
	const float Result = Super::TakeDamage(Incoming, Event, EventInstigator, Causer);
	if (Stasis && Before > Health->GetHealth() && !Health->IsDead())
	{
		FHitResult Melee;
		const FHitResult* Contact = Point ? &Point->HitInfo : nullptr;
		FVector Direction = Point ? FVector(Point->ShotDirection) : FVector::ZeroVector;
		if (!Point && Attacker && ContactBox && Combat->GetAction() == EJTSBossAction::Stagger)
		{
			const FVector Source = Attacker->GetActorLocation() + GetActorUpVector() * 50;
			if (ContactBox->GetClosestPointOnCollision(Source, Melee.ImpactPoint) > 0)
			{
				Direction = (Melee.ImpactPoint - Source).GetSafeNormal();
				Contact = &Melee;
			}
		}
		Stasis->HitPart(HitBone, Before - Health->GetHealth(), Attacker, Contact, Direction);
	}
	return Result;
}

void AJTSPlanetBoss::RefreshAction()
{
	const auto Action = Combat->GetAction();
	const bool bPresent = Combat->IsEncounterActive() || Combat->IsDormant();
	Mesh->SetVisibility(bPresent && !bCorpseSeparated);
	for (UBoxComponent* Body : DamageBodies)
	{
		Body->SetCollisionEnabled(bPresent && Action != EJTSBossAction::Death ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
		const int32 Index = FCString::Atoi(*Body->ComponentTags[0].ToString());
		if (HitZones.IsValidIndex(Index) && HitZones[Index].bBlocksMovement && !HitZones[Index].NonBlockingActions.IsEmpty())
			Body->SetCollisionResponseToChannel(ECC_Pawn, HitZones[Index].NonBlockingActions.Contains(Action) ? ECR_Ignore : ECR_Block);
	}
	if (!Combat->IsEncounterActive())
	{
		MotionBuffer.Reset();
		// Movement can arrive before the action notify. Apply the return teleport without interpolation.
		if (Combat->IsDormant() && !HasAuthority() && HasActorBegunPlay()) PostNetReceiveLocationAndRotation();
	}
	if (!bPresent)
	{
		FindComponentByClass<UJTSBossEmergenceFeedbackComponent>()->RefreshAction();
		return;
	}
	auto* Stasis = FindComponentByClass<UJTSBossStasisPresentationComponent>();
	auto* Clip = Animations.FindRef(Action).Get();
	if (Combat->IsLeftSwipe() && Combat->LeftSwipe) Clip = Combat->LeftSwipe;
	if (Stasis && Action == EJTSBossAction::ClawSwipe && Stasis->LeftClawSwipe
		&& (Combat->GetSecondAim() | GetActorRightVector()) < 0)
		Clip = Stasis->LeftClawSwipe;
	if (Clip)
	{
		const bool bLoop = Combat->IsDormant() || Action == EJTSBossAction::Idle || Action == EJTSBossAction::Walk || Action == EJTSBossAction::TurnLeft || Action == EJTSBossAction::TurnRight;
		Mesh->PlayAnimation(Clip, bLoop);
		const float Duration = Combat->GetActionDuration();
		const float Rate = Duration > 0 ? Clip->GetPlayLength() / Duration : 1;
		Mesh->SetPlayRate(Rate);
		const float Position = Combat->GetActionElapsed() * Rate;
		Mesh->SetPosition(bLoop ? FMath::Fmod(Position, Clip->GetPlayLength()) : FMath::Min(Position, Clip->GetPlayLength()), false);
	}
	if (Stasis)
		Stasis->Refresh(bPresent && !bCorpseSeparated, Action);
	if (Action == EJTSBossAction::Death && !FindComponentByClass<UJTSBossStasisPresentationComponent>())
	{
		Mesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Mesh->SetCollisionResponseToAllChannels(ECR_Ignore);
		Mesh->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);
		FindComponentByClass<UJTSBossDeathPresentationComponent>()->BeginDeath();
		OnRep_CorpseSeparated();
	}
	FindComponentByClass<UJTSBossEmergenceFeedbackComponent>()->RefreshAction();
}

void AJTSPlanetBoss::OnDied(AController*, AActor*)
{
	if(!HasAuthority()) return;
	Combat->Die(); ForceNetUpdate();
	// The stasis corpse stays intact at the last animation frame, including its slack chains.
	if (FindComponentByClass<UJTSBossStasisPresentationComponent>()) return;
	GetWorldTimerManager().SetTimer(CorpseSeparationTimer,this,&ThisClass::SeparateCorpse,
		FMath::Max(.1f,Combat->GetActionDuration()+.1f),false);
}
FText AJTSPlanetBoss::GetMeleeTargetDisplayName_Implementation() const
{ const auto* P=FindComponentByClass<UJTSBossPhaseComponent>(); return P && !P->Phases.IsEmpty()?DisplayName:UJTSDiscoveryComponent::DisplayName(this,EJTSItemId::MoonAntCorpse,SpecimenId); }
bool AJTSPlanetBoss::CanInteract_Implementation(APawn* Pawn) const
{
    const auto* P=FindComponentByClass<UJTSBossPhaseComponent>(); return !Health->IsDead() && P && P->CanFlip(Pawn);
}
FText AJTSPlanetBoss::GetInteractionPrompt_Implementation(APawn*) const
{
    return NSLOCTEXT("JTS","FlipBoss","[?? E] ?? ? ???????????");
}
float AJTSPlanetBoss::GetInteractionHoldDuration_Implementation(APawn*) const
{
    return UJTSBossPhaseComponent::SoloFlipHoldSeconds;
}
void AJTSPlanetBoss::SetInteractionHeld_Implementation(APawn* Pawn, bool bHeld)
{
    if (auto* Phase=FindComponentByClass<UJTSBossPhaseComponent>()) Phase->SetFlipHeld(Pawn,bHeld);
}
void AJTSPlanetBoss::Interact_Implementation(APawn* Pawn)
{
    if (auto* Phase=FindComponentByClass<UJTSBossPhaseComponent>()) Phase->FinishSoloFlip(Pawn);
}
void AJTSPlanetBoss::SeparateCorpse()
{
	if(bKeepIntactCorpse || !HasAuthority() || bCorpseSeparated || !Health->IsDead()) return;
	const auto* Discovery=UJTSDiscoveryComponent::Find(this);
	const auto* Catalog=Discovery?Discovery->GetCatalog():nullptr;
	const auto* Entry=Catalog?Catalog->Find(EJTSItemId::MoonAntCorpse,SpecimenId):nullptr;
	if(!Entry) return;
	const auto Parts=UJTSCorpseMeshComponent::GetPartBounds(*Entry,GetWorld());
	if(Parts.IsEmpty()) return;
	AJTSPlanetAnchor* Planet=Combat->GetPlanet();
	TArray<AJTSWorldPickupActor*> Spawned;
	for(int32 Index=0;Index<Parts.Num();++Index)
	{
		auto Sample=UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::MoonAntCorpse,1);
		Sample.SpecimenId=SpecimenId; Sample.CorpsePartIndex=Index;
		UJTSDiscoveryComponent::StampPickup(this,Sample,Parts[Index].GetSize().GetMax(),0);
		const FTransform Pose(Mesh->GetComponentQuat(),Mesh->GetComponentTransform().TransformPosition(Parts[Index].GetCenter()));
		AJTSWorldPickupActor* Part = nullptr;
		if (AJTSInteriorZone::FindAt(GetWorld(), GetActorLocation()))
		{
			Part = AJTSWorldPickupActor::SpawnGameplayDrop(GetWorld(), Sample, GetActorLocation(), nullptr, this, Mesh->GetForwardVector());
		}
		else
		{
			Part = GetWorld()->SpawnActorDeferred<AJTSWorldPickupActor>(AJTSWorldPickupActor::StaticClass(), Pose, Planet, nullptr,
				ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
			if (Part)
			{
				Part->InitializeItemInstance(Sample);
				Part->FinishSpawning(Pose);
				if (Planet) Part->PlaceOnPlanetSurface(Planet, Pose.GetLocation(), Mesh->GetForwardVector());
			}
		}
		if (!Part) { for (auto* P : Spawned) P->Destroy(); return; }
		Part->SetLifeSpan(FMath::Max(60.f,CorpseRetentionSeconds)); Spawned.Add(Part);
	}
	bCorpseSeparated=true; OnRep_CorpseSeparated(); ForceNetUpdate();
}
void AJTSPlanetBoss::OnRep_CorpseSeparated()
{
	if(!bCorpseSeparated) return;
	Mesh->SetVisibility(false); Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}
void AJTSPlanetBoss::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{ Super::GetLifetimeReplicatedProps(OutLifetimeProps); DOREPLIFETIME(AJTSPlanetBoss,bCorpseSeparated); DOREPLIFETIME(AJTSPlanetBoss,bKeepIntactCorpse); }
void AJTSPlanetBoss::OnDamaged(float, float, float Damage, AActor*)
{
	if (Combat->IsScripted())
	{
		if (const auto* Encounter = Cast<AJTSNestBossEncounter>(GetOwner()))
			if (auto* Director = Encounter->FindComponentByClass<UJTSNoctisComponent>())
			{
				if (Encounter->ActiveBoss != this) return;
				Director->HitFX(ScriptedImpact.Get(Mesh->Bounds.Origin), Director->ArmorClosed());
				Director->UpdateThreshold();
			}
		return;
	}
	// Switch before another hit (including another pellet in this frame) can see the old armor.
	if (FindComponentByClass<UJTSBossStasisCombatComponent>()) PhaseComponent->EvaluateHealthPhase();
	Combat->ReactToDamage(Damage);
}
bool AJTSPlanetBoss::CanReceiveMeleeHit_Implementation(APawn*) const { return !Health->IsDead() && Combat->IsDamageable(); }
void AJTSPlanetBoss::ReceiveMeleeHit_Implementation(APawn* Pawn, EJTSMeleeAttackType Type)
{
	if (HasAuthority()) UGameplayStatics::ApplyDamage(this, Type == EJTSMeleeAttackType::Punch ? 8 : 20, Pawn ? Pawn->GetController() : nullptr, Pawn, nullptr);
}
FText AJTSPlanetBoss::GetMeleeTargetPrompt_Implementation(APawn*) const { return FText::FromString(TEXT("攻击")); }
FVector AJTSPlanetBoss::GetMeleeTargetAnchorWorldLocation_Implementation() const { return Mesh->GetSocketLocation(TEXT("head")); }
void AJTSPlanetBoss::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(CorpseSeparationTimer);
	}
	for (UJTSBossHealthWidget* Hud : HudWidgets) if (Hud) Hud->RemoveFromParent();
	Super::EndPlay(Reason);
}
void AJTSPlanetBoss::Tick(float Dt)
{
	Super::Tick(Dt);
	FVector Location; FQuat Rotation;
	if (!HasAuthority() && Combat->IsEncounterActive() && MotionBuffer.Sample(GetWorld()->GetTimeSeconds(), .08f, Location, Rotation))
		SetActorLocationAndRotation(Location, Rotation, false);
}
void AJTSPlanetBoss::OnRep_ReplicatedMovement()
{
	if (HasAuthority() || !GetWorld() || !Combat->IsEncounterActive()) { Super::OnRep_ReplicatedMovement(); return; }
	const FRepMovement& Snapshot = GetReplicatedMovement();
	MotionBuffer.Push(GetWorld()->GetTimeSeconds(), FRepMovement::RebaseOntoLocalOrigin(Snapshot.Location, this), Snapshot.Rotation.Quaternion(), Snapshot.LinearVelocity);
}
