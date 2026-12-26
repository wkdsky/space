#include "space/Weapons/JTSEMPProjectile.h"

#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Components/JTSWallClimbComponent.h"
#include "space/Player/JTSCharacter.h"
#include "space/Systems/JTSExpeditionSubsystem.h"
#include "space/Systems/JTSMarsPerceptionSubsystem.h"
#include "space/World/Facility/JTSInteriorZone.h"
#include "space/World/JTSNestBossEncounter.h"
#include "space/World/JTSNoctisComponent.h"

FVector UJTSEMPFlight::ComputeAcceleration(const FVector&, float) const
{
    return Hall.IsValid() ? -980. * Hall->GetGravityUp(GetOwner()->GetActorLocation()) : FVector::ZeroVector;
}

AJTSEMPProjectile::AJTSEMPProjectile()
{
    bReplicates = true;
    SetReplicatingMovement(true);
    SetNetUpdateFrequency(60);
    InitialLifeSpan = 5;
    Shell = CreateDefaultSubobject<USphereComponent>(TEXT("Shell"));
    Shell->InitSphereRadius(10);
    Shell->SetCollisionProfileName(TEXT("BlockAllDynamic"));
    SetRootComponent(Shell);

    Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
    Body->SetupAttachment(Shell);
    Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Body->SetRelativeScale3D(FVector(.16));
    Body->SetRelativeLocation(FVector(0,0,-10));
    Body->SetIsReplicated(true);

    Movement = CreateDefaultSubobject<UJTSEMPFlight>(TEXT("Flight"));
    Movement->SetAutoActivate(false);
    Movement->ProjectileGravityScale = 0;
    Movement->bForceSubStepping = true;
    Movement->bShouldBounce = false;
}

void AJTSEMPProjectile::Launch(UJTSNoctisComponent* Arena, AJTSInteriorZone* Hall, const FVector& Direction)
{
    Encounter = Arena;
    if (auto* Prop = Arena->Fixture(TEXT("EMP01")))
        if (auto* Mesh = Prop->FindComponentByClass<UStaticMeshComponent>()) Body->SetStaticMesh(Mesh->GetStaticMesh());
    Shell->IgnoreActorWhenMoving(GetInstigator(), true);
    Movement->Hall = Hall;
    Movement->Velocity = Direction * 2350.;
    Movement->OnProjectileStop.AddDynamic(this, &ThisClass::Impact);
    Movement->Activate();
    Movement->UpdateComponentVelocity();
}

void AJTSEMPProjectile::Impact(const FHitResult& Hit)
{
    if (!HasAuthority() || IsActorBeingDestroyed()) return;
    if (Encounter.IsValid() && Encounter->CanThrow() && IsValid(GetInstigator()))
        Encounter->Detonate(GetInstigator(), Hit.bBlockingHit ? FVector(Hit.ImpactPoint) : GetActorLocation());
    Destroy();
}

// No client origin, launch velocity, landing point, encounter or damage amount is trusted.
void UJTSInventoryComponent::ServerThrowNoctisEMP_Implementation(FGuid ExpectedId, FVector_NetQuantizeNormal Aim)
{
    auto* Player = Cast<AJTSCharacter>(GetOwner());
    const auto Item = GetActiveItem();
    if (!Player || !Player->HasAuthority() || !Player->IsPlayerControlled() || !Player->CanUseCombatInput()
        || Player->GetHealthComponent()->IsDead() || Player->IsWindCarried()
        || UJTSMarsPerceptionSubsystem::IsSubmerged(Player) || Aim.ContainsNaN()
        || !FMath::IsNearlyEqual(Aim.SizeSquared(), 1., .03)
        || Item.ItemId != EJTSItemId::NoctisEMP || !ExpectedId.IsValid() || Item.InstanceId != ExpectedId) return;
    auto* Climb = Player->FindComponentByClass<UJTSWallClimbComponent>();
    if (Climb && Climb->IsClimbing()) return;
    auto* World = GetWorld();
    const double Now = World->GetTimeSeconds();
    if (Now < NextNoctisThrow) return;

    for (TActorIterator<AJTSNestBossEncounter> It(World); It; ++It)
    {
        auto* Hall = It->TriggerRoom.Get();
        if (!Hall || !Hall->Contains(Player->GetActorLocation())) continue;
        auto* Arena = It->FindComponentByClass<UJTSNoctisComponent>();
        if (!Arena || !Arena->IsConfigured() || !Arena->CanThrow()) continue;

        FActorSpawnParameters Params;
        Params.Owner = Player;
        Params.Instigator = Player;
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        const FTransform Pose(Player->GetActorQuat(), Player->GetPawnViewLocation());
        auto* Projectile = World->SpawnActor<AJTSEMPProjectile>(AJTSEMPProjectile::StaticClass(), Pose, Params);
        if (!Projectile) return;
        if (!TryConsumeActiveItem(EJTSItemId::NoctisEMP, 1))
        {
            Projectile->Destroy();
            return;
        }
        NextNoctisThrow = Now + .88;
        Projectile->Launch(Arena, Hall, Aim.GetSafeNormal());
        if (auto* Expedition = Player->GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>())
            Expedition->RequestSave();
        return;
    }
}
