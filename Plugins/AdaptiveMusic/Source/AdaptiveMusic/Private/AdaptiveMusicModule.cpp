// Copyright Epic Games, Inc. All Rights Reserved.

#include "Modules/ModuleManager.h"
#include "Interfaces/IPluginManager.h"
#include "GameplayTagsManager.h"
#include "Misc/Paths.h"

/**
 * The engine only reads Config/Tags/*.ini from the project and from game feature plugins, not from ordinary
 * plugins, so the plugin registers its own tag folder (Music.Layer.*, Music.Variant.*, Music.Section.*, ...).
 */
class FAdaptiveMusicModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		if (const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("AdaptiveMusic")))
		{
			UGameplayTagsManager::Get().AddTagIniSearchPath(FPaths::Combine(Plugin->GetBaseDir(), TEXT("Config"), TEXT("Tags")));
		}
	}
};

IMPLEMENT_MODULE(FAdaptiveMusicModule, AdaptiveMusic)
