// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#pragma once

#include "AdaptiveMusicTypes.h"
#include "AttributeSet.h"
#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"

#include "AdaptiveMusicComponent.generated.h"

class APlayerController;
class APlayerState;
class UAbilitySystemComponent;
class UAdaptiveMusicSongDefinition;
class UWorld;

/** When a Music component entry applies. */
UENUM(BlueprintType)
enum class EAdaptiveMusicWhen : uint8
{
	/** Always (as long as the component has someone to play for). A room's ambience, a layer an item always adds. The level's song belongs in its Adaptive Music Level Settings instead. */
	Always,
	/**
	 * While the owner has any of the entry's Tags. The tags are read from the owner's ability system (also a pawn's
	 * player state, or a player controller's pawn and player state) and from Add Music Tag on this component.
	 */
	OwnerHasTags,
	/** Between Activate Music and Deactivate Music on this component (a weapon that is equipped, a scripted event). */
	Manual
};

/** Compares one gameplay attribute of the owner, optionally as a fraction of another (Health of MaxHealth). */
USTRUCT(BlueprintType)
struct ADAPTIVEMUSIC_API FAdaptiveMusicAttributeCheck
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music")
	FGameplayAttribute Attribute;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music")
	EAdaptiveMusicCompare Compare = EAdaptiveMusicCompare::Less;

	/** The value to compare with (a fraction such as 0.3 when Of is set). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music")
	float Value = 0.3f;

	/** Optional: compare Attribute / Of instead (for example Health of MaxHealth: below 30 % health). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music")
	FGameplayAttribute Of;
};

/** Plays one variant of a layer instead of its default (for example the Guitar layer's PalmMuted riff). */
USTRUCT(BlueprintType)
struct ADAPTIVEMUSIC_API FAdaptiveMusicVariantChoice
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music", meta = (Categories = "Music.Layer"))
	FGameplayTag Layer;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music", meta = (Categories = "Music.Variant"))
	FGameplayTag Variant;
};

/** A change to the sound of the music while an entry applies: muffle and/or volume. */
USTRUCT(BlueprintType)
struct ADAPTIVEMUSIC_API FAdaptiveMusicEffect
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music", meta = (InlineEditConditionToggle))
	bool bMuffle = false;

	/** Low-pass cutoff: lower = more muffled (1000 sounds like through a wall). When several effects muffle, the lowest wins. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music", meta = (EditCondition = "bMuffle", ClampMin = "20.0", ClampMax = "20000.0", Units = "Hz"))
	float MuffleCutoffHz = 1000.0f;

	/** Volume change (added up across active effects). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music", meta = (Units = "dB"))
	float GainDb = 0.0f;

	/** Layers the effect applies to. Empty = every layer. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music", meta = (Categories = "Music.Layer"))
	FGameplayTagContainer OnlyLayers;

	bool IsEmpty() const { return !bMuffle && FMath::IsNearlyZero(GainDb); }
};

/**
 * One "when -> ask" line of a Music component. Every entry that applies adds its request (they don't exclude each
 * other; use Blocked By Tags for "Hunting but not Enraged").
 */
USTRUCT(BlueprintType)
struct ADAPTIVEMUSIC_API FAdaptiveMusicEntry
{
	GENERATED_BODY()

	/** Shown in the music HUD and log ("... because Player has Player.Weapon.Pistol (Armed)"). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Entry")
	FName Name;

	// ---- When ----

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "When")
	EAdaptiveMusicWhen When = EAdaptiveMusicWhen::Always;

	/** Owner Has Tags: applies while the owner has any of these (a parent tag such as Player.Weapon matches its children). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "When", meta = (EditCondition = "When == EAdaptiveMusicWhen::OwnerHasTags", EditConditionHides))
	FGameplayTagContainer Tags;

	/** Never applies while the owner has any of these (any When). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "When")
	FGameplayTagContainer BlockedByTags;

	/** Also required: every check holds (read from the owner's ability system). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "When")
	TArray<FAdaptiveMusicAttributeCheck> AttributeChecks;

	/** Only in these levels. Empty = every level. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "When")
	TArray<TSoftObjectPtr<UWorld>> OnlyInLevels;

	/**
	 * Keeps applying this long after the condition stops (so an enemy losing sight of you for a moment doesn't flip
	 * the music back and forth). 0 = stops at once.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "When", meta = (ClampMin = "0.0", Units = "s"))
	float HoldFor = 0.0f;

	// ---- Ask ----

	/** Song to ask for (optional). The highest-priority song asked for plays; when that request ends, the next one plays again. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ask")
	TObjectPtr<UAdaptiveMusicSongDefinition> Song = nullptr;

	/** What kind of music the song is; its priority comes from Project Settings > Adaptive Music > Music States. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ask", meta = (Categories = "Music.State"))
	FGameplayTag State;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ask", AdvancedDisplay, meta = (InlineEditConditionToggle))
	bool bOverridePriority = false;

	/** Priority used instead of the Music State's. Higher wins. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ask", AdvancedDisplay, meta = (EditCondition = "bOverridePriority"))
	int32 Priority = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ask", AdvancedDisplay, meta = (InlineEditConditionToggle))
	bool bOverrideTransition = false;

	/** How to switch to this song. Default: the song's own Transition In. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ask", AdvancedDisplay, meta = (EditCondition = "bOverrideTransition"))
	FAdaptiveMusicTransition Transition;

	/** Layers to turn on in whatever song plays. Layers the song doesn't have are ignored. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ask", meta = (Categories = "Music.Layer"))
	FGameplayTagContainer Layers;

	/** Layers to turn off (also ones that are on by default). Off wins over any entry that turns the layer on. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ask", meta = (Categories = "Music.Layer"))
	FGameplayTagContainer LayersOff;

	/**
	 * Variants to play instead of the layers' defaults (crossfaded on the beat; every variant keeps running, so it's
	 * in time). Doesn't turn the layer on. When entries disagree, the higher priority wins, then the most recent.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ask")
	TArray<FAdaptiveMusicVariantChoice> Variants;

	/**
	 * Section to jump to when the entry starts applying (or when a song with that section starts while it applies),
	 * at the entry's Quantization. Once per start; a looping section then holds by itself. Ignored by songs without it.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ask", meta = (Categories = "Music.Section"))
	FGameplayTag GoToSection;

	/** Muffle and/or volume change. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ask")
	FAdaptiveMusicEffect Effect;

	/** Layers, Layers Off, Variants, Go To Section and Effect only apply while one of these songs plays. Empty = any song. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ask")
	TArray<TObjectPtr<UAdaptiveMusicSongDefinition>> OnlyInSongs;

	/** When the layer, variant, section and effect changes take effect (on the song's beat, bar...). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ask")
	EAdaptiveMusicQuantization Quantization = EAdaptiveMusicQuantization::Beat;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ask", meta = (ClampMin = "0.0", Units = "s"))
	float FadeTime = 0.5f;

	/** True if Song may affect a song: OnlyInSongs is empty or contains it. */
	bool AppliesInSong(const UAdaptiveMusicSongDefinition* InSong) const;
};

/** A counted tag pushed with Add Music Tag (replicated). */
USTRUCT()
struct FAdaptiveMusicPushedTag
{
	GENERATED_BODY()

	UPROPERTY()
	FGameplayTag Tag;

	UPROPERTY()
	int32 Count = 0;
};

/**
 * The way anything in the game talks to the music (the level's own song is set in UAdaptiveMusicLevelSettings). Add it to
 * any actor: the player controller or pawn (weapon layers, hurt muffle), an enemy, a weapon, a room.
 *
 * Who it's for: the players it is interacting with.
 *  - A player's own things are for that player automatically: the player controller, the pawn, the player state, and
 *    anything whose owner chain leads to them (a picked-up weapon).
 *  - Anything else is for the players added with Add Music Target (an enemy when it engages a player, a hallway's box on
 *    overlap). Targets replicate, so in multiplayer each client knows which enemies are after its player.
 *  - With nobody to play for, the component does nothing.
 *
 * What it asks for: a list of Entries (when -> ask). Every entry that applies asks for its song, layers and effect.
 *
 * Multiplayer: a player's own things are evaluated on that player's machine. Everything else is evaluated on the server
 * (where its tags and attributes are reliable) and only the result replicates.
 */
UCLASS(Blueprintable, ClassGroup = (Music), meta = (BlueprintSpawnableComponent))
class ADAPTIVEMUSIC_API UAdaptiveMusicComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAdaptiveMusicComponent(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	//~UActorComponent interface
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	//~End of UActorComponent interface

	/** What this component asks for, and when. At most 32 entries. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Music", meta = (TitleProperty = "Name"))
	TArray<FAdaptiveMusicEntry> Entries;

	/** How often the owner's tags and attributes are checked. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Music", AdvancedDisplay, meta = (ClampMin = "0.0", Units = "s"))
	float CheckInterval = 0.1f;

	// ---- Targets: who it's for ----

	/** Plays for this player too (a pawn, controller or player state). Call it on the server, or locally for local-only things. */
	UFUNCTION(BlueprintCallable, Category = "Music")
	void AddMusicTarget(AActor* Player);

	UFUNCTION(BlueprintCallable, Category = "Music")
	void RemoveMusicTarget(AActor* Player);

	UFUNCTION(BlueprintCallable, Category = "Music")
	void ClearMusicTargets();

	/** Players added with Add Music Target. */
	UFUNCTION(BlueprintPure, Category = "Music")
	TArray<APlayerState*> GetMusicTargets() const;

	/** The player whose own thing this is (owner chain), or null. */
	UFUNCTION(BlueprintPure, Category = "Music")
	APlayerState* GetOwningPlayer() const;

	/** True if this component plays for the given player controller (its own thing, or a target). */
	bool IsForPlayer(const APlayerController* PlayerController) const;

	// ---- Tags without GAS ----

	/** Adds a tag the entries read as an owner tag (counted: every Add needs a Remove). Replicates. */
	UFUNCTION(BlueprintCallable, Category = "Music")
	void AddMusicTag(FGameplayTag Tag);

	UFUNCTION(BlueprintCallable, Category = "Music")
	void RemoveMusicTag(FGameplayTag Tag);

	/** Every tag the entries read: the owner's (ability system, player state, pawn) plus the ones added with Add Music Tag. */
	UFUNCTION(BlueprintPure, Category = "Music")
	FGameplayTagContainer GetOwnerTags() const;

	/** Tags of an actor as the music reads them: its own and its components' (ability systems), plus a pawn's player state, or a controller's pawn and player state. */
	static FGameplayTagContainer GatherActorTags(const AActor* Actor);

	// ---- Manual entries ----

	/** Turns on the Manual entries. Call it on the server (or for a player's own thing, on that player's machine); it replicates. */
	UFUNCTION(BlueprintCallable, Category = "Music")
	void ActivateMusic();

	UFUNCTION(BlueprintCallable, Category = "Music")
	void DeactivateMusic();

	UFUNCTION(BlueprintCallable, Category = "Music")
	void SetMusicActive(bool bActive);

	// ---- Results ----

	/** True if the entry applies now. */
	UFUNCTION(BlueprintPure, Category = "Music")
	bool IsEntryActive(int32 EntryIndex) const;

	/** Names of the entries that apply now. */
	UFUNCTION(BlueprintPure, Category = "Music")
	TArray<FName> GetActiveEntryNames() const;

	/** True if any entry applies. */
	UFUNCTION(BlueprintPure, Category = "Music")
	bool HasActiveEntries() const;

	/** Music time the entry last started applying (tie break between equal priorities: most recent wins). */
	double GetEntryActiveSince(int32 EntryIndex) const;

	/** Priority of an entry's song request (Music State table, or its override). */
	int32 GetEntryPriority(int32 EntryIndex) const;

	/** Transition to use when switching to an entry's song. */
	FAdaptiveMusicTransition GetEntryTransition(int32 EntryIndex) const;

	/** The owner tags that made an entry apply (for the music log). */
	FGameplayTagContainer GetEntryMatchedTags(int32 EntryIndex) const;

	/** Re-checks the entries now (normally done every Check Interval). */
	UFUNCTION(BlueprintCallable, Category = "Music")
	void RefreshMusic();

private:
	UFUNCTION()
	void OnRep_Targets();

	UFUNCTION()
	void OnRep_PushedTags();

	UFUNCTION()
	void OnRep_ManualActive();

	UFUNCTION()
	void OnRep_ActiveEntryBits();

	/** True if the entries are evaluated on this machine (see the class comment). */
	bool ShouldEvaluateHere() const;
	bool EvaluateEntry(const FAdaptiveMusicEntry& Entry, const FGameplayTagContainer& OwnerTags) const;
	/** Bit i = entry i's condition holds now (evaluated here). */
	int32 ComputeEntryBits() const;
	/** Keeps entries with Hold For on for that long after their condition stopped. */
	int32 ApplyHold(int32 RawBits);
	UAbilitySystemComponent* FindAbilitySystem() const;
	void SetActiveEntryBits(int32 NewBits);
	void NotifyChanged();

	/** Players this component plays for (besides its owning player). */
	UPROPERTY(ReplicatedUsing = OnRep_Targets)
	TArray<TObjectPtr<APlayerState>> Targets;

	UPROPERTY(ReplicatedUsing = OnRep_PushedTags)
	TArray<FAdaptiveMusicPushedTag> PushedTags;

	UPROPERTY(ReplicatedUsing = OnRep_ManualActive)
	bool bManualActive = false;

	/** Bit i = entry i applies. Written where the entries are evaluated; replicated for server-evaluated components. */
	UPROPERTY(ReplicatedUsing = OnRep_ActiveEntryBits)
	int32 ActiveEntryBits = 0;

	/** Bits seen last (to stamp EntryActiveSince). */
	int32 SeenEntryBits = 0;
	TArray<double> EntryActiveSince;
	/** World time each entry's condition last held (for Hold For). */
	TArray<double> EntryLastHeld;

	bool bRegistered = false;
};
