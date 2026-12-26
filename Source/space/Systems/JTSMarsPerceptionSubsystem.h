#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "JTSMarsPerceptionSubsystem.generated.h"

class FPrimitiveComponentId;
class AJTSCharacter;
class AJTSIcePoolGrid;
class UBoxComponent;
class UJTSFacilityConditionComponent;

enum class EJTSMarsVibration : uint8 { SlowWalk, Walk, Run, Landing, Gunshot, Mining, IceBreak };
enum class EJTSMarsLight : uint8 { WaistLamp, TerminalScreen, InsectTrap, NormalZone, ForcedZone, WorkLight };

struct FJTSMarsVibration
{
    FVector Location = FVector::ZeroVector;
    float Strength = 0;
    TWeakObjectPtr<AActor> Source;
    TWeakObjectPtr<AActor> Zone;
};

struct FJTSMarsLightTarget
{
    FVector Location = FVector::ZeroVector;
    TWeakObjectPtr<AActor> Source;
    EJTSMarsLight Kind = EJTSMarsLight::WaistLamp;
    float Brightness = 0;
};

/** World-local stimuli and spatial queries. Gameplay stimuli originate on the server. */
UCLASS()
class SPACE_API UJTSMarsPerceptionSubsystem : public UWorldSubsystem
{
    GENERATED_BODY()

public:
    DECLARE_MULTICAST_DELEGATE_ThreeParams(FOnAudibleAction, const FVector&, AActor*, float);
    FOnAudibleAction OnAudibleAction;
    void RegisterSoilZone(AActor* Zone, bool bSoftSoil);
    void UnregisterSoilZone(AActor* Zone);
    AActor* FindSoilZone(const FVector& Point) const;
    void EmitVibration(const FVector& Location, float Strength, AActor* Source, AActor* Zone = nullptr);
    void ReportGroundAction(const FVector& Location, AActor* Source, EJTSMarsVibration Action);
    void ReportFootstep(AJTSCharacter* Character, float Speed, float WalkSpeed, bool bSprinting);
    bool FindStrongestVibration(const FVector& Location, float Radius, FJTSMarsVibration& Out) const;
    bool FindBurrowVibration(const FVector& Location, FJTSMarsVibration& Out) const;
    void RegisterIcePool(AJTSIcePoolGrid* Pool);
    void UnregisterIcePool(AJTSIcePoolGrid* Pool);
    AJTSIcePoolGrid* FindIcePool(const FVector& Point) const;
    int32 FindIceAmbushCell(const AJTSIcePoolGrid& Pool, const FVector& Location, float Radius) const;
    void ReportIceBlast(const FVector& Origin, float Radius) const;
    static bool IsSubmerged(const AActor* Actor);
    static bool CanReachPoolsideDevice(const APawn* Pawn);
    static float GetSubmergedSpeedMultiplier(const AActor* Actor);

    void RegisterLightSource(AActor* Source, EJTSMarsLight Kind, float Range, const UBoxComponent* Bounds = nullptr);
    void UnregisterLightSource(AActor* Source);
    bool IsIlluminated(const FVector& Point, const AActor* Recipient = nullptr) const;
    bool FindWaistLamp(const FVector& Point, FJTSMarsLightTarget& Out, const AActor* Recipient = nullptr) const;
    bool FindWorkLight(const FVector& Point, FJTSMarsLightTarget& Out, const AActor* Recipient = nullptr) const;
    bool FindBrightestMothTarget(const FVector& Point, float SearchRadius, FJTSMarsLightTarget& Out, const AActor* Recipient = nullptr) const;

    void RegisterFog(AActor* Source, float Radius, float Density, const UBoxComponent* Bounds = nullptr,
        FName ReducedFlag = NAME_None, const UJTSFacilityConditionComponent* Conditions = nullptr);
    void UnregisterFog(AActor* Source);
    const class AJTSFacilityHazard* ImmersedFog(const FVector& Point) const;
    void HideSporeMeshes(TSet<FPrimitiveComponentId>& Hidden) const;
    float GetFogDensity(const FVector& Point) const;
    float GetWaistLampRange(const AJTSCharacter* Character) const;
    float GetWaistLampMultiplier(const AJTSCharacter* Character) const;
    bool UsesMarsLighting(const AJTSCharacter* Character) const;
    void SetMothObstruction(const AActor* Flock, AJTSCharacter* Character);
    static const FName UndergroundPowerFlag;
    bool HasUndergroundPower() const { return HasFacilityFlag(UndergroundPowerFlag); }
    bool HasFacilityFlag(FName Flag) const;
    double GetFacilityFlagAge(FName Flag);

    static bool Contains(const UBoxComponent* Bounds, const FVector& Point);
    static bool IsActivePlayer(const AJTSCharacter* Character);
    static float GroundStrength(EJTSMarsVibration Action, bool bSoftSoil);

protected:
    virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;

private:
    bool FindGroundVibration(const FVector& Location, float Radius, bool bBurrow, FJTSMarsVibration& Out) const;
    struct FVibrationEvent
    {
        FJTSMarsVibration Sample;
        double Time = 0;
    };
    struct FIceVibration
    {
        TWeakObjectPtr<AJTSIcePoolGrid> Pool;
        int32 Cell;
        EJTSMarsVibration Action;
        double Time;
    };
    struct FLightSource
    {
        EJTSMarsLight Kind = EJTSMarsLight::TerminalScreen;
        float Range = 0;
        double LitSince = 0;
        TWeakObjectPtr<const UBoxComponent> Bounds;
    };
    struct FFogVolume
    {
        float Radius = 0;
        float Density = 0;
        TWeakObjectPtr<const UBoxComponent> Bounds;
        FName ReducedFlag;
        TWeakObjectPtr<const UJTSFacilityConditionComponent> Conditions;
    };

    bool ReadWaistLamp(AJTSCharacter* Character, const FVector& Point, const AActor* Recipient, FJTSMarsLightTarget& Out) const;
    bool HasLineOfSight(const FVector& Start, const FVector& End, const AActor* Source, const AActor* Recipient) const;

    TMap<TWeakObjectPtr<AActor>, bool> SoilZones;
    TArray<FVibrationEvent> Vibrations;
    TSet<TWeakObjectPtr<AJTSIcePoolGrid>> IcePools;
    TArray<FIceVibration> IceVibrations;
    TMap<TWeakObjectPtr<AJTSCharacter>, double> NextFootsteps;
    TMap<TWeakObjectPtr<AActor>, FLightSource> Lights;
    TMap<TWeakObjectPtr<AActor>, FFogVolume> Fog;
    TMap<TWeakObjectPtr<const AActor>, TWeakObjectPtr<AJTSCharacter>> MothObstructions;
    TMap<FName, double> FacilityFlagFirstSeen;
};
