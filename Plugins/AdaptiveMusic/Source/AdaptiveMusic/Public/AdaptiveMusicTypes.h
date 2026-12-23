// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#pragma once

#include "GameplayTagContainer.h"
#include "Engine/EngineTypes.h"
#include "UObject/ObjectPtr.h"

#include "AdaptiveMusicTypes.generated.h"

class USoundBase;
class USoundWave;
class UAdaptiveMusicSongDefinition;
class UMidiFile;

/** When a music change is allowed to take effect (measured on the song's own musical clock). */
UENUM(BlueprintType)
enum class EAdaptiveMusicQuantization : uint8
{
	/** Right away, wherever the song is. */
	Immediate,
	/** On the next beat. */
	Beat,
	/** On the next bar line (the first beat of the next bar). */
	Bar,
	/** On the first bar of the next phrase (bar 1, 5, 9... with the song's Bars Per Phrase of 4). */
	Phrase,
	/** When the playing section ends: it loops back, moves to its Next Section, or the song wraps to the top. */
	SectionEnd
};

/** How an attribute check compares. */
UENUM(BlueprintType)
enum class EAdaptiveMusicCompare : uint8
{
	/** Attribute < Value. */
	Less,
	/** Attribute <= Value. */
	LessOrEqual,
	/** Attribute > Value. */
	Greater,
	/** Attribute >= Value. */
	GreaterOrEqual
};

/** Where a song starts playing when it becomes the current song. */
UENUM(BlueprintType)
enum class EAdaptiveMusicStartMode : uint8
{
	/** Start at the song's Start Section (its first bar), or bar 1 if the song has no Start Section. */
	FromStart,
	/**
	 * Continue where this song was when it last stopped (e.g. the level song after a boss fight).
	 * Positions are remembered per song, in memory, for the current session only. If there is no remembered
	 * position, or it is older than Resume Expire Seconds, Fallback Mode is used instead.
	 */
	Resume,
	/** Start at the first bar of the section named by Section. Falls back to From Start if the song has no such section. */
	Section,
	/** Start at the bar number given by Bar (1-based, counted from the start of the tempo map). */
	Bar
};

/** How a resumed position is rounded back before playback continues. */
UENUM(BlueprintType)
enum class EAdaptiveMusicResumeSnap : uint8
{
	/** No extra rounding. Seeks are bar-granular, so this resumes at the start of the remembered bar (same as Bar). */
	None,
	/** Resume at the start of the remembered bar. */
	Bar,
	/** Resume at the start of the section the remembered bar is in (the start of the song if the bar is in no section). The default. */
	Section
};

/**
 * One stem of a layer: one take of its instrument (for example the Guitar layer's normal riff, or a palm-muted one).
 * Every variant of every layer plays in sync the whole time; only the one in use is audible.
 */
USTRUCT(BlueprintType)
struct FAdaptiveMusicLayerVariant
{
	GENERATED_BODY()

	/** Names this variant (Music.Variant.*), so Music components and Default Variant can pick it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music", meta = (Categories = "Music.Variant"))
	FGameplayTag VariantTag;

	/** The stem audio. Every stem of a song must have the same length and sample rate, and start on bar 1. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music")
	TObjectPtr<USoundWave> Wave = nullptr;

	/** Volume of this stem in dB, to balance it against the others (0 = as recorded). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music", meta = (Units = "dB"))
	float GainDb = 0.0f;

	/**
	 * Layers silenced while this variant is audible. Example: a guitar stem with drums baked in suppresses the Drums
	 * layer, so the drums don't play twice.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music", meta = (Categories = "Music.Layer"))
	FGameplayTagContainer SuppressLayers;

	/** Gain applied to suppressed layers. -100 = fully off, -12 = duck. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music", meta = (Units = "dB"))
	float SuppressGainDb = -100.0f;
};

/** One instrument of a song (Drums, Bass, Guitar...), with its variants. Music components turn layers on and off. */
USTRUCT(BlueprintType)
struct FAdaptiveMusicLayer
{
	GENERATED_BODY()

	/** Names this layer (Music.Layer.*). Music component entries ask for layers by this tag. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music", meta = (Categories = "Music.Layer"))
	FGameplayTag LayerTag;

	/** The layer's stems (takes). At least one. Which one is heard: Default Variant, unless an entry picks another. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music")
	TArray<FAdaptiveMusicLayerVariant> Variants;

	/** On by default: the layer plays whenever the song plays, unless an entry turns it off (Layers Off). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music")
	bool bStartEnabled = false;

	/** Variant heard when no entry picks one. Empty = the first variant. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music", meta = (Categories = "Music.Variant"))
	FGameplayTag DefaultVariant;

	/** Low-pass cutoff of the layer when nothing muffles it. 20000 = open (no filtering). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music", meta = (ClampMin = "20.0", ClampMax = "20000.0", Units = "Hz"))
	float DefaultCutoffHz = 20000.0f;

	/** Volume of the layer in dB (0 = unchanged). Added to its variant's gain and the song's volume. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music", meta = (Units = "dB"))
	float DefaultGainDb = 0.0f;
};

/** A named bar range of the song. Bars are 1-based (this matches the MetaSound SeekBar input). */
USTRUCT(BlueprintType)
struct FAdaptiveMusicSection
{
	GENERATED_BODY()

	/** Names this section (Music.Section.*), for Start Section, Next Section, start options and Go To Section. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music", meta = (Categories = "Music.Section"))
	FGameplayTag SectionTag;

	/** First bar of the section (1 = the start of the song). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music", meta = (ClampMin = "1"))
	int32 StartBar = 1;

	/** How many bars long the section is. It ends after bar Start Bar + Length Bars - 1. Sections must not overlap. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music", meta = (ClampMin = "1"))
	int32 LengthBars = 4;

	/** At its end the section starts over from its first bar, until something moves the music on (Go To Section, another song). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music")
	bool bLoop = true;

	/** Where to go when a non-looping section ends (exactly on its last bar line). Empty = play on into the next bars. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music", meta = (Categories = "Music.Section"))
	FGameplayTag NextSection;
};

/** Where in a song playback starts. */
USTRUCT(BlueprintType)
struct FAdaptiveMusicStartOptions
{
	GENERATED_BODY()

	/**
	 * Where the song starts when it becomes the current song: From Start, Resume (where it last stopped),
	 * a Section, or a Bar. Fields below appear only when the chosen mode uses them.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music")
	EAdaptiveMusicStartMode Mode = EAdaptiveMusicStartMode::FromStart;

	/**
	 * Section to start at (its first bar). Used when Mode is Section, or when Mode is Resume and Fallback Mode is
	 * Section. Must be one of the song's sections, otherwise the song starts From Start (with a warning in the log).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music", meta = (Categories = "Music.Section",
		EditCondition = "Mode == EAdaptiveMusicStartMode::Section || (Mode == EAdaptiveMusicStartMode::Resume && FallbackMode == EAdaptiveMusicStartMode::Section)",
		EditConditionHides))
	FGameplayTag Section;

	/**
	 * Bar to start at, 1-based, counted from the start of the song's tempo map. Used when Mode is Bar, or when Mode
	 * is Resume and Fallback Mode is Bar.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music", meta = (ClampMin = "1",
		EditCondition = "Mode == EAdaptiveMusicStartMode::Bar || (Mode == EAdaptiveMusicStartMode::Resume && FallbackMode == EAdaptiveMusicStartMode::Bar)",
		EditConditionHides))
	int32 Bar = 1;

	/**
	 * Resume only. How the remembered position is rounded back. Section (default) goes back to the start of the
	 * section that bar is in, or to the start of the song if the song has no sections there. None/Bar resume at the
	 * start of the remembered bar (in the last 2 bars of a looping section, at the start of that section).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music",
		meta = (EditCondition = "Mode == EAdaptiveMusicStartMode::Resume", EditConditionHides))
	EAdaptiveMusicResumeSnap ResumeSnap = EAdaptiveMusicResumeSnap::Section;

	/**
	 * Resume only. How long (seconds) after the song stopped its remembered position is still used. If the song
	 * stopped longer ago than this, Fallback Mode is used instead. Example: 300 means a boss fight up to 5 minutes
	 * long returns to where the level music was; a longer one starts it per Fallback Mode.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music",
		meta = (ClampMin = "0.0", Units = "s", EditCondition = "Mode == EAdaptiveMusicStartMode::Resume", EditConditionHides))
	float ResumeExpireSeconds = 120.0f;

	/**
	 * Resume only. How to start when there is nothing to resume: the song has not played yet this session, or it
	 * stopped longer ago than Resume Expire Seconds. Section and Bar use the Section and Bar fields above.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music",
		meta = (InvalidEnumValues = "Resume", EditCondition = "Mode == EAdaptiveMusicStartMode::Resume", EditConditionHides))
	EAdaptiveMusicStartMode FallbackMode = EAdaptiveMusicStartMode::FromStart;
};

/**
 * A short one-shot played when a song starts or finishes (all optional; an empty Sound does nothing).
 * Start stinger: plays when the song is switched to. With Wait For Stinger the song itself starts when the stinger ends
 * (a lead-in); without, they start together.
 * Finish stinger: plays when the music moves from this song to a LOWER-priority song, or to silence (the song ended,
 * for example the boss died). It does not play when a higher- or equal-priority song interrupts it. With Wait For
 * Stinger the next music waits until it ends; without, the next song starts right away under it.
 */
USTRUCT(BlueprintType)
struct ADAPTIVEMUSIC_API FAdaptiveMusicStinger
{
	GENERATED_BODY()

	/** The one-shot to play. Empty = no stinger. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music")
	TObjectPtr<USoundBase> Sound = nullptr;

	/** Optional MIDI file of the stinger (same tempo as the song); its length is how long the stinger lasts. Empty = the sound's duration. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music")
	TObjectPtr<UMidiFile> TempoMap = nullptr;

	/** Start: the song waits for the stinger to end. Finish: the next music waits for it to end. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music")
	bool bWaitForStinger = true;

	/** Volume of the stinger in dB (0 = as recorded). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music", meta = (Units = "dB"))
	float VolumeDb = 0.0f;

	bool IsSet() const { return Sound != nullptr; }

	/** Musical length in seconds (TempoMap, else the sound's duration; 0 if unknown or looping). */
	float GetLengthSeconds() const;
};

/** What kind of change a music event describes (for the music HUD and OnMusicEvent). */
UENUM(BlueprintType)
enum class EAdaptiveMusicEventKind : uint8
{
	/** The wanted song changed, or a song started playing. */
	Song,
	/** A stinger or transition one-shot played. */
	Stinger,
	/** A layer came in. */
	LayerOn,
	/** A layer went out. */
	LayerOff,
	/** A muffle or volume change on the mix. */
	Effect,
	/** The local player gained a tag some entry reads. */
	TagAdded,
	/** The local player lost a tag some entry reads. */
	TagRemoved,
	/** A Music component turned on or off, or changed mode. */
	Request,
	/** Detail, e.g. where a song started (from the top / resumed at bar N) or a stinger wait. */
	Info,
	/** A layer switched to another variant (another riff of the same instrument). */
	Variant,
	/** A jump to a section of the song was asked for (Go To Section). */
	Section
};

/** One line of the music log: what changed and why. */
USTRUCT(BlueprintType)
struct FAdaptiveMusicEvent
{
	GENERATED_BODY()

	/** Music time (seconds, UAdaptiveMusicSubsystem::GetMusicTime) when it happened. */
	UPROPERTY(BlueprintReadOnly, Category = "Music")
	double Time = 0.0;

	/** What kind of change it was (colours the HUD line). */
	UPROPERTY(BlueprintReadOnly, Category = "Music")
	EAdaptiveMusicEventKind Kind = EAdaptiveMusicEventKind::Info;

	/** The line itself, e.g. "GT_HeavyGuitars added because Player has Player.Weapon.Pistol (Armed)". */
	UPROPERTY(BlueprintReadOnly, Category = "Music")
	FString Text;
};

/** How the music changes from the current song to another. */
USTRUCT(BlueprintType)
struct FAdaptiveMusicTransition
{
	GENERATED_BODY()

	/** When the switch happens, measured on the OUTGOING song's clock (for example on its next bar). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music")
	EAdaptiveMusicQuantization Quantization = EAdaptiveMusicQuantization::Immediate;

	/** Seconds the outgoing song takes to fade out. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music", meta = (ClampMin = "0.0", Units = "s"))
	float FadeOutTime = 1.0f;

	/** Seconds the incoming song takes to fade in. Ignored after a start stinger it waited for (it comes in at full volume on the beat). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music", meta = (ClampMin = "0.0", Units = "s"))
	float FadeInTime = 0.5f;

	/** Optional one-shot played at the moment of the switch (on top of the songs' own start and finish stingers). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music")
	TObjectPtr<USoundBase> Stinger = nullptr;

	/** Where the incoming song starts playing (From Start, Resume, a Section or a Bar). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music")
	FAdaptiveMusicStartOptions StartOptions;
};

/** Evaluated state of one layer (runtime only, built from the song defaults and the Music components' requests). */
USTRUCT(BlueprintType)
struct FAdaptiveMusicLayerMixState
{
	GENERATED_BODY()

	/** The layer is on (audible unless suppressed). */
	UPROPERTY(BlueprintReadOnly, Category = "Music")
	bool bEnabled = false;

	/** Index into the layer's Variants, INDEX_NONE if none. */
	UPROPERTY(BlueprintReadOnly, Category = "Music")
	int32 VariantIndex = INDEX_NONE;

	/** Low-pass cutoff now (the layer's default, or the lowest muffle that applies). */
	UPROPERTY(BlueprintReadOnly, Category = "Music")
	float CutoffHz = 20000.0f;

	/** Layer volume in dB now (its default plus every effect that applies). */
	UPROPERTY(BlueprintReadOnly, Category = "Music")
	float GainDb = 0.0f;

	/** Gain applied because another layer's variant suppresses this one. 0 = not suppressed. */
	UPROPERTY(BlueprintReadOnly, Category = "Music")
	float SuppressGainDb = 0.0f;

	/** Index of the layer whose variant suppresses this layer, or INDEX_NONE. */
	UPROPERTY(BlueprintReadOnly, Category = "Music")
	int32 SuppressedBy = INDEX_NONE;

	/** Quantization/FadeTime of the request that last changed this layer. */
	UPROPERTY(BlueprintReadOnly, Category = "Music")
	EAdaptiveMusicQuantization Quantization = EAdaptiveMusicQuantization::Immediate;

	/** Crossfade time (seconds) of the request that last changed this layer. */
	UPROPERTY(BlueprintReadOnly, Category = "Music")
	float FadeTime = 0.5f;
};

/** Evaluated state of a whole song (runtime only). */
USTRUCT(BlueprintType)
struct FAdaptiveMusicMixState
{
	GENERATED_BODY()

	/** Same order as the song's Layers. */
	UPROPERTY(BlueprintReadOnly, Category = "Music")
	TArray<FAdaptiveMusicLayerMixState> Layers;

	/** Section to jump to, if any (the newest Go To Section of an entry that applies). */
	UPROPERTY(BlueprintReadOnly, Category = "Music")
	FGameplayTag PendingSection;

	/** Quantization of the PendingSection jump. */
	UPROPERTY(BlueprintReadOnly, Category = "Music")
	EAdaptiveMusicQuantization PendingSectionQuantization = EAdaptiveMusicQuantization::Immediate;
};
