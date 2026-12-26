#include "space/Planets/Mars/JTSWormInfestation.h"

#include "Components/BoxComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/Components/JTSCreatureTacticsComponent.h"
#include "space/Components/JTSDiscoveryComponent.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Components/JTSExperienceRewardComponent.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Items/JTSItemDefinitionLibrary.h"
#include "space/Player/JTSCharacter.h"
#include "space/Systems/JTSMarsPerceptionSubsystem.h"
#include "space/World/JTSPlanetSettlementEnemy.h"
#include "space/World/Facility/JTSInteriorZone.h"
#include "space/World/JTSPlanetAnchor.h"

AJTSWormInfestation::AJTSWormInfestation()
{
    bReplicates = true;
    Shell = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Shell"));
    SetRootComponent(Shell);
    Shell->SetMobility(EComponentMobility::Movable);
    Shell->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    HitBox = CreateDefaultSubobject<UBoxComponent>(TEXT("HitBox"));
    HitBox->SetupAttachment(Shell);
    HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    HitBox->SetCollisionObjectType(ECC_WorldDynamic);
    HitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
    HitBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
    HitBox->SetGenerateOverlapEvents(false);
    Health = CreateDefaultSubobject<UJTSHealthComponent>(TEXT("Health"));
}

void AJTSWormInfestation::BeginPlay()
{
    Super::BeginPlay();
    if (const UStaticMesh* Mesh = Shell->GetStaticMesh())
    {
        const FBoxSphereBounds Bounds = Mesh->GetBounds();
        HitBox->SetRelativeLocation(Bounds.Origin);
        const FVector LocalPadding = HatchlingClass ? FVector::ZeroVector
            : FVector(ClingerHitPadding) / Shell->GetComponentScale().GetAbs().ComponentMax(FVector(UE_SMALL_NUMBER));
        HitBox->SetBoxExtent(Bounds.BoxExtent.ComponentMax(FVector(8.)) + LocalPadding);
    }
    // Only a living clinger counts. An egg grants XP through its hatchlings.
    if (HasAuthority() && !HatchlingClass && !ClingerSpecimenId.IsNone())
        NewObject<UJTSExperienceRewardComponent>(this)->RegisterComponent();
    Health->OnDeath.AddDynamic(this, &ThisClass::OnShellBroken);
    if (!HasAuthority()) return;
    Health->SetMaxHealth(ShellHealth);
    if (HatchlingClass && IsValid(Room))
        GetWorldTimerManager().SetTimer(ProximityTimer, this, &ThisClass::CheckProximity, .18f, true);
}

void AJTSWormInfestation::CheckProximity()
{
    if (!IsValid(Room)) return;
    const FVector Position = GetActorLocation() + GetActorUpVector() * 22.f;
    for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
    {
        const auto* Controller = It->Get();
        auto* Player = Cast<AJTSCharacter>(Controller ? Controller->GetPawn() : nullptr);
        if (!UJTSMarsPerceptionSubsystem::IsActivePlayer(Player) || !Room->Contains(Player->GetActorLocation())
            || FVector::DistSquared(Position, Player->GetActorLocation()) > FMath::Square(HatchRadius)) continue;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(WormEggProximity), true, this);
        Query.AddIgnoredActor(Player);
        if (GetWorld()->LineTraceTestByChannel(Player->GetActorLocation(), Position, ECC_Visibility, Query)) continue;
        OnShellBroken(Player->GetController(), Player);
        return;
    }
}

void AJTSWormInfestation::OnShellBroken(AController*, AActor*)
{
    if (IsActorBeingDestroyed()) return;
    if (!HatchlingClass)
    {
        CollapseClinger();
        return;
    }
    if (!HasAuthority() || bHatched) return;
    bHatched = true;
    GetWorldTimerManager().ClearTimer(ProximityTimer);
    OnRep_Hatched();
    if (IsValid(Room))
    {
        const FVector Exit = GetActorTransform().TransformPositionNoScale(HatchExitOffset);
        for (int32 Index = 0; Index < HatchlingCount; ++Index)
        {
            const FVector Direction = GetActorForwardVector().RotateAngleAxis(Index * 360. / HatchlingCount, GetActorUpVector());
            FJTSPlanetSurfaceFrame Frame;
            const FVector Start = HatchlingCount == 1 ? Exit : Exit + Direction * 64.f;
            if (!AJTSInteriorZone::GroundFrame(Room->Planet, Start, Direction, Frame)
                || !Room->Contains(Frame.Location + Frame.Up * 30.f, 40.f)) continue;
            FActorSpawnParameters Params;
            Params.OverrideLevel = GetLevel();
            Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            FTransform Spawn = Frame.Transform;
            Spawn.SetLocation(GetActorLocation() + GetActorUpVector() * 25.f);
            Spawn.SetScale3D(FVector(HatchlingScale));
            auto* Worm = GetWorld()->SpawnActor<AJTSPlanetSurfaceCreature>(HatchlingClass, Spawn, Params);
            if (!Worm) continue;
            auto* Tactics = Worm->FindComponentByClass<UJTSCreatureTacticsComponent>();
            if (!Tactics || !IJTSPlanetSettlementEnemy::Execute_InitializeForSettlement(Worm, Room->Planet, Frame.Location, Frame.Location)
                || !Tactics->ConfigureRoomWorm(Room, &Frame.Location))
            {
                Worm->Destroy();
                continue;
            }
            if (auto* WormHealth = Worm->FindComponentByClass<UJTSHealthComponent>())
                WormHealth->SetMaxHealth(HatchlingHealth);
        }
    }
    if (!CrackedShellMesh) Destroy();
    else
    {
        ForceNetUpdate();
        SetLifeSpan(12.f);
    }
}

void AJTSWormInfestation::OnRep_Hatched()
{
    if (!bHatched) return;
    HitBox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    if (CrackedShellMesh) Shell->SetStaticMesh(CrackedShellMesh);
}

void AJTSWormInfestation::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AJTSWormInfestation, bHatched);
}

void AJTSWormInfestation::CollapseClinger()
{
    HitBox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    const AActor* Fixture = GetAttachParentActor();
    const AJTSInteriorZone* Zone = AJTSInteriorZone::FindAt(GetWorld(), GetActorLocation());
    FJTSPlanetSurfaceFrame Ground;
    if (Fixture && Zone && Zone->Planet)
    {
        const FVector Up = Zone->GetGravityUp(GetActorLocation());
        const FVector Outward = FVector::VectorPlaneProject(GetActorLocation() - Fixture->GetActorLocation(), Up).GetSafeNormal();
        const FVector DropPoint = GetActorLocation() + Outward * 95.f;
        USkeletalMeshComponent* Corpse = nullptr;
        if (AJTSInteriorZone::GroundFrame(Zone->Planet, DropPoint, Outward, Ground)
            && ClingerDeathPose.Play(*Shell, Ground.Location, Ground.Transform.GetRotation(), &Corpse))
        {
            ClingerCorpse = Corpse;
            if (!ClingerSpecimenId.IsNone())
                GetWorldTimerManager().SetTimer(ProximityTimer, this, &ThisClass::EnableClingerCorpseInteraction, 1.f, false);
            if (HasAuthority()) SetLifeSpan(60.f);
            return;
        }
    }
    if (!ClingerSpecimenId.IsNone())
    {
        EnableClingerCorpseInteraction();
        if (HasAuthority()) SetLifeSpan(60.f);
    }
    else if (HasAuthority()) Destroy();
}

void AJTSWormInfestation::EnableClingerCorpseInteraction()
{
    const auto* Corpse = ClingerCorpse.Get();
    const auto& Bounds = Corpse ? Corpse->Bounds : Shell->Bounds;
    HitBox->SetAbsolute(true, true, true);
    HitBox->SetWorldTransform(FTransform(FQuat::Identity, Bounds.Origin));
    HitBox->SetBoxExtent(Bounds.BoxExtent.ComponentMax(FVector(10.f)));
    HitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
}

bool AJTSWormInfestation::CanInteract_Implementation(APawn* Pawn) const
{
    return !ClingerSpecimenId.IsNone() && !HatchlingClass && Health->IsDead() && HitBox->IsQueryCollisionEnabled()
        && UJTSMarsPerceptionSubsystem::IsActivePlayer(Cast<AJTSCharacter>(Pawn))
        && Pawn->GetWorld() == GetWorld()
        && FVector::DistSquared(Pawn->GetActorLocation(), HitBox->GetComponentLocation()) <= FMath::Square(300.f);
}

void AJTSWormInfestation::Interact_Implementation(APawn* Pawn)
{
    if (!HasAuthority() || !CanInteract_Implementation(Pawn)) return;
    FJTSItemInstance Sample;
    const UPrimitiveComponent* Visual = nullptr;
    if (!GetHandScanSample(Sample, Visual)) return;
    Sample.InstanceId = FGuid::NewGuid();
    UJTSDiscoveryComponent::StampPickup(this, Sample, Visual->Bounds.BoxExtent.GetMax() * 2.f, 0);
    auto* Inventory = Pawn->FindComponentByClass<UJTSInventoryComponent>();
    if (!Inventory || !Inventory->CanAddItemInstance(Sample)) return;
    int32 Remaining = 0;
    if (!Inventory->TryAddItem(Sample, Remaining)) return;
    if (auto* Discovery = UJTSDiscoveryComponent::Find(this)) Discovery->ObservePickup(Sample);
    Destroy();
}

FText AJTSWormInfestation::GetInteractionPrompt_Implementation(APawn*) const
{
    return NSLOCTEXT("BM", "CarryClingerCorpse", "[E] 携带样本");
}

FText AJTSWormInfestation::GetInteractionLabel_Implementation() const
{
    return GetMeleeTargetDisplayName_Implementation();
}

FVector AJTSWormInfestation::GetInteractionPromptAnchor_Implementation() const
{
    return HitBox->GetComponentLocation();
}

bool AJTSWormInfestation::CanReceiveMeleeHit_Implementation(APawn* Pawn) const
{
    return IsValid(Pawn) && !bHatched && !Health->IsDead();
}

void AJTSWormInfestation::ReceiveMeleeHit_Implementation(APawn* Pawn, EJTSMeleeAttackType Type)
{
    if (HasAuthority() && CanReceiveMeleeHit_Implementation(Pawn))
        Health->ApplyDamage(Type == EJTSMeleeAttackType::Punch ? 10.f : 24.f, Pawn->GetController(), Pawn);
}

FText AJTSWormInfestation::GetMeleeTargetDisplayName_Implementation() const
{
    if (HatchlingClass) return NSLOCTEXT("BM", "WormEgg", "蠕虫卵");
    return ClingerSpecimenId.IsNone() ? FText::GetEmpty() : UJTSDiscoveryComponent::CreatureName(
        this, ClingerSpecimenId, EJTSCreatureLifeStage::Juvenile, Health->IsDead());
}

bool AJTSWormInfestation::GetHandScanSample(FJTSItemInstance& OutSample, const UPrimitiveComponent*& OutVisual) const
{
    if (ClingerSpecimenId.IsNone() || HatchlingClass || !HitBox->IsQueryCollisionEnabled()) return false;
    OutSample = {};
    OutSample.ItemId = EJTSItemId::MoonAntCorpse;
    OutSample.StackCount = 1;
    OutSample.SpecimenId = ClingerSpecimenId;
    OutSample.CreatureLifeStage = EJTSCreatureLifeStage::Juvenile;
    const auto* Corpse = ClingerCorpse.Get();
    OutVisual = Corpse ? static_cast<const UPrimitiveComponent*>(Corpse) : Shell.Get();
    return true;
}

FVector AJTSWormInfestation::GetMeleeTargetAnchorWorldLocation_Implementation() const
{
    return HitBox->GetComponentLocation();
}
