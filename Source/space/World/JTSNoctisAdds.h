#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "JTSNoctisAdds.generated.h"

class AJTSPlanetSurfaceCreature;


USTRUCT()
struct FJTSAddMotion
{
    GENERATED_BODY()
    UPROPERTY() TObjectPtr<AJTSPlanetSurfaceCreature> Body;
    UPROPERTY() TObjectPtr<APawn> Target;
    UPROPERTY() int32 Id = 0;
    UPROPERTY() uint8 Kind = 0;
    UPROPERTY() FVector Lock = FVector::ZeroVector;
    UPROPERTY() FVector Origin = FVector::ZeroVector;
    UPROPERTY() double Contact = 0.;
    UPROPERTY() float Reach = 0;
    UPROPERTY() bool bHit = false;
};

/** One server scheduler per encounter. Uses the encounter's simulation step, including during swaps. */
UCLASS()
class SPACE_API UJTSNoctisAdds : public UActorComponent
{
    GENERATED_BODY()
public:
    UJTSNoctisAdds();
    void Start(int32 Players, bool bNorthSealed, const TArray<TSubclassOf<AActor>>& Classes,
        AActor* NorthAnchor, const TArray<AActor*>& Air, const TArray<AActor*>& Ground);
    void Step(float DeltaSeconds, int32 Phase, bool bPauseMantis, const TArray<APawn*>& Living);
    void EMP(FVector Landing);
    void Stop();
    const TArray<FJTSAddMotion>& GetMotions() const { return Motions; }
    UPROPERTY(Replicated) bool bNorthWarning = false;
    UPROPERTY(Replicated) bool bNorthOpen = false;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
protected:
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    enum EChannel : uint8 { Robot, Mantis, Worm, Louse, ChannelCount };
    enum class EMove : uint8 { Enter, Hunt, Lock, Dive, Windup, Recover };
    struct FUnit
    {
        TWeakObjectPtr<AJTSPlanetSurfaceCreature> Body;
        EChannel Kind = Robot;
        EMove Move = EMove::Enter;
        FVector Origin = FVector::ZeroVector;
        FVector Lock = FVector::ZeroVector;
        double Until = 0.;
        double NextStrike = 0.;
        float Speed = 0;
        FJTSAddMotion Motion;
    };
    TArray<FUnit> Units;
    UPROPERTY(Transient) TArray<TSubclassOf<AActor>> Recipes;
    TArray<FVector> Vents[ChannelCount];
    int32 Ordinal[ChannelCount] = {};
    double Beat[ChannelCount] = {};
    int32 Party = 0;
    double GateUntil = 0.;
    double LastMove = 0.;
    bool bSealed = false;
    void Spawn(EChannel Kind, int32 Slot, int32 Size, double Now);
    void Pursue(FUnit& Unit, APawn& Target, double Now, float Dt, int32 Phase);
    void Ambush(FUnit& Unit, APawn& Target, double Now, const TArray<APawn*>& Living, int32& FreeDives);
    int32 NextId = 0;
    void RefreshWarnings();
    UPROPERTY(Replicated) TArray<FJTSAddMotion> Motions;
};
