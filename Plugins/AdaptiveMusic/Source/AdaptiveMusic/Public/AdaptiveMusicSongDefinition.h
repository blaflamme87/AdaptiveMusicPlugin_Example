// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#pragma once

#include "AdaptiveMusicTypes.h"
#include "Engine/DataAsset.h"

#include "AdaptiveMusicSongDefinition.generated.h"

class UMidiFile;
class USoundBase;

/**
 * One song: a set of stems (layers x variants) that loop together, plus sections and rules.
 * A MetaSound is generated from this asset in the editor (GeneratedMetaSound).
 */
UCLASS(BlueprintType)
class ADAPTIVEMUSIC_API UAdaptiveMusicSongDefinition : public UDataAsset
{
	GENERATED_BODY()

public:
	/** Identifies this song (Music.Song.*). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Song", meta = (Categories = "Music.Song"))
	FGameplayTag SongTag;

	/** Which side's rules drive the layers. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Song")
	EAdaptiveMusicDriver Driver = EAdaptiveMusicDriver::Player;

	/** Optional tempo map exported from Reason. Without it Bpm/BeatsPerBar/BeatType drive a Metronome clock. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Song|Clock")
	TObjectPtr<UMidiFile> TempoMap = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Song|Clock", meta = (ClampMin = "1.0"))
	float Bpm = 120.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Song|Clock", meta = (ClampMin = "1"))
	int32 BeatsPerBar = 4;

	/** Time signature denominator (4 = quarter note). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Song|Clock", meta = (ClampMin = "1"))
	int32 BeatType = 4;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Song|Clock", meta = (ClampMin = "1"))
	int32 BarsPerPhrase = 4;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Song")
	TArray<FAdaptiveMusicSection> Sections;

	/** Section to start in for a "from start" start. Empty = bar 1. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Song", meta = (Categories = "Music.Section"))
	FGameplayTag StartSection;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Song")
	TArray<FAdaptiveMusicLayer> Layers;

	/** Rules authored inside this song. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Song")
	TArray<FAdaptiveMusicLayerRule> LayerRules;

	/** Don't apply the director config's GlobalLayerRules to this song. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Song")
	bool bIgnoreGlobalRules = false;

	/** Used when switching TO this song unless the song rule overrides it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Song")
	FAdaptiveMusicTransition TransitionIn;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Song")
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

	UFUNCTION(BlueprintPure, Category = "Music")
	int32 FindLayerIndex(FGameplayTag LayerTag) const;

	UFUNCTION(BlueprintPure, Category = "Music")
	int32 FindVariantIndex(int32 LayerIndex, FGameplayTag VariantTag) const;

	/** Section by tag, or nullptr. */
	const FAdaptiveMusicSection* FindSection(FGameplayTag SectionTag) const;

	/** Section containing a 1-based bar, or nullptr. */
	const FAdaptiveMusicSection* BarToSection(int32 Bar) const;

	/** Hash of what the generator bakes into the MetaSound: stem waves in flat order, clock settings. */
	FString ComputeStemHash() const;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif
};
