#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Engine/NetSerialization.h"
#include "JTSMarsRobotTypes.generated.h"

class AJTSPlanetAnchor;
class USkeletalMesh;
class UCameraShakeBase;

UENUM(BlueprintType)
enum class EJTSRobotTier : uint8 { Light, Medium, Heavy };

UENUM(BlueprintType)
enum class EJTSRobotAction : uint8 { Ranged, Poke, Sweep, Reverse, Stow, Slam, Kick, DrawHammer, HammerIdle, HammerSwing, StowHammer };

UENUM(BlueprintType)
enum class EJTSRobotPhase : uint8 { Ready, Windup, Active, Recovery };

USTRUCT(BlueprintType)
struct SPACE_API FJTSRobotGait
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FVector2D RestHalfSize = FVector2D(32.62208,44.80268);
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FVector2D StrideCm = FVector2D(45,65);
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FVector2D Cadence = FVector2D(4.5,5.5);
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FVector2D Speed = FVector2D(580,680);
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0.1")) float DriveScale = .75f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0.05")) float AccelerationTime = .32f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="1")) float TurnDegreesPerSecond = 285.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float Lift = 15;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float SlideCm = 0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float PitchLimit = 25;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float StairClearance = 0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float Range = 1450;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float ShotInterval = .62f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float ShotDamage = .8f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float LaserDPS = 0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FVector HitExtent = FVector(43,38,44);
    UPROPERTY(EditAnywhere, BlueprintReadWrite) TObjectPtr<USkeletalMesh> Rig;
    // Indexed by workshop weapon kind minus Pistol. Mesh origins coincide with the rig bearings.
    UPROPERTY(EditAnywhere, BlueprintReadWrite) TArray<TObjectPtr<UStaticMesh>> PrimaryArm;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) TArray<TObjectPtr<UStaticMesh>> SecondaryArm;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FTransform RigTransform = FTransform::Identity;
    float TravelSpeed() const { return FMath::Max(1.f, float((Speed.X+Speed.Y)*.5)*DriveScale); }
};

USTRUCT(BlueprintType)
struct SPACE_API FJTSRobotStrike
{
    GENERATED_BODY()
    FJTSRobotStrike() = default;
    FJTSRobotStrike(float W,float A,float R,float D,float K) :
        Windup(W), Active(A), Recovery(R), Damage(D), KnockbackCm(K) {}
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float Windup = 0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float Active = 0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float Recovery = 0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float Damage = 0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float KnockbackCm = 0;
    float Duration() const { return Windup+Active+Recovery; }
    EJTSRobotPhase Phase(float Age) const;
};

/** Optional shared asset. Distances in cm, times in seconds. No runtime source-art dependency. */
UCLASS(BlueprintType, Blueprintable)
class SPACE_API UJTSMarsRobotProfile : public UDataAsset
{
    GENERATED_BODY()
public:
    UJTSMarsRobotProfile();
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FJTSRobotGait Light;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FJTSRobotGait Medium;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FJTSRobotGait Heavy;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FJTSRobotStrike Poke;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FJTSRobotStrike Sweep;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FJTSRobotStrike Slam;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FJTSRobotStrike Kick;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FJTSRobotStrike HammerSwing;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float HammerFlipTime = .575f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float HammerPause = .20f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float HammerChaseTime = 1.35f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float DrawHammerRange = 600;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float StowHammerRange = 850;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float HammerSwingMin = 220;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float HammerSwingRange = 420;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="130",ClampMax="140")) float HammerDegrees = 135;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float StrafeSpeed = 120;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float SettleTime = .36f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float SettleThreshold = 2.5f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float MaxStep = 21;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float MaxSlope = 40;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float TreadDepth = 25;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float Leash = 1800;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float RetreatStart = 600;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float RetreatEnd = 1000;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float PokeRange = 220;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float SweepRange = 225;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float ComboRange = 195;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float StowRange = 420;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="140",ClampMax="160")) float SweepDegrees = 150;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float KickRange = 250;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float SlamRange = 550;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float ShockRadius = 550;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float HammerStroke = 25.9898f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float HammerDrop = 9.5f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float DrillBelowPivot = 9.75f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float ExposedMultiplier = 1.75f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) TSubclassOf<UCameraShakeBase> ImpactShake;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) TObjectPtr<UMaterialInterface> ShockMaterial;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) TObjectPtr<UMaterialInterface> TierMarker;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) TObjectPtr<UMaterialInterface> Gunmetal;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) TObjectPtr<UStaticMesh> Beam;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) TObjectPtr<UMaterialInterface> Burning;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) TObjectPtr<UMaterialInterface> Warning;
    const FJTSRobotGait& Gait(EJTSRobotTier Tier) const;
    FJTSRobotStrike Strike(EJTSRobotAction Action) const;
};

USTRUCT()
struct FJTSRobotSetup
{
    GENERATED_BODY()
    UPROPERTY() EJTSRobotTier Tier = EJTSRobotTier::Light;
    UPROPERTY() TObjectPtr<AJTSPlanetAnchor> Planet;
    UPROPERTY() TObjectPtr<UJTSMarsRobotProfile> Profile;
    // The mine simulates allied durability and combat on its production clock.
    UPROPERTY() bool bFleet = false;
    UPROPERTY() TArray<int32> Weapons;
    UPROPERTY() bool bEnhanced = false;
    UPROPERTY() TObjectPtr<UStaticMesh> Beam;
    UPROPERTY() TObjectPtr<UMaterialInterface> Burning;
    UPROPERTY() TObjectPtr<UMaterialInterface> Warning;
    const UJTSMarsRobotProfile& Config() const { return Profile ? *Profile : *GetDefault<UJTSMarsRobotProfile>(); }
};

// Replicate cues, never bones or foot contacts. The clock is GameState server time.
USTRUCT()
struct SPACE_API FJTSRobotState
{
    GENERATED_BODY()
    UPROPERTY() EJTSRobotAction Action = EJTSRobotAction::Ranged;
    UPROPERTY() uint8 Leg = 0;
    UPROPERTY() uint8 Cycle = 0;
    UPROPERTY() bool bBlade = false;
    UPROPERTY() bool bHammer = false;
    // Only the server chooses the next move.
    EJTSRobotAction LastHeavy = EJTSRobotAction::Ranged;
    float HammerApproachRange(const UJTSMarsRobotProfile& Profile,float Now) const;
    bool CanMove() const { return Action==EJTSRobotAction::Ranged || Action==EJTSRobotAction::HammerIdle; }
    UPROPERTY() bool bRetreat = false;
    UPROPERTY() bool bLaser = false;
    UPROPERTY() bool bInTransfer = false;
    UPROPERTY() float Started = 0;
    UPROPERTY() int16 StrikeYaw = 0;
    UPROPERTY() FVector_NetQuantize10 Aim = FVector::ZeroVector;
    EJTSRobotPhase Phase(const UJTSMarsRobotProfile& Profile, float Now) const;
    bool Decide(const UJTSMarsRobotProfile& Profile, EJTSRobotTier Tier, float Now, float Distance,
                bool bRearBlocked, bool bBlindSpot, uint8 ClosestLeg, float LateralSpeed=0);
};

struct FJTSRobotLegSolution
{
    FVector Knee = FVector::ZeroVector;
    FVector End = FVector::ZeroVector;
};

namespace JTSRobot
{
    // Leg indices always follow FL, FR, BL, BR. Heavy order is FL, BR, FR, BL.
    SPACE_API FName LegBone(int32 Index, const TCHAR* Suffix);
    SPACE_API float PhaseOffset(EJTSRobotTier Tier, int32 Leg);
    SPACE_API float Swing(EJTSRobotTier Tier, int32 Leg, float Cycle);
    SPACE_API int32 StepsAhead(EJTSRobotTier Tier, float SpeedAlpha);
    SPACE_API FRotator Tilt(EJTSRobotTier Tier, const FJTSRobotGait& Gait, float Slope, float Cycle, float Speed, float Accel);
    SPACE_API float ChassisHeight(const FJTSRobotGait& Gait, float Slope, float Crouch, float DrillFloor);
    SPACE_API FJTSRobotLegSolution Solve(const FVector& Hip, const FVector& Bend, const FVector& Goal, double A, double B);
    SPACE_API FVector Launch(const FVector& Away, const FVector& Up, float Gravity, float Distance);
    // The weapon, its trail and swept hit interval share one angular clock.
    inline float SweepProgress(float T) { return FMath::SmoothStep(0.f,1.f,T); }
    SPACE_API bool InSweep(float Yaw, float Start, float End, float HalfWidth);
    SPACE_API FVector ImpactOffset(const FJTSRobotGait& Gait);
    SPACE_API float ShockReach(const UJTSMarsRobotProfile& Profile,float Age);
}

