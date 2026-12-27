#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "JTSMarsEcoTypes.h"
#include "JTSMarsMixProjectorComponent.generated.h"

class UTextureRenderTarget2D;
struct FJTSMixArt;
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FJTSMixReady);

UCLASS(Config=Game)
class SPACE_API UJTSMarsMixProjectorComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UPROPERTY(Config) FString DataDirectory;
	UPROPERTY(Transient, BlueprintReadOnly) TArray<TObjectPtr<UTextureRenderTarget2D>> Screens;
	UPROPERTY(BlueprintAssignable) FJTSMixReady OnReady;
	UFUNCTION(BlueprintPure) static double ShellMm(double Logical);
	static bool ValidPacket(const TArray<uint8>& Bytes);
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	bool IsReady() const { return Art.IsValid(); }
	void Sync();
	void SetActiveTube(int32 Index);
	void Preview(int32 Index, FJTSMixValues Values);
	FString NameFor(int32 Index, bool Hint) const;
private:
	void Queue(int32 Index, FJTSMixValues Values);
	void Flush();
	FTimerHandle Timer;
	int32 Seed = 0, Round = 0, Generation = 0, Active = -1;
	int32 Dirty = 0, Busy = 0, Known = 0;
	FJTSMixValues Last[3];
	double Next[3]{};
	TSharedPtr<FJTSMixArt, ESPMode::ThreadSafe> Art;
};
