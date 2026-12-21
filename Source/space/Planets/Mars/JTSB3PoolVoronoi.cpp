#include "space/Planets/Mars/JTSMarsB3Devices.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameStateBase.h"
#include "Kismet/GameplayStatics.h"
#include "ProceduralMeshComponent.h"
#include "Sound/SoundBase.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Planets/Mars/JTSB3Heating.h"
#include "space/Player/JTSCharacter.h"
#include "space/Player/JTSCharacterMovementComponent.h"
#include "space/Systems/JTSMarsPerceptionSubsystem.h"
#include "TimerManager.h"

namespace
{
using ECondition = FJTSB3VoronoiIce::ECondition;

void MakeFloeSections(UProceduralMeshComponent& Mesh, const FJTSB3VoronoiIce::FFloe& Floe)
{
    const int32 Count = Floe.Polygon.Num();
    TArray<FVector> Hull;
    TArray<FVector> Vertices;
    TArray<FVector> Normals;
    TArray<FVector2D> UVs;
    TArray<FLinearColor> Colors;
    TArray<int32> Triangles;
    constexpr float Thickness = FJTSB3VoronoiIce::Thickness;
    for (int32 Layer = 0; Layer < 2; ++Layer)
    {
        for (const FVector2D& Point : Floe.Polygon)
        {
            const FVector2D Edge = Point - Floe.Center;
            Hull.Emplace(Edge, -Layer * Thickness);
            FVector2D VisibleEdge = Edge * .976;
            constexpr double HalfZone = FJTSB3VoronoiIce::ZoneSize * .5;
            const FVector2D SectorCenter = FJTSB3VoronoiIce::ZoneCenter(Floe.Zone);
            for (int32 Axis = 0; Axis < 2; ++Axis)
            {
                const FVector2D Across = Point + (Axis == 0 ? FVector2D(FMath::Sign(Point.X-SectorCenter.X),0)
                    : FVector2D(0,FMath::Sign(Point.Y-SectorCenter.Y)));
                const int32 AdjacentZone = FJTSB3VoronoiIce::FindZone(Across);
                if (FMath::IsNearlyEqual(FMath::Abs(Point[Axis]-SectorCenter[Axis]), HalfZone, .005)
                    && AdjacentZone != INDEX_NONE && AdjacentZone != FJTSB3VoronoiIce::OpenWaterZone)
                    VisibleEdge[Axis] = Edge[Axis] * .997;
            }
            Vertices.Emplace(VisibleEdge, -Layer * Thickness);
            Normals.Add(Layer == 0 ? FVector::UpVector : FVector::DownVector);
            UVs.Add(Point / 200.f);
            Colors.Add(FLinearColor::White);
        }
    }
    for (int32 I = 1; I + 1 < Count; ++I)
        Triangles.Append({0, I+1, I, Count, Count+I, Count+I+1});
    for (int32 I = 0; I < Count; ++I)
    {
        const int32 Next = (I+1) % Count;
        const int32 First = Vertices.Num();
        const FVector Normal = FVector::CrossProduct(Vertices[Next] - Vertices[I], FVector::UpVector).GetSafeNormal();
        const FVector TopA = Vertices[I];
        const FVector TopB = Vertices[Next];
        const FVector BottomA = Vertices[I+Count];
        const FVector BottomB = Vertices[Next+Count];
        Vertices.Append({TopA, TopB, BottomA, BottomB});
        Normals.Append({Normal, Normal, Normal, Normal});
        UVs.Append({{0,0}, {1,0}, {0,1}, {1,1}});
        Colors.Append({FLinearColor::White, FLinearColor::White, FLinearColor::White, FLinearColor::White});
        Triangles.Append({First, First+1, First+2, First+1, First+3, First+2});
    }
    Mesh.CreateMeshSection_LinearColor(0, Vertices, Triangles, Normals, UVs, Colors, {}, false);
    Mesh.AddCollisionConvexMesh(Hull);

    for (int32 Section = 1; Section <= 2; ++Section)
    {
        Vertices.Reset();
        Triangles.Reset();
        const bool bDeep = Section == 2;
        const auto Cut = [&](FVector2D A, FVector2D B, double WidthA, double WidthB)
        {
            const FVector2D Ray = (B - A).GetSafeNormal();
            const FVector2D Side(-Ray.Y, Ray.X);
            const int32 First = Vertices.Num();
            Vertices.Append({FVector(A+Side*WidthA,.50), FVector(A-Side*WidthA,.50),
                FVector(B+Side*WidthB,.50), FVector(B-Side*WidthB,.50)});
            Triangles.Append({First, First+1, First+2, First+1, First+3, First+2,
                First, First+2, First+1, First+1, First+2, First+3});
        };
        const double Width = bDeep ? 5.5 : 1.55;
        for (int32 Branch = 0; Branch < Count; ++Branch)
        {
            const FVector2D Tip = (Floe.Polygon[Branch] - Floe.Center) * (bDeep ? .99 : .75);
            const FVector2D Side(-Tip.Y, Tip.X);
            const FVector2D Knee = Tip * .32 + Side * (Branch % 2 == 0 ? .13 : -.14);
            const FVector2D Bend = Tip * .65 - Side * .09;
            Cut(Tip * .08, Knee, Width * .75, Width);
            Cut(Knee, Bend, Width, Width * .70);
            Cut(Bend, Tip, Width * .70, .15);
            const FVector2D Fork = (Floe.Polygon[(Branch+1)%Count] - Floe.Center) * .55;
            if (bDeep)
            {
                Cut(Knee, Fork, Width * .44, .15);
                Cut(Bend, Tip * .84 + Side * .14, Width * .28, .10);
            }
        }
        Mesh.CreateMeshSection_LinearColor(Section, Vertices, Triangles, {}, {}, {}, {}, false);
        Mesh.SetMeshSectionVisible(Section, false);
    }
}
}

void AJTSIcePoolGrid::BuildVoronoiGeometry()
{
    bHasVoronoiSnapshot = false;
    for (UBoxComponent* Component : CellCollisions)
        if (IsValid(Component)) Component->DestroyComponent();
    CellCollisions.Reset();
    for (UStaticMeshComponent* Component : CellVisuals)
        if (IsValid(Component)) Component->DestroyComponent();
    CellVisuals.Reset();
    for (UProceduralMeshComponent* Component : FloeMeshes)
        if (IsValid(Component)) Component->DestroyComponent();
    FloeMeshes.Reset();
    BuiltCols = BuiltRows = 0;
    Voronoi.Build(VoronoiSeed);
    BuiltVoronoiSeed = VoronoiSeed;
    DisplayedConditions.Init(ECondition::Intact, GetCellCount());
    for (const auto& Floe : Voronoi.Floes)
    {
        // Character movement sends the standing base by path. Both peers build the same ordered cells.
        const bool bGameWorld = GetWorld() && GetWorld()->IsGameWorld();
        const FName BaseName = bGameWorld
            ? FName(*FString::Printf(TEXT("IceFloe_%d_%d"), VoronoiSeed, FloeMeshes.Num())) : NAME_None;
        auto* Mesh = NewObject<UProceduralMeshComponent>(this, BaseName, RF_Transient | RF_DuplicateTransient);
        if (bGameWorld) Mesh->SetNetAddressable();
        Mesh->SetupAttachment(GetRootComponent());
        Mesh->SetRelativeLocation(FVector(Floe.Center, 0.));
        Mesh->SetCollisionProfileName(TEXT("BlockAll"));
        Mesh->SetGenerateOverlapEvents(false);
        Mesh->SetCanEverAffectNavigation(false);
        Mesh->SetCastShadow(false);
        Mesh->bUseComplexAsSimpleCollision = false;
        MakeFloeSections(*Mesh, Floe);
        if (VoronoiMaterials.IsValidIndex(0)) Mesh->SetMaterial(0, VoronoiMaterials[0]);
        if (VoronoiMaterials.IsValidIndex(3)) Mesh->SetMaterial(1, VoronoiMaterials[3]);
        if (VoronoiMaterials.IsValidIndex(4)) Mesh->SetMaterial(2, VoronoiMaterials[4]);
        Mesh->RegisterComponent();
        FloeMeshes.Add(Mesh);
    }
}

void AJTSIcePoolGrid::KeepSwimmersBelowFloe(int32 Index)
{
    // Restore collision only after clearing the underside. Otherwise penetration
    // resolution can choose the top face and eject a treading swimmer onto the ice.
    const auto& Polygon = Voronoi.Floes[Index].Polygon;
    const FVector Up = GetActorUpVector();
    const FVector Underside = GetActorLocation() - Up * FJTSB3VoronoiIce::Thickness;
    for (TActorIterator<AJTSCharacter> It(GetWorld()); It; ++It)
    {
        AJTSCharacter* Player = *It;
        if ((!HasAuthority() && !Player->IsLocallyControlled()) || !UJTSMarsPerceptionSubsystem::IsActivePlayer(Player)) continue;
        auto* Movement = Cast<UJTSCharacterMovementComponent>(Player->GetCharacterMovement());
        if (!Movement || Movement->IsPoolClimbing()) continue;
        const auto* Capsule = Player->GetCapsuleComponent();
        const double HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
        const FVector Center = Player->GetActorLocation();
        const FVector Feet = Center - Up * HalfHeight;
        // The new cell state is already published. Catch a fall between water
        // samples using the same surface threshold as an open hole.
        if (!Movement->IsPoolSwimming() && !IsSubmergedAt(Feet)
            && !(Movement->IsFalling() && FVector::DotProduct(Feet - GetActorLocation(), Up) < -4.)) continue;
        const double Overlap = FVector::DotProduct(Center - Underside, Up) + HalfHeight;
        if (Overlap <= 0.) continue;

        // A capsule straddling a crack may overlap the returning floe even
        // when its centre still belongs to the neighbouring open cell.
        if (CellAt(Center) != Index)
        {
            const FVector2D Point(GetActorTransform().InverseTransformPosition(Center));
            const double RadiusSquared = FMath::Square(Capsule->GetScaledCapsuleRadius());
            bool bTouches = false;
            for (int32 N = 0; N < Polygon.Num(); ++N)
            {
                const FVector2D Edge = FMath::ClosestPointOnSegment2D(Point, Polygon[N], Polygon[(N + 1) % Polygon.Num()]);
                if (FVector2D::DistSquared(Edge, Point) <= RadiusSquared) { bTouches = true; break; }
            }
            if (!bTouches) continue;
        }

        Player->SetActorLocation(Center - Up * (Overlap + 2.), false, nullptr, ETeleportType::TeleportPhysics);
        Movement->SetMovementMode(MOVE_Custom, UJTSCharacterMovementComponent::ColdWaterMode);
        Movement->Velocity -= Up * FMath::Max(0., FVector::DotProduct(Movement->Velocity, Up));
        if (HasAuthority()) Player->ForceNetUpdate();
    }
}

void AJTSIcePoolGrid::RefreshVoronoiCell(int32 Index, bool bAnimate)
{
    if (!FloeMeshes.IsValidIndex(Index)) return;
    const ECondition Condition = FJTSB3VoronoiIce::ReadCondition(PackedVoronoiStates, Index);
    UProceduralMeshComponent* Mesh = FloeMeshes[Index];
    const ECondition Previous = DisplayedConditions[Index];
    DisplayedConditions[Index] = Condition;
    const bool bBroken = Condition == ECondition::Broken;
    if (Previous == Condition && HasActorBegunPlay()) return;
    if (!bBroken)
    {
        SinkingFloes.Remove(Index);
        Mesh->SetRelativeLocationAndRotation(LocalCellCenter(Index), FRotator::ZeroRotator);
        if (Previous == ECondition::Broken) KeepSwimmersBelowFloe(Index);
    }
    Mesh->SetCollisionEnabled(bBroken ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryAndPhysics);
    Mesh->SetMeshSectionVisible(1, Condition == ECondition::LightCrack);
    Mesh->SetMeshSectionVisible(2, Condition == ECondition::DeepCrack);
    const int32 Material = bBroken ? 2 : static_cast<int32>(Condition);
    if (VoronoiMaterials.IsValidIndex(Material)) Mesh->SetMaterial(0, VoronoiMaterials[Material]);
    const bool bLocalFX = bAnimate && HasActorBegunPlay() && GetNetMode() != NM_DedicatedServer;
    if (bLocalFX && Condition > Previous)
    {
        // Rate-limit each stage separately so a trail of fine cracks cannot mask imminent failure.
        const bool bDeep = Condition == ECondition::DeepCrack;
        double& NextCue = bBroken ? NextBreakCue : (bDeep ? NextDeepCrackCue : NextLightCrackCue);
        const double Now = GetWorld()->GetTimeSeconds();
        const APawn* Listener = UGameplayStatics::GetPlayerPawn(this, 0);
        const FVector Location = GetCellCenter(Index);
        if (Listener && Now >= NextCue)
        {
            const float Gain = 1.f - FVector::Distance(Location, Listener->GetActorLocation()) / (bBroken ? 1600.f : 750.f);
            if (Gain > 0.f)
            {
                NextCue = Now + (bBroken ? .09 : bDeep ? .12 : .22);
                if (WarningSound)
                    UGameplayStatics::PlaySoundAtLocation(this, WarningSound, Location,
                        Gain * (bBroken ? .95f : bDeep ? .83f : .38f), bBroken ? .72f : bDeep ? .94f : 1.40f);
                if (bBroken && ShatterSound)
                    UGameplayStatics::PlaySoundAtLocation(this, ShatterSound, Location, Gain * .45f);
            }
        }
    }
    if (bLocalFX && bBroken)
    {
        SinkingFloes.Add(Index, GetWorld()->GetTimeSeconds());
        if (!GetWorldTimerManager().IsTimerActive(SinkTimer))
            GetWorldTimerManager().SetTimer(SinkTimer, this, &ThisClass::AnimateSinkingFloes, 1.f/30.f, true);
        return;
    }
    Mesh->SetVisibility(!bBroken);
}

void AJTSIcePoolGrid::AnimateSinkingFloes()
{
    const double Now = GetWorld()->GetTimeSeconds();
    for (auto It = SinkingFloes.CreateIterator(); It; ++It)
    {
        const int32 Index = It.Key();
        const double Age = (Now - It.Value()) * 1.6;
        auto* Mesh = FloeMeshes[Index].Get();
        Mesh->SetRelativeLocationAndRotation(LocalCellCenter(Index) - FVector(0,0,190*Age*Age),
            FRotator(58*Age, 17*Age, (Index%2 ? -65 : 65)*Age));
        if (Age >= .82)
        {
            Mesh->SetVisibility(false);
            It.RemoveCurrent();
        }
    }
    if (SinkingFloes.IsEmpty()) GetWorldTimerManager().ClearTimer(SinkTimer);
}

void AJTSIcePoolGrid::PublishVoronoiChanges(const TArray<int32>& Changed)
{
    bool bChanged = false;
    for (const int32 Index : Changed)
    {
        const ECondition Before = FJTSB3VoronoiIce::ReadCondition(PackedVoronoiStates, Index);
        const ECondition Next = Voronoi.Condition(Index);
        if (Before == Next) continue;
        FJTSB3VoronoiIce::WriteCondition(PackedVoronoiStates, Index, Next);
        if (Next == ECondition::Broken)
            if (auto* Perception = GetWorld()->GetSubsystem<UJTSMarsPerceptionSubsystem>())
                Perception->ReportGroundAction(GetCellCenter(Index), this, EJTSMarsVibration::IceBreak);
        RefreshVoronoiCell(Index);
        bChanged = true;
    }
    if (bChanged) ForceNetUpdate();
}

void AJTSIcePoolGrid::UpdateVoronoiPool(double Now, float Seconds)
{
    TArray<int32> Changed;
    Voronoi.AdvanceFractures(Seconds, Changed);
    TSet<int32> Occupied;
    TArray<TObjectPtr<AJTSCharacter>> InWater;
    for (TActorIterator<AJTSCharacter> It(GetWorld()); It; ++It)
    {
        AJTSCharacter* Character = *It;
        if (!UJTSMarsPerceptionSubsystem::IsActivePlayer(Character)) continue;
        const FVector Feet = Character->GetActorLocation() - Character->GetActorUpVector() * Character->GetSimpleCollisionHalfHeight();
        if (IsSubmergedAt(Feet))
        {
            InWater.Add(Character);
            if (Seconds > 0.f)
                Character->GetHealthComponent()->ApplyDamage(HypothermiaDamagePerSecond * Seconds, nullptr, this, true);
            continue;
        }
        const auto* Movement = Character->GetCharacterMovement();
        const int32 Cell = CellAt(Feet);
        if (Cell == INDEX_NONE || !Character->IsSupportedByFloor()
            || Movement->CurrentFloor.HitResult.GetActor() != this) continue;
        const bool bSprint = Character->IsActivelySprinting();
        Voronoi.Load(Cell, Seconds * (bSprint ? SprintLoadPerSecond : FootLoadPerSecond), Changed);
        if (bSprint)
        {
            double& Step = NextSprintStep.FindOrAdd(Character);
            if (Now >= Step)
            {
                Voronoi.Load(Cell, 18.f, Changed);
                Step = Now + .36;
            }
        }
        Occupied.Add(Cell);
    }
    Voronoi.ResetUnoccupiedFloes(Occupied);
    if (SubmergedPlayers != InWater)
    {
        SubmergedPlayers = MoveTemp(InWater);
        ForceNetUpdate();
    }
    for (const int32 Cell : Occupied) Voronoi.Stand(Cell, Seconds, Changed);
    for (auto It = JuvenileBeacons.CreateIterator(); It; ++It)
        if (!It.Key().IsValid() || !SubmergedPlayers.Contains(It.Key().Get()) || Now - It.Value().LastContact > 2.2)
            It.RemoveCurrent();
    Voronoi.AdvanceFreeze(Now, Changed);
    PublishVoronoiChanges(Changed);
    UpdatePickups(Now);
}

bool AJTSIcePoolGrid::ContainsTacticalLocation(const FVector& Point) const
{
    if (!bVoronoi) return false;
    const FVector Local = GetActorTransform().InverseTransformPosition(Point);
    return FMath::Abs(Local.X) <= FJTSB3VoronoiIce::HalfWidth
        && Local.Y >= -FJTSB3VoronoiIce::HalfWidth && Local.Y <= 2600
        && Local.Z >= -PoolDepth && Local.Z < 600;
}

bool AJTSIcePoolGrid::ActivateCondenser(int32 Zone, AJTSCharacter& Operator)
{
    if (!HasAuthority() || !ContainsTacticalLocation(Operator.GetActorLocation())
        || !UJTSMarsPerceptionSubsystem::IsActivePlayer(&Operator)
        || !JTSB3Progression::Has(GetWorld(), EJTSB3Module::Terrain)
        || !JTSB3Progression::Has(GetWorld(), EJTSB3Module::Condenser)) return false;
    if (!Voronoi.StartFreeze(Zone, GetWorld()->GetTimeSeconds())) return false;
    CondenserTimes = Voronoi.ActivatedAt;
    ForceNetUpdate();
    return true;
}

double AJTSIcePoolGrid::GetCondenserAge(int32 Zone) const
{
    if (!CondenserTimes.IsValidIndex(Zone)) return FJTSB3VoronoiIce::CooldownSeconds;
    const auto* State = GetWorld()->GetGameState();
    const double Now = State ? State->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
    return Now - CondenserTimes[Zone];
}

void AJTSIcePoolGrid::ReportJuvenileContact(AJTSCharacter& Player)
{
    if (!HasAuthority() || !SubmergedPlayers.Contains(&Player)) return;
    const double Now = GetWorld()->GetTimeSeconds();
    FJuvenileBeacon& Beacon = JuvenileBeacons.FindOrAdd(&Player, {Now, Now});
    Beacon.LastContact = Now;
    if (Now - Beacon.FirstContact >= 4. && Now >= Beacon.NextCue)
    {
        Beacon.NextCue = Now + 2.2;
        MulticastAquaticCue(Player.GetActorLocation(), false);
    }
}

void AJTSIcePoolGrid::MulticastAquaticCue_Implementation(FVector_NetQuantize Location, bool bRam)
{
    if (GetNetMode() == NM_DedicatedServer) return;
    const auto* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0);
    if (!Camera || FVector::DistSquared(Location, Camera->GetCameraLocation()) > FMath::Square(2400.)) return;
    if (JuvenileBeaconSound) UGameplayStatics::PlaySoundAtLocation(this, JuvenileBeaconSound, Location, bRam ? .85f : .55f, bRam ? .72f : 1.f);
    const int32 Cell = CellAt(Location);
    if (!JuvenileRippleMesh || !JuvenileRippleMaterial
        || (!bRam && Cell != INDEX_NONE && GetCellState(Cell) != EJTSIceCellState::Broken)) return;

    FVector Local = GetActorTransform().InverseTransformPosition(Location);
    Local.Z = 3.;
    auto* Splash = NewObject<UStaticMeshComponent>(this);
    Splash->SetupAttachment(GetRootComponent());
    Splash->SetStaticMesh(JuvenileRippleMesh);
    Splash->SetMaterial(0, JuvenileRippleMaterial);
    Splash->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Splash->SetCastShadow(false);
    Splash->SetRelativeLocation(Local);
    Splash->SetRelativeScale3D(FVector(1.8, 1.8, 1.));
    Splash->RegisterComponent();
    FTimerHandle Cue;
    GetWorldTimerManager().SetTimer(Cue, FTimerDelegate::CreateWeakLambda(Splash, [Splash]
    {
        Splash->SetRelativeScale3D(FVector(2.6, 2.6, 1.));
        FTimerHandle Fade;
        Splash->GetWorld()->GetTimerManager().SetTimer(Fade, FTimerDelegate::CreateWeakLambda(Splash, [Splash]
        {
            Splash->DestroyComponent();
        }), .27f, false);
    }), .17f, false);
}

bool AJTSIcePoolGrid::HasJuvenileBeacon(const AJTSCharacter& Player) const
{
    const auto* Beacon = JuvenileBeacons.Find(TWeakObjectPtr<AJTSCharacter>(const_cast<AJTSCharacter*>(&Player)));
    return Beacon && Beacon->LastContact - Beacon->FirstContact >= 4.0;
}
