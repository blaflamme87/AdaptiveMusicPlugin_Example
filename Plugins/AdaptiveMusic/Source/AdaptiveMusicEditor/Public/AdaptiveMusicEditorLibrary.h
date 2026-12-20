// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Kismet/BlueprintFunctionLibrary.h"

#include "AdaptiveMusicEditorLibrary.generated.h"

class UAdaptiveMusicSongDefinition;

/**
 * Editor tools of the adaptive music plugin: builds a song's MetaSound (MSS_<Song>, next to the song asset)
 * from its layers/variants with the MetaSound Builder API. The graph exposes exactly what the runtime sets by
 * name: inputs Play/Stop/Seek/SeekBar, Gains (one per stem, flat order), Cutoffs (one per layer), FadeTime,
 * LoopEnabled, RegionLoop/RegionStartBar/RegionEndBar, and the "MIDI Clock" output.
 * Also available from the Content Browser (right-click a song) and Tools > Adaptive Music.
 */
UCLASS()
class ADAPTIVEMUSICEDITOR_API UAdaptiveMusicEditorLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * Generates (or regenerates) the song's MetaSound, writes GeneratedMetaSound + GeneratedStemHash and saves both
	 * packages. Skipped when the stored hash matches and the MetaSound exists, unless bForce.
	 * @return true on success (including "up to date, skipped"); OutMessage says what happened.
	 */
	UFUNCTION(BlueprintCallable, Category = "Adaptive Music|Editor")
	static bool GenerateSongMetaSound(UAdaptiveMusicSongDefinition* Song, bool bForce, FString& OutMessage);

	/** Runs GenerateSongMetaSound on every song asset in the project. Returns how many were (re)generated. */
	UFUNCTION(BlueprintCallable, Category = "Adaptive Music|Editor")
	static int32 RegenerateAllSongs(bool bForce);

	/** Same as RegenerateAllSongs, with one report line per song. */
	static int32 RegenerateAllSongsWithReport(bool bForce, TArray<FString>& OutReport, int32& OutNumFailed);

	/** True if the song's MetaSound must be (re)generated: missing, or built from a different stem list. */
	UFUNCTION(BlueprintPure, Category = "Adaptive Music|Editor")
	static bool IsSongMetaSoundOutOfDate(const UAdaptiveMusicSongDefinition* Song);
};
