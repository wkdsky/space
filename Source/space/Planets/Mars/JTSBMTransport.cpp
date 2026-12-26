#include "space/Planets/Mars/JTSBMTransport.h"
#include "Components/AudioComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/GameInstance.h"
#include "space/Systems/JTSWorldPickupRegistrySubsystem.h"
#include "Kismet/GameplayStatics.h"
#include "space/Core/JTSGameState.h"
#include "space/Items/JTSWorldPickupActor.h"
#include "space/Planets/Mars/JTSBMIntakeHopper.h"
#include "space/Planets/Mars/JTSMarsB4Devices.h"
#include "space/Systems/JTSExpeditionSubsystem.h"

AJTSBMTransport::AJTSBMTransport()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Line")));
    bReplicates = true;
    bAlwaysRelevant = true;
    Teeth = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Scrapers"));
    Plume = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("DustTrail"));
    for (auto* Mesh : {Teeth.Get(), Plume.Get()})
    {
        Mesh->SetupAttachment(GetRootComponent());
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetCastShadow(false);
    }
    Core = CreateDefaultSubobject<UPointLightComponent>(TEXT("ReactorGlow"));
    Core->SetupAttachment(GetRootComponent());
    Core->SetAttenuationRadius(900);
    Core->SetCastShadows(false);
    Motor = CreateDefaultSubobject<UAudioComponent>(TEXT("ChainMotor"));
    Motor->SetupAttachment(GetRootComponent());
    Motor->bAutoActivate = false;
}

void AJTSBMTransport::BeginPlay()
{
    Super::BeginPlay();
    Teeth->SetStaticMesh(Tooth);
    Teeth->SetMaterial(0, Steel);
    Plume->SetStaticMesh(Tooth);
    Plume->SetMaterial(0, Dust);
    if (Wind && GetNetMode() != NM_DedicatedServer)
    {
        for (int32 I = 0; I < VentLamps.Num(); ++I)
        {
            auto* Vent = VentLamps[I].Get();
            if (!Vent) continue;
            auto* Fan = I == 0 ? Motor.Get() : NewObject<UAudioComponent>(Vent);
            Fan->bAutoActivate = false;
            if (I == 0) Fan->SetWorldLocation(Vent->GetActorLocation());
            else Fan->SetupAttachment(Vent->GetRootComponent());
            Fan->SetSound(Wind);
            Fan->bOverrideAttenuation = true;
            Fan->AttenuationOverrides.AttenuationShapeExtents.X = 400.f;
            Fan->AttenuationOverrides.FalloffDistance = HalfBed * 1.45f;
            if (I != 0) Fan->RegisterComponent();
        }
    }
    FVector Center = FVector::ZeroVector;
    int32 Count = 0;
    for (const AActor* Ring : Rings)
        if (Ring) { Center += Ring->GetActorLocation(); ++Count; }
    if (Count) Core->SetWorldLocation(Center / Count);
    GetWorldTimerManager().SetTimer(StepTimer, this, &ThisClass::Step, .033f, true);
}

void AJTSBMTransport::EndPlay(EEndPlayReason::Type Reason)
{
    GetWorldTimerManager().ClearTimer(StepTimer);
    Super::EndPlay(Reason);
}

bool AJTSBMTransport::Covered(const FVector& P, int32 Tier) const
{
    const double X = FMath::Abs(P.X);
    return Tier > 0 && X >= Curb - .5 && X <= HalfBed + .5 && P.Y >= BedStart && P.Y <= BedEnd
        && (X <= Curb + .5 || Tier >= 5 || P.Y <= BedStart + Tier * RowLength);
}

FVector AJTSBMTransport::Route(FVector P, float Rate, double Elapsed) const
{
    if (Rate <= 0 || Elapsed <= 0) return P;
    const double Width = FMath::Max(0., FMath::Abs(P.X) - Curb);
    const double WindTime = Width / WindSpeed;
    P.X = FMath::Sign(P.X) * (Curb + FMath::Max(0., Width - WindSpeed * Elapsed));
    const double End = BedEnd + TrenchWidth*.5;
    const double StartY = P.Y;
    P.Y = FMath::Min(End, StartY + FMath::Max(0., Elapsed - WindTime) * Rate * ChainSpeed);
    // Integrate the chute slope from the current point, including a mid-slope restart.
    P.Z -= .36 * FMath::Max(0., P.Y - FMath::Max(StartY, double(BedEnd)));
    return P;
}

void AJTSBMTransport::Scan()
{
    TArray<AJTSWorldPickupActor*> Pickups;
    GetWorld()->GetSubsystem<UJTSWorldPickupRegistrySubsystem>()->GetRegisteredPickups(Pickups);
    for (auto* It : Pickups)
    {
        if (!It->IsGroundFeedstock() || Blocks.Contains(It)) continue;
        const FVector P = GetActorTransform().InverseTransformPositionNoScale(It->GetActorLocation());
        if (It->FeedRoute.Rate < 0 && (FMath::Abs(P.Z) > 85 || P.Y < BedStart || P.Y > BedEnd+TrenchWidth
            || FMath::Abs(P.X) < Curb-.5 || FMath::Abs(P.X) > HalfBed+.5)) continue;
        Blocks.Add(It, GetWorld()->GetTimeSeconds() + .2);
        if (It->GetItemInstance().bAmberBlock && GetNetMode() != NM_DedicatedServer)
        {
            if (auto* Mesh = It->FindComponentByClass<UStaticMeshComponent>()) Mesh->SetMaterial(0, Amber);
            auto* Camera = UGameplayStatics::GetPlayerCameraManager(this,0);
            if (Camera && Chime && FVector::DistSquared(Camera->GetCameraLocation(),It->GetActorLocation()) < FMath::Square(2300.))
                UGameplayStatics::PlaySoundAtLocation(this, Chime, It->GetActorLocation(), .55f, 1.6f);
        }
    }
}

void AJTSBMTransport::Collect(const FJTSBMBatteryState& Battery, double Now)
{
    auto* E = HasAuthority() ? GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>() : nullptr;
    const bool bSolar = E && E->GetSnapshot().FacilityFlagIds.Contains(AJTSWindrowTurner::PowerFlag);
    if (bSolar)
    {
        const auto Cue = E->FlushBM(Now);
        if (Cue.WeightGrams)
        {
            for (AJTSBMIntakeHopper* D : Drains) if (D) D->Pulse(Cue);
        }
    }
    const auto& Frame = GetActorTransform();
    for (auto It = Blocks.CreateIterator(); It; ++It)
    {
        auto* Block = It.Key().Get();
        if (!Block || !Block->IsGroundFeedstock()) { It.RemoveCurrent(); continue; }
        auto& Track = Block->FeedRoute;
        FVector P = Track.Rate >= 0 ? Route(Track.Origin, Track.Rate, Now - Track.Start)
            : Frame.InverseTransformPositionNoScale(Block->GetActorLocation());
        if (bSolar && GetWorld()->GetTimeSeconds() >= It.Value())
        {
            if (Track.Rate > 0 && P.Y >= BedEnd + TrenchWidth*.5)
            {
                const auto Item = Block->GetItemInstance();
                if (Block->Destroy()) E->QueueBM(Item.StackCount, Item.FeedstockGrams());
                It.RemoveCurrent();
                continue;
            }
            const float Rate = Battery.ChainMultiplier();
            if (Rate != Track.Rate && (Track.Rate >= 0 || (Rate > 0 && Covered(P, Battery.ChainTier()))))
            {
                Block->SetReplicateMovement(false);
                if (Track.Rate < 0) P.Z = FMath::Clamp(P.Z, 3., 45.);
                Track.Origin = P;
                Track.Rate = Rate;
                Track.Start = Now;
                Block->ForceNetUpdate();
            }
        }
        if (Track.Rate >= 0)
            Block->SetActorLocation(Frame.TransformPositionNoScale(P), false, nullptr, ETeleportType::TeleportPhysics);
    }
}

void AJTSBMTransport::Step()
{
    const auto* State = GetWorld()->GetGameState<AJTSGameState>();
    if (!State) return;
    const double Now = State->GetSynchronizedServerTimeSeconds();
    const float Dt = FMath::Clamp(Now - Previous, 0., .15);
    Previous = Now;
    if (Now >= NextScan) { Scan(); NextScan = Now + .15; }
    const auto Battery = State->GetMarsBMBattery();
    Collect(Battery, Now);
    if (GetNetMode() != NM_DedicatedServer) Present(Battery, Dt);
}

void AJTSBMTransport::Flash(bool bSurge)
{
    if (bSurge) SurgeEnd = GetWorld()->GetTimeSeconds() + 1.2;
}

void AJTSBMTransport::PresentAirflow(const FJTSBMBatteryState& Battery, double Time)
{
    const float Rate = Battery.ChainMultiplier();
    const int32 Tier = Battery.ChainTier();
    TArray<FTransform> Streams;
    if (Battery.TurnerSpeedBonus() > 0)
        for (AJTSWindrowTurner* T : Turners) if (T && T->GetOperator())
            for (int I=0; I<14; ++I)
            {
                const double Age = FMath::Frac(Time*2.+I*.071);
                const FVector P = T->GetActorTransform().TransformPositionNoScale(FVector(-120-Age*155, (I%2 ? 1 : -1)*(85+Age*50), -50+60*Age));
                Streams.Add(FTransform(FRotator(Age*90,I*24,0),P,FVector(.12+Age*.17)).GetRelativeTransform(GetActorTransform()));
            }
    const auto& Frame = GetActorTransform();
    const auto* Listener = UGameplayStatics::GetPlayerCameraManager(this, 0);
    for (int32 I = 0; I < VentLamps.Num(); ++I)
    {
        auto* Vent = VentLamps[I].Get();
        if (!Vent) continue;
        const bool bOn = Rate > 0 && I / 2 < Tier;
        Vent->SetActorHiddenInGame(!bOn);
        if (auto* Fan = I == 0 ? Motor.Get() : Vent->FindComponentByClass<UAudioComponent>())
        {
            if (!bOn && Fan->IsPlaying()) Fan->Stop();
            if (bOn)
            {
                Fan->SetPitchMultiplier(1.f + .5f * (Rate - 1.f) + .005f * I);
                Fan->SetVolumeMultiplier(.78f * Rate);
                if (!Fan->IsPlaying()) Fan->FadeIn(.35f, 1.f, I * .47f);
            }
        }
        if (!bOn || !Listener || FVector::DistSquared(Listener->GetCameraLocation(), Vent->GetActorLocation())
            > FMath::Square(double(HalfBed) * 2.5)) continue;

        const FVector Start = Frame.InverseTransformPositionNoScale(Vent->GetActorLocation());
        const double Width = FMath::Abs(Start.X) - Curb;
        if (Width < 1.) continue;
        // Follow the same inward flow as the loose blocks, fanning out across the row.
        for (int32 J = 0; J < 24; ++J)
        {
            const double Seed = J * 2.39996 + I * 7.13;
            const double Age = FMath::Frac(Time * WindSpeed / Width * (.95 + .18 * FMath::Sin(Seed)) + Seed);
            const double Spread = FMath::Sin(Seed * 3.17);
            const double Wave = Seed + Age * 12.;
            const double Fade = FMath::Min(1., FMath::Min(Age * 12., (1. - Age) * 5.));
            const double Sign = FMath::Sign(Start.X);
            const double Offset = Spread * (86. + Age * RowLength * .37) + 24. * FMath::Sin(Wave);
            const FVector P(Start.X - Sign * Age * Width, Start.Y + Offset,
                Start.Z + 11. * FMath::Cos(Wave) + Age * (37. + 28. * FMath::Sin(Seed)));
            const double Slope = (Spread * RowLength * .37 + 288. * FMath::Cos(Wave)) / Width;
            const FQuat Rotation = FVector(-Sign, Slope, -.055 * FMath::Sin(Wave)).Rotation().Quaternion();
            const double Length = J % 3 == 0 ? 2.3 : 1.2;
            Streams.Emplace(Rotation, P, FVector(Length, .065, .05) * Fade);
            if (J % 3 == 0)
                Streams.Emplace(Rotation, P + FVector(0., 13., 6.), FVector(Length * .6, .036, .035) * Fade);
        }
    }
    if (Streams.Num() != Plume->GetInstanceCount())
    {
        Plume->ClearInstances();
        if (Streams.Num()) Plume->AddInstances(Streams, false);
    }
    else if (Streams.Num()) Plume->BatchUpdateInstancesTransforms(0, Streams, false, true, true);
}

void AJTSBMTransport::Present(const FJTSBMBatteryState& B, float Dt)
{
    const float Rate = B.ChainMultiplier();
    const double Time = GetWorld()->GetTimeSeconds();
    const bool bStorm = B.bPowered && B.GetStacks(EJTSBMUpgrade::StormSweep);
    const bool bPulse = bStorm || Time < SurgeEnd;
    if (!bRevealed && B.bWormKingDefeated && Chime) UGameplayStatics::PlaySoundAtLocation(this, Chime, Core->GetComponentLocation());
    bRevealed = B.bWormKingDefeated;
    PresentAirflow(B, Time);
    // The last segment marks stored surplus. Even a partial first segment must be visible.
    const float Ratio = B.ReserveRatio();
    const int32 Cells = Gauge.Num() - 1;
    const int32 Filled = B.HasFuel() ? FMath::Max(1, FMath::FloorToInt(Ratio * Cells + .0001f)) : 0;
    const FVector Color = Ratio < B.IgnitionRatio ? FVector(3., .015, .005)
        : Ratio < B.MediumThreshold() ? FVector(3., 1.85, .015)
        : Ratio < B.FullThreshold() || B.CapacityStage != EJTSBMCapacityStage::Full ? FVector(.03, 2., 2.5) : FVector(.08, 2.6, .48);
    for (int32 I = 0; I < Gauge.Num(); ++I)
    {
        AActor* Segment = Gauge[I];
        if (!Segment) continue;
        const bool bLit = I == Cells ? B.OverflowRuntime() > 0.f : I < Filled;
        if (bLit)
            if (auto* Mesh = Cast<UPrimitiveComponent>(Segment->GetRootComponent()))
                Mesh->SetCustomPrimitiveDataVector3(0, Color);
        Segment->SetActorHiddenInGame(!bLit);
    }
    Core->SetLightColor(bPulse ? FLinearColor(1,.42f,.03f) : FLinearColor(.1f,.85f,1));
    Core->SetIntensity(B.bPowered ? (1700+B.AppliedUpgradeCount()*100)*(bPulse ? 2+.8*FMath::Sin(Time*14) : 1.) : 0);
    if (B.bPowered) for (AActor* Ring : Rings) if (Ring)
        Ring->AddActorLocalRotation(FRotator(0, Dt*(20+B.AppliedUpgradeCount()*5)*(bPulse ? 3 : 1),0));
    for (AJTSBMIntakeHopper* Drain : Drains) if (Drain)
    {
        if (!bStorm)
        {
            if (Drain->IntakeLED->Intensity != 125.f)
            {
                Drain->IntakeLED->SetIntensity(125.f);
                Drain->IntakeLED->SetVisibility(false);
            }
            continue;
        }
        Drain->IntakeLED->SetVisibility(true);
        Drain->IntakeLED->SetLightColor(FLinearColor(1,.42f,.03f));
        Drain->IntakeLED->SetIntensity(260+180*FMath::Sin(12*Time));
    }
    if (!Rate && Teeth->GetInstanceCount()) return;
    const double Length = BedEnd+TrenchWidth;
    const double Pitch = Length / 86;
    Phase = FMath::Fmod(Phase+Rate*Dt*ChainSpeed,Pitch);
    TArray<FTransform> Poses;
    Poses.Reserve(172);
    for (int I=0; I<86; ++I)
        for (int Side : {-1,1})
            Poses.Emplace(FQuat::Identity,FVector(Side*(Curb+6), I*Pitch+Phase, 21),FVector(.15,.08,.25));
    if (Teeth->GetInstanceCount()) Teeth->BatchUpdateInstancesTransforms(0,Poses,false,true,true);
    else Teeth->AddInstances(Poses,false);
}
