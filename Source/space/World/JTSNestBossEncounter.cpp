#include "space/World/JTSNestBossEncounter.h"
#include "EngineUtils.h"
#include "space/World/JTSNoctisComponent.h"
#include "space/World/JTSNoctisAdds.h"
#include "space/Planets/Mars/JTSMineSettlement.h"
#include "Engine/TriggerBox.h"
#include "space/World/Facility/JTSFacilityController.h"
#include "space/World/Facility/JTSAutomaticAccessDoor.h"
#include "space/Components/JTSFacilityConditionComponent.h"
#include "space/World/Facility/JTSInteriorZone.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Math/RotationMatrix.h"
#include "Net/UnrealNetwork.h"
#include "ProceduralMeshComponent.h"
#include "TimerManager.h"
#include "space/Characters/JTSPlanetBoss.h"
#include "space/World/JTSPlanetAnchor.h"
#include "space/World/JTSPlanetEcologyHabitat.h"
#include "space/Components/JTSPlanetSurfaceScatterComponent.h"
#include "space/World/JTSPlanetDistributionData.h"
#include "Engine/GameInstance.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Components/JTSBossPhaseComponent.h"
#include "space/Components/JTSBossStasisCombatComponent.h"
#include "space/Components/JTSBossStasisPresentationComponent.h"
#include "space/Items/JTSExpeditionKeyPickup.h"
#include "space/Systems/JTSExpeditionSubsystem.h"

AJTSNestBossEncounter::AJTSNestBossEncounter()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
    Noctis = CreateDefaultSubobject<UJTSNoctisComponent>(TEXT("Noctis"));
    Adds = CreateDefaultSubobject<UJTSNoctisAdds>(TEXT("NoctisAdds"));
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	Conditions=CreateDefaultSubobject<UJTSFacilityConditionComponent>(TEXT("Conditions"));
	Ridges = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("SurfaceRidges"));
	Ridges->SetupAttachment(RootComponent);
	Ridges->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Ridges->SetGenerateOverlapEvents(false);
	Ridges->SetCanEverAffectNavigation(false);
	Ridges->SetCastShadow(false);
}
void AJTSNestBossEncounter::BeginPlay()
{
	Super::BeginPlay();
	// The level anchors are the original encounter layout. Use the same baked surface poses
	// as scatter on both peers before the first ridge build, even if the planet activates later.
	if (!bRoomTrigger && Planet)
	{
		for (AJTSPlanetEcologyHabitat* Nest : Nests)
		{
			if (!IsValid(Nest) || !Nest->bDestructibleEntrance || !Nest->SurfaceScatter) continue;
			const auto* Scatter = Nest->SurfaceScatter.Get();
			const auto* Data = Scatter->DistributionData.Get();
			if (!Data || Data->IsCapturing()) continue;
			const FName Key = Scatter->LayoutKey.IsNone() ? Nest->GetFName() : Scatter->LayoutKey;
			if (const auto* Layout = Data->FindScatter(Key))
				Nest->SetActorTransform(Layout->OwnerPose, false, nullptr, ETeleportType::TeleportPhysics);
		}
	}
	RebuildRidges();
    if (Noctis->IsConfigured())
    {
        bAlwaysRelevant = true;
        SetNetUpdateFrequency(30);
        OnRep_ArenaClosed();
    }
	RewardOrigin = GetActorLocation();
	if (bRoomTrigger && !bLockArenaOnEnter) OnRep_ArenaClosed();
	if (HasAuthority() && GetGameInstance())
		if (const auto* Expedition = GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>())
			if (!EncounterId.IsNone() && Expedition->GetSnapshot().DefeatedEncounterIds.Contains(EncounterId))
			{
				bTriggered = true;
				OpenDefeatFacility();
				GetWorldTimerManager().SetTimer(RewardTimer, this, &ThisClass::SpawnReward, .5f);
				return;
			}
	if (HasAuthority()) GetWorldTimerManager().SetTimer(CheckTimer, this, &ThisClass::CheckNests, .25f, true, 1);
}
bool AJTSNestBossEncounter::AreAllNestsDestroyed() const
{
	if (Nests.IsEmpty()) return false;
	int32 Count=0;
	for (const AJTSPlanetEcologyHabitat* Nest : Nests) if (IsValid(Nest) && Nest->IsEntranceBlocked()) ++Count;
	return Count >= (MinimumDestroyedNests>0?MinimumDestroyedNests:Nests.Num());
}
bool AJTSNestBossEncounter::HasLivingParticipant(bool bCheckActivation) const
{
	if (!IsValid(TriggerRoom)) return false;
	for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		const auto* Controller = It->Get();
		const APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
		if (!UJTSBossCombatComponent::IsLivingParticipant(Pawn) || !TriggerRoom->Contains(Pawn->GetActorLocation())) continue;
		// Keep the entrant clear of the closing door but allow the entire deck during combat.
        if (bCheckActivation && Noctis->IsConfigured() && !TriggerRoom->Contains(Pawn->GetActorLocation(), 140)) continue;
        if (!bCheckActivation || !IsValid(ActivationVolume)) return true;
		const auto* Box = CastChecked<UBoxComponent>(ActivationVolume->GetCollisionComponent());
		const FVector Local = Box->GetComponentTransform().InverseTransformPosition(Pawn->GetActorLocation()).GetAbs();
		const FVector Extent = Box->GetUnscaledBoxExtent();
		if (Local.X <= Extent.X && Local.Y <= Extent.Y && Local.Z <= Extent.Z) return true;
	}
	return false;
}
void AJTSNestBossEncounter::OnRep_ArenaClosed()
{
    for (const auto& Door : ArenaDoors) if (IsValid(Door))
    {
        if (auto* Leaves = Cast<AJTSAutomaticAccessDoor>(Door))
        {
            Leaves->SetEncounterLocked(bArenaClosed);
            continue;
        }
        // Keep the room's blocker open even if planet streaming re-enables its actor.
        if (auto* Blocker = Cast<UStaticMeshComponent>(Door->GetRootComponent()))
        {
            Door->SetActorEnableCollision(true);
            Blocker->SetVisibility(bArenaClosed && !Noctis->IsConfigured());
            Blocker->SetCollisionEnabled(bArenaClosed ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
        }
        Door->SetActorHiddenInGame(!bArenaClosed);
        Door->SetActorEnableCollision(bArenaClosed);
    }
}
void AJTSNestBossEncounter::CheckNests()
{
	if (!HasAuthority()) return;
	if (bTriggered)
	{
		if (bRoomTrigger && !Noctis->Committed() && !HasLivingParticipant())
		{
			if (IsValid(ActiveBoss) && !ActiveBoss->Health->IsDead())
			{
				if (bLockArenaOnEnter && !bPreSpawnDormant)
				{
					ActiveBoss->Destroy();
					ActiveBoss = nullptr;
				}
				else ActiveBoss->ResetEncounter();
				RearmRoom();
			}
			else if (GetWorldTimerManager().IsTimerActive(WakeTimer)) RearmRoom();
		}
		return;
	}
	if (!Planet || !BossClass) return;
	if (bRoomTrigger && bPreSpawnDormant)
	{
		// The room floor may still be streamed out. Retry on the existing encounter timer.
		if (!IsValid(TriggerRoom) || !TriggerRoom->GetActorEnableCollision()) return;
		if (!IsValid(ActiveBoss) && !SpawnBoss(true)) return;
		ActiveBoss->RefreshPartyHealth();
	}
	if (!Conditions->IsSatisfied() || (bRoomTrigger ? !HasLivingParticipant(true) : !AreAllNestsDestroyed())) return;
	TriggerEncounter();
}
bool AJTSNestBossEncounter::TryWakeFromHit(AJTSPlanetBoss* Boss, const APawn* Attacker)
{
	if (!HasAuthority() || bTriggered || !bRoomTrigger || !bPreSpawnDormant || !IsValid(Boss)
		|| Boss != ActiveBoss || !Boss->Combat->IsDormant() || !Conditions->IsSatisfied()
		|| !UJTSBossCombatComponent::IsLivingParticipant(Attacker) || !Attacker->IsPlayerControlled()
		|| !IsValid(TriggerRoom) || !TriggerRoom->Contains(Attacker->GetActorLocation())) return false;
	TriggerEncounter();
	return Boss->Combat->IsEncounterActive();
}
void AJTSNestBossEncounter::TriggerEncounter()
{
	bTriggered = true;
	bArenaClosed = bRoomTrigger && bLockArenaOnEnter;
	OnRep_ArenaClosed();
	ForceNetUpdate();
	if (Noctis->IsConfigured() || (bRoomTrigger && bPreSpawnDormant)) WakeBoss();
	else GetWorldTimerManager().SetTimer(WakeTimer, this, &ThisClass::WakeBoss, FMath::Max(.01f, WakeDelay));
}
void AJTSNestBossEncounter::RearmRoom()
{
    if (Noctis->IsConfigured()) Noctis->Stop(false);
	GetWorldTimerManager().ClearTimer(WakeTimer);
	bTriggered = false;
	bArenaClosed = false;
	OnRep_ArenaClosed();
	ForceNetUpdate();
}
void AJTSNestBossEncounter::WakeBoss()
{
	if (!HasAuthority() || !Planet || !BossClass) return;
	if (bRoomTrigger && !HasLivingParticipant()) { RearmRoom(); return; }
	if (IsValid(ActiveBoss))
	{
		if (ActiveBoss->Combat->IsDormant()) ActiveBoss->RefreshPartyHealth();
		ActiveBoss->Combat->Wake();
	}
	else if (!SpawnBoss(false)) { RearmRoom(); return; }
	if (Noctis->IsConfigured()) Noctis->Start();
	if (!WakeFlag.IsNone() && GetGameInstance())
		if (auto* Expedition = GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>())
			Expedition->SetFacilityFlag(WakeFlag);
}
bool AJTSNestBossEncounter::SpawnBoss(bool bDormant)
{
	const auto* Arena = bRoomTrigger ? TriggerRoom.Get() : nullptr;
	// The foundry sits below two other decks. Never fall back to the planetary surface.
	const bool bFoundry = RewardClass && RewardClass.GetDefaultObject()->ImportantItemId == FJTSMineProgress::LogisticsChip();
	if (bFoundry)
	{
		const auto* Expedition = GetGameInstance() ? GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>() : nullptr;
		if (!IsValid(Arena) || !Arena->Contains(GetActorLocation()) || !Expedition ||
			!Expedition->GetSnapshot().Mine.HasProcessingAuthority()) return false;
	}
	FVector SpawnPoint = GetActorLocation();
	const float Inset = Arena ? BossClass.GetDefaultObject()->Combat->GetArenaInset() : 0;
	if (Arena) SpawnPoint = Arena->ClampToBounds(SpawnPoint, Inset + 1);
	FJTSPlanetSurfaceHit Surface;
	if (!AJTSInteriorZone::ProjectGameplayGround(Planet, SpawnPoint, Surface)
		|| (Arena && !Arena->Contains(Surface.ImpactPoint, Inset))) return false;
	FActorSpawnParameters Params;
	Params.Owner = this;
	Params.OverrideLevel = GetLevel();
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const FVector Up = AJTSInteriorZone::GetGameplayUp(*Planet, Surface.ImpactPoint);
	const FTransform Pose(FRotationMatrix::MakeFromZX(Up, GetActorForwardVector()).ToQuat(), Surface.ImpactPoint);
	ActiveBoss = GetWorld()->SpawnActor<AJTSPlanetBoss>(BossClass, Pose, Params);
	if (ActiveBoss)
	{
		if (!bRoomTrigger) GetWorldTimerManager().ClearTimer(CheckTimer);
        if (auto* Phase=ActiveBoss->FindComponentByClass<UJTSBossPhaseComponent>())
            if (const auto* E=GetGameInstance() ? GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>() : nullptr)
                for (const auto& M:RemainingNestModifiers) if (!M.EntranceId.IsNone() && !E->IsEntranceBlocked(M.EntranceId))
                { Phase->EncounterArmor=FMath::Min(Phase->EncounterArmor,M.ArmorMultiplier); if (M.SummonClass) { Phase->BonusSummonClass=M.SummonClass; Phase->BonusSummonCount=M.SummonCount; } }
		for (TActorIterator<AJTSMineSettlement> It(GetWorld()); It; ++It)
            if (!EncounterId.IsNone() && It->King == EncounterId) ActiveBoss->bKeepIntactCorpse = true;
        ActiveBoss->Health->OnDeath.AddDynamic(this, &ThisClass::OnBossDefeated);
		ActiveBoss->InitializeOnPlanet(Planet, bRoomTrigger ? TriggerRoom.Get() : nullptr, bDormant);
	}
	ForceNetUpdate();
	return IsValid(ActiveBoss);
}
void AJTSNestBossEncounter::GrantDebugDefeat()
{
	const auto* Expedition = GetGameInstance() ? GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>() : nullptr;
	if (!HasAuthority() || !Expedition || EncounterId.IsNone()
		|| Expedition->GetSnapshot().DefeatedEncounterIds.Contains(EncounterId)) return;

	bTriggered = true;
	GetWorldTimerManager().ClearTimer(WakeTimer);
	if (IsValid(ActiveBoss))
	{
		ActiveBoss->Destroy();
		ActiveBoss = nullptr;
	}
	OnBossDefeated(nullptr, nullptr);
}

void AJTSNestBossEncounter::OnBossDefeated(AController*, AActor*)
{
	if (!HasAuthority()) return;
    GetWorldTimerManager().ClearTimer(CheckTimer);
    bArenaClosed=false; OnRep_ArenaClosed(); ForceNetUpdate();
	RewardOrigin = IsValid(ActiveBoss) ? ActiveBoss->GetActorLocation() : GetActorLocation();
	OpenDefeatFacility();
	if (GetGameInstance())
		if (auto* Expedition = GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>()) Expedition->MarkEncounterDefeated(EncounterId);
	if (Noctis->IsConfigured())
    {
        Noctis->Stop(true);
        return;
    }
    if (IsValid(ActiveBoss) && ActiveBoss->bKeepIntactCorpse)
        for (TActorIterator<AJTSMineSettlement> It(GetWorld()); It; ++It)
            if (It->King == EncounterId) It->DropScent(*ActiveBoss);
    const auto* Stasis = IsValid(ActiveBoss) ? ActiveBoss->FindComponentByClass<UJTSBossStasisCombatComponent>() : nullptr;
	const float Delay = Stasis ? Stasis->CollarReleaseTime() : RewardDelay;
	if (Delay > 0) GetWorldTimerManager().SetTimer(RewardTimer, this, &ThisClass::SpawnReward, Delay);
	else SpawnReward();
}
void AJTSNestBossEncounter::OpenDefeatFacility()
{
	if (!IsValid(DefeatFacility) || !GetGameInstance()) return;
	if (auto* Expedition = GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>())
	{
		Expedition->SetFacilityFlag(DefeatFacility->CompletedFlag);
		DefeatFacility->ApplyGrantedCompletion();
	}
}
bool AJTSNestBossEncounter::FindRewardPose(FTransform& Pose) const
{
	FJTSPlanetSurfaceHit Hit;
	const FVector Heading = IsValid(ActiveBoss) ? ActiveBoss->GetActorForwardVector() : GetActorForwardVector();
	const auto* Stasis = IsValid(ActiveBoss) ? ActiveBoss->FindComponentByClass<UJTSBossStasisCombatComponent>() : nullptr;
	const double Scale = Stasis ? Stasis->BodyScale() : 1.;
	const FVector RewardPoint = RewardOrigin + Heading * (RewardForwardOffset * Scale);
	const bool bFoundry = RewardClass && RewardClass.GetDefaultObject()->ImportantItemId == FJTSMineProgress::LogisticsChip();
	if (bFoundry && !IsValid(TriggerRoom)) return false;
	if (!TriggerRoom)
	{
		if (!AJTSInteriorZone::ProjectGameplayGround(Planet, RewardPoint, Hit)) return false;
		Pose = FTransform(Planet->MakeSurfaceAlignedRotation(Hit.ImpactPoint, Heading), Hit.ImpactPoint + Hit.ImpactNormal * 18);
		return true;
	}
	const FTransform& Room = TriggerRoom->GetActorTransform();
	const double Height = FMath::Max(0., TriggerRoom->Bounds->GetUnscaledBoxExtent().Z - 40.);
	const FVector Up = AJTSInteriorZone::GetGameplayUp(*Planet, RewardOrigin);
	const FVector Right = (Up ^ Heading).GetSafeNormal();
	const bool bSliding = Stasis != nullptr;
	TOptional<FTransform> ClearFloor;
	// At a wall or pillar, try either side of the head before moving farther around the body.
	for (const double Lateral : {0., -175., 175., -260., 260., -350., 350., -460., 460.})
	{
		if (!bSliding && !bFoundry && Lateral != 0) break;
		FVector Local = Room.InverseTransformPosition(TriggerRoom->ClampToBounds(RewardPoint + Right * (Lateral * Scale), 115.f * Scale));
		Local.Z = FMath::Clamp(Local.Z, -Height, Height);
		if (!AJTSInteriorZone::ProjectFloor(Planet, Room.TransformPosition(Local), Hit)) continue;
		if (bFoundry && !TriggerRoom->Contains(Hit.ImpactPoint, 40.f)) continue;
		const FTransform Candidate(FRotationMatrix::MakeFromZX(Hit.ImpactNormal, Heading).ToQuat(), Hit.ImpactPoint + Hit.ImpactNormal * 18);
		if (bSliding)
		{
			const FVector Delta = Hit.ImpactPoint - RewardOrigin;
			// A clamp against the wall can push the landing back beneath the head.
			if ((Delta | Heading) < 375 * Scale && FMath::Abs(Delta | Right) < 255 * Scale) continue;
			FCollisionQueryParams Query(SCENE_QUERY_STAT(BossRewardLanding), false, ActiveBoss);
			const FVector Probe = Hit.ImpactPoint + Up * (100 * Scale);
			if (GetWorld()->OverlapAnyTestByObjectType(Probe, FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic),
				FCollisionShape::MakeSphere(92.f * Scale), Query)) continue;
			const auto* Collar = ActiveBoss->FindComponentByClass<UJTSBossStasisPresentationComponent>();
			if (Collar && GetWorld()->LineTraceTestByObjectType(Collar->GetComponentLocation(), Probe,
				FCollisionObjectQueryParams(ECC_WorldStatic), Query))
			{
				// If the neck itself clips a pillar every ray can start blocked. Keep the nearest usable floor.
				if (!ClearFloor.IsSet()) ClearFloor = Candidate;
				continue;
			}
		}
		Pose = Candidate;
		return true;
	}
	if (!ClearFloor.IsSet()) return false;
	Pose = ClearFloor.GetValue();
	return true;
}

void AJTSNestBossEncounter::SpawnReward()
{
	if (Noctis->IsConfigured() || !HasAuthority() || !Planet || !RewardClass || IsValid(ActiveReward)) return;
	const auto* Config = RewardClass.GetDefaultObject();
	if (!Config || Config->ImportantItemId.IsNone()) return;
	if (GetGameInstance())
		if (const auto* Expedition = GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>())
			if (Expedition->GetSnapshot().ImportantItemIds.Contains(Config->ImportantItemId)) return;
	auto* Stasis = IsValid(ActiveBoss) ? ActiveBoss->FindComponentByClass<UJTSBossStasisCombatComponent>() : nullptr;
	FTransform Pose;
	if (PendingRewardPose.IsSet()) Pose = PendingRewardPose.GetValue();
	else if (!FindRewardPose(Pose))
	{
		// A restored encounter can begin before the planet's interior floor collision is streamed in.
		if (TriggerRoom) GetWorldTimerManager().SetTimer(RewardTimer, this, &ThisClass::SpawnReward, .5f);
		return;
	}
	if (Stasis)
	{
		const float Age = ActiveBoss->Combat->GetActionElapsed();
		const float Release = Stasis->CollarReleaseTime();
		if (Age >= Release && !Stasis->IsCollarDetached())
		{
			PendingRewardPose = Pose;
			Stasis->DetachCollar(Config->Mesh->GetRelativeTransform() * Pose);
		}
		const float Next = Age < Release ? Release : Release + Stasis->SettleSeconds;
		if (Age < Next)
		{
			GetWorldTimerManager().SetTimer(RewardTimer, this, &ThisClass::SpawnReward, Next - Age);
			return;
		}
	}
	FActorSpawnParameters Params;
	// The two visuals can swap on arrival without waiting for the arena's ActiveBoss reference.
	Params.Owner = Stasis ? Stasis->GetOwner() : this;
	Params.OverrideLevel = GetLevel();
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ActiveReward = GetWorld()->SpawnActor<AJTSExpeditionKeyPickup>(RewardClass, Pose, Params);
}
void AJTSNestBossEncounter::RebuildRidges()
{
	Ridges->ClearAllMeshSections();
	if (bRoomTrigger || !Planet || Nests.IsEmpty()) return;
	const FVector Center = GetActorLocation();
	const FVector Up = Planet->GetRadialUpVector(Center);
	const FTransform Inverse = GetActorTransform().Inverse();
	int32 Section = 0;
	for (int32 NestIndex = 0; NestIndex < Nests.Num(); ++NestIndex)
	{
		const AJTSPlanetEcologyHabitat* Nest = Nests[NestIndex];
		if (!IsValid(Nest)) continue;
		const FVector Start = Nest->GetActorLocation();
		const FVector Direction = FVector::VectorPlaneProject(Start - Center, Up).GetSafeNormal();
		const FVector Side = FVector::CrossProduct(Up, Direction).GetSafeNormal();
		FJTSPlanetSurfaceHit End;
		if (!Planet->ProjectPointToSurface(Center + Direction * EndRingRadius, End)) continue;
		const float Length = FVector::Dist(Start, End.ImpactPoint);
		const int32 Steps = FMath::Clamp(FMath::CeilToInt(Length / 25.f), 24, 256);
		constexpr int32 Columns = 13;
		// Use the authored index, independent of local projection failures and spawn order.
		const float Seed = NestIndex * 17.37f + 5.23f;
		TArray<FVector> Vertices, Normals;
		TArray<FVector2D> UV;
		TArray<FLinearColor> Colors;
		TArray<int32> Triangles;
		bool bSupported = true;
		for (int32 Row = 0; Row <= Steps && bSupported; ++Row)
		{
			const float T = float(Row) / Steps;
			const float Fade = FMath::SmoothStep(0.f, .145f, T) * FMath::SmoothStep(0.f, .18f, 1.f - T);
			const float S = T * Length / 310.f;
			const auto Noise = [Seed, S](float Frequency, float Offset)
			{
				return FMath::PerlinNoise1D(Seed + S * Frequency + Offset);
			};
			const float Bend = 1.8f * Noise(.42f, 0) + .52f * Noise(1.05f, 3) + .14f * Noise(2.8f, 7);
			const FVector Mid = FMath::Lerp(Start, End.ImpactPoint, T) + Side * (RidgeHalfWidth * Bend * Fade);
			const float Width = RidgeHalfWidth * Fade * (1.28f + .62f * Noise(.94f, 22) + .28f * Noise(3.2f, 56));
			const float Deposit = FMath::SmoothStep(-.54f, .34f, Noise(1.37f, 41) + .35f * Noise(4.f, 10));
			for (int32 Column = 0; Column < Columns; ++Column)
			{
				const float Across = 2.f * Column / (Columns - 1) - 1.f;
				const float Bank = FMath::Abs(Across);
				const float Jag = Noise(3.7f, Across < 0 ? 85.f : 21.f);
				const float Edge = 1.f - FMath::SmoothStep(.18f, 1.f, Bank);
				const float Grain = FMath::PerlinNoise2D(FVector2D(S * 6.f, Seed + Across * 4.f));
				FJTSPlanetSurfaceHit Hit;
				if (!Planet->ProjectPointToSurface(Mid + Side * (Across * Width * (1.f + .23f * Jag)), Hit))
				{
					bSupported = false;
					break;
				}
				const float Lip = FMath::Max(0.f, 1.f - FMath::Square((Bank - .38f - .13f * Jag) * 3.2f));
				const float Relief = RidgeHeight * Lip * (.55f + Deposit + .52f * Grain);
				const float Lift = -.36f + Fade * Edge * (1.24f + Relief);
				const FVector Normal = Hit.ImpactNormal.GetSafeNormal();
				Vertices.Add(Inverse.TransformPosition(Hit.ImpactPoint + Normal * Lift));
				Normals.Add(Inverse.TransformVectorNoScale(Normal));
				UV.Add(FVector2D(S + Seed, Across * .5f + .5f));
				const float Density = FMath::Clamp(.30f + .63f * Deposit + .32f * Grain, .08f, 1.f);
				Colors.Add(FLinearColor(.44f + .35f * Lip + .16f * Grain, Edge, Fade, Edge * Fade * Density));
				if (Row < Steps && Column < Columns - 1)
				{
					// Both end rows converge to a point. Omit the collapsed half of each quad.
					const int32 I = Row * Columns + Column;
					if (Row > 0) Triangles.Append({I, I + Columns, I + 1});
					if (Row < Steps - 1) Triangles.Append({I + 1, I + Columns, I + Columns + 1});
				}
			}
		}
		if (!bSupported) continue;
		// Recover the slope of the displaced banks while keeping the tips aligned with the surface.
		for (int32 I = Columns; I < Vertices.Num() - Columns; ++I)
		{
			if (I % Columns == 0 || I % Columns == Columns - 1) continue;
			const FVector Along = Vertices[I + Columns] - Vertices[I - Columns];
			const FVector Cross = Vertices[I + 1] - Vertices[I - 1];
			const FVector Raised = (Cross ^ Along).GetSafeNormal();
			Normals[I] = FMath::Lerp(Normals[I], Raised, .8f * Colors[I].A).GetSafeNormal();
		}

		Ridges->CreateMeshSection_LinearColor(Section, Vertices, Triangles, Normals, UV, Colors, TArray<FProcMeshTangent>(), false);
		Ridges->SetMaterial(Section++, RidgeMaterial);
	}
}
void AJTSNestBossEncounter::EndPlay(const EEndPlayReason::Type Reason)
{
	GetWorldTimerManager().ClearTimer(CheckTimer);
	GetWorldTimerManager().ClearTimer(WakeTimer);
	GetWorldTimerManager().ClearTimer(RewardTimer);
	Super::EndPlay(Reason);
}
void AJTSNestBossEncounter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AJTSNestBossEncounter, ActiveBoss);
    DOREPLIFETIME(AJTSNestBossEncounter,bArenaClosed);
}
