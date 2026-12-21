#pragma once

#include "CoreMinimal.h"

class AJTSSpacecraftActor;
class AActor;
struct FKey;
struct FJTSSpacecraftInputState;

// Local pilot intent only. No replicated target or alternate movement path.
namespace JTSCruiseAssist
{
	bool Available(const AJTSSpacecraftActor* Ship);
	const AActor* Target(const AJTSSpacecraftActor* Ship);
	void Toggle(const AJTSSpacecraftActor* Ship, const AActor* Contact = nullptr);
	void Cancel(const AJTSSpacecraftActor* Ship);
	bool ManualKey(const FKey& Key);
	bool CanContinue(bool bDriver, bool bFreeFlight, bool bCharted, const FJTSSpacecraftInputState& Input);
	void Steer(FVector LocalDirection, FJTSSpacecraftInputState& Input);
}
