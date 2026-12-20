// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#pragma once

#include "AdaptiveMusicPlayer.h"
#include "AdaptiveMusicRuleEvaluator.h"
#include "AdaptiveMusicTypes.h"
#include "GameplayTagContainer.h"
#include "Subsystems/WorldSubsystem.h"

#include "AdaptiveMusicSubsystem.generated.h"

class AActor;
class APlayerController;
class APlayerState;
class UAdaptiveMusicContextSource;
class UAdaptiveMusicDirectorConfig;
class UAdaptiveMusicFocusComponent;
class UAdaptiveMusicPlayerComponent;
class UAdaptiveMusicSongDefinition;
class USoundBase;
class USoundClass;

ADAPTIVEMUSIC_API DECLARE_LOG_CATEGORY_EXTERN(LogAdaptiveMusic, Log, All);

/** A song override pushed from gameplay (e.g. a cutscene or a scripted event). */
USTRUCT()
struct FAdaptiveMusicSongOverride
{
	GENERATED_BODY()

	UPROPERTY()
	int32 Handle = INDEX_NONE;

	UPROPERTY()
	TObjectPtr<UAdaptiveMusicSongDefinition> Song = nullptr;

	UPROPERTY()
	int32 Priority = 0;

	UPROPERTY()
	FAdaptiveMusicTransition Transition;

	/** World time the override was pushed (tie break: most recent wins). */
	double PushTime = 0.0;
};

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
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FAdaptiveMusicSectionChanged, UAdaptiveMusicSongDefinition*, Song, FGameplayTag, OldSection, FGameplayTag, NewSection);

/** Where a song was when it stopped (for EAdaptiveMusicStartMode::Resume). */
struct FAdaptiveMusicRememberedPosition
{
	int32 Bar = 1;
	double StopTime = 0.0;
};

/**
 * Client-side adaptive music brain: builds the music context (player and focus sides), picks the desired
 * song and evaluates the layer rules. It plays the chosen song through one MetaSound per song (see AdaptiveMusicSubsystem_Playback.cpp).
 * Inactive on dedicated servers (checked with the world's NetMode, since PIE dedicated servers run in-process).
 */
UCLASS()
class ADAPTIVEMUSIC_API UAdaptiveMusicSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	UAdaptiveMusicSubsystem();

	/** Returns the subsystem of the world (nullptr outside game worlds). */
	UFUNCTION(BlueprintPure, Category = "Music", meta = (WorldContext = "WorldContextObject", DisplayName = "Get Adaptive Music Subsystem"))
	static UAdaptiveMusicSubsystem* Get(const UObject* WorldContextObject);

	//~USubsystem interface
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Deinitialize() override;
	//~End of USubsystem interface

	//~UWorldSubsystem interface
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	//~End of UWorldSubsystem interface

	//~FTickableGameObject interface
	virtual void Tick(float DeltaTime) override;
	virtual bool IsTickable() const override;
	virtual TStatId GetStatId() const override;
	//~End of FTickableGameObject interface

	// ---- Config (called by UAdaptiveMusicDirectorComponent) ----
	UFUNCTION(BlueprintCallable, Category = "Music")
	void SetDirectorConfig(UAdaptiveMusicDirectorConfig* InConfig);

	UFUNCTION(BlueprintCallable, Category = "Music")
	void ClearDirectorConfig();

	const UAdaptiveMusicDirectorConfig* GetDirectorConfig() const { return DirectorConfig; }

	// ---- Focus (called by UAdaptiveMusicFocusComponent) ----
	void RegisterFocusComponent(UAdaptiveMusicFocusComponent* Component);
	void UnregisterFocusComponent(UAdaptiveMusicFocusComponent* Component);

	// ---- Player component (called by UAdaptiveMusicPlayerComponent on the local player's controller) ----
	void RegisterPlayerComponent(UAdaptiveMusicPlayerComponent* Component);
	void UnregisterPlayerComponent(UAdaptiveMusicPlayerComponent* Component);

	// ---- Context sources (see UAdaptiveMusicContextSource) ----
	/** Adds a source (initialized immediately when the subsystem is active). The subsystem keeps it alive until it shuts down. */
	UFUNCTION(BlueprintCallable, Category = "Music")
	void RegisterContextSource(UAdaptiveMusicContextSource* Source);

	UFUNCTION(BlueprintCallable, Category = "Music")
	void UnregisterContextSource(UAdaptiveMusicContextSource* Source);

	/** Rebuild the context on the next tick. */
	void MarkContextDirty() { bContextDirty = true; }

	// ---- Local context tags (counted: every Add needs a Remove) ----
	UFUNCTION(BlueprintCallable, Category = "Music")
	void AddContextTag(FGameplayTag Tag);

	UFUNCTION(BlueprintCallable, Category = "Music")
	void RemoveContextTag(FGameplayTag Tag);

	// ---- Song overrides ----
	/** Forces a song at the given priority (it competes with focus and song rules). Returns a handle for PopSongOverride. */
	UFUNCTION(BlueprintCallable, Category = "Music")
	int32 PushSongOverride(UAdaptiveMusicSongDefinition* Song, int32 Priority, const FAdaptiveMusicTransition& Transition);

	UFUNCTION(BlueprintCallable, Category = "Music")
	void PopSongOverride(int32 Handle);

	// ---- Results ----
	UFUNCTION(BlueprintPure, Category = "Music")
	const FAdaptiveMusicDesiredSong& GetDesiredSong() const { return DesiredSong; }

	const FAdaptiveMusicMixState& GetMixState() const { return MixState; }
	const FAdaptiveMusicContext& GetContext() const { return Context; }
	UAdaptiveMusicFocusComponent* GetActiveFocus() const;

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

	/** Local override of a FOCUS-side value (console: AdaptiveMusic.SetFocusValue). */
	void SetDebugFocusValue(FGameplayTag ValueTag, float Amount);

	/** Human readable state, one line per entry (used by the on-screen debug and AdaptiveMusic.Dump). */
	void BuildDebugLines(TArray<FString>& OutLines) const;

private:
	void CreateConfiguredContextSources();
	void DeinitializeContextSources();

	void RebuildContext(double Now);
	void RefreshPlayerValues();
	void SelectFocus(const APlayerState* LocalPlayerState, double Now);
	void SelectSong(double Now);
	void UpdateMix(double Now);
	void DrawDebug() const;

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

	FBoundaries UpdateClock(FAdaptiveMusicPlayer& Player);
	void UpdateStartSequence(FAdaptiveMusicPlayer& Player, double Now);
	void UpdateSections(FAdaptiveMusicPlayer& Player, const FBoundaries& Boundaries, double Now);
	void ApplyRegionForSection(FAdaptiveMusicPlayer& Player, const FAdaptiveMusicSection* Section);
	void ApplyMix(FAdaptiveMusicPlayer& Player, const FAdaptiveMusicMixState& Target, const FBoundaries& Boundaries);
	void SendMix(FAdaptiveMusicPlayer& Player, float FadeTime);
	void PublishPlaybackDebug();
	USoundClass* GetMusicSoundClass();

	static bool MixEquals(const FAdaptiveMusicMixState& A, const FAdaptiveMusicMixState& B);

	/** Rebuilt from the Director config. */
	UPROPERTY(Transient)
	TObjectPtr<UAdaptiveMusicDirectorConfig> DirectorConfig;

	UPROPERTY(Transient)
	TArray<FAdaptiveMusicSongOverride> SongOverrides;

	UPROPERTY(Transient)
	FAdaptiveMusicDesiredSong DesiredSong;

	UPROPERTY(Transient)
	FAdaptiveMusicMixState MixState;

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

	TMap<TWeakObjectPtr<const UAdaptiveMusicSongDefinition>, FAdaptiveMusicRememberedPosition> RememberedPositions;

	/** Throttle for a song that failed to start (missing MetaSound). */
	TWeakObjectPtr<UAdaptiveMusicSongDefinition> FailedSong;
	double FailedSongRetryTime = 0.0;
	bool bWarnedMusicSoundClass = false;

	bool bActive = false;
	bool bContextDirty = true;
	double LastContextRebuildTime = -1.0e18;
	int32 NextOverrideHandle = 1;

	FAdaptiveMusicContext Context;
	FAdaptiveMusicRuleStates RuleStates;
	FAdaptiveMusicPlaybackDebugInfo PlaybackDebug;

	/** Counted local tags. */
	TMap<FGameplayTag, int32> LocalTags;

	/** Local debug overrides of focus-side values. */
	TMap<FGameplayTag, float> DebugFocusValues;

	TArray<TWeakObjectPtr<UAdaptiveMusicFocusComponent>> FocusComponents;
	TMap<TWeakObjectPtr<UAdaptiveMusicFocusComponent>, double> FocusEngagedSince;
	TWeakObjectPtr<UAdaptiveMusicFocusComponent> ActiveFocus;

	/** Runtime memory of the director's song rules (same order as DirectorConfig->SongRules). */
	struct FSongRuleRuntime
	{
		double LastMatchTime = -1.0e18;
		double ActiveSince = -1.0;
	};
	TArray<FSongRuleRuntime> SongRuleRuntime;

	/** The local player's push component (optional). */
	TWeakObjectPtr<UAdaptiveMusicPlayerComponent> PlayerComponent;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UAdaptiveMusicContextSource>> ContextSources;
};
