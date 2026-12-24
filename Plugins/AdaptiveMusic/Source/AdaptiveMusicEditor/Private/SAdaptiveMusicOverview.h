// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class SDockTab;
class FSpawnTabArgs;

/**
 * Music Overview: every Adaptive Music component in one place.
 *  - Music States table (song priorities), edited in place; writes Project Settings > Adaptive Music.
 *  - Global view: every Blueprint in the project with an Adaptive Music component, one row per entry. Clicking a row
 *    opens that entry in the details panel; edits go to the Blueprint's component template.
 *  - Level view: the actors in the open level (or the running game during Play) with an Adaptive Music component, with live
 *    columns (which entries apply, who it plays for, whose song wins). "Apply to Blueprint" copies an instance's
 *    entries to its Blueprint, so changes made while playing can be kept. The header shows the level music and its
 *    transition.
 *  - Transition column: how each entry's song switches in, and whether that comes from the entry or the song.
 *  - Bookmarks: a star per row (Blueprint in the Global view, actor in the Level view) and a "Bookmarked only" filter.
 *    In the Level view, actors made from a bookmarked Blueprint count too. Stored per user in EditorPerProjectUserSettings.
 */
namespace AdaptiveMusicOverview
{
	extern const FName TabName;

	TSharedRef<SDockTab> SpawnTab(const FSpawnTabArgs& Args);
}
