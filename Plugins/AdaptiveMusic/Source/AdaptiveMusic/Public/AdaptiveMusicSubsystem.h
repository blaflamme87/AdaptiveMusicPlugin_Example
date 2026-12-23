// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#pragma once

#include "AdaptiveMusicPlayer.h"
#include "AdaptiveMusicTypes.h"
#include "GameplayTagContainer.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Tickable.h"

#include "AdaptiveMusicSubsystem.generated.h"

class AActor;
class APlayerController;
class APlayerState;
class UAdaptiveMusicComponent;
class UAdaptiveMusicLevelSettings;
class UAdaptiveMusicSongDefinition;
class USoundBase;
class UAudioComponent;
class UUserWidget;
struct FAdaptiveMusicStinger;
class USoundClass;

ADAPTIVEMUSIC_API DECLARE_LOG_CATEGORY_EXTERN(LogAdaptiveMusic, Log, All);

/** What the subsystem decided the music should be right now. */
USTRUCT(BlueprintType)
struct FAdaptiveMusicDesiredSong
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Music")
	TObjectPtr<UAdaptiveMusicSongDefinition> Song = nullptr;

	/** Transition to use when switching to Song (includes how to start it). */
	UPROPERTY(BlueprintReadOnly, Category = "Music")
	FAdaptiveMusicTransition Transition;

	UPROPERTY(BlueprintReadOnly, Category = "Music")
	int32 Priority = 0;

	/** Why this song won (debug). */
	UPROPERTY(BlueprintReadOnly, Category = "Music")
	FString Reason;
};

/** One layer of the wanted song, as the music status reports it. */
USTRUCT(BlueprintType)
struct FAdaptiveMusicLayerStatus
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Music")
	FGameplayTag LayerTag;

	/** Short name (the tag's last part, e.g. Guitar). */
	UPROPERTY(BlueprintReadOnly, Category = "Music")
	FString Name;

	UPROPERTY(BlueprintReadOnly, Category = "Music")
	bool bOn = false;

	/** A change to this layer is waiting for its quantization point (beat, bar...). */
	UPROPERTY(BlueprintReadOnly, Category = "Music")
	bool bPending = false;

	/** Low-pass cutoff (20000 = open, lower = muffled). */
	UPROPERTY(BlueprintReadOnly, Category = "Music")
	float CutoffHz = 20000.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Music")
	float GainDb = 0.0f;

	/** Why it is on: the Music component entries asking for it (or "it is on by default"). */
	UPROPERTY(BlueprintReadOnly, Category = "Music")
	FString Cause;
};

/** One Music component playing for the local player with entries that apply, as the music status reports it. */
USTRUCT(BlueprintType)
struct FAdaptiveMusicRequestStatus
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Music")
	TObjectPtr<UAdaptiveMusicComponent> Component = nullptr;

	/** The owner's display name (actor label). */
	UPROPERTY(BlueprintReadOnly, Category = "Music")
	FString Owner;

	/** Names of its entries that apply now. */
	UPROPERTY(BlueprintReadOnly, Category = "Music")
	TArray<FName> Entries;

	UPROPERTY(BlueprintReadOnly, Category = "Music")
	FGameplayTag State;

	/** Song it asks for (null = layers only). */
	UPROPERTY(BlueprintReadOnly, Category = "Music")
	TObjectPtr<UAdaptiveMusicSongDefinition> Song = nullptr;

	UPROPERTY(BlueprintReadOnly, Category = "Music")
	int32 Priority = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Music")
	FGameplayTagContainer Layers;

	/** Its song is the one that wins. */
	UPROPERTY(BlueprintReadOnly, Category = "Music")
	bool bWins = false;
};

/** Everything about the music right now: what plays and why, layers, requests, player tags. */
USTRUCT(BlueprintType)
struct FAdaptiveMusicStatus
{
	GENERATED_BODY()

	/** Song playing now (may differ from the wanted one while a switch waits for its beat or a stinger). */
	UPROPERTY(BlueprintReadOnly, Category = "Music")
	TObjectPtr<UAdaptiveMusicSongDefinition> PlayingSong = nullptr;

	UPROPERTY(BlueprintReadOnly, Category = "Music")
	TObjectPtr<UAdaptiveMusicSongDefinition> WantedSong = nullptr;

	/** Who asked for the wanted song. */
	UPROPERTY(BlueprintReadOnly, Category = "Music")
	FString Reason;

	UPROPERTY(BlueprintReadOnly, Category = "Music")
	int32 Priority = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Music")
	FGameplayTag Section;

	/** Bar of the playing song (0 = not running yet). */
	UPROPERTY(BlueprintReadOnly, Category = "Music")
	int32 Bar = 0;

	/** Song about to start (waiting for a stinger or a quantization point), or null. */
	UPROPERTY(BlueprintReadOnly, Category = "Music")
	TObjectPtr<UAdaptiveMusicSongDefinition> NextSong = nullptr;

	/** When the next song starts, e.g. "after its stinger (2.6 s)" or "on the next Bar". */
	UPROPERTY(BlueprintReadOnly, Category = "Music")
	FString NextSongWhen;

	/** Layers of the wanted song, in song order. */
	UPROPERTY(BlueprintReadOnly, Category = "Music")
	TArray<FAdaptiveMusicLayerStatus> Layers;

	/** Active Music components, strongest song request first. */
	UPROPERTY(BlueprintReadOnly, Category = "Music")
	TArray<FAdaptiveMusicRequestStatus> Requests;

	UPROPERTY(BlueprintReadOnly, Category = "Music")
	int32 NumIdleComponents = 0;

	/** The local player's tags (ability system, player state, controller), as Music components read them. */
	UPROPERTY(BlueprintReadOnly, Category = "Music")
	FGameplayTagContainer PlayerTags;

	/** Music time (seconds) of this snapshot. */
	UPROPERTY(BlueprintReadOnly, Category = "Music")
	double MusicTime = 0.0;
};

/** Playback facts the playback layer (Step 6) hands back so the debug display can show them. */
struct FAdaptiveMusicPlaybackDebugInfo
{
	TObjectPtr<UAdaptiveMusicSongDefinition> CurrentSong = nullptr;
	FGameplayTag CurrentSection;
	int32 Bar = 0;
	float Beat = 0.0f;

	/** Per layer (song order): a change to this layer is waiting for its quantization point. */
	TArray<bool> LayerPending;
};

DECLARE_MULTICAST_DELEGATE_OneParam(FAdaptiveMusicDesiredSongChanged, const FAdaptiveMusicDesiredSong& /*NewDesired*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FAdaptiveMusicMixChanged, const FAdaptiveMusicMixState& /*NewMix*/);

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FAdaptiveMusicSongChanged, UAdaptiveMusicSongDefinition*, OldSong, UAdaptiveMusicSongDefinition*, NewSong);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FAdaptiveMusicEventSignature, const FAdaptiveMusicEvent&, Event);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FAdaptiveMusicStatusSignature, const FAdaptiveMusicStatus&, Status);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FAdaptiveMusicSectionChanged, UAdaptiveMusicSongDefinition*, Song, FGameplayTag, OldSection, FGameplayTag, NewSection);

/** Where a song was when it stopped (for EAdaptiveMusicStartMode::Resume). */
struct FAdaptiveMusicRememberedPosition
{
	int32 Bar = 1;
	double StopTime = 0.0;
};

/**
 * Client-side adaptive music brain. Every Music component (UAdaptiveMusicComponent) playing for the local player asks
 * for songs, layers and effects through its entries: the highest-priority song plays, every asked-for layer is on, the
 * effects muffle and change the volume. It plays the chosen song through one MetaSound per song (see
 * AdaptiveMusicSubsystem_Playback.cpp).
 * Inactive on dedicated servers (checked with the world's NetMode, since PIE dedicated servers run in-process).
 *
 * A game instance subsystem, so it lives for the whole game session: the playing song (audio and music clock) survives
 * level changes, and remembered song positions persist. Its clock (GetMusicTime) is its own and doesn't reset per level.
 */
UCLASS()
class ADAPTIVEMUSIC_API UAdaptiveMusicSubsystem : public UGameInstanceSubsystem, public FTickableGameObject
{
	GENERATED_BODY()

public:
	UAdaptiveMusicSubsystem();

	/** Returns the music subsystem of the context object's game instance (nullptr outside game worlds). */
	UFUNCTION(BlueprintPure, Category = "Music", meta = (WorldContext = "WorldContextObject", DisplayName = "Get Adaptive Music Subsystem"))
	static UAdaptiveMusicSubsystem* Get(const UObject* WorldContextObject);

	//~USubsystem interface
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	//~End of USubsystem interface

	//~UObject interface
	/** The game instance's current world (changes on level travel). */
	virtual UWorld* GetWorld() const override;
	//~End of UObject interface

	//~FTickableGameObject interface
	virtual void Tick(float DeltaTime) override;
	virtual bool IsTickable() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }
	virtual UWorld* GetTickableGameObjectWorld() const override { return GetWorld(); }
	virtual TStatId GetStatId() const override;
	//~End of FTickableGameObject interface

	/** Seconds the music system has been running (its own clock: survives level changes, keeps running while paused). */
	double GetMusicTime() const { return MusicTime; }

	// ---- Music components (called by UAdaptiveMusicComponent) ----
	void RegisterMusicComponent(UAdaptiveMusicComponent* Component);
	void UnregisterMusicComponent(UAdaptiveMusicComponent* Component);

	/** A Music component changed (targets, tags, entries): re-checked on the next tick. */
	void MarkContextDirty() { bStatusDirty = true; }

	// ---- Results ----
	UFUNCTION(BlueprintPure, Category = "Music")
	const FAdaptiveMusicDesiredSong& GetDesiredSong() const { return DesiredSong; }

	const FAdaptiveMusicMixState& GetMixState() const { return MixState; }

	/** The level music settings in use (see UAdaptiveMusicLevelSettings for where they come from), or null. */
	UFUNCTION(BlueprintPure, Category = "Music")
	UAdaptiveMusicLevelSettings* GetLevelMusic() const;

	/** The local player's tags, as Music components read them (updated every tick). */
	const FGameplayTagContainer& GetLocalPlayerTags() const { return LocalPlayerTags; }

	/** Fired when the desired song changes (the song itself, not just its transition). */
	FAdaptiveMusicDesiredSongChanged OnDesiredSongChanged;

	/** Fired when any layer value, suppression or the pending section of the desired song's mix changes. */
	FAdaptiveMusicMixChanged OnMixChanged;

	/** Fired when the song that is playing changes (Old or New may be null). */
	UPROPERTY(BlueprintAssignable, Category = "Music")
	FAdaptiveMusicSongChanged OnSongChanged;

	/** Fired when the playing song enters another section. */
	UPROPERTY(BlueprintAssignable, Category = "Music")
	FAdaptiveMusicSectionChanged OnSectionChanged;

	/** Song that is playing now (not necessarily the desired one while a transition waits for its boundary). */
	UFUNCTION(BlueprintPure, Category = "Music")
	UAdaptiveMusicSongDefinition* GetCurrentSong() const { return CurrentPlayer.Song; }

	/** Playback layer reports what it is doing, for AdaptiveMusic.Debug. */
	void SetPlaybackDebugInfo(const FAdaptiveMusicPlaybackDebugInfo& Info) { PlaybackDebug = Info; }

	/** Human readable state, one line per entry (used by the on-screen debug and AdaptiveMusic.Dump). */
	void BuildDebugLines(TArray<FString>& OutLines) const;

	/** Fired for every line of the music log (song changes, stingers, layers on/off, effects, tags, Music component entries). */
	UPROPERTY(BlueprintAssignable, Category = "Music")
	FAdaptiveMusicEventSignature OnMusicEvent;

	/**
	 * Fired (at most once per tick) whenever anything in the music status changes: the playing or wanted song, the next
	 * switch, the bar or section, a layer (on/off, muffle, volume, waiting for its beat), a Music component, the local
	 * player's tags. Carries the full snapshot, so listeners never need to poll.
	 */
	UPROPERTY(BlueprintAssignable, Category = "Music")
	FAdaptiveMusicStatusSignature OnMusicStatusChanged;

	/** The music status right now (same snapshot OnMusicStatusChanged sends). */
	UFUNCTION(BlueprintPure, Category = "Music")
	FAdaptiveMusicStatus GetMusicStatus() const;

	/** The latest music log lines, oldest first. */
	UFUNCTION(BlueprintPure, Category = "Music")
	TArray<FAdaptiveMusicEvent> GetRecentMusicEvents() const { return RecentEvents; }

	/** Adds a line to the music log (also logged to LogAdaptiveMusic). */
	void AddMusicEvent(EAdaptiveMusicEventKind Kind, const FString& Text);

	/** Short display names: a song without its SONG_ prefix, an actor's label ("Player" for the local player's own things), a tag's last part. */
	static FString DisplayName(const UObject* Object);
	static FString LayerName(const FGameplayTag& LayerTag);


private:
	/** The game instance moved to another world (level travel): re-evaluate activity. */
	void HandleWorldChanged(UWorld* NewWorld);

	/** The local player's controller (first local player), or null. */
	APlayerController* GetLocalPlayerController() const;
	/** Refreshes LocalPlayerTags. */
	void RefreshLocalPlayer();
	void SelectSong(double Now);
	void UpdateMix(double Now);
	void DrawDebug() const;

	/** Logs the causes that changed since last tick (player tags some entry reads, Music component entries). Runs before SelectSong. */
	void TrackCauses();
	/** Logs what the music did since last tick (layers on/off, muffle, volume). Runs after UpdateMix. */
	void TrackChanges();
	/** True if some Music component entry reads this tag (Tags or Blocked By Tags). */
	bool IsTagReadByEntries(const FGameplayTag& Tag) const;
	/** Shows or hides the music HUD widget (Project Settings > Adaptive Music > Show Music HUD, or AdaptiveMusic.HUD). */
	void UpdateHUD(UWorld* World);

	/** One Music component entry that asks for something. */
	struct FAsker
	{
		TWeakObjectPtr<const UAdaptiveMusicComponent> Component;
		int32 EntryIndex = INDEX_NONE;
	};
	/**
	 * Why an entry applies, e.g. "Player has Player.Weapon.Pistol (Armed)" or "FireSpider_1 has Enemy.Hunting (Hunting)".
	 * bEnded gives the wording for when it stops ("... lost ...").
	 */
	FString DescribeEntryCause(const UAdaptiveMusicComponent& Component, int32 EntryIndex, bool bEnded = false) const;
	/** The causes of a layer of the desired song (its askers), joined with "and"; "it is on by default" for a default layer. */
	FString DescribeLayerCause(int32 LayerIndex, bool bEnded = false) const;
	/** The causes of several askers, joined with "and". */
	FString DescribeAskers(const TArray<FAsker>& Askers, bool bEnded = false) const;
	/** Name of the stem a layer plays now (its current variant's wave), else the layer tag's last part. */
	FString StemName(int32 LayerIndex) const;
	/** Name of a variant's stem (its wave), else the variant tag. */
	FString VariantStemName(int32 LayerIndex, int32 VariantIndex) const;

	// ---- Playback (AdaptiveMusicSubsystem_Playback.cpp) ----
	/** Boundaries the music clock crossed since the previous tick. */
	struct FBoundaries
	{
		bool bClockRunning = false;
		bool bBeat = false;
		bool bBar = false;
		bool bPhrase = false;
		bool bSectionEnd = false;

		/** True when a change with this quantization may take effect now. */
		bool IsDue(EAdaptiveMusicQuantization Quantization) const;
	};

	void TickPlayback(double Now);
	void UpdateSongSwitch(double Now, const FBoundaries& CurrentBoundaries);
	bool StartSong(UAdaptiveMusicSongDefinition* Song, const FAdaptiveMusicStartOptions& Options, float FadeInTime, double Now);
	int32 ResolveStartBar(const UAdaptiveMusicSongDefinition& Song, const FAdaptiveMusicStartOptions& Options, double Now, bool bAllowResume) const;
	void RememberPosition(const FAdaptiveMusicPlayer& Player, double Now);
	void DestroyPlayer(FAdaptiveMusicPlayer& Player);
	void StopAllPlayback(double Now);
	/** Makes Previous the fading-out Outgoing player (destroying any older one). */
	void DemoteToOutgoing(const FAdaptiveMusicPlayer& Previous, float FadeOutTime, double Now);

	/** Runs a switch that waits for stingers: plays the start stinger on time, then starts the song. */
	void UpdateDelayedStart(double Now);
	/** Plays a stinger one-shot on the music sound class (persists across level changes). */
	/** Why is logged as "<sound> played because <Why>". */
	void PlayStinger(const FAdaptiveMusicStinger& Stinger, const FString& Why);
	void PlayMusicOneShot(USoundBase* Sound, float VolumeDb, const FString& Why);

	FBoundaries UpdateClock(FAdaptiveMusicPlayer& Player);
	void UpdateStartSequence(FAdaptiveMusicPlayer& Player, double Now);
	void UpdateSections(FAdaptiveMusicPlayer& Player, const FBoundaries& Boundaries, double Now);
	void ApplyRegionForSection(FAdaptiveMusicPlayer& Player, const FAdaptiveMusicSection* Section);
	void ApplyMix(FAdaptiveMusicPlayer& Player, const FAdaptiveMusicMixState& Target, const FBoundaries& Boundaries);
	void SendMix(FAdaptiveMusicPlayer& Player, float FadeTime);
	void PublishPlaybackDebug();
	USoundClass* GetMusicSoundClass();

	static bool MixEquals(const FAdaptiveMusicMixState& A, const FAdaptiveMusicMixState& B);

	UPROPERTY(Transient)
	FAdaptiveMusicDesiredSong DesiredSong;

	UPROPERTY(Transient)
	FAdaptiveMusicMixState MixState;

	/** Song MixState was built for (a layer nobody asks for any more keeps the timing of whoever asked last). */
	TWeakObjectPtr<const UAdaptiveMusicSongDefinition> MixSong;

	/** Playback: at most two players. */
	UPROPERTY(Transient)
	FAdaptiveMusicPlayer CurrentPlayer;

	UPROPERTY(Transient)
	FAdaptiveMusicPlayer OutgoingPlayer;

	UPROPERTY(Transient)
	TObjectPtr<USoundClass> MusicSoundClass = nullptr;

	/** A song switch waiting for its quantization boundary on the current song's clock. */
	struct FPendingSwitch
	{
		TWeakObjectPtr<UAdaptiveMusicSongDefinition> Song;
		FAdaptiveMusicTransition Transition;
	};
	FPendingSwitch PendingSwitch;

	/** A song switch already under way, waiting for the old song's finish stinger and/or the new song's start stinger. */
	struct FDelayedStart
	{
		TWeakObjectPtr<UAdaptiveMusicSongDefinition> Song;
		TWeakObjectPtr<UAdaptiveMusicSongDefinition> OldSong;
		FAdaptiveMusicTransition Transition;
		double StartTime = 0.0;
		double StartStingerTime = 0.0;
		bool bStartStingerPlayed = true;
		bool bActive = false;
	};
	FDelayedStart DelayedStart;

	/** Priority the playing song is requested at (kept up to date while it plays). A finish stinger only plays when the
	 *  music moves to something of lower priority (or to silence). */
	int32 PlayingPriority = 0;

	/** Music log. */
	TArray<FAdaptiveMusicEvent> RecentEvents;

	/** Last state seen by TrackChanges. */
	TWeakObjectPtr<const UAdaptiveMusicSongDefinition> TrackedMixSong;
	TArray<bool> TrackedLayerOn;
	TArray<FString> TrackedLayerCause;
	/** Who asks for each layer of the desired song, and for the effects (rebuilt by UpdateMix). */
	TArray<TArray<FAsker>> LayerAskers;
	TArray<FAsker> EffectAskers;
	/** Who turns each layer off (Layers Off), and whose variant each layer plays (Component null = the default). */
	TArray<TArray<FAsker>> LayerOffAskers;
	TArray<FAsker> VariantAskers;
	/** Section jumps asked for by entries (Go To Section): one per entry and song, kept while the entry applies. */
	struct FJumpRequest
	{
		TWeakObjectPtr<const UAdaptiveMusicComponent> Component;
		int32 EntryIndex = INDEX_NONE;
		TWeakObjectPtr<const UAdaptiveMusicSongDefinition> Song;
		FGameplayTag Section;
		EAdaptiveMusicQuantization Quantization = EAdaptiveMusicQuantization::Bar;
		double Time = 0.0;
	};
	TArray<FJumpRequest> JumpRequests;
	TArray<int32> TrackedLayerVariant;
	TArray<FString> TrackedVariantEndCause;
	TArray<FString> TrackedLayerOffEndCause;
	/** The same causes, worded for when they go away (used for the "removed because" line). */
	TArray<FString> TrackedLayerEndCause;
	float TrackedCutoffHz = 20000.0f;
	float TrackedGainDb = 0.0f;
	FGameplayTagContainer TrackedPlayerTags;
	FString TrackedEffectCause;
	bool bTrackedPlayerTags = false;
	TMap<TWeakObjectPtr<UAdaptiveMusicComponent>, FString> TrackedComponents;

	TWeakObjectPtr<UUserWidget> HUDWidget;

	/** Something in the music status changed this tick: OnMusicStatusChanged fires at the end of the tick. */
	bool bStatusDirty = true;
	TWeakObjectPtr<const UAdaptiveMusicSongDefinition> TrackedNextSong;
	/** Sends OnMusicStatusChanged if the status changed (also notices next-switch changes). */
	void BroadcastStatusIfChanged();

	/** Stingers that are playing (stopped when all music stops). */
	TArray<TWeakObjectPtr<UAudioComponent>> ActiveStingers;

	TMap<TWeakObjectPtr<const UAdaptiveMusicSongDefinition>, FAdaptiveMusicRememberedPosition> RememberedPositions;

	/** Throttle for a song that failed to start (missing MetaSound). */
	TWeakObjectPtr<UAdaptiveMusicSongDefinition> FailedSong;
	double FailedSongRetryTime = 0.0;
	bool bWarnedMusicSoundClass = false;

	bool bActive = false;

	/** The music system's own clock (accumulated tick time). */
	double MusicTime = 0.0;

	/** World seen on the last tick (to notice level travel). */
	TWeakObjectPtr<UWorld> TrackedWorld;

	/** Music time of the last level change (the playing song is held for LevelChangeGraceSeconds after it). */
	double WorldChangedTime = -1.0e18;

	/** The level music settings in use, and where they came from (re-checked every tick; logged when they change). */
	TWeakObjectPtr<UAdaptiveMusicLevelSettings> LevelMusic;
	FString LevelMusicSource;
	/** Updates LevelMusic for the current world. */
	void RefreshLevelMusic();

	/** Registered Music components (any actor). */
	TArray<TWeakObjectPtr<UAdaptiveMusicComponent>> MusicComponents;

	/** The local player's tags (see GetLocalPlayerTags). */
	FGameplayTagContainer LocalPlayerTags;

	FAdaptiveMusicPlaybackDebugInfo PlaybackDebug;
};
