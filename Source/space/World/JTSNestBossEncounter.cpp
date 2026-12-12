#include "space/World/JTSNestBossEncounter.h"
#include "Engine/TriggerBox.h"
#include "Components/BoxComponent.h"
#include "space/World/Facility/JTSFacilityController.h"
#include "space/Components/JTSFacilityConditionComponent.h"
#include "space/World/Facility/JTSInteriorZone.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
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
#include "space/Items/JTSExpeditionKeyPickup.h"
#include "space/Systems/JTSExpeditionSubsystem.h"

AJTSNestBossEncounter::AJTSNestBossEncounter()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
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
        // Keep the room's blocker open even if planet streaming re-enables its actor.
        if (auto* Blocker = Cast<UStaticMeshComponent>(Door->GetRootComponent()))
        {
            Door->SetActorEnableCollision(true);
            Blocker->SetVisibility(bArenaClosed);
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
		if (bRoomTrigger && !HasLivingParticipant())
		{
			if (IsValid(ActiveBoss) && !ActiveBoss->Health->IsDead())
			{
				if (bLockArenaOnEnter)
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
	if (!Planet || !BossClass || !Conditions->IsSatisfied()
		|| (bRoomTrigger ? !HasLivingParticipant(true) : !AreAllNestsDestroyed())) return;
	bTriggered = true;
	bArenaClosed = bRoomTrigger && bLockArenaOnEnter;
	OnRep_ArenaClosed();
	ForceNetUpdate();
	GetWorldTimerManager().SetTimer(WakeTimer, this, &ThisClass::WakeBoss, FMath::Max(.01f, WakeDelay));
}
void AJTSNestBossEncounter::RearmRoom()
{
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
		ActiveBoss->Combat->Wake();
		return;
	}
	const auto* Arena = bRoomTrigger ? TriggerRoom.Get() : nullptr;
	FVector SpawnPoint = GetActorLocation();
	const float Inset = Arena ? BossClass.GetDefaultObject()->Combat->GetArenaInset() : 0;
	if (Arena) SpawnPoint = Arena->ClampToBounds(SpawnPoint, Inset + 1);
	FJTSPlanetSurfaceHit Surface;
	if (!AJTSInteriorZone::ProjectGameplayGround(Planet, SpawnPoint, Surface)
		|| (Arena && !Arena->Contains(Surface.ImpactPoint, Inset))) { RearmRoom(); return; }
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
		ActiveBoss->Health->OnDeath.AddDynamic(this, &ThisClass::OnBossDefeated);
		ActiveBoss->InitializeOnPlanet(Planet, bRoomTrigger ? TriggerRoom.Get() : nullptr);
        if (!WakeFlag.IsNone() && GetGameInstance())
            if (auto* Expedition = GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>())
                Expedition->SetFacilityFlag(WakeFlag);
	}
	else RearmRoom();
	ForceNetUpdate();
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
	if (RewardDelay > 0) GetWorldTimerManager().SetTimer(RewardTimer, this, &ThisClass::SpawnReward, RewardDelay);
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
void AJTSNestBossEncounter::SpawnReward()
{
	if (!HasAuthority() || !Planet || !RewardClass || IsValid(ActiveReward)) return;
	const auto* Config = RewardClass.GetDefaultObject();
	if (!Config || Config->ImportantItemId.IsNone()) return;
	if (GetGameInstance())
		if (const auto* Expedition = GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>())
			if (Expedition->GetSnapshot().ImportantItemIds.Contains(Config->ImportantItemId)) return;
	FJTSPlanetSurfaceHit Hit;
	const FVector Heading = IsValid(ActiveBoss) ? ActiveBoss->GetActorForwardVector() : GetActorForwardVector();
	FVector RewardPoint=RewardOrigin+Heading*RewardForwardOffset;
	if (TriggerRoom)
	{
		const FTransform& RoomTransform = TriggerRoom->GetActorTransform();
		FVector Local = RoomTransform.InverseTransformPosition(TriggerRoom->ClampToBounds(RewardPoint, 130.f));
		const double Height = FMath::Max(0., TriggerRoom->Bounds->GetUnscaledBoxExtent().Z - 40.);
		Local.Z = FMath::Clamp(Local.Z, -Height, Height);
		RewardPoint = RoomTransform.TransformPosition(Local);
		if (!AJTSInteriorZone::ProjectFloor(Planet,RewardPoint,Hit)) return;
	}
	else if (!AJTSInteriorZone::ProjectGameplayGround(Planet,RewardPoint,Hit)) return;
	FActorSpawnParameters Params; Params.Owner = this; Params.OverrideLevel = GetLevel();
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ActiveReward = GetWorld()->SpawnActor<AJTSExpeditionKeyPickup>(RewardClass,
		Hit.ImpactPoint + Hit.ImpactNormal * 18, Planet->MakeSurfaceAlignedRotation(Hit.ImpactPoint, Heading), Params);
}
void AJTSNestBossEncounter::RebuildRidges()
{
	Ridges->ClearAllMeshSections();
	if (bRoomTrigger || !Planet || Nests.IsEmpty()) return;
	const FVector Center = GetActorLocation();
	const FVector Up = Planet->GetRadialUpVector(Center);
	const FTransform Inverse = GetActorTransform().Inverse();
	int32 Section = 0;
	for (const AJTSPlanetEcologyHabitat* Nest : Nests)
	{
		if (!IsValid(Nest)) continue;
		const FVector Start = Nest->GetActorLocation();
		const FVector Direction = FVector::VectorPlaneProject(Start - Center, Up).GetSafeNormal();
		const FVector Side = FVector::CrossProduct(Up, Direction).GetSafeNormal();
		FJTSPlanetSurfaceHit End;
		if (!Planet->ProjectPointToSurface(Center + Direction * EndRingRadius, End)) continue;
		const int32 Steps = FMath::Clamp(FMath::CeilToInt(FVector::Dist(Start, End.ImpactPoint) / 45.f), 16, 256);
		TArray<FVector> Vertices, Normals;
		TArray<FVector2D> UV;
		TArray<FLinearColor> Colors;
		TArray<int32> Triangles;
		bool bSupported = true;
		for (int32 Row = 0; Row <= Steps && bSupported; ++Row)
		{
			const float T = float(Row) / Steps;
			const float Fade = FMath::Sin(PI * FMath::Clamp(T * 7, 0.f, .5f)) * FMath::Sin(PI * FMath::Clamp((1 - T) * 9, 0.f, .5f));
			const float Width = RidgeHalfWidth * (.22f + .78f * Fade) * (.8f + .16f * FMath::Sin(T * 42 + Section * 2));
			const FVector Mid = FMath::Lerp(Start, End.ImpactPoint, T) + Side * FMath::Sin(T * PI) * FMath::Sin(T * 13 + Section) * 28;
			for (int32 Column = 0; Column < 9; ++Column)
			{
				const float Across = (Column - 4) / 4.f;
				FJTSPlanetSurfaceHit Hit;
				if (!Planet->ProjectPointToSurface(Mid + Side * Across * Width, Hit)) { bSupported = false; break; }
				// Twin lifted lips flank the dark central split; all relief stays below walking collision.
				const float Lip = FMath::Pow(FMath::Max(0.f, FMath::Sin(PI * FMath::Abs(Across))), .7f);
				const float Ridge = Lip * RidgeHeight * Fade * (.9f + .1f * FMath::Sin(T * 139 + Section));
				const FVector Normal = Hit.ImpactNormal.GetSafeNormal();
				Vertices.Add(Inverse.TransformPosition(Hit.ImpactPoint + Normal * (.65f + Ridge)));
				Normals.Add(Inverse.TransformVectorNoScale(Normal));
				UV.Add(FVector2D(T * FVector::Dist(Start, End.ImpactPoint) / 180, Column / 8.f));
				const float Shade = Column == 4 ? .38f : .70f + .22f * FMath::Abs(Across);
				Colors.Add(FLinearColor(Shade, Shade, Shade, 1));
				if (Row < Steps && Column < 8)
				{
					const int32 I = Row * 9 + Column;
					Triangles.Append({I, I + 9, I + 1, I + 1, I + 9, I + 10});
				}
			}
		}
		if (!bSupported) continue;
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
