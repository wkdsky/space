#pragma once
#include "CoreMinimal.h"
#include "space/Items/JTSItemTypes.h"
#include "JTSMarsEcoTypes.generated.h"

UENUM(BlueprintType)
enum class EJTSEcoWire : uint8 { Buried, Exposed, Repaired };
UENUM(BlueprintType)
enum class EJTSEcoFault : uint8 { Unknown, Burnt, Tripped };
UENUM(BlueprintType)
enum class EJTSEcoBox : uint8 { Closed, Diagnosed, Empty, Ready };
UENUM(BlueprintType)
enum class EJTSEcoPort : uint8 { BadgePod03, Cable, Box, Rock, EDS, MainDock, Tube, Breaker, LabDock, PoweredDevice, Airlock, Tape };
UENUM(BlueprintType)
enum class EJTSMixAction : uint8 { Unlock, Reset, Leave };
UENUM(BlueprintType)
enum class EJTSEcoCue : uint8
{
	ProbeGreen, ProbeSilent, LowTone, DoubleBeep, Arc, Sweep, Click, InAngle, Breathe, Locked, Charging, Cancel, Power
};

USTRUCT(BlueprintType)
struct FJTSEcoBranch
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) int32 BranchId = 0;
	UPROPERTY(BlueprintReadOnly) EJTSEcoWire WireState = EJTSEcoWire::Buried;
	UPROPERTY(BlueprintReadOnly) EJTSEcoFault Diagnosis = EJTSEcoFault::Unknown;
	UPROPERTY(BlueprintReadOnly) EJTSEcoBox BoxState = EJTSEcoBox::Closed;
	UPROPERTY(BlueprintReadOnly) int32 RockMask = 0;
	UPROPERTY(BlueprintReadOnly) bool bClean = false;
	UPROPERTY(BlueprintReadOnly) int32 Revision = 0;
	UPROPERTY(BlueprintReadOnly) int32 FoundMask = 0;
	UPROPERTY(BlueprintReadOnly) int32 RepairedMask = 0;
	bool DigOrPatch(int32 Gap, int32 Count, int32 Taken, int32& Spent);
	bool IsLit() const { return WireState == EJTSEcoWire::Repaired && BoxState == EJTSEcoBox::Ready && bClean; }
	bool AdvanceBox(const FJTSItemInstance& Held, FGuid Expected, TSet<FGuid>& Used, TFunctionRef<bool()> Consume);
	EJTSEcoCue Pulse();
};

USTRUCT(BlueprintType)
struct FJTSMixValues
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) double Lamp = 90;
	UPROPERTY(BlueprintReadOnly) double NearAngle = 0;
	UPROPERTY(BlueprintReadOnly) double MidAngle = 0;
	UPROPERTY(BlueprintReadOnly) double FarAngle = 0;
	double& At(int32 I) { return I == 0 ? Lamp : I == 1 ? NearAngle : I == 2 ? MidAngle : FarAngle; }
	double Get(int32 I) const { return I == 0 ? Lamp : I == 1 ? NearAngle : I == 2 ? MidAngle : FarAngle; }
	bool Valid() const;
};

USTRUCT()
struct FJTSEcoSave
{
	GENERATED_BODY()
	UPROPERTY() int32 Schema = 0;
	UPROPERTY() int32 Version = 2;
	UPROPERTY() int32 Seed = 0;
	UPROPERTY() int32 Round = 1;
	UPROPERTY() TArray<FJTSEcoBranch> Branches;
	UPROPERTY() TSet<FGuid> SpentCores;
	UPROPERTY() int32 TapeTakenMask = 0;
	UPROPERTY() int32 TapeSpent = 0;
	UPROPERTY() bool bBadge = false;
	UPROPERTY() bool bPowered = false;
	UPROPERTY() bool bCatalog = false;
	UPROPERTY() FJTSItemInstance MainDevice;
	UPROPERTY() FJTSItemInstance LabDevice;
	UPROPERTY() TArray<FJTSMixValues> Readings;
	UPROPERTY() int32 LockedMask = 0;
	void Migrate(TSet<FName>& Flags);
};
