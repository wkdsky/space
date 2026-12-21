#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "space/World/Facility/JTSIndoorFixtures.h"
#include "JTSRoomLightingController.generated.h"

UCLASS(Blueprintable)
class SPACE_API AJTSRoomLightingController : public AActor
{
    GENERATED_BODY()
public:
    AJTSRoomLightingController();

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Lighting") TObjectPtr<UJTSIndoorLightingPreset> Preset;
    /** Components on this actor, the linked actors and their attached children are searched once. */
    UPROPERTY(EditInstanceOnly, Category="Lighting") TArray<TObjectPtr<AActor>> FixtureRoots;
    UPROPERTY(EditAnywhere, Category="Lighting") FName ExclusionTag = TEXT("JTS.Light.Exclude");
    UPROPERTY(EditAnywhere, Category="Lighting") bool bAllowBlackoutAccents = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, ReplicatedUsing=OnRep_CurrentTier, Category="Lighting")
    EJTSIndoorLightingTier CurrentTier = EJTSIndoorLightingTier::Medium;

    /** Called by server-side gameplay after validating the initiating player's interaction. */
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Lighting")
    void ServerSetLightingTier(EJTSIndoorLightingTier NewTier);

#if WITH_EDITORONLY_DATA
    UPROPERTY(EditAnywhere, Category="Lighting|Preview") EJTSIndoorLightingTier PreviewTier = EJTSIndoorLightingTier::Medium;
#endif
    UFUNCTION(CallInEditor, Category="Lighting|Preview") void PreviewLighting();
    UFUNCTION(CallInEditor, Category="Lighting|Preview") void RestoreLighting();

protected:
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    virtual void BeginPlay() override;
    virtual void EndPlay(EEndPlayReason::Type Reason) override;
    virtual void Tick(float DeltaSeconds) override;
#if WITH_EDITOR
    virtual void Destroyed() override;
#endif
private:
    UFUNCTION() void OnRep_CurrentTier();
    void Collect();
    void TransitionTo(EJTSIndoorLightingTier Tier, bool bInstant);
    void Apply(float Alpha);

    struct FLayer
    {
        FJTSIndoorFixtures Fixtures;
        FJTSIndoorOutput Start, Current, Target;
    };
    FLayer LightLayers[3];
    UPROPERTY(Transient) FJTSLightingTierConfig Transition;
    float Elapsed = 0.f;
    bool bReady = false;
};
