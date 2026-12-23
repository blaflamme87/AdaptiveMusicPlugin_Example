// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class SDockTab;
class FSpawnTabArgs;

/**
 * Music Overview: every Music component in one place.
 *  - Global view: every Blueprint in the project with a Music component, one row per entry. Edits go to the
 *    Blueprint's component template.
 *  - Level view: the actors in the open level (or the running game during Play) with a Music component, with live
 *    columns (which entries apply, who it plays for, whose song wins). "Apply to Blueprint" copies an instance's
 *    entries to its Blueprint, so changes made while playing can be kept.
 */
namespace AdaptiveMusicOverview
{
	extern const FName TabName;

	TSharedRef<SDockTab> SpawnTab(const FSpawnTabArgs& Args);
}
