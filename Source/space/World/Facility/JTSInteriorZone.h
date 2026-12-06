#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "JTSInteriorZone.generated.h"
class UBoxComponent;
class AJTSPlanetAnchor;
struct FJTSPlanetSurfaceHit;
struct FJTSPlanetSurfaceFrame;
/** Authored pocket volume; its floor is separate geometry, never the planet's mesh. */
UCLASS(Blueprintable)
class SPACE_API AJTSInteriorZone : public AActor
{
    GENERATED_BODY()
public:
    AJTSInteriorZone();
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UBoxComponent> Bounds;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FName ZoneId;
    UPROPERTY(EditInstanceOnly, BlueprintReadWrite) TObjectPtr<AJTSPlanetAnchor> Planet;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FText DisplayName;
    /** Moths in this room sense a player's switched-on lamp without requiring a direct beam. */
    UPROPERTY(EditAnywhere, Category="Perception") bool bRoomWideLampAttraction = false;
    UPROPERTY(EditAnywhere) TArray<TObjectPtr<AActor>> FloorActors;
    UPROPERTY(EditAnywhere, Category="Interior", meta=(ClampMin="0")) float CircularRadius = 0.f;
    /** Use the authored deck normal throughout this interior. Surface gravity remains radial. */
    UPROPERTY(EditInstanceOnly, Category="Interior") bool bUseDeckGravity = false;
    /** Higher priority wins deterministically when multiple interior volumes overlap. */
    UPROPERTY(EditInstanceOnly, Category="Interior") int32 Priority = 0;
    bool Contains(const FVector& Point, float HorizontalInset = 0) const;
    FVector ClampToBounds(const FVector& Point, float HorizontalInset = 0) const;
    FVector GetGravityUp(const FVector& Point) const;
    static FVector GetGameplayUp(const AJTSPlanetAnchor& Planet, const FVector& Point);
    static AJTSInteriorZone* FindAt(const UWorld* World,const FVector& Point);
    static bool ProjectFloor(AJTSPlanetAnchor* Planet,const FVector& Point,FJTSPlanetSurfaceHit& Out);
    static bool ProjectGameplayGround(AJTSPlanetAnchor* Planet,const FVector& Point,FJTSPlanetSurfaceHit& Out);
    static bool GroundFrame(AJTSPlanetAnchor* Planet,const FVector& Point,const FVector& Forward,FJTSPlanetSurfaceFrame& Out);
private:
    double GetContainmentScore(const FVector& Point) const;
    FVector GetInsetExtent(float HorizontalInset) const;
    double GetInsetRadius(float HorizontalInset) const;
};
