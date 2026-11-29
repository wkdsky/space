#include "space/Planets/Mars/JTSDustDevil.h"
#include "space/Planets/Mars/JTSDustDevilSpawner.h"
#include "space/World/JTSPlanetAnchor.h"
#include "Components/AudioComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Net/UnrealNetwork.h"

AJTSDustDevil::AJTSDustDevil()
{
    bReplicates=true;
    SetReplicateMovement(true);
    SetNetUpdateFrequency(20);
    PrimaryActorTick.bCanEverTick=true;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
    Column=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Column"));
    GroundDust=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("GroundDust"));
    for (auto* Mesh:{Column.Get(),GroundDust.Get()})
    {
        Mesh->SetupAttachment(RootComponent);
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetCastShadow(false);
        Mesh->SetCanEverAffectNavigation(false);
    }
    Wind=CreateDefaultSubobject<UAudioComponent>(TEXT("Wind"));
    Wind->SetupAttachment(RootComponent);
    Wind->bAutoActivate=false;
}

void AJTSDustDevil::BeginPlay()
{
    Super::BeginPlay();
    Spawner=Cast<AJTSDustDevilSpawner>(GetOwner());
    Heading=DesiredHeading=GetActorForwardVector();
    Speed=FMath::RandRange(SpeedRange.X,SpeedRange.Y);
    Remaining=FMath::RandRange(TravelRange.X,TravelRange.Y);
    TurnIn=FMath::RandRange(TurnInterval.X,TurnInterval.Y);
    ColumnScale=Column->GetRelativeScale3D();
    DustScale=GroundDust->GetRelativeScale3D();
    if (GetNetMode()!=NM_DedicatedServer)
    {
        Animate(0);
        Wind->Play();
    }
}

void AJTSDustDevil::OnRep_Phase()
{
    PhaseAge=0;
    if (Phase==EJTSDustPhase::Dissipating) Wind->FadeOut(FMath::Max(.01f,FadeSeconds),0);
}

void AJTSDustDevil::Dissipate()
{
    if (!HasAuthority() || Phase==EJTSDustPhase::Dissipating) return;
    Phase=EJTSDustPhase::Dissipating;
    OnRep_Phase();
    ForceNetUpdate();
}

void AJTSDustDevil::Animate(float Dt)
{
    const float Fade=Phase==EJTSDustPhase::Dissipating ?
        1-FMath::Clamp(PhaseAge/FMath::Max(.01f,FadeSeconds),0.f,1.f):1;
    const float Growth=Phase==EJTSDustPhase::Roaming ? FMath::Clamp(PhaseAge*2,0.f,1.f):1;
    Column->SetVisibility(Phase!=EJTSDustPhase::Warning);
    Column->SetRelativeScale3D(ColumnScale*FMath::Max(.001f,Growth*Fade));
    const float Ring=Phase==EJTSDustPhase::Warning ? .35f+.65f*FMath::Clamp(PhaseAge/FMath::Max(.01f,WarningSeconds),0.f,1.f):1;
    GroundDust->SetRelativeScale3D(DustScale*FMath::Max(.001f,Ring*Fade));
    Column->AddLocalRotation(FRotator(0,Dt*80,0));
    GroundDust->AddLocalRotation(FRotator(0,-Dt*35,0));
}

void AJTSDustDevil::MoveOnSurface(float Dt)
{
    auto* Source=Spawner.Get();
    if (!Source || !Source->GetPlanet()) { Dissipate(); return; }
    const FVector P=GetActorLocation(), Up=Source->GetPlanet()->GetRadialUpVector(P);
    TurnIn-=Dt;
    Heading=FVector::VectorPlaneProject(Heading,Up).GetSafeNormal();
    DesiredHeading=FVector::VectorPlaneProject(DesiredHeading,Up).GetSafeNormal();
    if (TurnIn<=0)
    {
        DesiredHeading=Heading.RotateAngleAxis((FMath::RandBool()?1:-1)*FMath::RandRange(TurnAngle.X,TurnAngle.Y),Up);
        TurnIn=FMath::RandRange(TurnInterval.X,TurnInterval.Y);
    }
    const double Angle=FMath::RadiansToDegrees(FMath::Atan2(Up.Dot(Heading.Cross(DesiredHeading)),Heading.Dot(DesiredHeading)));
    Heading=Heading.RotateAngleAxis(FMath::Clamp(Angle,-double(TurnRate*Dt),double(TurnRate*Dt)),Up);
    const float Step=FMath::Min(Remaining,Speed*Dt);
    FVector Ground;
    auto Walkable=[&](const FVector& Dir,float Distance,FVector& Destination)
    {
        return Source->SafeGround(P+Dir*Distance,CaptureRadius,Destination)
            && Source->CanRoam(this,Destination)
            && FVector::Distance(P,Destination)<=Distance/FMath::Max(.1f,FMath::Cos(FMath::DegreesToRadians(Source->MaxSlopeDegrees)))+10;
    };
    if (Walkable(Heading,Step,Ground))
    {
        SetActorLocationAndRotation(Ground,FRotationMatrix::MakeFromZX(Source->GetPlanet()->GetRadialUpVector(Ground),Heading).ToQuat());
        Remaining-=FVector::Distance(P,Ground);
        BlockedTime=0;
        if (Remaining<=1) Dissipate();
    }
    else
    {
        BlockedTime+=Dt;
        // Choose a free tangent, then turn towards it over subsequent updates.
        FVector LookAhead;
        if (!Walkable(DesiredHeading,Speed,LookAhead))
        {
            for (float Offset:{45.f,-45.f,90.f,-90.f,135.f,-135.f,180.f})
            {
                const FVector Candidate=Heading.RotateAngleAxis(Offset,Up);
                if (Walkable(Candidate,Speed,LookAhead)) { DesiredHeading=Candidate; TurnIn=3; break; }
            }
        }
        if (BlockedTime>6) Dissipate();
    }
}

void AJTSDustDevil::Tick(float Dt)
{
    Super::Tick(Dt);
    PhaseAge+=Dt;
    if (HasAuthority())
    {
        if (Phase==EJTSDustPhase::Warning && PhaseAge>=WarningSeconds)
        {
            Phase=EJTSDustPhase::Roaming;
            OnRep_Phase();
            ForceNetUpdate();
        }
        if (Phase==EJTSDustPhase::Roaming)
        {
            MoveOnSurface(Dt);
            ScanIn-=Dt;
            if (Phase==EJTSDustPhase::Roaming && ScanIn<=0) { CaptureNearby(); ScanIn=.1f; }
        }
        UpdateRiders(Dt);
        if (Phase==EJTSDustPhase::Dissipating && PhaseAge>=FadeSeconds && Riders.IsEmpty()) { Destroy(); return; }
    }
    if (GetNetMode()!=NM_DedicatedServer) Animate(Dt);
}

void AJTSDustDevil::EndPlay(const EEndPlayReason::Type Reason)
{
    if (HasAuthority())
    {
        for (auto& Rider:Riders) Release(Rider);
        if (Spawner.IsValid()) Spawner->StormFinished(this);
    }
    Super::EndPlay(Reason);
}

void AJTSDustDevil::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AJTSDustDevil,Phase);
}
