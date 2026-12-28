#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "JTSMarsEcoTypes.h"
#include "MarsMix.hpp"
#include "JTSMarsMixConsole.generated.h"

class AJTSMarsEcoStation;
class UJTSMarsEcoPresentation;
class UJTSMarsMixProjectorComponent;
class UJTSExpeditionSubsystem;

USTRUCT(BlueprintType)
struct FJTSMixSlot
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) FJTSMixValues Readings;
	UPROPERTY(BlueprintReadOnly) TObjectPtr<APlayerState> OwnerPlayerState;
	UPROPERTY(BlueprintReadOnly) int32 Epoch = 0;
	UPROPERTY(BlueprintReadOnly) int32 Seq = 0;
	UPROPERTY(BlueprintReadOnly) double StableSince = -1;
	UPROPERTY(BlueprintReadOnly) bool bLocked = false;

	TWeakObjectPtr<AJTSMarsEcoStation> Station;
	double LastPacket = -1, LastContact = -1;
	bool Claim(APlayerState* PS, double Now);
	void Release();
	bool Adjust(int32 InEpoch, int32 InSeq, FJTSMixValues Next, bool Held, double Now);
	bool Settle(const MarsMix::Tube& Tube, double Now);
	void Reset(const MarsMix::Tube& Tube);
	void Unlock();
	static MarsMix::Values Values(FJTSMixValues V) { return {V.Lamp,V.NearAngle,V.MidAngle,V.FarAngle}; }
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FJTSEcoChanged);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FJTSEcoFeedback, EJTSEcoCue, Cue, int32, Index, int32, Detail);

UCLASS()
class SPACE_API AJTSMarsMixConsole : public AActor
{
	GENERATED_BODY()
public:
	AJTSMarsMixConsole();
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UJTSMarsEcoPresentation> Presentation;
	UPROPERTY(ReplicatedUsing=RefreshView, BlueprintReadOnly) bool bHatchOpen = false;
	virtual void BeginPlay() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UJTSMarsMixProjectorComponent> Projector;
	UPROPERTY(EditAnywhere, Category="Eco") FIntVector RockCounts = FIntVector(2,3,4);
	UPROPERTY(BlueprintAssignable) FJTSEcoChanged OnState;
	UPROPERTY(BlueprintAssignable) FJTSEcoFeedback OnCue;

	UPROPERTY(ReplicatedUsing=RefreshView, BlueprintReadOnly) int32 Version = 2;
	UPROPERTY(ReplicatedUsing=RefreshView, BlueprintReadOnly) int32 Seed = 0;
	UPROPERTY(ReplicatedUsing=RefreshView, BlueprintReadOnly) int32 Round = 1;
	UPROPERTY(ReplicatedUsing=RefreshView, BlueprintReadOnly) TArray<FJTSMixSlot> Slots;
	UPROPERTY(ReplicatedUsing=RefreshView, BlueprintReadOnly) TArray<FJTSEcoBranch> Branches;
	UPROPERTY(ReplicatedUsing=RefreshView, BlueprintReadOnly) int32 TapeTakenMask = 0;
	UPROPERTY(ReplicatedUsing=RefreshView, BlueprintReadOnly) int32 TapeSpent = 0;
	UPROPERTY(ReplicatedUsing=RefreshView, BlueprintReadOnly) bool bBadge = false;
	UPROPERTY(ReplicatedUsing=RefreshView, BlueprintReadOnly) bool bCatalog = false;
	UPROPERTY(ReplicatedUsing=RefreshView, BlueprintReadOnly) bool bPowered = false;
	UPROPERTY(ReplicatedUsing=RefreshView, BlueprintReadOnly) FGuid MainDock;
	UPROPERTY(ReplicatedUsing=RefreshView, BlueprintReadOnly) FGuid LabDock;
	UPROPERTY(ReplicatedUsing=RefreshView, BlueprintReadOnly) int32 DeskRevision = 0;
	UPROPERTY(ReplicatedUsing=RefreshView, BlueprintReadOnly) TObjectPtr<APlayerState> BreakerHolder;
	UPROPERTY(ReplicatedUsing=RefreshView, BlueprintReadOnly) double BreakerHoldStart = -1;

	UFUNCTION(BlueprintPure) bool HasPower() const { return bPowered; }
	UFUNCTION(BlueprintPure) bool LineLit(int32 Index) const;
	UFUNCTION(BlueprintPure) bool AllLines() const;
	UFUNCTION(BlueprintPure) bool Decoding() const;
	bool AllLocked() const;
	bool BeginTube(AJTSMarsEcoStation* Port, APawn* Pawn);
	void EndTube(APawn* Pawn, int32 Index, int32 Epoch);
	void TubeAction(APawn* Pawn, int32 Index, int32 Epoch, EJTSMixAction Action);
	void AdjustTube(APawn* Pawn, int32 Index, int32 Epoch, int32 Seq, FJTSMixValues Values, bool Held);
	void Use(AJTSMarsEcoStation* Port, APawn* Pawn, FGuid Item, int32 Revision);
	void Hold(APawn* Pawn, bool Pressed);
	bool FinishHold(APawn* Pawn);
	const MarsMix::Puzzle& Puzzle() const { return Layout; }
	UFUNCTION(NetMulticast, Unreliable) void MulticastCue(EJTSEcoCue Cue, int32 Index, int32 Detail);
private:
	friend class FJTSMarsEcoAuthority;
	UFUNCTION() void RefreshView();
	void Poll();
	void Changed(bool Save = true);
	void SaveProgress(FJTSEcoSave& Data) const;
	void Restore(FJTSEcoSave& Data);
	bool Owns(APawn* Pawn, int32 Index, int32 Epoch) const;
	UJTSExpeditionSubsystem* Expedition() const;
	FTimerHandle PollTimer;
	MarsMix::Puzzle Layout{};
	int32 LayoutSeed = 0, LayoutRound = 0;
	bool bTransaction = false;
};
