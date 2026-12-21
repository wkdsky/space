// Copyright Epic Games, Inc. All Rights Reserved.

#include "space.h"
#include "Misc/Paths.h"
#include "Misc/CoreDelegates.h"
#include "Modules/ModuleManager.h"
#include "ShaderCore.h"
#include "space/World/Facility/JTSIndoorLightingView.h"

class FSpaceModule final : public FDefaultGameModuleImpl
{
public:
	virtual void StartupModule() override
	{
		FCoreDelegates::OnPostEngineInit.AddRaw(this, &FSpaceModule::InitLightingView);
		const FString ShaderDirectory = FPaths::Combine(FPaths::ProjectDir(), TEXT("Shaders"));
		if (FPaths::DirectoryExists(ShaderDirectory) && !AllShaderSourceDirectoryMappings().Contains(TEXT("/JTS")))
		{
			AddShaderSourceDirectoryMapping(TEXT("/JTS"), ShaderDirectory);
		}
	}

	virtual void ShutdownModule() override
	{
		FCoreDelegates::OnPostEngineInit.RemoveAll(this);
		LightingView.Reset();
		FDefaultGameModuleImpl::ShutdownModule();
	}

private:
	void InitLightingView()
	{
		if (!IsRunningDedicatedServer() && !IsRunningCommandlet())
			LightingView = FSceneViewExtensions::NewExtension<FJTSIndoorLightingView>();
	}
	TSharedPtr<FJTSIndoorLightingView, ESPMode::ThreadSafe> LightingView;
};

IMPLEMENT_PRIMARY_GAME_MODULE(FSpaceModule, space, "space");
