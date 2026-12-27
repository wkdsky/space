#pragma once
#include "CoreMinimal.h"
#include "space/Core/JTSMineProgress.h"
#include "space/Interaction/IInteractable.h"
#include "space/World/JTSPlanetEnemySettlement.h"
#include "JTSMineSettlement.generated.h"

class AJTSMineSettlement;
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnReclaimSkillUnlocked, int32 /*Id*/, int32 /*NewLevel*/);
class AJTSPlanetSurfaceCreature;
class AJTSCharacter;
class UJTSExpeditionSubsystem;
class UJTSMarsRobotProfile;

UENUM()
enum class EJTSMineAction : uint8
{
    Key, Reader, Lever, Scent, Socket, Exchange, Worm, Harvest, Plow,
    Manufacture, Research, Assign, Select, Split, Relay, Indicator, Visual, BioFeed, BioMode, BioOutlet, Spread, Doser, Authority
};

UCLASS()
class SPACE_API AJTSMineStation : public AActor, public IInteractable
{
    GENERATED_BODY()
public:
    AJTSMineStation();
    UPROPERTY(ReplicatedUsing=BindAuthorityTrigger) TObjectPtr<class ATriggerBox> AuthorityTrigger;
    UFUNCTION() void BindAuthorityTrigger();
    void SetupScreen();
    FVector InteractionPoint(const APawn* Pawn) const;
    bool IsReclaimPanel() const { return Action==EJTSMineAction::Visual && ActorHasTag(TEXT("RH.Console")); }
    bool FacilityAvailable() const;
    bool IsCommand() const {return (Action==EJTSMineAction::Manufacture && Slot==0) || (Action==EJTSMineAction::Assign && Slot>=0);}
    bool IsTable() const { return Action==EJTSMineAction::Manufacture && Slot==2; }
    bool IsBioStation() const { return Action>=EJTSMineAction::BioFeed && Action<=EJTSMineAction::Doser; }
    UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Mesh;
    UPROPERTY(EditInstanceOnly) TObjectPtr<AJTSMineSettlement> Mine;
    UPROPERTY(EditInstanceOnly) EJTSMineAction Action=EJTSMineAction::Visual;
    UPROPERTY(EditInstanceOnly) int32 Slot=0;
    UPROPERTY(EditInstanceOnly) FText Title;
    UPROPERTY(EditInstanceOnly) TObjectPtr<UMaterialInterface> ActiveMaterial;
    UPROPERTY(EditInstanceOnly) TObjectPtr<UStaticMesh> ActiveGeometry;
    UPROPERTY(ReplicatedUsing=Refresh) bool Lit=false;
    UPROPERTY(ReplicatedUsing=Refresh) bool Shown=true;
    UPROPERTY(ReplicatedUsing=Refresh) TObjectPtr<class USkeletalMesh> WormSkin;
    UPROPERTY(ReplicatedUsing=Refresh) TObjectPtr<class UAnimSequence> ClosedPose;
    UPROPERTY(Transient) TObjectPtr<class USkeletalMeshComponent> WormBody;
    UPROPERTY(ReplicatedUsing=RefreshField) TObjectPtr<class AJTSSoilBed> Field;
    UPROPERTY(ReplicatedUsing=RefreshReadings) TArray<int32> Readings;
    UFUNCTION() void RefreshReadings();
    UFUNCTION() void RefreshField();
    UPROPERTY(Transient) TArray<TObjectPtr<class UTextRenderComponent>> Readouts;
    UPROPERTY(Transient) TObjectPtr<class UInstancedStaticMeshComponent> Hardware;
    void SetWormBody(USkeletalMesh* Skin,UAnimSequence* Pose);
    UPROPERTY(Replicated) FString Status;
    UPROPERTY(Replicated) bool Enabled=false;
    void Display(bool Visible,bool Active,bool Usable,const FString& Info);
    virtual bool CanInteract_Implementation(APawn* Pawn) const override;
    virtual bool CanExecuteInteraction_Implementation(APawn* Pawn) const override;
    virtual FText GetInteractionLabel_Implementation() const override;
    virtual FText GetInteractionPrompt_Implementation(APawn* Pawn) const override;
    virtual void Interact_Implementation(APawn* Pawn) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
protected:
    virtual void BeginPlay() override;
private:
    friend class AJTSMineSettlement;
    UPROPERTY(Transient) TObjectPtr<class UJTSNewIndicatorComponent> Notice;
    UPROPERTY(Transient) TObjectPtr<class UWidgetComponent> Census;
    UPROPERTY() TObjectPtr<UMaterialInterface> IdleMaterial;
    UPROPERTY() TObjectPtr<UStaticMesh> IdleGeometry;
    UPROPERTY(Transient) TObjectPtr<class UBoxComponent> AuthorityQuery;
    UFUNCTION() void Refresh();
};

USTRUCT()
struct FJTSMineRoute
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere) TArray<FVector> Points;
    UPROPERTY(EditAnywhere) int32 Source=-1;
    UPROPERTY(EditAnywhere) int32 Destination=-1;
    TArray<float> Lengths;
    void Measure();
    float Length() const {return Lengths.IsEmpty()?0.f:Lengths.Last();}
    FVector At(float Distance) const;
};
USTRUCT()
struct FJTSMineSector
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere) FName Code;
    UPROPERTY(EditAnywhere) FVector Center=FVector::ZeroVector;
    UPROPERTY(EditAnywhere) float Radius=0;
    UPROPERTY(EditAnywhere) TArray<int32> Neighbours;
};

USTRUCT()
struct FJTSMineGuard
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere) FVector Point=FVector::ZeroVector;
    UPROPERTY(EditAnywhere) int32 Sector=INDEX_NONE;
    UPROPERTY(EditAnywhere) int32 District=0;
    UPROPERTY(EditAnywhere) int32 Stage=0;
    UPROPERTY(EditAnywhere) int32 Model=0;
    UPROPERTY(EditAnywhere) float HP=0;
    UPROPERTY(EditAnywhere) float Along=0;
    UPROPERTY(EditAnywhere) int32 Post=-1;
};
USTRUCT()
struct FJTSMineModel
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere) FIntVector Price=FIntVector::ZeroValue;
    UPROPERTY(EditAnywhere) FVector2D Speed=FVector2D::ZeroVector;
    UPROPERTY(EditAnywhere) FVector2D Power=FVector2D::ZeroVector;
    UPROPERTY(EditAnywhere) FVector2D Hull=FVector2D::ZeroVector;
    UPROPERTY(EditAnywhere) FVector2D Load=FVector2D::ZeroVector;
    UPROPERTY(EditAnywhere) TSubclassOf<AJTSPlanetSurfaceCreature> GuardClass;
    float MaxHull(const FJTSMineUnit& Unit) const
    {
        return FMath::Lerp(Hull.X,Hull.Y,Unit.Tech.Y*.5)*Unit.StatScale();
    }
};

struct FJTSMineSentry
{
    TWeakObjectPtr<AJTSPlanetSurfaceCreature> Actor;
};

struct FJTSMineCargo
{
    enum EMode { Unused, Closing, Calm, Follow, Approaching, Queue, Riding, Delivered, Guide, Burrowing, Planting, Rest };
    EMode Mode=Unused;
    TWeakObjectPtr<AJTSPlanetSurfaceCreature> Source;
    TArray<FVector> Trail;
    TWeakObjectPtr<AJTSCharacter> Handler;
    int32 Seat=-1;
    float Health=60;
    float Delay=0;
    FVector Surface=FVector::ZeroVector;
};

/** A single mine clock owns the authored settlement, factory routes and freight queues. */
UCLASS()
class SPACE_API AJTSMineSettlement : public AJTSPlanetEnemySettlement
{
    GENERATED_BODY()
public:
    AJTSMineSettlement();
    int32 GetSkillLevel(int32 Id) const { return Skills.Level(Id); }
    bool IsSkillUnlocked(int32 Id) const { return Skills.Unlocked(Id); }
    FOnReclaimSkillUnlocked OnReclaimSkillUnlocked;
    UPROPERTY(ReplicatedUsing=OnRep_Skills) FJTSReclaimSkillState Skills;
    UPROPERTY(Replicated) FJTSReclaimTimers ReclaimTimers;
    UFUNCTION() void OnRep_Skills(const FJTSReclaimSkillState& Previous);
    bool IsFacilityActive(int32 Slot) const;
    FString WorkshopKey(int32 Device=INDEX_NONE) const;
    void ReadFacility(AJTSCharacter& Player, int32 Slot) const;
    UPROPERTY(ReplicatedUsing=RefreshProduction) uint8 ProductionState=0;
    bool IsPlantHeld(int32 I) const { return I>=0 && I<4 && (ProductionState & (1<<I))!=0; }
    bool IsPlantAuthorized(int32 I) const { return I>=0 && I<4 && (ProductionState & (16<<I))!=0; }
    bool IsProductionOnline() const { return ProductionState==0xff; }
    UFUNCTION() void RefreshProduction();
    void PublishProduction();
    void StopFoundryWaves();
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    UPROPERTY(EditInstanceOnly) TObjectPtr<AJTSPlanetAnchor> Planet;
    UPROPERTY(EditInstanceOnly) TArray<FJTSMineGuard> Guards;
    UPROPERTY(EditInstanceOnly) TArray<FJTSMineSector> Sectors;
    UPROPERTY(EditInstanceOnly) TArray<TObjectPtr<AActor>> VisorOccluders;
    UPROPERTY(EditInstanceOnly) FVector ObservationEye=FVector::ZeroVector;
    bool WithinSector(int32 Index,const FVector& Point) const;
    void HitFleet(AActor* Bot,float Damage);
    bool IsFieldTarget(const AActor* Bot) const;
    void SyncGarrison();
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Mine|Combat") TObjectPtr<UJTSMarsRobotProfile> RobotProfile;
    UPROPERTY(EditInstanceOnly) TArray<TObjectPtr<class AJTSInteriorZone>> Platforms;
    UPROPERTY(EditInstanceOnly) float FallDepth=0.f;
    UPROPERTY(EditInstanceOnly) FVector FallReturn=FVector::ZeroVector;
    UPROPERTY(EditInstanceOnly) TArray<FJTSMineModel> Models;
    UPROPERTY(EditInstanceOnly) TArray<FJTSMineRoute> Roads;
    UPROPERTY(EditInstanceOnly) TArray<FJTSMineRoute> Posts;
    UPROPERTY(EditInstanceOnly) TArray<FJTSMineRoute> Responses;
    UPROPERTY(EditInstanceOnly) TArray<FJTSMineRoute> Patrols;
    UPROPERTY(EditInstanceOnly) TArray<FJTSMineRoute> Freight;
    UPROPERTY(EditInstanceOnly) FJTSMineRoute Track;
    UPROPERTY(EditInstanceOnly) FJTSMineRoute Guide;
    UPROPERTY(EditInstanceOnly) FJTSMineRoute Stairs;
    UPROPERTY(EditInstanceOnly) FJTSMineRoute Intake;
    UPROPERTY(EditInstanceOnly) TArray<TObjectPtr<AJTSMineStation>> Stations;
    UPROPERTY(EditInstanceOnly) TArray<TObjectPtr<AActor>> Carts;
    UPROPERTY(EditInstanceOnly) TArray<FVector> Waiting;
    UPROPERTY(EditInstanceOnly) TArray<FVector> Receiving;
    UPROPERTY(EditInstanceOnly) TArray<FVector> Berths;
    UPROPERTY(EditInstanceOnly) FName Breach;
    UPROPERTY(EditInstanceOnly) FName King;
    UPROPERTY(EditInstanceOnly) FName FinalBoss;
    UPROPERTY(EditInstanceOnly) FName KeyFlag;
    UPROPERTY(EditInstanceOnly) TArray<FName> ReaderFlags;
    UPROPERTY(EditInstanceOnly) FName AccessFlag;
    UPROPERTY(EditInstanceOnly) FName LeverFlag;
    UPROPERTY(EditInstanceOnly) FName RailFlag;
    UPROPERTY(EditInstanceOnly) FName PrintFlag;
    UPROPERTY(EditInstanceOnly) TObjectPtr<UStaticMesh> Block;
    UPROPERTY(EditInstanceOnly) TObjectPtr<UMaterialInterface> Warning;
    UPROPERTY(EditInstanceOnly) TObjectPtr<UMaterialInterface> Burning;
    bool IsEscorted(const AJTSMineStation& Station) const;
    void HitEscort(AJTSMineStation& Station,float Damage);
    void ToggleDebugRail();
    void DropScent(const AActor& Boss);
    void Use(AJTSMineStation& Station,AJTSCharacter& Player);
    static inline const FName PatrolClearFlag{TEXT("DebugReclaimPatrolsCleared")};
    void BindTunnelPatrols();
    static void Produce(FJTSMineProgress& S);
    static void Initialize(FJTSMineProgress& S);
    bool Cleared(int32 District,int32 Stage) const;
    virtual void BeginPlay() override;
    virtual void EndPlay(EEndPlayReason::Type Reason) override;
private:
    friend class AJTSMineTerminal;
    void StepWorkshop(float Dt);
    friend class FJTSMineFlowTest;
    friend class FJTSMarsRobotDeckTest;
    TWeakObjectPtr<UJTSExpeditionSubsystem> Expedition;
    FJTSMineProgress& State() const;
    TArray<FJTSMineSentry> Sentries,Mobile;
    TArray<TWeakObjectPtr<AJTSPlanetSurfaceCreature>> Units;
    struct FAuthorityPost
    {
        TWeakObjectPtr<AJTSPlanetEnemySettlement> Settlement;
        bool bPopulated=false;
    };
    TArray<FAuthorityPost> AuthorityPosts[3];
    void BindAuthorityStations();
    bool AuthorityAreaClear(int32 Slot);
    TArray<FJTSMineCargo> Cargo;
    void StepReclaim(float Dt);
    void CreditHarvest(int32 Count,int32 Grams);
    void UpdateBioStation(AJTSMineStation& Station);
    bool UseBioStation(AJTSMineStation& Station,AJTSCharacter& Player);
    float ReclaimSyncElapsed=0;
    float HarvestSaveDelay=0;
    struct FDriver
    {
        TWeakObjectPtr<class AJTSWindrowTurner> Cart;
        FVector Last, Goal;
        float Rest=0;
        double Travel=0;
    };
    TArray<FDriver> Drivers;
    void FindExposedWorms();
    TWeakObjectPtr<AJTSCharacter> Carrier,LeverHolder;
    TWeakObjectPtr<AJTSMineStation> Handle,Pedestal;
    FTransform HandleHome,InsertFrom;
    FTimerHandle HandleTimer;
    double HandleStart=0;
    bool Pulling=false;
    void MoveHandle();
    void SyncHandle();
    TArray<AJTSCharacter*> Players;
    int32 Selected=-1;
    float RotationTime=0, LastStep=0, NextSave=0;
    FTimerHandle Timer, RailTimer;
    void PositionCarts(float Phase);
    void Advance();
    void UpdateStations();
    void MoveCargo(float Dt);
    void StepFactory(float Dt);
    void StepFleet(float Dt);
    int32 FreeBerth(int32 Preferred=INDEX_NONE) const;
    FVector FactoryGate() const;
    FVector TransferPoint() const;
    void BuildBayTrim();
    void StepHangar(float Dt);
    void StepWaves(float Dt);
    AJTSPlanetSurfaceCreature* SpawnRobot(int32 Model,const FVector& Point,const FQuat& Facing,const FJTSMineUnit* Allied=nullptr);
    void MoveFleetUnit(int32 Index,int32 Model,const FVector& Point,const FVector& Facing=FVector::ZeroVector);
    bool Defend(FJTSMineSentry& Unit,FVector Point,float& HP,int32 Model,int32 Sector=INDEX_NONE);
    TWeakObjectPtr<class AJTSSoilBed> ReclaimBed;
    void KillGuard(int32 Index);
    void ResetPlant(int32 Index);
    void Dispatch(int32 Index,bool Sealed);
    FVector FleetPoint(const FJTSMineUnit& Unit) const;
    FVector WavePoint(const FJTSMineWave& Wave) const;
    void PublishSkills();
    FString PurchaseSkill(int32 Id,int32 ExpectedLevel);
    FString FacilityKey(int32 Slot) const;
    UPROPERTY(ReplicatedUsing=RefreshFacilities) FString WorkshopScope;
    UFUNCTION() void RefreshFacilities();
    void RefreshTurners();
    void HandleTurnerUnlock(int32 Id, int32 Rank);
    TArray<TWeakObjectPtr<class AJTSWindrowTurner>> ReclaimTurners;
    AJTSCharacter* Nearest(FVector Point,float Radius) const;
    bool Flag(FName Id) const;
    bool Defeated(FName Id) const;
};

