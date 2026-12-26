#include "space/Systems/JTSMarsPerceptionSubsystem.h"

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "space/Components/JTSFacilityConditionComponent.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Core/JTSGameState.h"
#include "space/Player/JTSCharacter.h"
#include "space/Player/JTSCharacterMovementComponent.h"
#include "space/Systems/JTSExpeditionSubsystem.h"
#include "space/World/Facility/JTSInteriorZone.h"
#include "space/World/Facility/JTSFacilityHazard.h"
#include "space/Planets/Mars/JTSMarsB3Devices.h"
#include "space/Planets/Mars/JTSMarsB4Devices.h"
#include "space/Planets/Mars/JTSMarsBioDevices.h"
#include "space/World/JTSPlanetAnchor.h"

namespace
{
constexpr double VibrationWindow = .75;
constexpr int32 MaxVibrationEvents = 512;
constexpr double FixedLightWarmup = 8;
constexpr double WaistLampConeCos = .5299192642; // cos(58 degrees), matching the lamp's outer cone.
}

bool UJTSMarsPerceptionSubsystem::DoesSupportWorldType(EWorldType::Type WorldType) const
{
    return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

bool UJTSMarsPerceptionSubsystem::Contains(const UBoxComponent* Bounds, const FVector& Point)
{
    return IsValid(Bounds) && Bounds->GetComponentScale().GetAbsMin() > UE_SMALL_NUMBER
        && FBox(-Bounds->GetUnscaledBoxExtent(), Bounds->GetUnscaledBoxExtent())
            .IsInsideOrOn(Bounds->GetComponentTransform().InverseTransformPosition(Point));
}

bool UJTSMarsPerceptionSubsystem::IsActivePlayer(const AJTSCharacter* Character)
{
    return IsValid(Character) && !Character->IsBoarded() && !Character->GetHealthComponent()->IsDead();
}

void UJTSMarsPerceptionSubsystem::RegisterSoilZone(AActor* Zone, bool bSoftSoil)
{
    if (GetWorld()->GetNetMode() != NM_Client && IsValid(Zone) && Zone->GetWorld() == GetWorld() && Zone->HasAuthority())
        SoilZones.Add(Zone, bSoftSoil);
}

void UJTSMarsPerceptionSubsystem::UnregisterSoilZone(AActor* Zone)
{
    SoilZones.Remove(Zone);
}

AActor* UJTSMarsPerceptionSubsystem::FindSoilZone(const FVector& Point) const
{
    AActor* Best = nullptr;
    double BestVolume = TNumericLimits<double>::Max();
    for (const auto& Entry : SoilZones)
    {
        AActor* Zone = Entry.Key.Get();
        if (!Zone) continue;
        const auto* Bounds = Zone->FindComponentByClass<UBoxComponent>();
        const FBox Box = Bounds ? Bounds->Bounds.GetBox() : Zone->GetComponentsBoundingBox(true);
        if (!(Bounds ? Contains(Bounds, Point) : Box.IsInsideOrOn(Point))) continue;
        const double Volume = Box.GetVolume();
        if (Volume < BestVolume || (Volume == BestVolume && Best && SoilZones.FindRef(Best) && !Entry.Value))
        {
            Best = Zone;
            BestVolume = Volume;
        }
    }
    return Best;
}

float UJTSMarsPerceptionSubsystem::GroundStrength(EJTSMarsVibration Action, bool bSoftSoil)
{
    switch (Action)
    {
        case EJTSMarsVibration::SlowWalk: return bSoftSoil ? 1.f : 0.f;
        case EJTSMarsVibration::Walk: return bSoftSoil ? 2.f : 0.f;
        case EJTSMarsVibration::Run: return bSoftSoil ? 4.f : 1.f;
        case EJTSMarsVibration::Landing: return bSoftSoil ? 6.f : 3.f;
        case EJTSMarsVibration::Gunshot: return bSoftSoil ? 6.f : 3.f;
        case EJTSMarsVibration::Mining: return bSoftSoil ? 4.f : 2.f;
        case EJTSMarsVibration::IceBreak: return 4.f;
    }
    return 0;
}

void UJTSMarsPerceptionSubsystem::EmitVibration(const FVector& Location, float Strength, AActor* Source, AActor* Zone)
{
    if (GetWorld()->GetNetMode() == NM_Client || Location.ContainsNaN() || !FMath::IsFinite(Strength) || Strength <= 0
        || (Source && (Source->GetWorld() != GetWorld() || !Source->HasAuthority()))
        || (Zone && Zone->GetWorld() != GetWorld())) return;

    const double Now = GetWorld()->GetTimeSeconds();
    Vibrations.RemoveAll([Now](const FVibrationEvent& Event) { return Now - Event.Time > VibrationWindow; });
    if (Vibrations.Num() >= MaxVibrationEvents) Vibrations.RemoveAt(0, 1, EAllowShrinking::No);
    Vibrations.Add({{Location, Strength, Source, Zone ? Zone : FindSoilZone(Location)}, Now});
    if (Source) Source->MakeNoise(FMath::Min(Strength / 6.f, 1.f), Cast<APawn>(Source), Location);
}

void UJTSMarsPerceptionSubsystem::ReportGroundAction(const FVector& Location, AActor* Source, EJTSMarsVibration Action)
{
    if (GetWorld()->GetNetMode() == NM_Client || Location.ContainsNaN()
        || (Source && (!Source->HasAuthority() || Source->GetWorld() != GetWorld()))) return;
    if (OnAudibleAction.IsBound())
    {
        float Radius = 100.f;
        switch (Action)
        {
        case EJTSMarsVibration::Run: Radius = 850.f; break;
        case EJTSMarsVibration::Landing: Radius = 1000.f; break;
        case EJTSMarsVibration::Gunshot: Radius = 5000.f; break;
        case EJTSMarsVibration::Mining: Radius = 950.f; break;
        case EJTSMarsVibration::IceBreak: Radius = 1800.f; break;
        default: break;
        }
        OnAudibleAction.Broadcast(Location, Source, Radius);
    }
    if (auto* Pool = FindIcePool(Location))
    {
        const int32 Cell = Pool->CellAt(Location);
        if (Pool->IsPier(Cell) || IsSubmerged(Source)) return;
        const double Now = GetWorld()->GetTimeSeconds();
        IceVibrations.RemoveAllSwap([Now](const FIceVibration& Event)
        {
            return !Event.Pool.IsValid() || Now - Event.Time > VibrationWindow;
        }, EAllowShrinking::No);
        if (IceVibrations.Num() >= MaxVibrationEvents) IceVibrations.RemoveAt(0, 1, EAllowShrinking::No);
        IceVibrations.Add({Pool, Cell, Action, Now});
        return;
    }
    AActor* Zone = FindSoilZone(Location);
    EmitVibration(Location, GroundStrength(Action, SoilZones.FindRef(Zone)), Source, Zone);
}

void UJTSMarsPerceptionSubsystem::RegisterIcePool(AJTSIcePoolGrid* Pool)
{
    if (IsValid(Pool) && Pool->GetWorld() == GetWorld()) IcePools.Add(Pool);
}

void UJTSMarsPerceptionSubsystem::UnregisterIcePool(AJTSIcePoolGrid* Pool)
{
    IcePools.Remove(Pool);
}

AJTSIcePoolGrid* UJTSMarsPerceptionSubsystem::FindIcePool(const FVector& Point) const
{
    for (const auto& Entry : IcePools)
        if (auto* Pool = Entry.Get(); Pool && Pool->IsNearIce(Point)) return Pool;
    return nullptr;
}

bool UJTSMarsPerceptionSubsystem::IsSubmerged(const AActor* Actor)
{
    const auto* Character = Cast<AJTSCharacter>(Actor);
    const auto* World = Character ? Character->GetWorld() : nullptr;
    const auto* Perception = World ? World->GetSubsystem<UJTSMarsPerceptionSubsystem>() : nullptr;
    if (!Perception) return false;
    for (const auto& Entry : Perception->IcePools)
    {
        const auto* Pool = Entry.Get();
        if (!Pool) continue;
        if (World->GetNetMode() == NM_Client)
        {
            if (Pool->GetSubmergedPlayers().Contains(Character)) return true;
        }
        else if (IsActivePlayer(Character) && Pool->IsSubmergedAt(
            Character->GetActorLocation() - Character->GetActorUpVector() * Character->GetSimpleCollisionHalfHeight()))
        {
            return true;
        }
    }
    return false;
}

float UJTSMarsPerceptionSubsystem::GetSubmergedSpeedMultiplier(const AActor* Actor)
{
    return IsSubmerged(Actor) ? .3f : 1.f;
}

bool UJTSMarsPerceptionSubsystem::CanReachPoolsideDevice(const APawn* Pawn)
{
    if (!IsValid(Pawn)) return false;
    const auto* Movement = Cast<UJTSCharacterMovementComponent>(Pawn->GetMovementComponent());
    if (Movement && Movement->IsPoolClimbing()) return false;
    if (Movement && Movement->IsPoolSwimming()) return !Movement->IsPoolDiving();
    return !IsSubmerged(Pawn);
}

int32 UJTSMarsPerceptionSubsystem::FindIceAmbushCell(const AJTSIcePoolGrid& Pool, const FVector& Location, float Radius) const
{
    int32 BestCell = INDEX_NONE;
    double BestDistance = FMath::Square(AJTSFeederDevice::AttractionRadius);
    for (TActorIterator<AJTSFeederDevice> It(GetWorld()); It; ++It)
    {
        const auto& Feeder = **It;
        const int32 Cell = Feeder.GetBaitCell(&Pool);
        const double Distance = FVector::DistSquared(Location, Feeder.GetActorLocation());
        if (Cell != INDEX_NONE && Feeder.IsActive() && Distance <= BestDistance)
        {
            BestCell = Cell;
            BestDistance = Distance;
        }
    }
    if (BestCell != INDEX_NONE) return BestCell;

    const double Now = GetWorld()->GetTimeSeconds();
    const int32 DirectCell = Pool.CellAt(Location);
    TArray<float, TInlineAllocator<AJTSIcePoolGrid::CellCount>> Strengths;
    Strengths.SetNumZeroed(Pool.GetCellCount());
    for (const auto& Sample : IceVibrations)
    {
        if (Sample.Pool.Get() != &Pool || !Strengths.IsValidIndex(Sample.Cell) || Now - Sample.Time > VibrationWindow
            || (Sample.Action == EJTSMarsVibration::SlowWalk && Sample.Cell != DirectCell)) continue;
        Strengths[Sample.Cell] += GroundStrength(Sample.Action, true);
    }
    float BestStrength = 0;
    BestDistance = FMath::Square(Radius);
    for (int32 Cell = 0; Cell < Pool.GetCellCount(); ++Cell)
    {
        if (Strengths[Cell] <= 0 || Strengths[Cell] < BestStrength) continue;
        const double Distance = FVector::DistSquared(Location, Pool.GetCellCenter(Cell));
        if (Distance > FMath::Square(Radius) || (Strengths[Cell] == BestStrength && Distance >= BestDistance)) continue;
        BestCell = Cell;
        BestStrength = Strengths[Cell];
        BestDistance = Distance;
    }
    return BestCell;
}

void UJTSMarsPerceptionSubsystem::ReportIceBlast(const FVector& Origin, float Radius) const
{
    for (const auto& Entry : IcePools)
        if (auto* Pool = Entry.Get()) Pool->ApplyBlast(Origin, Radius);
}

void UJTSMarsPerceptionSubsystem::ReportFootstep(AJTSCharacter* Character, float Speed, float WalkSpeed, bool bSprinting)
{
    if (!IsActivePlayer(Character) || !Character->HasAuthority() || Speed < 15.f) return;
    const double Now = GetWorld()->GetTimeSeconds();
    double& Next = NextFootsteps.FindOrAdd(Character);
    if (Now < Next) return;
    const bool bRunning = bSprinting && Speed > WalkSpeed;
    const bool bSlow = Speed < WalkSpeed * .5f;
    Next = Now + (bRunning ? .28 : bSlow ? .55 : .4);
    const float HalfHeight = Character->GetSimpleCollisionHalfHeight();
    ReportGroundAction(Character->GetActorLocation() - Character->GetActorUpVector() * HalfHeight, Character,
        bRunning ? EJTSMarsVibration::Run : bSlow ? EJTSMarsVibration::SlowWalk : EJTSMarsVibration::Walk);
}

bool UJTSMarsPerceptionSubsystem::FindStrongestVibration(const FVector& Location, float Radius, FJTSMarsVibration& Out) const
{
    return FindGroundVibration(Location, Radius, false, Out);
}

bool UJTSMarsPerceptionSubsystem::FindBurrowVibration(const FVector& Location, FJTSMarsVibration& Out) const
{
    return FindGroundVibration(Location, 800.f, true, Out);
}

bool UJTSMarsPerceptionSubsystem::FindGroundVibration(const FVector& Location, float Radius, bool bBurrow, FJTSMarsVibration& Out) const
{
    Out = {};
    if (Radius < 0) return false;
    struct FGroup
    {
        FVector WeightedLocation = FVector::ZeroVector;
        FJTSMarsVibration Strongest;
        float Strength = 0;
        double DistanceSquared = TNumericLimits<double>::Max();
    };
    TArray<FGroup, TInlineAllocator<8>> Groups;
    TMap<TWeakObjectPtr<AActor>, int32> ZoneGroups;
    const double Now = GetWorld()->GetTimeSeconds();
    const auto* Room = bBurrow ? AJTSInteriorZone::FindAt(GetWorld(), Location) : nullptr;
    const auto* HomeSoil = bBurrow ? FindSoilZone(Location) : nullptr;
    TSet<const AJTSWindrowTurner*> SampledTurners;
    double NearestTurner = TNumericLimits<double>::Max();
    for (int32 Offset = 0; Offset < Vibrations.Num(); ++Offset)
    {
        const FVibrationEvent& Event = Vibrations[bBurrow ? Vibrations.Num() - 1 - Offset : Offset];
        const FJTSMarsVibration& Sample = Event.Sample;
        if (Now - Event.Time > VibrationWindow) continue;
        const double DistanceSquared = FVector::DistSquared(Location, Sample.Location);
        if (bBurrow)
        {
            if (const auto* Turner = Cast<AJTSWindrowTurner>(Sample.Source.Get()))
            {
                if (!Turner->bRunning || SampledTurners.Contains(Turner)) continue;
                SampledTurners.Add(Turner);
                const bool bSameBed = HomeSoil && Sample.Zone.Get() == HomeSoil;
                if ((bSameBed || DistanceSquared <= FMath::Square(Radius)) && DistanceSquared < NearestTurner
                    && AJTSInteriorZone::FindAt(GetWorld(), Sample.Location) == Room)
                {
                    Out = Sample;
                    NearestTurner = DistanceSquared;
                }
                continue;
            }
            if (Sample.Source.IsStale() || AJTSInteriorZone::FindAt(GetWorld(), Sample.Location) != Room) continue;
        }
        if (DistanceSquared > FMath::Square(Radius)) continue;
        int32 GroupIndex;
        if (Sample.Zone.IsValid())
        {
            int32& Index = ZoneGroups.FindOrAdd(Sample.Zone, INDEX_NONE);
            if (Index == INDEX_NONE) Index = Groups.AddDefaulted();
            GroupIndex = Index;
        }
        else GroupIndex = Groups.AddDefaulted();
        FGroup& Group = Groups[GroupIndex];
        Group.WeightedLocation += Sample.Location * Sample.Strength;
        Group.Strength += Sample.Strength;
        if (Sample.Strength > Group.Strongest.Strength
            || (Sample.Strength == Group.Strongest.Strength && DistanceSquared < Group.DistanceSquared))
        {
            Group.Strongest = Sample;
            Group.DistanceSquared = DistanceSquared;
        }
    }
    if (NearestTurner < TNumericLimits<double>::Max()) return true;
    double BestDistance = TNumericLimits<double>::Max();
    for (const FGroup& Group : Groups)
    {
        const FVector Center = Group.WeightedLocation / Group.Strength;
        const double Distance = FVector::DistSquared(Location, Center);
        if (bBurrow && (Group.Strength < 2.f || (Group.Strength < 4.f && Distance > FMath::Square(400.)))) continue;
        if (Group.Strength < Out.Strength || (Group.Strength == Out.Strength && Distance >= BestDistance)) continue;
        Out = Group.Strongest;
        Out.Location = Center;
        Out.Strength = Group.Strength;
        BestDistance = Distance;
    }
    return Out.Strength > 0;
}

void UJTSMarsPerceptionSubsystem::RegisterLightSource(AActor* Source, EJTSMarsLight Kind, float Range, const UBoxComponent* Bounds)
{
    if (!IsValid(Source) || Source->GetWorld() != GetWorld() || !Source->HasAuthority() || Range <= 0 || !FMath::IsFinite(Range)) return;
    FLightSource* Existing = Lights.Find(Source);
    const double LitSince = Existing ? Existing->LitSince : GetWorld()->GetTimeSeconds();
    Lights.Add(Source, {Kind, Range, LitSince, Bounds});
}

void UJTSMarsPerceptionSubsystem::UnregisterLightSource(AActor* Source)
{
    Lights.Remove(Source);
}

bool UJTSMarsPerceptionSubsystem::HasLineOfSight(const FVector& Start, const FVector& End, const AActor* Source, const AActor* Recipient) const
{
    FCollisionQueryParams Query(SCENE_QUERY_STAT(MarsLight), true, Source);
    if (Recipient) Query.AddIgnoredActor(Recipient);
    return !GetWorld()->LineTraceTestByChannel(Start, End, ECC_Visibility, Query);
}

bool UJTSMarsPerceptionSubsystem::ReadWaistLamp(AJTSCharacter* Character, const FVector& Point, const AActor* Recipient, FJTSMarsLightTarget& Out) const
{
    if (!IsActivePlayer(Character) || !Character->GetInventoryComponent()->IsWaistLampEquipped() || Character == Recipient) return false;
    const FVector Up = Character->GetActorUpVector();
    const FVector Forward = FQuat(Character->GetActorRightVector(), FMath::DegreesToRadians(-Character->GetAimPitch()))
        .RotateVector(Character->GetActorForwardVector());
    const FVector Origin = Character->GetActorLocation() + Up * (Character->GetSimpleCollisionHalfHeight() * .5) + Forward * 20;
    const FVector Offset = Point - Origin;
    const double Range = GetFogDensity(Point) >= .75f ? 300. : GetWaistLampRange(Character);
    if (Offset.SizeSquared() > FMath::Square(Range)
        || (!Offset.IsNearlyZero() && FVector::DotProduct(Forward, Offset.GetSafeNormal()) < WaistLampConeCos)
        || !HasLineOfSight(Origin, Point, Character, Recipient)) return false;

    Out = {Character->GetActorLocation(), Character, EJTSMarsLight::WaistLamp, GetWaistLampMultiplier(Character)};
    return true;
}

bool UJTSMarsPerceptionSubsystem::FindWaistLamp(const FVector& Point, FJTSMarsLightTarget& Out, const AActor* Recipient) const
{
    Out = {};
    double BestDistance = TNumericLimits<double>::Max();
    for (TActorIterator<AJTSCharacter> It(GetWorld()); It; ++It)
    {
        FJTSMarsLightTarget Candidate;
        if (!ReadWaistLamp(*It, Point, Recipient, Candidate)) continue;
        const double Distance = FVector::DistSquared(Point, Candidate.Location);
        if (Candidate.Brightness < Out.Brightness || (Candidate.Brightness == Out.Brightness && Distance >= BestDistance)) continue;
        Out = Candidate;
        BestDistance = Distance;
    }
    return Out.Source.IsValid();
}

bool UJTSMarsPerceptionSubsystem::FindWorkLight(const FVector& Point, FJTSMarsLightTarget& Out, const AActor* Recipient) const
{
    Out = {};
    double BestDistance = TNumericLimits<double>::Max();
    for (const auto& Entry : Lights)
    {
        const AActor* Source = Entry.Key.Get();
        const auto& Light = Entry.Value;
        if (!Source || Light.Kind != EJTSMarsLight::WorkLight) continue;
        const double Distance = FVector::DistSquared(Point, Source->GetActorLocation());
        if (Distance > FMath::Square(Light.Range) || Distance >= BestDistance
            || !HasLineOfSight(Source->GetActorLocation(), Point, Source, Recipient)) continue;
        Out = {Source->GetActorLocation(), Entry.Key, Light.Kind, 6};
        BestDistance = Distance;
    }
    return Out.Source.IsValid();
}

bool UJTSMarsPerceptionSubsystem::IsIlluminated(const FVector& Point, const AActor* Recipient) const
{
    for (const auto& Entry : Lights)
    {
        const AActor* Source = Entry.Key.Get();
        if (!Source) continue;
        if (const auto* Bounds = Entry.Value.Bounds.Get())
        {
            if (Contains(Bounds, Point)) return true;
            continue;
        }
        if (FVector::DistSquared(Source->GetActorLocation(), Point) <= FMath::Square(Entry.Value.Range)
            && HasLineOfSight(Source->GetActorLocation(), Point, Source, Recipient)) return true;
    }
    FJTSMarsLightTarget Lamp;
    return FindWaistLamp(Point, Lamp, Recipient);
}

bool UJTSMarsPerceptionSubsystem::FindBrightestMothTarget(const FVector& Point, float SearchRadius, FJTSMarsLightTarget& Out, const AActor* Recipient) const
{
    Out = {};
    double BestDistance = TNumericLimits<double>::Max();
    const double Now = GetWorld()->GetTimeSeconds();
    const auto* Room = AJTSInteriorZone::FindAt(GetWorld(), Point);
    const bool bRoomWide = Room && Room->bRoomWideLampAttraction;
    for (const auto& Entry : Lights)
    {
        const AActor* Source = Entry.Key.Get();
        const FLightSource& Light = Entry.Value;
        if (!Source || Light.Kind == EJTSMarsLight::WorkLight || Now - Light.LitSince < FixedLightWarmup) continue;
        const bool bInside = Contains(Light.Bounds.Get(), Point);
        FVector Target = Light.Bounds.IsValid() ? Light.Bounds->GetComponentLocation() : Source->GetActorLocation();
        if (const auto* Trap = Cast<AJTSInsectTrap>(Source)) Target = Trap->Light->GetComponentLocation();
        if (bRoomWide && AJTSInteriorZone::FindAt(GetWorld(), Target) != Room) continue;
        const double Distance = FVector::DistSquared(Point, Target);
        const float Brightness = 1.f + static_cast<uint8>(Light.Kind);
        if ((!bInside && (Distance > FMath::Square(FMath::Min(SearchRadius, Light.Range))
                || !HasLineOfSight(Target, Point, Source, Recipient)))
            || Brightness < Out.Brightness || (Brightness == Out.Brightness && Distance >= BestDistance)) continue;
        Out = {Target, Entry.Key, Light.Kind, Brightness};
        BestDistance = Distance;
    }
    if (Out.Source.IsValid()) return true;
    if (!bRoomWide)
        return FindWaistLamp(Point, Out, Recipient) && FVector::DistSquared(Point, Out.Location) <= FMath::Square(SearchRadius);

    for (TActorIterator<AJTSCharacter> It(GetWorld()); It; ++It)
    {
        if (!IsActivePlayer(*It) || !It->GetInventoryComponent()->IsWaistLampEquipped()
            || AJTSInteriorZone::FindAt(GetWorld(), It->GetActorLocation()) != Room) continue;
        const FVector Target = It->GetActorLocation();
        const float Brightness = GetWaistLampMultiplier(*It);
        const double Distance = FVector::DistSquared(Point, Target);
        if (Brightness < Out.Brightness || (Brightness == Out.Brightness && Distance >= BestDistance)) continue;
        Out = {Target, *It, EJTSMarsLight::WaistLamp, Brightness};
        BestDistance = Distance;
    }
    return Out.Source.IsValid();
}

void UJTSMarsPerceptionSubsystem::RegisterFog(AActor* Source, float Radius, float Density, const UBoxComponent* Bounds,
    FName ReducedFlag, const UJTSFacilityConditionComponent* Conditions)
{
    if (IsValid(Source) && Source->GetWorld() == GetWorld())
        Fog.Add(Source, {Radius, FMath::Clamp(Density, 0.f, 1.f), Bounds, ReducedFlag, Conditions});
}

void UJTSMarsPerceptionSubsystem::UnregisterFog(AActor* Source)
{
    Fog.Remove(Source);
}

const AJTSFacilityHazard* UJTSMarsPerceptionSubsystem::ImmersedFog(const FVector& Point) const
{
    for (const auto& Entry : Fog)
    {
        const auto* Hazard = Cast<AJTSFacilityHazard>(Entry.Key.Get());
        if (Hazard && Hazard->ImmersedView && Hazard->ContainsSporeFog(Point)) return Hazard;
    }
    return nullptr;
}

void UJTSMarsPerceptionSubsystem::HideSporeMeshes(TSet<FPrimitiveComponentId>& Hidden) const
{
    for (const auto& Entry : Fog)
        if (const auto* Hazard = Cast<AJTSFacilityHazard>(Entry.Key.Get()); Hazard && Hazard->ImmersedView)
            Hidden.Add(Hazard->Visual->GetPrimitiveSceneId());
}

float UJTSMarsPerceptionSubsystem::GetFogDensity(const FVector& Point) const
{
    float Density = 0;
    for (const auto& Entry : Fog)
    {
        const AActor* Source = Entry.Key.Get();
        if (!Source) continue;
        const auto& Volume = Entry.Value;
        if (const auto* Hazard = Cast<AJTSFacilityHazard>(Source))
        {
            if (Hazard->ContainsSporeFog(Point)) Density = FMath::Max(Density, Volume.Density);
            continue;
        }
        const auto* Bounds = Volume.Bounds.Get();
        if (Bounds ? Contains(Bounds, Point) : FVector::DistSquared(Source->GetActorLocation(), Point) <= FMath::Square(Volume.Radius))
        {
            if (const auto* Conditions = Volume.Conditions.Get(); Conditions && !Conditions->IsSatisfied()) continue;
            Density = FMath::Max(Density, HasFacilityFlag(Volume.ReducedFlag) ? Volume.Density * .2f : Volume.Density);
        }
    }
    return Density;
}

float UJTSMarsPerceptionSubsystem::GetWaistLampRange(const AJTSCharacter* Character) const
{
    return GetFogDensity(Character->GetActorLocation()) >= .75f ? 300.f : 800.f;
}

bool UJTSMarsPerceptionSubsystem::UsesMarsLighting(const AJTSCharacter* Character) const
{
    if (GetFogDensity(Character->GetActorLocation()) > 0) return true;
    const auto* Interior = AJTSInteriorZone::FindAt(GetWorld(), Character->GetActorLocation());
    return Interior && Interior->Planet && Interior->Planet->GetPlanetId() == FName(TEXT("Mars"));
}

float UJTSMarsPerceptionSubsystem::GetWaistLampMultiplier(const AJTSCharacter* Character) const
{
    for (const auto& Entry : MothObstructions)
        if (Entry.Key.IsValid() && Entry.Value.Get() == Character) return .4f;
    return 1.f;
}

void UJTSMarsPerceptionSubsystem::SetMothObstruction(const AActor* Flock, AJTSCharacter* Character)
{
    if (Character) MothObstructions.Add(Flock, Character);
    else MothObstructions.Remove(Flock);
}

const FName UJTSMarsPerceptionSubsystem::UndergroundPowerFlag(TEXT("Mars_BM_Powered"));

bool UJTSMarsPerceptionSubsystem::HasFacilityFlag(FName Flag) const
{
    if (Flag.IsNone()) return false;
    if (GetWorld()->GetNetMode() == NM_Client)
    {
        const auto* State = GetWorld()->GetGameState<AJTSGameState>();
        return State && State->FacilityFlagIds.Contains(Flag);
    }
    const auto* Instance = GetWorld()->GetGameInstance();
    const auto* Expedition = Instance ? Instance->GetSubsystem<UJTSExpeditionSubsystem>() : nullptr;
    return Expedition && Expedition->GetSnapshot().FacilityFlagIds.Contains(Flag);
}

double UJTSMarsPerceptionSubsystem::GetFacilityFlagAge(FName Flag)
{
    if (!HasFacilityFlag(Flag))
    {
        FacilityFlagFirstSeen.Remove(Flag);
        return -1;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    return Now - FacilityFlagFirstSeen.FindOrAdd(Flag, Now);
}
