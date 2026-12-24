// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#pragma once

#include "AdaptiveMusicTypes.h"
#include "Engine/DataAsset.h"

#include "AdaptiveMusicSongDefinition.generated.h"

class UMidiFile;
class USoundBase;

/**
 * One song: a set of stems (layers x variants) that loop together, plus sections and stingers. Purely musical: what
 * turns layers on and when the song plays is decided by Music components (UAdaptiveMusicComponent).
 * A MetaSound is generated from this asset in the editor (GeneratedMetaSound).
 */
UCLASS(BlueprintType)
class ADAPTIVEMUSIC_API UAdaptiveMusicSongDefinition : public UDataAsset
{
	GENERATED_BODY()

public:
	/** Optional name for this song (Music.Song.*), for your own code to tell songs apart. The plugin itself doesn't need it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Song", meta = (Categories = "Music.Song"))
	FGameplayTag SongTag;

	/**
	 * Optional MIDI file with the song's tempo and time signature (for example exported from your DAW). The music clock
	 * follows it, so tempo changes stay in time. Without it, Bpm / Beats Per Bar / Beat Type drive a steady clock.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Song|Clock")
	TObjectPtr<UMidiFile> TempoMap = nullptr;

	/** Tempo in beats per minute. Used only without a Tempo Map. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Song|Clock", meta = (ClampMin = "1.0"))
	float Bpm = 120.0f;

	/** Beats in one bar: the time signature's top number (4 for 4/4, 3 for 3/4). Used only without a Tempo Map. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Song|Clock", meta = (ClampMin = "1"))
	int32 BeatsPerBar = 4;

	/** The time signature's bottom number: which note counts as one beat (4 = quarter note, 8 = eighth note). Used only without a Tempo Map. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Song|Clock", meta = (ClampMin = "1"))
	int32 BeatType = 4;

	/** Bars in one phrase. A change with Phrase quantization waits for the next phrase start (bar 1, 5, 9... with 4). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Song|Clock", meta = (ClampMin = "1"))
	int32 BarsPerPhrase = 4;

	/**
	 * Named bar ranges of the song (Intro, Main, Chorus...). A section can loop by itself or lead to another one, and Music
	 * components can jump to one (Go To Section). Empty = the whole song loops from its end back to bar 1.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Song")
	TArray<FAdaptiveMusicSection> Sections;

	/** Where a From Start start begins: the first bar of this section. Empty = bar 1. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Song", meta = (Categories = "Music.Section"))
	FGameplayTag StartSection;

	/**
	 * The song's instruments (Drums, Bass, Guitar...). Each layer has one or more variants (stems); all stems play in
	 * sync the whole time and the mix turns them up or down, so a layer always comes in exactly on time.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Song")
	TArray<FAdaptiveMusicLayer> Layers;

	/** Used when switching TO this song, unless the Music component entry asking for it overrides it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Song")
	FAdaptiveMusicTransition TransitionIn;

	/** Volume of the whole song in dB (0 = as recorded, -6 = about half as loud). Added to every stem's own gain. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Song", meta = (Units = "dB"))
	float VolumeDb = 0.0f;

	/** Optional one-shot when the music switches TO this song (for example a lead-in hit). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Song|Stingers")
	FAdaptiveMusicStinger StartStinger;

	/** Optional one-shot when the music leaves this song for a lower-priority song or silence (for example a crash-out ending). Not played when a higher- or equal-priority song interrupts it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Song|Stingers")
	FAdaptiveMusicStinger FinishStinger;

	/** Filled by the editor generator (right-click the song > Generate Music MetaSound, or UAdaptiveMusicEditorLibrary::GenerateSongMetaSound). Don't edit by hand. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Generated", AdvancedDisplay)
	TSoftObjectPtr<USoundBase> GeneratedMetaSound;

	/** Hash of the stem list the generated MetaSound was built from (see ComputeStemHash). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Generated", AdvancedDisplay)
	FString GeneratedStemHash;

	/** Total number of stems (all layers x variants). */
	UFUNCTION(BlueprintPure, Category = "Music")
	int32 GetNumStems() const;

	/** Index of a stem in the flat Gains array (layers in order, variants in order). INDEX_NONE if invalid. */
	UFUNCTION(BlueprintPure, Category = "Music")
	int32 GetFlatIndex(int32 LayerIndex, int32 VariantIndex) const;

	/** Index of the layer with this tag in Layers, or INDEX_NONE. */
	UFUNCTION(BlueprintPure, Category = "Music")
	int32 FindLayerIndex(FGameplayTag LayerTag) const;

	/** Index of the variant with this tag in a layer's Variants, or INDEX_NONE. */
	UFUNCTION(BlueprintPure, Category = "Music")
	int32 FindVariantIndex(int32 LayerIndex, FGameplayTag VariantTag) const;

	/** Section by tag, or nullptr. */
	const FAdaptiveMusicSection* FindSection(FGameplayTag SectionTag) const;

	/** Section containing a 1-based bar, or nullptr. */
	const FAdaptiveMusicSection* BarToSection(int32 Bar) const;

	/** Hash of what the generator bakes into the MetaSound: stem waves in flat order, clock settings. */
	FString ComputeStemHash() const;

#if WITH_EDITOR
	/** Data validation: missing or duplicate tags, stems that differ in length or sample rate, overlapping or unknown sections, too many stems, a missing or out-of-date MetaSound. */
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif
};
