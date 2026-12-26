#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "JTSNoctisComponent.generated.h"

class UMaterialInterface;
class UMaterialInstanceDynamic;
class UPointLightComponent;
class UProceduralMeshComponent;
class AJTSPlanetBoss;
class AJTSNestBossEncounter;

UENUM()
enum class ENocAction : uint8
{
    Idle, Wake, Shift, Press, Second, Aim, Open, Clamp, Low, High, Flood, Current, Wave, Double, Drop, Volley, FollowUp
};

/** One room clock. Only the authority runs hit tests and the spawn budget. */
UCLASS()
class SPACE_API UJTSNoctisComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UJTSNoctisComponent();
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void TickComponent(float Dt, ELevelTick Type, FActorComponentTickFunction* Tick) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;

    bool IsConfigured() const { return bConfigured; }
    bool Committed() const { return Action == ENocAction::Drop; }
    void Start();
    void Stop(bool bVictory);
    AActor* Fixture(FName Id) const;
    UMaterialInterface* FXMaterial() const { return Palette.IsValidIndex(0) ? Palette[0].Get() : nullptr; }
    bool CanThrow() const;
    void Detonate(APawn* Sender, FVector Landing);
    double Now() const;
    FTransform ArenaFrame() const;
    TArray<APawn*> Living() const;
    AActor* Anvil(int32 Index) const;
    void ClearAdds();

    void StartBattle(int32 Players);
    void StepBattle();
    float FilterDamage(float Damage) const;
    void EMPHit(APawn* Sender);
    bool ArmorClosed() const;
    static ENocAction SelectStrike(ENocAction Move, double Range, bool bAtAnvil);
    static bool IsVolley(ENocAction Move) { return Move == ENocAction::Volley || Move == ENocAction::FollowUp; }
    static double StrikeRadius(ENocAction Move) { return IsVolley(Move) ? 265. : Move == ENocAction::Aim ? 500. : 360.; }
    static double RingRadius(double Elapsed,int32 Index);
    void BeginMove(ENocAction Move,double Start);
    void AdvanceMove(double Start);
    void UpdateThreshold();
    UFUNCTION(NetMulticast, Unreliable) void Impact(FVector Point, bool bClamp, bool bCannon);
    UFUNCTION(NetMulticast, Unreliable) void HitFX(FVector Point, bool bClosed);
    UFUNCTION(NetMulticast, Unreliable) void Pulse(FVector Point);

    UFUNCTION() void ActionChanged();
    UPROPERTY(ReplicatedUsing=ActionChanged) ENocAction Action = ENocAction::Idle;
    UPROPERTY(Replicated) int32 Phase = 1;
    UPROPERTY(Replicated) int32 ActionId = 0;
    UPROPERTY(Replicated) double ActionStart = 0;
    UPROPERTY(Replicated) double ActionEnd = 0;
    UPROPERTY(Replicated) float TrackTime = 0;
    UPROPERTY(Replicated) float SweepStart = 0;
    UPROPERTY(Replicated) FVector Focus = FVector::ZeroVector;
    UPROPERTY(Replicated) bool bDry = false;
    UPROPERTY(Replicated) bool bFurnaceReady = false;
    UPROPERTY(Replicated) bool bNorthSealed = false;
    UPROPERTY(Replicated) bool bHasEMP = false;
    UPROPERTY(Replicated) bool bDropped = false;

private:
    TWeakObjectPtr<APawn> Target;
    int32 Cursor = 0;
    bool bPreferFar = false;
    AActor* NearbyAnvil(FVector Point) const;
    TSet<TWeakObjectPtr<APawn>> Struck[2];
    TMap<TWeakObjectPtr<APawn>,FVector> LastFeet;
    double LastStep = 0;
    bool bApplyingEMP = false;
    bool bFinishing = false;

    AJTSNestBossEncounter* Room() const;
    bool Bind();
    void Refresh();
    void Draw(double Time);
    void PoseAnimals(double Time);
    void PoseMachine(double Time);
    void Sound(uint8 Index, FVector Local, float Volume=.65f, float Pitch=1.f);
    TSharedPtr<struct FNoctisPerformance> Performance;
    UPROPERTY() TArray<TObjectPtr<class USkeletalMesh>> Skins;
    UPROPERTY() TArray<TObjectPtr<class USoundBase>> Foley;
    void Slide(FName Role, FVector Offset);
    void Paint(FName Role, FName Slot, int32 Index);
    void Burst(FVector Point, uint8 Kind);
    struct FSpark { FVector Point; double Start; uint8 Kind; };
    TArray<FSpark> Sparks;
    bool bConfigured = false;
    int32 PreviousChains = -1;
    UPROPERTY(Transient) TObjectPtr<class USoundAttenuation> CueAttenuation;
    float WheelAngle = 0;
    FTimerHandle RefreshTimer;
    TMap<FName,TWeakObjectPtr<AActor>> Fixtures;
    TMap<FName,FTransform> Rest;
    UPROPERTY() TArray<TObjectPtr<UMaterialInterface>> Palette;
    UPROPERTY() TArray<TSubclassOf<AActor>> Recipes;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Mesh;
    UPROPERTY() TObjectPtr<UPointLightComponent> CoreLight;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> Rail;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> Water;
    TWeakObjectPtr<AJTSPlanetBoss> LastBoss;
};
