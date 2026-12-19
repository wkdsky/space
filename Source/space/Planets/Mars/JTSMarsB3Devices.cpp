#include "space/Planets/Mars/JTSMarsB3Devices.h"

#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "space/Player/JTSCharacterMovementComponent.h"
#include "GameFramework/GameStateBase.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "ProceduralMeshComponent.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Core/JTSGameState.h"
#include "space/Items/JTSWorldPickupActor.h"
#include "space/Planets/Mars/JTSB3Heating.h"
#include "space/Player/JTSCharacter.h"
#include "space/Systems/JTSExpeditionSubsystem.h"
#include "space/Systems/JTSMarsPerceptionSubsystem.h"
#include "space/Systems/JTSWorldPickupRegistrySubsystem.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"

namespace
{
constexpr float PoolInterval = .1f;
constexpr float IceThickness = 4;
constexpr float MaxDurability = 100;
constexpr float CrackThreshold = 50;
constexpr float ThinDurability = 35;
constexpr float FreezeSeconds = 25;
constexpr float ThickenSeconds = 60;
constexpr float RescueRange = 360;
constexpr float SelfRescueSeconds = 3;
constexpr float GrabLadderSeconds = .32f;
constexpr float TeamRescueSeconds = 1;
constexpr double PatrolBiteWarningSeconds = .85;
constexpr double PatrolBiteIntervalSeconds = 2.4;

FVector FeetOf(const AJTSCharacter& Character)
{
    return Character.GetActorLocation() - Character.GetActorUpVector() * Character.GetSimpleCollisionHalfHeight();
}

double ServerTime(const AActor& Actor)
{
    if (const auto* State = Actor.GetWorld()->GetGameState()) return State->GetServerWorldTimeSeconds();
    return Actor.GetWorld()->GetTimeSeconds();
}

void SetInteractionVolume(UBoxComponent* Box, const FVector& Extent)
{
    Box->InitBoxExtent(Extent);
    Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Box->SetCollisionObjectType(ECC_WorldDynamic);
    Box->SetCollisionResponseToAllChannels(ECR_Overlap);
    Box->SetGenerateOverlapEvents(false);
}
}

const FName AJTSIcePoolGrid::RestartingFlag(TEXT("Mars_B3_Restarting"));
const FName AJTSIcePoolGrid::RestartedFlag(TEXT("Mars_B3_Restarted"));
const FName AJTSB3Bridge::BridgeFlag(TEXT("Mars_B3_Bridge_Down"));
const FName AJTSB3Bridge::HeatingCompleteFlag(TEXT("Mars_B3_Heating_Complete"));

AJTSIcePoolGrid::AJTSIcePoolGrid()
{
    bReplicates = true;
    // Planet-owned collision must replicate independently of the planet anchor's relevancy.
    bAlwaysRelevant = true;
    SetNetUpdateFrequency(15);
    SetNetCullDistanceSquared(FMath::Square(10000.f));
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("PoolSurface")));
}

FVector AJTSIcePoolGrid::LocalCellCenter(int32 Index) const
{
    if (bVoronoi)
    {
        return Voronoi.Floes.IsValidIndex(Index) ? FVector(Voronoi.Floes[Index].Center, 0) : FVector::ZeroVector;
    }
    return FVector((Index % Cols + .5 - Cols * .5) * CellSize,
        (Index / Cols + .5 - Rows * .5) * CellSize, 0);
}

void AJTSIcePoolGrid::InitializeCellState()
{
    if (bVoronoi)
    {
        RebuildCellGeometry();
        Voronoi.Reset();
        PackedVoronoiStates.Init(0, FMath::DivideAndRoundUp(GetCellCount(), 4));
        CondenserTimes = Voronoi.ActivatedAt;
        return;
    }
    CellStates.Init(EJTSIceCellState::Thick, GetCellCount());
    ReplicatedDurability.Init(MaxDurability, GetCellCount());
    WarningCounts.Init(0, GetCellCount());
    Durability.Init(MaxDurability, GetCellCount());
    BrokenSeconds.Init(0, GetCellCount());
}

void AJTSIcePoolGrid::RebuildCellGeometry()
{
    if (bVoronoi)
    {
        if (BuiltVoronoiSeed != VoronoiSeed || FloeMeshes.IsEmpty()) BuildVoronoiGeometry();
        return;
    }
    for (UProceduralMeshComponent* Component : FloeMeshes)
        if (IsValid(Component)) Component->DestroyComponent();
    FloeMeshes.Reset();
    if (BuiltCols == Cols && BuiltRows == Rows && CellCollisions.Num() == GetCellCount()) return;
    for (auto& Handle : WarningTimers) GetWorldTimerManager().ClearTimer(Handle);
    for (auto* Components : {&CellVisuals, &WarningRipples, &WarningShadows})
    {
        for (UStaticMeshComponent* Component : *Components)
            if (IsValid(Component)) Component->DestroyComponent();
        Components->Reset();
    }
    for (UBoxComponent* Collision : CellCollisions)
        if (IsValid(Collision)) Collision->DestroyComponent();
    CellCollisions.Reset();
    WarningTimers.Reset();
    WarningTimers.SetNum(GetCellCount());
    WarningRipples.SetNum(GetCellCount());
    WarningShadows.SetNum(GetCellCount());
    BuiltCols = Cols;
    BuiltRows = Rows;

    const FVector HalfExtent(CellSize / 2, CellSize / 2, IceThickness / 2);
    for (int32 Index = 0; Index < GetCellCount(); ++Index)
    {
        auto* Collision = NewObject<UBoxComponent>(this, NAME_None, RF_Transient | RF_DuplicateTransient);
        Collision->SetupAttachment(GetRootComponent());
        Collision->InitBoxExtent(HalfExtent);
        Collision->SetRelativeLocation(LocalCellCenter(Index) - FVector(0, 0, HalfExtent.Z));
        Collision->SetCollisionProfileName(TEXT("BlockAll"));
        Collision->SetGenerateOverlapEvents(false);
        Collision->RegisterComponent();
        CellCollisions.Add(Collision);

        auto* Visual = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient | RF_DuplicateTransient);
        Visual->SetupAttachment(GetRootComponent());
        Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Visual->SetCastShadow(false);
        Visual->RegisterComponent();
        CellVisuals.Add(Visual);
    }
}

void AJTSIcePoolGrid::PostRegisterAllComponents()
{
    Super::PostRegisterAllComponents();
    if (GetWorld() && !GetWorld()->IsGameWorld()) OnRep_Cells();
}

void AJTSIcePoolGrid::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    Cols = FMath::Clamp(Cols, 1, 64);
    Rows = FMath::Clamp(Rows, 1, 64);
    if (HasAuthority() && !HasActorBegunPlay()) InitializeCellState();
    OnRep_Cells();
}

void AJTSIcePoolGrid::BeginPlay()
{
    Super::BeginPlay();
    if (auto* Perception = GetWorld()->GetSubsystem<UJTSMarsPerceptionSubsystem>()) Perception->RegisterIcePool(this);
    if (HasAuthority()) InitializeCellState();
    OnRep_Cells();
    if (HasAuthority())
    {
        LastUpdate = GetWorld()->GetTimeSeconds();
        UpdatePool();
        GetWorldTimerManager().SetTimer(PoolTimer, this, &ThisClass::UpdatePool, PoolInterval, true);
    }
}

void AJTSIcePoolGrid::EndPlay(EEndPlayReason::Type Reason)
{
    GetWorldTimerManager().ClearAllTimersForObject(this);
    for (auto& Handle : WarningTimers) GetWorldTimerManager().ClearTimer(Handle);
    for (const auto& Pair : HoleStations)
        if (auto* Station = Pair.Value.Get()) Station->Destroy();
    if (auto* Perception = GetWorld()->GetSubsystem<UJTSMarsPerceptionSubsystem>()) Perception->UnregisterIcePool(this);
    Super::EndPlay(Reason);
}

void AJTSIcePoolGrid::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME_CONDITION(AJTSIcePoolGrid, Cols, COND_InitialOnly);
    DOREPLIFETIME_CONDITION(AJTSIcePoolGrid, Rows, COND_InitialOnly);
    DOREPLIFETIME_CONDITION(AJTSIcePoolGrid, PierCells, COND_InitialOnly);
    DOREPLIFETIME_CONDITION(AJTSIcePoolGrid, bVoronoi, COND_InitialOnly);
    DOREPLIFETIME_CONDITION(AJTSIcePoolGrid, VoronoiSeed, COND_InitialOnly);
    DOREPLIFETIME(AJTSIcePoolGrid, PackedVoronoiStates);
    DOREPLIFETIME(AJTSIcePoolGrid, CondenserTimes);
    DOREPLIFETIME(AJTSIcePoolGrid, CellStates);
    DOREPLIFETIME(AJTSIcePoolGrid, ReplicatedDurability);
    DOREPLIFETIME(AJTSIcePoolGrid, WarningCounts);
    DOREPLIFETIME(AJTSIcePoolGrid, SubmergedPlayers);
}

EJTSIceCellState AJTSIcePoolGrid::GetCellState(int32 Index) const
{
    if (bVoronoi)
    {
        if (!Voronoi.Floes.IsValidIndex(Index)) return EJTSIceCellState::Broken;
        using ECondition = FJTSB3VoronoiIce::ECondition;
        switch (FJTSB3VoronoiIce::ReadCondition(PackedVoronoiStates, Index))
        {
        case ECondition::LightCrack: return EJTSIceCellState::Cracked;
        case ECondition::DeepCrack: return EJTSIceCellState::Thin;
        case ECondition::Broken: return EJTSIceCellState::Broken;
        default: return EJTSIceCellState::Thick;
        }
    }
    return CellStates.IsValidIndex(Index) ? CellStates[Index] : EJTSIceCellState::Broken;
}

float AJTSIcePoolGrid::GetDurability(int32 Index) const
{
    if (bVoronoi)
    {
        if (!Voronoi.Floes.IsValidIndex(Index)) return 0;
        if (HasAuthority()) return Voronoi.Integrity[Index];
        constexpr float Representative[] = {100.f, 55.f, 25.f, 0.f};
        return Representative[static_cast<uint8>(FJTSB3VoronoiIce::ReadCondition(PackedVoronoiStates, Index))];
    }
    if (HasAuthority()) return Durability.IsValidIndex(Index) ? Durability[Index] : 0;
    return ReplicatedDurability.IsValidIndex(Index) ? ReplicatedDurability[Index] : 0;
}

const UPrimitiveComponent* AJTSIcePoolGrid::GetCellCollision(int32 Index) const
{
    if (bVoronoi) return FloeMeshes.IsValidIndex(Index) ? FloeMeshes[Index].Get() : nullptr;
    return CellCollisions.IsValidIndex(Index) ? CellCollisions[Index].Get() : nullptr;
}

bool AJTSIcePoolGrid::IsPier(int32 Index) const
{
    return !bVoronoi && PierCells.Contains(Index);
}

FVector AJTSIcePoolGrid::GetCellCenter(int32 Index) const
{
    return GetActorTransform().TransformPosition(LocalCellCenter(Index));
}

int32 AJTSIcePoolGrid::CellAt(const FVector& Point) const
{
    const FVector Local = GetActorTransform().InverseTransformPosition(Point);
    if (bVoronoi) return Voronoi.FindCell(FVector2D(Local));
    const double HalfWidth = Cols * CellSize / 2;
    const double HalfLength = Rows * CellSize / 2;
    if (Local.ContainsNaN() || Local.X < -HalfWidth || Local.X >= HalfWidth
        || Local.Y < -HalfLength || Local.Y >= HalfLength) return INDEX_NONE;
    const int32 Column = FMath::FloorToInt((Local.X + HalfWidth) / CellSize);
    const int32 Row = FMath::FloorToInt((Local.Y + HalfLength) / CellSize);
    return Row * Cols + Column;
}

bool AJTSIcePoolGrid::IsNearIce(const FVector& Point) const
{
    if (bVoronoi)
    {
        const FVector Local = GetActorTransform().InverseTransformPosition(Point);
        return Local.Z >= -PoolDepth - 20 && Local.Z <= 110
            && (FJTSB3VoronoiIce::FindZone(FVector2D(Local)) != INDEX_NONE || IsSubmergedAt(Point));
    }
    const double Z = GetActorTransform().InverseTransformPosition(Point).Z;
    return CellAt(Point) != INDEX_NONE && Z >= -PoolDepth - 20 && Z <= 110;
}

bool AJTSIcePoolGrid::IsSubmergedAt(const FVector& Feet) const
{
    if (bVoronoi)
    {
        const FVector Local = GetActorTransform().InverseTransformPosition(Feet);
        if (Local.Z < -PoolDepth - 20 || Local.Z > -4) return false;
        if (FJTSB3VoronoiIce::FindZone(FVector2D(Local)) != INDEX_NONE)
            return Local.Z < -26 || GetCellState(CellAt(Feet)) == EJTSIceCellState::Broken;
        return EscapeWells.ContainsByPredicate([&](const FVector2D& Well)
        {
            return FMath::Abs(Local.X - Well.X) < 120 && Local.Y >= FJTSB3VoronoiIce::HalfWidth
                && Local.Y < Well.Y + 120;
        });
    }
    const int32 Index = CellAt(Feet);
    if (Index == INDEX_NONE) return false;
    const double Z = GetActorTransform().InverseTransformPosition(Feet).Z;
    return Z >= -PoolDepth - 55 && (Z < -26 || (GetCellState(Index) == EJTSIceCellState::Broken && Z < -4));
}

bool AJTSIcePoolGrid::NeedsPickupRecovery(const AJTSWorldPickupActor& Pickup) const
{
    const FVector Point = Pickup.GetActorLocation();
    if (IsSubmergedAt(Point)) return true;
    const int32 Index = CellAt(Point);
    return Index != INDEX_NONE && GetCellState(Index) == EJTSIceCellState::Broken
        && Pickup.IsAvailableForShipScan()
        && FMath::Abs(GetActorTransform().InverseTransformPosition(Point).Z) < 65;
}

bool AJTSIcePoolGrid::IsRestarting() const
{
    const auto* Perception = GetWorld()->GetSubsystem<UJTSMarsPerceptionSubsystem>();
    return Perception && Perception->HasFacilityFlag(RestartingFlag);
}

bool AJTSIcePoolGrid::DamageCell(int32 Index, float Amount)
{
    if (bVoronoi)
    {
        if (!HasAuthority() || !FMath::IsFinite(Amount) || Amount <= 0 || GetDurability(Index) <= 0) return false;
        TArray<int32> Changed;
        Voronoi.Load(Index, Amount, Changed);
        PublishVoronoiChanges(Changed);
        return true;
    }
    if (!HasAuthority() || !Durability.IsValidIndex(Index) || IsPier(Index) || !FMath::IsFinite(Amount)
        || Amount <= 0 || GetCellState(Index) == EJTSIceCellState::Broken) return false;
    ApplyCellDamage(Index, Amount);
    return true;
}

void AJTSIcePoolGrid::ApplyCellDamage(int32 Index, float Amount)
{
    const float Health = FMath::Max(0.f, Durability[Index] - Amount);
    if (Health <= UE_KINDA_SMALL_NUMBER)
    {
        SetDurability(Index, 0);
        BrokenSeconds[Index] = 0;
        SetCellState(Index, EJTSIceCellState::Broken);
        return;
    }
    SetDurability(Index, Health);
    if (Health <= CrackThreshold && GetCellState(Index) == EJTSIceCellState::Thick)
    {
        SetCellState(Index, EJTSIceCellState::Cracked);
    }
}

void AJTSIcePoolGrid::SetDurability(int32 Index, float Value)
{
    Durability[Index] = Value;
    ReplicatedDurability[Index] = static_cast<uint8>(FMath::RoundToInt(Value));
}

bool AJTSIcePoolGrid::StrikeIce(const FVector& Contact, AJTSCharacter* Source)
{
    if (!UJTSMarsPerceptionSubsystem::IsActivePlayer(Source) || UJTSMarsPerceptionSubsystem::IsSubmerged(Source)
        || FMath::Abs(GetActorTransform().InverseTransformPosition(Contact).Z)
            > (bVoronoi ? FJTSB3VoronoiIce::Thickness : IceThickness) + 8) return false;
    if (!DamageCell(CellAt(Contact), 10)) return false;
    if (auto* Perception = GetWorld()->GetSubsystem<UJTSMarsPerceptionSubsystem>())
        Perception->ReportGroundAction(Contact, Source, EJTSMarsVibration::Mining);
    return true;
}

void AJTSIcePoolGrid::ApplyBlast(const FVector& Origin, float Radius)
{
    if (!HasAuthority() || !FMath::IsFinite(Radius) || Radius <= 0 || Origin.ContainsNaN()) return;
    const FVector Local = GetActorTransform().InverseTransformPosition(Origin);
    for (int32 Index = 0; Index < GetCellCount(); ++Index)
    {
        const FVector Delta = (Local - LocalCellCenter(Index)).GetAbs();
        const double Footprint = bVoronoi ? 0. : CellSize / 2.;
        const FVector ToCell(FMath::Max(0., Delta.X - Footprint), FMath::Max(0., Delta.Y - Footprint), Delta.Z);
        if (ToCell.SizeSquared() <= FMath::Square(Radius)) DamageCell(Index, 40);
    }
}

void AJTSIcePoolGrid::SetCellState(int32 Index, EJTSIceCellState State)
{
    if (CellStates[Index] == State) return;
    CellStates[Index] = State;
    RefreshCell(Index);
    if (State == EJTSIceCellState::Broken)
    {
        const FTransform Pose(GetActorQuat(), GetCellCenter(Index));
        auto* Station = GetWorld()->SpawnActorDeferred<AJTSPoolLadder>(AJTSPoolLadder::StaticClass(), Pose,
            this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
        if (Station)
        {
            Station->SetHole(this, Index);
            Station->FinishSpawning(Pose);
            HoleStations.Add(Index, Station);
        }
    }
    else if (TWeakObjectPtr<AJTSPoolLadder> Station; HoleStations.RemoveAndCopyValue(Index, Station) && Station.IsValid())
    {
        Station->Destroy();
    }
    ForceNetUpdate();
}

void AJTSIcePoolGrid::RefreshCell(int32 Index)
{
    const bool bPier = IsPier(Index);
    const auto State = CellStates.IsValidIndex(Index) ? CellStates[Index] : EJTSIceCellState::Thick;
    const bool bBroken = State == EJTSIceCellState::Broken;
    CellCollisions[Index]->SetCollisionEnabled(bPier || bBroken ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryAndPhysics);
    auto* Visual = CellVisuals[Index].Get();
    Visual->SetStaticMesh(bBroken && RippleMesh ? RippleMesh : CellMesh);
    Visual->SetVisibility(!bPier);
    const float VisualZ = bBroken ? -18 : -IceThickness / 2 + .5f;
    Visual->SetRelativeLocation(LocalCellCenter(Index) + FVector(0, 0, VisualZ));
    Visual->SetRelativeScale3D(FVector(3.99, 3.99, bBroken && RippleMesh ? 1 : IceThickness / 100));
    const int32 MaterialIndex = static_cast<int32>(State);
    if (CellMaterials.IsValidIndex(MaterialIndex)) Visual->SetMaterial(0, CellMaterials[MaterialIndex]);
}

void AJTSIcePoolGrid::OnRep_Cells()
{
    RebuildCellGeometry();
    const bool bAnimate = HasAuthority() || bHasVoronoiSnapshot;
    for (int32 Index = 0; Index < GetCellCount(); ++Index)
    {
        if (bVoronoi)
        {
            RefreshVoronoiCell(Index, bAnimate);
            continue;
        }
        RefreshCell(Index);
        if (HasActorBegunPlay()) RefreshWarning(Index);
    }
    bHasVoronoiSnapshot |= bVoronoi && !PackedVoronoiStates.IsEmpty();
}

bool AJTSIcePoolGrid::IsCellWarning(int32 Index) const
{
    return WarningCounts.IsValidIndex(Index) && WarningCounts[Index] > 0;
}

void AJTSIcePoolGrid::SetCellWarning(int32 Index, bool bAdd)
{
    if (bVoronoi) return;
    if (!HasAuthority() || !WarningCounts.IsValidIndex(Index)) return;
    WarningCounts[Index] = FMath::Clamp<int32>(WarningCounts[Index] + (bAdd ? 1 : -1), 0, 255);
    if (WarningTimers.IsValidIndex(Index)) RefreshWarning(Index);
    ForceNetUpdate();
}

void AJTSIcePoolGrid::RefreshWarning(int32 Index)
{
    if (GetNetMode() == NM_DedicatedServer) return;
    const bool bVisible = IsCellWarning(Index);
    if (bVisible && RippleMesh && !WarningRipples[Index])
    {
        const auto MakeOverlay = [&](UMaterialInterface* Material, float Height, const FVector& Scale)
        {
            auto* Overlay = NewObject<UStaticMeshComponent>(this);
            Overlay->SetupAttachment(GetRootComponent());
            Overlay->SetStaticMesh(RippleMesh);
            Overlay->SetMaterial(0, Material);
            Overlay->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Overlay->SetCastShadow(false);
            Overlay->SetRelativeLocation(LocalCellCenter(Index) + FVector(0, 0, Height));
            Overlay->SetRelativeScale3D(Scale);
            Overlay->RegisterComponent();
            return Overlay;
        };
        WarningShadows[Index] = MakeOverlay(ShadowMaterial, 1.8f, FVector(2.8, 1.15, 1));
        WarningRipples[Index] = MakeOverlay(RippleMaterial, 3, FVector(3.45, 3.45, 1));
        WarningShadows[Index]->SetVisibility(false);
        WarningRipples[Index]->SetVisibility(false);
    }
    auto* Ripple = WarningRipples[Index].Get();
    const bool bAlreadyWarning = GetWorldTimerManager().TimerExists(WarningTimers[Index]) || (Ripple && Ripple->IsVisible());
    if (Ripple)
    {
        Ripple->SetVisibility(bVisible);
        WarningShadows[Index]->SetVisibility(bVisible);
    }
    if (!bVisible)
    {
        GetWorldTimerManager().ClearTimer(WarningTimers[Index]);
        return;
    }
    if (bAlreadyWarning || (!Ripple && !WarningSound)) return;
    const FVector Location = GetCellCenter(Index);
    UGameplayStatics::PlaySoundAtLocation(this, WarningSound, Location);
    GetWorldTimerManager().SetTimer(WarningTimers[Index], FTimerDelegate::CreateWeakLambda(this, [this, Index, Location]
    {
        if (auto* Visual = WarningRipples[Index].Get())
        {
            const float Scale = Visual->GetRelativeScale3D().X > 3 ? 2.4f : 3.45f;
            Visual->SetRelativeScale3D(FVector(Scale, Scale, 1));
        }
        UGameplayStatics::PlaySoundAtLocation(this, WarningSound, Location, .65f, .8f);
    }), .32f, true);
}

void AJTSIcePoolGrid::UpdatePool()
{
    const double Now = GetWorld()->GetTimeSeconds();
    const float Elapsed = FMath::Max(0., Now - LastUpdate);
    LastUpdate = Now;
    if (bVoronoi)
    {
        UpdateVoronoiPool(Now, Elapsed);
        return;
    }
    const bool bRestarting = IsRestarting();
    const auto* Perception = GetWorld()->GetSubsystem<UJTSMarsPerceptionSubsystem>();
    const bool bOpenOutlets = bRestarting || (Perception && Perception->HasFacilityFlag(RestartedFlag));
    TArray<int32, TInlineAllocator<CellCount>> Loads;
    TArray<bool, TInlineAllocator<CellCount>> OccupiedWater;
    Loads.SetNumZeroed(GetCellCount());
    OccupiedWater.SetNumZeroed(GetCellCount());
    TArray<TObjectPtr<AJTSCharacter>> InWater;

    for (TActorIterator<AJTSCharacter> It(GetWorld()); It; ++It)
    {
        auto* Character = *It;
        if (!UJTSMarsPerceptionSubsystem::IsActivePlayer(Character)) continue;
        const FVector Feet = FeetOf(*Character);
        const int32 Index = CellAt(Feet);
        if (Index == INDEX_NONE || IsPier(Index)) continue;
        if (IsSubmergedAt(Feet))
        {
            OccupiedWater[Index] = true;
            InWater.Add(Character);
            PatrolBiteReadyAt.FindOrAdd(Character, Now + PatrolBiteWarningSeconds);
            if (Elapsed > 0) Character->GetHealthComponent()->ApplyDamage(HypothermiaDamagePerSecond * Elapsed, nullptr, this, true);
            continue;
        }
        const auto* Movement = Character->GetCharacterMovement();
        const auto& Floor = Movement->CurrentFloor;
        const double Z = GetActorTransform().InverseTransformPosition(Feet).Z;
        if (Character->IsSupportedByFloor() && FMath::Abs(Z) <= 25
            && (!Floor.IsWalkableFloor() || Floor.HitResult.GetActor() == this))
        {
            ++Loads[Index];
        }
    }
    if (SubmergedPlayers != InWater)
    {
        SubmergedPlayers = MoveTemp(InWater);
        for (auto It = PatrolBiteReadyAt.CreateIterator(); It; ++It)
            if (!It.Key().IsValid() || !SubmergedPlayers.Contains(It.Key().Get())) It.RemoveCurrent();
        ForceNetUpdate();
    }

    for (int32 Index = 0; Index < GetCellCount(); ++Index)
    {
        if (IsPier(Index)) continue;
        if (bOpenOutlets && OutletCells.Contains(Index))
        {
            DamageCell(Index, MaxDurability);
            BrokenSeconds[Index] = 0;
            continue;
        }

        if (GetCellState(Index) == EJTSIceCellState::Broken)
        {
            if (!OccupiedWater[Index])
            {
                BrokenSeconds[Index] += Elapsed;
                if (BrokenSeconds[Index] + UE_KINDA_SMALL_NUMBER >= FreezeSeconds)
                {
                    SetDurability(Index, ThinDurability);
                    SetCellState(Index, EJTSIceCellState::Thin);
                }
            }
            continue;
        }

        const int32 Load = Loads[Index];
        float DamagePerSecond = Load == 0 ? 0 : Load == 1 ? 12 : Load == 2 ? 30 : 48;
        if (bRestarting)
        {
            for (const int32 Outlet : OutletCells)
                if (CellStates.IsValidIndex(Outlet) && !IsPier(Outlet)
                    && FMath::Abs(Index % Cols - Outlet % Cols) + FMath::Abs(Index / Cols - Outlet / Cols) == 1)
                    DamagePerSecond += 3;
        }
        if (DamagePerSecond > 0)
        {
            ApplyCellDamage(Index, DamagePerSecond * Elapsed);
            continue;
        }

        const auto State = GetCellState(Index);
        if (State == EJTSIceCellState::Cracked || State == EJTSIceCellState::Thin)
        {
            const float Recovery = State == EJTSIceCellState::Cracked ? 5 : (MaxDurability - ThinDurability) / ThickenSeconds;
            const float Recovered = FMath::Min(MaxDurability, Durability[Index] + Recovery * Elapsed);
            if (Recovered >= MaxDurability - .001f)
            {
                SetDurability(Index, MaxDurability);
                SetCellState(Index, EJTSIceCellState::Thick);
            }
            else SetDurability(Index, Recovered);
        }
    }
    UpdatePickups(Now);
}

bool AJTSIcePoolGrid::ApplyPatrolBite(AJTSCharacter& Target, float Damage, AActor& Source)
{
    if (!HasAuthority() || !IsSubmergedAt(FeetOf(Target))) return false;
    double* ReadyAt = PatrolBiteReadyAt.Find(&Target);
    const double Now = GetWorld()->GetTimeSeconds();
    if (!ReadyAt || Now < *ReadyAt) return false;

    // Stagger the damage from the school so a swimmer can still use a nearby ladder.
    *ReadyAt = Now + PatrolBiteIntervalSeconds;
    return Target.GetHealthComponent()->ApplyDamage(Damage, nullptr, &Source) > 0.f;
}

void AJTSIcePoolGrid::UpdatePickups(double Now)
{
    auto* Registry = GetWorld()->GetSubsystem<UJTSWorldPickupRegistrySubsystem>();
    if (!Registry) return;
    TArray<AJTSWorldPickupActor*> Pickups;
    Registry->GetRegisteredPickups(Pickups);
    for (auto It = CommunicatorSubmergedAt.CreateIterator(); It; ++It)
        if (!It.Key().IsValid() || !NeedsPickupRecovery(*It.Key().Get())) It.RemoveCurrent();

    for (auto* Pickup : Pickups)
    {
        if (!NeedsPickupRecovery(*Pickup)) continue;
        if (Pickup->GetItemInstance().ItemId == EJTSItemId::PortableCommunicator)
        {
            if (Now - CommunicatorSubmergedAt.FindOrAdd(Pickup, Now) >= 3)
            {
                CommunicatorSubmergedAt.Remove(Pickup);
                Pickup->MarkCommunicatorUnreachable();
            }
            continue;
        }
        FVector Surface;
        if (FindSafeSurface(Pickup->GetActorLocation(), nullptr, Surface)) Pickup->AdjustToGround(Surface);
    }
}

bool AJTSIcePoolGrid::IsSafeRescuer(const AJTSCharacter& Character) const
{
    if (!Character.IsSupportedByFloor()) return false;
    const FVector Feet = FeetOf(Character);
    const int32 Index = CellAt(Feet);
    const FVector Local = GetActorTransform().InverseTransformPosition(Feet);
    if (bVoronoi) return !IsSubmergedAt(Feet);
    if (FMath::Abs(Local.Z) > 32) return false;
    if (Index != INDEX_NONE)
    {
        const auto State = GetCellState(Index);
        return IsPier(Index) || State == EJTSIceCellState::Thick || State == EJTSIceCellState::Thin;
    }
    return SafePlatforms.ContainsByPredicate([&](const FVector& Point)
    {
        return FVector::DistSquared(Local, Point) < FMath::Square(360.f);
    });
}

bool AJTSIcePoolGrid::CanRescue(const AJTSCharacter* Rescuer, const AJTSCharacter* Target,
    const FVector& Station, int32 HoleIndex) const
{
    if (!UJTSMarsPerceptionSubsystem::IsActivePlayer(Rescuer) || !UJTSMarsPerceptionSubsystem::IsActivePlayer(Target)
        || !SubmergedPlayers.Contains(Target)) return false;
    if (HoleIndex != INDEX_NONE && (GetCellState(HoleIndex) != EJTSIceCellState::Broken || CellAt(FeetOf(*Target)) != HoleIndex))
        return false;
    const FVector Source = Rescuer->GetActorLocation();
    const FVector Victim = Target->GetActorLocation();
    if (FVector::DistSquared(Station, Source) > FMath::Square(RescueRange + 40)
        || FVector::DistSquared(Station, Victim) > FMath::Square(RescueRange + 40)
        || FVector::DistSquared(Source, Victim) > FMath::Square(RescueRange)) return false;
    return Target == Rescuer || IsSafeRescuer(*Rescuer);
}

AJTSCharacter* AJTSIcePoolGrid::FindRescueTarget(AJTSCharacter* Rescuer, const FVector& Station, int32 HoleIndex) const
{
    if (CanRescue(Rescuer, Rescuer, Station, HoleIndex)) return Rescuer;
    AJTSCharacter* Best = nullptr;
    double BestDistance = TNumericLimits<double>::Max();
    for (AJTSCharacter* Target : SubmergedPlayers)
    {
        if (!CanRescue(Rescuer, Target, Station, HoleIndex)) continue;
        const double Distance = FVector::DistSquared(Rescuer->GetActorLocation(), Target->GetActorLocation());
        if (Distance < BestDistance)
        {
            BestDistance = Distance;
            Best = Target;
        }
    }
    return Best;
}

bool AJTSIcePoolGrid::FindSafeSurface(const FVector& Near, const AJTSCharacter* Target, FVector& Out) const
{
    double BestDistance = TNumericLimits<double>::Max();
    const auto Consider = [&](const FVector& Local)
    {
        const FVector Point = GetActorTransform().TransformPosition(Local);
        const double Distance = FVector::DistSquared(Point, Near);
        if (Distance >= BestDistance) return;
        if (Target)
        {
            const auto* Capsule = Target->GetCapsuleComponent();
            const float HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
            const auto Shape = FCollisionShape::MakeCapsule(Capsule->GetScaledCapsuleRadius(), HalfHeight - 3);
            const FVector Center = Point + Target->GetActorUpVector() * (HalfHeight + 5);
            if (GetWorld()->OverlapBlockingTestByProfile(Center, Target->GetActorQuat(), Capsule->GetCollisionProfileName(),
                Shape, FCollisionQueryParams(SCENE_QUERY_STAT(B3RescueClearance), false, Target))) return;
        }
        BestDistance = Distance;
        Out = Point;
    };

    for (const FVector& Point : SafePlatforms) Consider(Point);
    for (int32 Index = 0; Index < GetCellCount(); ++Index)
    {
        const FVector Center = LocalCellCenter(Index);
        const auto State = GetCellState(Index);
        if (IsPier(Index))
        {
            // The structural column occupies the middle of each pier.
            for (const FVector& Exit : {FVector(120, 0, 0), FVector(-120, 0, 0), FVector(0, 120, 0), FVector(0, -120, 0)})
                Consider(Center + Exit);
        }
        else if (Target && (State == EJTSIceCellState::Thick || State == EJTSIceCellState::Thin))
        {
            FVector Local = GetActorTransform().InverseTransformPosition(Near) - Center;
            Local = FVector(FMath::Clamp(Local.X, -125., 125.), FMath::Clamp(Local.Y, -125., 125.), 0);
            Consider(Center + Local);
            Consider(Center);
        }
    }
    return BestDistance < TNumericLimits<double>::Max();
}

bool AJTSIcePoolGrid::Rescue(AJTSCharacter& Target, const FVector& Near)
{
    if (!HasAuthority() || !SubmergedPlayers.Contains(&Target)) return false;
    FVector Surface;
    if (!FindSafeSurface(Near, &Target, Surface)) return false;
    return MoveToSurface(Target, Surface);
}

bool AJTSIcePoolGrid::MoveToSurface(AJTSCharacter& Target, const FVector& Surface)
{
    if (!HasAuthority() || !SubmergedPlayers.Contains(&Target)) return false;
    const auto* Capsule = Target.GetCapsuleComponent();
    const FVector Center = Surface + Target.GetActorUpVector() * (Capsule->GetScaledCapsuleHalfHeight() + 5);
    if (GetWorld()->OverlapBlockingTestByProfile(Center, Target.GetActorQuat(), Capsule->GetCollisionProfileName(),
        FCollisionShape::MakeCapsule(Capsule->GetScaledCapsuleRadius(), Capsule->GetScaledCapsuleHalfHeight() - 2),
        FCollisionQueryParams(SCENE_QUERY_STAT(B3ClimbClearance), false, &Target))) return false;
    Target.GetCharacterMovement()->StopMovementImmediately();
    Target.SetActorLocation(Center, false, nullptr, ETeleportType::TeleportPhysics);
    Target.GetCharacterMovement()->SetMovementMode(MOVE_Falling);
    SubmergedPlayers.Remove(&Target);
    Target.ForceNetUpdate();
    ForceNetUpdate();
    return true;
}

bool AJTSIcePoolGrid::ClimbOutAtIceEdge(AJTSCharacter& Target, const FVector& Near) const
{
    FVector Surface;
    const FVector Start = Target.GetActorLocation();
    auto* Movement = Cast<UJTSCharacterMovementComponent>(Target.GetCharacterMovement());
    return HasAuthority() && Movement && FindSafeSurface(Near, &Target, Surface)
        && FVector::DistSquared(Surface, Start) < FMath::Square(250.)
        && Movement->StartPoolExit(Surface, Start);
}

AJTSPoolLadder::AJTSPoolLadder()
{
    bReplicates = true;
    SetNetCullDistanceSquared(FMath::Square(10000.f));
    Reach = CreateDefaultSubobject<UBoxComponent>(TEXT("Reach"));
    SetRootComponent(Reach);
    SetInteractionVolume(Reach, FVector(70, 75, 100));
}

void AJTSPoolLadder::SetHole(AJTSIcePoolGrid* InPool, int32 Index)
{
    Pool = InPool;
    HoleIndex = Index;
    Reach->SetBoxExtent(FVector(195, 195, 140));
}

FVector AJTSPoolLadder::GetInteractionWorldLocation(const FVector& Reference, const AJTSCharacter* Player) const
{
    if (Pool && Pool->bVoronoi && bUseFixedLanding)
    {
        const FTransform& Frame = GetActorTransform();
        if (Player && GetMountDistanceSquared(*Player, true) < MAX_dbl)
            return Frame.TransformPosition(FVector(0., 0., FixedLanding.Z + 32.));
        const FVector Local = Frame.InverseTransformPosition(Player ? Player->GetActorLocation() : Reference);
        const double LastRungHeight = FirstRungHeight + FMath::Max(0, RungCount - 1) * RungSpacing;
        const auto* Movement = Player ? Cast<UJTSCharacterMovementComponent>(Player->GetCharacterMovement()) : nullptr;
        double AimHeight = Local.Z;
        if (Movement && Movement->IsPoolSwimming())
        {
            AimHeight = Movement->IsPoolDiving() ? Local.Z + 28.
                : Frame.InverseTransformPosition(Pool->GetActorLocation()).Z + 40.;
        }
        return Frame.TransformPosition(FVector(0., 12., FMath::Clamp(AimHeight, double(FirstRungHeight), LastRungHeight)));
    }
    if (HoleIndex == INDEX_NONE) return GetActorLocation() + GetActorUpVector() * 55;
    FVector Local = GetActorTransform().InverseTransformPosition(Reference);
    const FVector2D Direction = FVector2D(Local.X, Local.Y).GetSafeNormal();
    const float Edge = Direction.IsNearlyZero() ? 0 : 158 / FMath::Max(FMath::Abs(Direction.X), FMath::Abs(Direction.Y));
    return GetActorTransform().TransformPosition(FVector(Direction.X * Edge, Direction.Y * Edge, Local.Z < 0 ? -12 : 15));
}

double AJTSPoolLadder::GetMountDistanceSquared(const AJTSCharacter& Player, bool bDescending) const
{
    if (!Pool || !Pool->bVoronoi || !bUseFixedLanding || RungCount <= 0 || RungSpacing <= 0.f) return MAX_dbl;
    const auto* Movement = Cast<UJTSCharacterMovementComponent>(Player.GetCharacterMovement());
    if (!Movement || (bDescending ? !Movement->IsMovingOnGround() : !Movement->IsPoolSwimming())) return MAX_dbl;

    const FTransform& Frame = GetActorTransform();
    const auto* Capsule = Player.GetCapsuleComponent();
    const FVector Position = Player.GetActorLocation();
    const double Radius = Capsule->GetScaledCapsuleRadius();
    if (bDescending)
    {
        const FVector Feet = Position + Movement->GetGravityDirection() * Capsule->GetScaledCapsuleHalfHeight();
        const FVector Local = Frame.InverseTransformPosition(Feet);
        if (FMath::Abs(Local.X - FixedLanding.X) > 55. || FMath::Abs(Local.Z - FixedLanding.Z) > 22.
            || Local.Y < FixedLanding.Y - 35. || Local.Y > -Radius * .5) return MAX_dbl;
        return FVector::DistSquared(Local, FixedLanding);
    }

    const FVector Local = Frame.InverseTransformPosition(Position);
    const double RailOffset = Radius + 21.;
    // Leave room to swim up far enough to reach the lowest bar.
    const double LowestApproach = FirstRungHeight - UJTSCharacterMovementComponent::PoolLadderGripAboveMount - RungSpacing;
    if (FMath::Abs(Local.X) > 65. || Local.Y < 0. || Local.Y > RailOffset + 60.
        || Local.Z < LowestApproach || Local.Z > FixedLanding.Z) return MAX_dbl;
    return FMath::Square(Local.X) + FMath::Square(Local.Y - RailOffset);
}

bool AJTSPoolLadder::TryMount(AJTSCharacter& Player, bool bDescending) const
{
    if (!HasAuthority() || GetMountDistanceSquared(Player, bDescending) == MAX_dbl) return false;
    auto* Movement = Cast<UJTSCharacterMovementComponent>(Player.GetCharacterMovement());
    if (!Movement) return false;

    const FTransform& Frame = GetActorTransform();
    const double Clearance = Player.GetCapsuleComponent()->GetScaledCapsuleRadius() + 21.;
    const FVector Mount = Frame.TransformPosition(FVector(0., Clearance, 0.));
    const FVector FirstRung = Frame.TransformPosition(FVector(0., 0., FirstRungHeight));
    const FVector WaterLevel = Pool->GetActorLocation();
    return Movement->StartPoolExit(Frame.TransformPosition(FixedLanding), Mount, FirstRung, RungSpacing, RungCount,
        &WaterLevel, bDescending);
}

AJTSCharacter* AJTSPoolLadder::GetTarget(AJTSCharacter* Rescuer) const
{
    if (!IsValid(Pool) || !IsValid(Rescuer)) return nullptr;
    const FVector Station = GetInteractionWorldLocation(Rescuer->GetActorLocation());
    if (const auto* Hold = HeldRescues.Find(Rescuer))
    {
        auto* Target = Hold->Target.Get();
        return Pool->CanRescue(Rescuer, Target, Station, HoleIndex) ? Target : nullptr;
    }
    auto* Target = Pool->FindRescueTarget(Rescuer, Station, HoleIndex);
    return Pool->bVoronoi && bUseFixedLanding && Target == Rescuer ? nullptr : Target;
}

bool AJTSPoolLadder::CanInteract_Implementation(APawn* Pawn) const
{
    auto* Player = Cast<AJTSCharacter>(Pawn);
    const auto* Movement = Pawn ? Cast<UJTSCharacterMovementComponent>(Pawn->GetMovementComponent()) : nullptr;
    if (!UJTSMarsPerceptionSubsystem::IsActivePlayer(Player) || (Movement && Movement->IsPoolClimbing())) return false;
    return GetMountDistanceSquared(*Player, true) < MAX_dbl
        || GetMountDistanceSquared(*Player, false) < MAX_dbl || GetTarget(Player) != nullptr;
}

float AJTSPoolLadder::GetInteractionHoldDuration_Implementation(APawn* Pawn) const
{
    auto* Player = Cast<AJTSCharacter>(Pawn);
    if (Player && (GetMountDistanceSquared(*Player, true) < MAX_dbl
        || GetMountDistanceSquared(*Player, false) < MAX_dbl)) return 0.f;
    const auto* Target = GetTarget(Player);
    if (!Target) return 0.f;
    return Target == Pawn ? (Pool->bVoronoi ? GrabLadderSeconds : SelfRescueSeconds) : TeamRescueSeconds;
}

FText AJTSPoolLadder::GetInteractionLabel_Implementation() const
{
    return NSLOCTEXT("MarsB3", "PoolLadderLabel", "梯子");
}

FText AJTSPoolLadder::GetInteractionPrompt_Implementation(APawn* Pawn) const
{
    auto* Player = Cast<AJTSCharacter>(Pawn);
    if (Player && GetMountDistanceSquared(*Player, true) < MAX_dbl)
        return NSLOCTEXT("MarsB3", "MountLadderFromDeck", "[E] 抓住梯子");
    if (Player && GetMountDistanceSquared(*Player, false) < MAX_dbl)
    {
        const auto* Movement = Cast<UJTSCharacterMovementComponent>(Player->GetCharacterMovement());
        if (Movement->IsPoolDiving())
            return NSLOCTEXT("MarsB3", "MountLadderFromDepth", "[E] 抓住梯子");
        return NSLOCTEXT("MarsB3", "MountLadderFromWater", "[E] 抓住梯子 · [W/↑] 自动抓握");
    }
    if (GetTarget(Player) != Pawn)
        return NSLOCTEXT("MarsB3", "PullOut", "长按 E 拉起队友");
    return NSLOCTEXT("MarsB3", "ClimbOut", "长按 E 爬上岸");
}

void AJTSPoolLadder::SetInteractionHeld_Implementation(APawn* Pawn, bool bHeld)
{
    auto* Rescuer = Cast<AJTSCharacter>(Pawn);
    if (!HasAuthority() || !Rescuer) return;
    if (!bHeld) HeldRescues.Remove(Rescuer);
    else if (auto* Target = GetTarget(Rescuer)) HeldRescues.Add(Rescuer, {Target, GetWorld()->GetTimeSeconds()});
}

void AJTSPoolLadder::Interact_Implementation(APawn* Pawn)
{
    auto* Rescuer = Cast<AJTSCharacter>(Pawn);
    if (!HasAuthority() || !Rescuer) return;
    if (GetMountDistanceSquared(*Rescuer, true) < MAX_dbl)
    {
        TryMount(*Rescuer, true);
        return;
    }
    if (GetMountDistanceSquared(*Rescuer, false) < MAX_dbl)
    {
        TryMount(*Rescuer, false);
        return;
    }
    const auto* Hold = HeldRescues.Find(Rescuer);
    auto* Target = GetTarget(Rescuer);
    if (!Hold || !Target || GetWorld()->GetTimeSeconds() - Hold->StartedAt < GetInteractionHoldDuration_Implementation(Pawn))
        return;
    const FTransform& Frame = GetActorTransform();
    const FVector Landing = bUseFixedLanding ? Frame.TransformPosition(FixedLanding) : Rescuer->GetActorLocation();
    if (Pool->bVoronoi && !bUseFixedLanding && Target == Rescuer)
    {
        Pool->ClimbOutAtIceEdge(*Target, GetInteractionWorldLocation(Target->GetActorLocation()));
        return;
    }
    if (bUseFixedLanding)
        for (const double Side : {0., -80., 80., -145., 145.})
            if (Pool->MoveToSurface(*Target, Frame.TransformPosition(FixedLanding + FVector(Side, 0, 0)))) return;
    Pool->Rescue(*Target, Landing);
}

void AJTSPoolLadder::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AJTSPoolLadder, Pool);
    DOREPLIFETIME(AJTSPoolLadder, HoleIndex);
}

AJTSFeederDevice::AJTSFeederDevice()
{
    bReplicates = true;
    bAlwaysRelevant = true;
    Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
    SetRootComponent(Mesh);
    Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("FeedLamp"));
    Light->SetupAttachment(Mesh);
    Light->SetLightColor(FLinearColor(.18f, 1.f, .47f));
    Light->SetIntensity(1500);
    Light->SetAttenuationRadius(250);
    Light->SetCastShadows(false);
    Light->SetVisibility(false);
}

void AJTSFeederDevice::BeginPlay()
{
    Super::BeginPlay();
    GetWorld()->GameStateSetEvent.AddUObject(this, &ThisClass::BindGameState);
    BindGameState(GetWorld()->GetGameState());
}

void AJTSFeederDevice::EndPlay(EEndPlayReason::Type Reason)
{
    GetWorld()->GameStateSetEvent.RemoveAll(this);
    if (auto* State = GameState.Get()) State->OnExpeditionStateChanged.RemoveAll(this);
    GetWorldTimerManager().ClearTimer(ActiveTimer);
    Super::EndPlay(Reason);
}

void AJTSFeederDevice::BindGameState(AGameStateBase* NewState)
{
    if (auto* State = GameState.Get()) State->OnExpeditionStateChanged.RemoveAll(this);
    GameState = Cast<AJTSGameState>(NewState);
    if (auto* State = GameState.Get()) State->OnExpeditionStateChanged.AddUniqueDynamic(this, &ThisClass::RefreshPower);
    RefreshPower();
}

bool AJTSFeederDevice::HasPower() const
{
    const auto* Perception = GetWorld()->GetSubsystem<UJTSMarsPerceptionSubsystem>();
    return Perception && Perception->HasUndergroundPower();
}

void AJTSFeederDevice::RefreshPower()
{
    if (HasAuthority() && !HasPower() && ActiveUntil > ServerTime(*this))
    {
        ActiveUntil = 0;
        ReadyAt = ServerTime(*this) + CooldownSeconds;
        ForceNetUpdate();
    }
    OnRep_Active();
}

int32 AJTSFeederDevice::GetBaitCell(const AJTSIcePoolGrid* InPool) const
{
    return InPool && Pool == InPool && BaitCell >= 0 && BaitCell < InPool->GetCellCount() && !InPool->IsPier(BaitCell)
        ? BaitCell : INDEX_NONE;
}

bool AJTSFeederDevice::IsActive() const
{
    return HasPower() && ActiveUntil > ServerTime(*this);
}

bool AJTSFeederDevice::CanInteract_Implementation(APawn* Pawn) const
{
    const auto* Character = Cast<AJTSCharacter>(Pawn);
    return UJTSMarsPerceptionSubsystem::IsActivePlayer(Character) && UJTSMarsPerceptionSubsystem::CanReachPoolsideDevice(Character);
}

bool AJTSFeederDevice::CanExecuteInteraction_Implementation(APawn* Pawn) const
{
    return CanInteract_Implementation(Pawn) && HasPower() && ServerTime(*this) >= ReadyAt;
}

FText AJTSFeederDevice::GetInteractionPrompt_Implementation(APawn* Pawn) const
{
    if (!HasPower()) return NSLOCTEXT("MarsB3", "FeederPowerRequired", "需要 BM 地下主电源");
    if (IsActive()) return NSLOCTEXT("MarsB3", "Feeding", "Feeder active");
    if (ServerTime(*this) < ReadyAt) return NSLOCTEXT("MarsB3", "FeederCooling", "Feeder cooling down");
    return NSLOCTEXT("MarsB3", "StartFeeder", "E  Activate feeder");
}

void AJTSFeederDevice::Interact_Implementation(APawn* Pawn)
{
    if (!HasAuthority() || !CanExecuteInteraction_Implementation(Pawn)) return;
    ActiveUntil = ServerTime(*this) + ActiveSeconds;
    ReadyAt = ActiveUntil + CooldownSeconds;
    OnRep_Active();
    ForceNetUpdate();
}

void AJTSFeederDevice::OnRep_Active()
{
    const bool bActive = IsActive();
    Light->SetVisibility(bActive);
    if (bActive)
        GetWorldTimerManager().SetTimer(ActiveTimer, this, &ThisClass::OnRep_Active, FMath::Max(.01, ActiveUntil - ServerTime(*this)), false);
    else
        GetWorldTimerManager().ClearTimer(ActiveTimer);
}

void AJTSFeederDevice::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AJTSFeederDevice, ActiveUntil);
    DOREPLIFETIME(AJTSFeederDevice, ReadyAt);
}

AJTSB3Bridge::AJTSB3Bridge()
{
    bReplicates = true;
    bAlwaysRelevant = true;
    SetNetCullDistanceSquared(FMath::Square(10000.f));
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("BridgeRoot")));
    DeckCollision = CreateDefaultSubobject<UBoxComponent>(TEXT("DeckCollision"));
    DeckCollision->SetupAttachment(GetRootComponent());
    DeckCollision->SetCollisionProfileName(TEXT("BlockAll"));
    DeckCollision->SetGenerateOverlapEvents(false);
    Deck = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Deck"));
    Deck->SetupAttachment(DeckCollision);
    Deck->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    FoldedDeck = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FoldedDeck"));
    FoldedDeck->SetupAttachment(GetRootComponent());
    FoldedDeck->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    NearHandle = CreateDefaultSubobject<UBoxComponent>(TEXT("EntryHandle"));
    NearHandle->SetupAttachment(GetRootComponent());
    SetInteractionVolume(NearHandle, FVector(70, 70, 70));
    FarHandle = CreateDefaultSubobject<UBoxComponent>(TEXT("ExitHandle"));
    FarHandle->SetupAttachment(GetRootComponent());
    SetInteractionVolume(FarHandle, FVector(70, 70, 70));
    for (int32 N = 0; N < 4; ++N)
    {
        auto* Segment = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("Segment%d"), N));
        Segment->SetupAttachment(GetRootComponent());
        Segment->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Segments.Add(Segment);
    }
}

void AJTSB3Bridge::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    if (bAutomatic)
    {
        Deck->SetVisibility(false);
        for (UStaticMeshComponent* Segment : Segments) Segment->SetStaticMesh(SegmentMesh);
        UpdateAutomaticDeck();
        return;
    }
    DeckCollision->SetRelativeLocation(FVector(0, 0, 4));
    DeckCollision->SetBoxExtent(FVector(Width / 2, Span / 2, 6));
    Deck->SetRelativeScale3D(FVector(Width / 100, Span / 100, .12));
    NearHandle->SetRelativeLocation(FVector(Width / 2 + 35, -Span / 2 - 30, 65));
    FarHandle->SetRelativeLocation(FVector(Width / 2 + 35, Span / 2 + 30, 65));
    FoldedDeck->SetRelativeLocation(NearHandle->GetRelativeLocation() + FVector(20, 8, -2));
    FoldedDeck->SetRelativeScale3D(FVector(.45, .7, 1.3));
    OnRep_Deployed();
}

void AJTSB3Bridge::BeginPlay()
{
    Super::BeginPlay();
    if (HasAuthority())
    {
        if (auto* Expedition = GetGameInstance() ? GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>() : nullptr)
        {
            const auto& Flags = Expedition->GetSnapshot().FacilityFlagIds;
            bDeployed = Flags.Contains(BridgeFlag);
            if (bAutomatic && !Flags.Contains(AJTSIcePoolGrid::RestartedFlag))
            {
                bDeployed = false;
                Expedition->ClearFacilityFlag(BridgeFlag);
            }
            if (bAutomatic && bDeployed) DeployedAt = ServerTime(*this) - 4.;
        }
        if (bAutomatic)
        {
            GetWorld()->GameStateSetEvent.AddUObject(this, &ThisClass::BindGameState);
            BindGameState(GetWorld()->GetGameState());
            GetWorldTimerManager().SetTimerForNextTick(this, &ThisClass::TryAutoDeploy);
        }
    }
    OnRep_Deployed();
}

void AJTSB3Bridge::EndPlay(EEndPlayReason::Type Reason)
{
    GetWorld()->GameStateSetEvent.RemoveAll(this);
    if (auto* State = GameState.Get()) State->OnExpeditionStateChanged.RemoveAll(this);
    GetWorldTimerManager().ClearTimer(DeployTimer);
    Super::EndPlay(Reason);
}

void AJTSB3Bridge::BindGameState(AGameStateBase* NewState)
{
    if (auto* State = GameState.Get()) State->OnExpeditionStateChanged.RemoveAll(this);
    GameState = Cast<AJTSGameState>(NewState);
    if (auto* State = GameState.Get())
        State->OnExpeditionStateChanged.AddUniqueDynamic(this, &ThisClass::TryAutoDeploy);
}

FVector AJTSB3Bridge::GetInteractionWorldLocation(const FVector& Reference) const
{
    const FVector Near = NearHandle->GetComponentLocation();
    const FVector Far = FarHandle->GetComponentLocation();
    return FVector::DistSquared(Reference, Near) <= FVector::DistSquared(Reference, Far) ? Near : Far;
}

bool AJTSB3Bridge::CanInteract_Implementation(APawn* Pawn) const
{
    const auto* Character = Cast<AJTSCharacter>(Pawn);
    return !bAutomatic && !bDeployed && UJTSMarsPerceptionSubsystem::IsActivePlayer(Character)
        && UJTSMarsPerceptionSubsystem::CanReachPoolsideDevice(Character);
}

bool AJTSB3Bridge::CanExecuteInteraction_Implementation(APawn* Pawn) const
{
    const auto* Perception = GetWorld()->GetSubsystem<UJTSMarsPerceptionSubsystem>();
    return CanInteract_Implementation(Pawn) && (RequiredFlag.IsNone() || (Perception && Perception->HasFacilityFlag(RequiredFlag)));
}

FText AJTSB3Bridge::GetInteractionPrompt_Implementation(APawn* Pawn) const
{
    return CanExecuteInteraction_Implementation(Pawn)
        ? NSLOCTEXT("MarsB3", "DeployBridge", "E  Deploy service bridge")
        : NSLOCTEXT("MarsB3", "BridgeLocked", "Service bridge requires pump restart");
}

void AJTSB3Bridge::Interact_Implementation(APawn* Pawn)
{
    if (!HasAuthority() || !CanExecuteInteraction_Implementation(Pawn)) return;
    auto* Expedition = GetGameInstance() ? GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>() : nullptr;
    if (!Expedition) return;
    Expedition->SetFacilityFlag(BridgeFlag);
    bDeployed = Expedition->GetSnapshot().FacilityFlagIds.Contains(BridgeFlag);
    OnRep_Deployed();
    ForceNetUpdate();
}

void AJTSB3Bridge::OnRep_Deployed()
{
    if (bAutomatic)
    {
        GetWorldTimerManager().ClearTimer(DeployTimer);
        UpdateAutomaticDeck();
        if (IsDeploying())
            GetWorldTimerManager().SetTimer(DeployTimer, this, &ThisClass::UpdateAutomaticDeck, 1.f/30.f, true);
        return;
    }
    DeckCollision->SetCollisionEnabled(bDeployed ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
    Deck->SetVisibility(bDeployed);
    FoldedDeck->SetVisibility(!bDeployed);
}

double AJTSB3Bridge::GetDeployRatio() const
{
    return bDeployed ? FMath::Clamp((ServerTime(*this) - DeployedAt) / 4., 0., 1.) : 0.;
}

void AJTSB3Bridge::TryAutoDeploy()
{
    if (!HasAuthority() || !bAutomatic || HeatingValves.Num() != 4) return;
    auto* Expedition = GetGameInstance() ? GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>() : nullptr;
    if (!Expedition) return;
    if (bDeployed)
    {
        if (Expedition->GetSnapshot().FacilityFlagIds.Contains(AJTSIcePoolGrid::RestartedFlag)) return;
        bDeployed = false;
        Expedition->ClearFacilityFlag(BridgeFlag);
        OnRep_Deployed();
        ForceNetUpdate();
        return;
    }
    for (const AJTSB3HeatingValve* Valve : HeatingValves)
        if (!IsValid(Valve) || Valve->GetGear() != AJTSB3HeatingValve::FinalGear) return;
    Expedition->SetFacilityFlag(HeatingCompleteFlag);
    if (bDeployed || !Expedition->GetSnapshot().FacilityFlagIds.Contains(AJTSIcePoolGrid::RestartedFlag)) return;
    bDeployed = true;
    DeployedAt = ServerTime(*this);
    Expedition->SetFacilityFlag(BridgeFlag);
    OnRep_Deployed();
    ForceNetUpdate();
}

void AJTSB3Bridge::UpdateAutomaticDeck()
{
    constexpr float HalfWidth = 130.f;
    constexpr float Thickness = 45.f;
    const double Ratio = GetDeployRatio();
    for (AJTSB3HeatingValve* Valve : HeatingValves)
        if (IsValid(Valve)) Valve->RefreshBridgeClearance();
    const double Extension = Span * FMath::SmoothStep(0., 1., Ratio);
    DeckCollision->SetRelativeLocation(FVector(0, Extension / 2, -Thickness / 2));
    DeckCollision->SetBoxExtent(FVector(HalfWidth, FMath::Max(Extension / 2, 1.), Thickness / 2));
    DeckCollision->SetCollisionEnabled(Extension > 6. ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
    const double SegmentLength = Span / Segments.Num();
    for (int32 N = 0; N < Segments.Num(); ++N)
    {
        const double Offset = Extension - N * SegmentLength;
        Segments[N]->SetRelativeLocation(FVector(0, Offset - SegmentLength / 2, -FMath::Max(0., 4.-Offset) * N));
        Segments[N]->SetVisibility(Offset > 2.);
    }
    if (IslandIndicator && !IslandLamp)
        if (auto* Shell = IslandIndicator->FindComponentByClass<UStaticMeshComponent>())
        {
            const int32 Slot = Shell->GetMaterialIndex(TEXT("B3_Status"));
            if (Slot != INDEX_NONE) IslandLamp = Shell->CreateDynamicMaterialInstance(Slot);
        }
    if (IslandLamp)
        IslandLamp->SetVectorParameterValue(TEXT("StatusGlow"),
            bDeployed ? FLinearColor(.24f, 2.5f, 1.8f) : FLinearColor(.025f, .12f, .9f));
    if (Ratio >= 1.) GetWorldTimerManager().ClearTimer(DeployTimer);
}

void AJTSB3Bridge::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AJTSB3Bridge, RequiredFlag);
    DOREPLIFETIME(AJTSB3Bridge, bDeployed);
    DOREPLIFETIME(AJTSB3Bridge, DeployedAt);
}
