#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "JTSMarsEcoTypes.h"
#include "JTSMarsMixFocusController.generated.h"

class AJTSMarsEcoStation;
class AJTSMarsMixConsole;
class ACameraActor;
class SJTSEcoFocus;
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FJTSMixHaptic, EJTSEcoCue, Cue, int32, Tube, int32, Handle);

UCLASS(ClassGroup=Interaction)
class SPACE_API UJTSMarsMixFocusController : public UActorComponent
{
	GENERATED_BODY()
public:
	UJTSMarsMixFocusController();
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void TickComponent(float Dt, ELevelTick Type, FActorComponentTickFunction* Tick) override;
	UPROPERTY(BlueprintAssignable) FJTSMixHaptic Feedback;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
	void UseSpade(AJTSMarsEcoStation* Target);
	void SetProbing(bool Held);
	bool IsProbing() const;
	void SolveSpadeGrip(FVector& Center,FQuat& Palm,float& Lean);
	void StartSpadeStroke(FVector Target,FVector Normal,FVector Out,bool Toss);
	void PoseSpade(UStaticMeshComponent* Tool, const FVector& Hand, double WrapCenter);
	float GetSpadeSupport() const { return SupportAlpha; }
	UFUNCTION(Server,Reliable) void ServerSetProbe(FGuid Item);
	UFUNCTION(Server,Reliable) void ServerUseEco(AJTSMarsEcoStation* Port, FGuid Expected, int32 Revision);
	UFUNCTION(Server,Reliable) void ServerBeginTube(AJTSMarsEcoStation* Port);
	UFUNCTION(Server,Reliable) void ServerEndTube(AJTSMarsMixConsole* Hub, int32 Index, int32 Token);
	UFUNCTION(Server,Reliable) void ServerTubeAction(AJTSMarsMixConsole* Hub, int32 Index, int32 Token, EJTSMixAction Action);
	UFUNCTION(Server,Unreliable) void ServerAdjustTube(AJTSMarsMixConsole* Hub, int32 Index, int32 Token, int32 Number, FJTSMixValues Values, bool Held);
	UFUNCTION(Client,Reliable) void ClientFocus(AJTSMarsEcoStation* Port, int32 Token, FJTSMixValues Readings);
	UFUNCTION(Client,Unreliable) void ClientProbe(EJTSEcoCue Cue, int32 Index);
	UFUNCTION(BlueprintCallable) void ExitFocus();
	static float CubicEaseInOut(float Alpha);
private:
	friend class SJTSEcoFocus;
	UPROPERTY(Replicated) FGuid ProbeItem;
	float ProbeBlend=0;
	double LastPoseTime=-1;
	float SupportAlpha=0;
	double StrokeTime=-2, ShaftGrip=41., GripOffset=41., SpadeLength=112.86, ProbeGround=0;
	bool bThrowStone=false;
	FVector StrokePoint=FVector::ZeroVector, StrokeNormal=FVector::ZeroVector, StrokeOut=FVector::ZeroVector;
	FQuat SpadeOrientation=FQuat::Identity;
	double LastSpadeUse=-1;
	TWeakObjectPtr<AJTSMarsEcoStation> Station;
	TWeakObjectPtr<APlayerController> PC;
	TWeakObjectPtr<AActor> Previous;
	UPROPERTY(Transient) TObjectPtr<ACameraActor> Camera;
	TSharedPtr<SJTSEcoFocus> Bar;
	FTransform Origin;
	float OriginFov = 0, Elapsed = 0, SendIn = 0, Direction = 0;
	int32 Current = 0, Epoch = 0, Seq = 0, View = 0, Hint = 0;
	bool bDragging = false, bFine = false, bLeaving = false, bCursor = false;
	bool bHeldLast = false, bLocked = false, bDirty = false, bReceived = false, bInBand = false;
	FJTSMixValues Exact, Display, Velocity;
	void Nudge(double Amount);
	void Select(int32 Index);
	void Action(EJTSMixAction Request);
	void UpdateLight();
	FText Status() const;
	void Cleanup();
	void Send(bool Held);
};
