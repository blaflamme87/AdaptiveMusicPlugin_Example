// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#include "AdaptiveMusicSubsystem.h"

#include "AdaptiveMusicComponent.h"
#include "AdaptiveMusicContextSource.h"
#include "AdaptiveMusicDirectorConfig.h"
#include "AdaptiveMusicFocusComponent.h"
#include "AdaptiveMusicPlayerComponent.h"
#include "AdaptiveMusicSettings.h"
#include "AdaptiveMusicSongDefinition.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Misc/CoreMisc.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AdaptiveMusicSubsystem)

DEFINE_LOG_CATEGORY(LogAdaptiveMusic);

static TAutoConsoleVariable<int32> CVarAdaptiveMusicDebug(
	TEXT("AdaptiveMusic.Debug"),
	0,
	TEXT("Show the adaptive music state on screen (0 = off, 1 = on)."),
	ECVF_Default);

/** Safety net: rebuild the context at least this often even if nothing signalled a change. */
static constexpr double AdaptiveMusicContextRefreshInterval = 0.25;

/** Base key for on-screen debug lines (fixed keys so lines update in place). */
static constexpr int32 AdaptiveMusicDebugBaseKey = 0x4D550000;

UAdaptiveMusicSubsystem::UAdaptiveMusicSubsystem()
{
}

UAdaptiveMusicSubsystem* UAdaptiveMusicSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull) : nullptr;
	const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	return GameInstance ? GameInstance->GetSubsystem<UAdaptiveMusicSubsystem>() : nullptr;
}

bool UAdaptiveMusicSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	// Standalone dedicated servers have no music. PIE dedicated servers share the process, so their game
	// instance gets one too, and HandleWorldChanged switches it off by NetMode.
	return Super::ShouldCreateSubsystem(Outer) && !IsRunningDedicatedServer();
}

void UAdaptiveMusicSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	CreateConfiguredContextSources();
}

UWorld* UAdaptiveMusicSubsystem::GetWorld() const
{
	const UGameInstance* GameInstance = GetGameInstance();
	return GameInstance ? GameInstance->GetWorld() : nullptr;
}

void UAdaptiveMusicSubsystem::HandleWorldChanged(UWorld* NewWorld)
{
	TrackedWorld = NewWorld;

	// PIE dedicated servers run in-process, so IsRunningDedicatedServer() is not enough: ask the world.
	const bool bWasActive = bActive;
	bActive = NewWorld && NewWorld->IsGameWorld() && NewWorld->GetNetMode() != NM_DedicatedServer;
	UE_LOG(LogAdaptiveMusic, Log, TEXT("Music subsystem %s in %s (NetMode %d)"), bActive ? TEXT("active") : TEXT("inactive"),
		*GetNameSafe(NewWorld), NewWorld ? static_cast<int32>(NewWorld->GetNetMode()) : -1);

	// Sources created by actors of an earlier world are stale; the rest are (re)bound to the new world.
	ContextSources.RemoveAll([NewWorld](const TObjectPtr<UAdaptiveMusicContextSource>& Source)
	{
		const UWorld* SourceWorld = Source ? Source->GetTypedOuter<UWorld>() : nullptr;
		return !Source || (SourceWorld && SourceWorld != NewWorld);
	});
	for (UAdaptiveMusicContextSource* Source : ContextSources)
	{
		if (bWasActive)
		{
			Source->Deinitialize();
		}
		if (bActive)
		{
			Source->Initialize(this);
		}
	}

	WorldChangedTime = MusicTime;
	MusicComponents.RemoveAll([](const TWeakObjectPtr<UAdaptiveMusicComponent>& Weak) { return !Weak.IsValid(); });

	// Counted tags and debug values came from the previous world's actors.
	LocalTags.Reset();
	DebugFocusValues.Reset();
	MarkContextDirty();

	if (!bActive)
	{
		StopAllPlayback(MusicTime);
	}
}

void UAdaptiveMusicSubsystem::Deinitialize()
{
	StopAllPlayback(MusicTime);
	PendingSwitch = FPendingSwitch();
	RememberedPositions.Reset();
	DeinitializeContextSources();
	PlayerComponent.Reset();

	DirectorConfig = nullptr;
	FocusComponents.Reset();
	FocusEngagedSince.Reset();
	ActiveFocus.Reset();
	SongOverrides.Reset();
	OnDesiredSongChanged.Clear();
	OnMixChanged.Clear();
	OnSongChanged.Clear();
	OnSectionChanged.Clear();

	Super::Deinitialize();
}

bool UAdaptiveMusicSubsystem::IsTickable() const
{
	// Ticks without a world to notice the next one; ticks without a config to play out the grace period.
	return !IsTemplate();
}

TStatId UAdaptiveMusicSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UAdaptiveMusicSubsystem, STATGROUP_Tickables);
}

// ---------------------------------------------------------------------------------------------------------
// Config, focus registration, local tags, overrides
// ---------------------------------------------------------------------------------------------------------

void UAdaptiveMusicSubsystem::SetDirectorConfig(UAdaptiveMusicDirectorConfig* InConfig)
{
	if (DirectorConfig == InConfig)
	{
		return;
	}

	DirectorConfig = InConfig;
	RuleStates.Reset();
	SongRuleRuntime.Reset();
	if (DirectorConfig)
	{
		SongRuleRuntime.SetNum(DirectorConfig->SongRules.Num());
	}
	MarkContextDirty();

	UE_LOG(LogAdaptiveMusic, Log, TEXT("Director config set: %s"), *GetNameSafe(DirectorConfig));
}

void UAdaptiveMusicSubsystem::ClearDirectorConfig()
{
	// The playing song isn't stopped here: song selection decides (and holds it briefly across a level change).
	SetDirectorConfig(nullptr);
}

void UAdaptiveMusicSubsystem::RegisterMusicComponent(UAdaptiveMusicComponent* Component)
{
	if (Component)
	{
		MusicComponents.AddUnique(Component);
		MarkContextDirty();
	}
}

void UAdaptiveMusicSubsystem::UnregisterMusicComponent(UAdaptiveMusicComponent* Component)
{
	MusicComponents.Remove(Component);
	MarkContextDirty();
}

void UAdaptiveMusicSubsystem::RegisterFocusComponent(UAdaptiveMusicFocusComponent* Component)
{
	if (Component)
	{
		FocusComponents.AddUnique(Component);
		MarkContextDirty();
	}
}

void UAdaptiveMusicSubsystem::UnregisterFocusComponent(UAdaptiveMusicFocusComponent* Component)
{
	FocusComponents.Remove(Component);
	FocusEngagedSince.Remove(Component);
	if (ActiveFocus.Get() == Component)
	{
		ActiveFocus.Reset();
	}
	MarkContextDirty();
}

UAdaptiveMusicFocusComponent* UAdaptiveMusicSubsystem::GetActiveFocus() const
{
	return ActiveFocus.Get();
}

void UAdaptiveMusicSubsystem::AddContextTag(FGameplayTag Tag)
{
	if (Tag.IsValid())
	{
		++LocalTags.FindOrAdd(Tag);
		MarkContextDirty();
	}
}

void UAdaptiveMusicSubsystem::RemoveContextTag(FGameplayTag Tag)
{
	if (int32* Count = LocalTags.Find(Tag))
	{
		if (--(*Count) <= 0)
		{
			LocalTags.Remove(Tag);
		}
		MarkContextDirty();
	}
}

int32 UAdaptiveMusicSubsystem::PushSongOverride(UAdaptiveMusicSongDefinition* Song, int32 Priority, const FAdaptiveMusicTransition& Transition)
{
	if (!Song)
	{
		return INDEX_NONE;
	}

	FAdaptiveMusicSongOverride& Entry = SongOverrides.AddDefaulted_GetRef();
	Entry.Handle = NextOverrideHandle++;
	Entry.Song = Song;
	Entry.Priority = Priority;
	Entry.Transition = Transition;
	Entry.PushTime = MusicTime;
	return Entry.Handle;
}

void UAdaptiveMusicSubsystem::PopSongOverride(int32 Handle)
{
	SongOverrides.RemoveAll([Handle](const FAdaptiveMusicSongOverride& Entry) { return Entry.Handle == Handle; });
}

void UAdaptiveMusicSubsystem::SetDebugFocusValue(FGameplayTag ValueTag, float Amount)
{
	if (ValueTag.IsValid())
	{
		DebugFocusValues.Add(ValueTag, Amount);
		MarkContextDirty();
	}
}

// ---------------------------------------------------------------------------------------------------------
// Player component and context sources
// ---------------------------------------------------------------------------------------------------------

void UAdaptiveMusicSubsystem::RegisterPlayerComponent(UAdaptiveMusicPlayerComponent* Component)
{
	PlayerComponent = Component;
	MarkContextDirty();
}

void UAdaptiveMusicSubsystem::UnregisterPlayerComponent(UAdaptiveMusicPlayerComponent* Component)
{
	if (PlayerComponent.Get() == Component)
	{
		PlayerComponent.Reset();
		MarkContextDirty();
	}
}

void UAdaptiveMusicSubsystem::RegisterContextSource(UAdaptiveMusicContextSource* Source)
{
	if (Source && !ContextSources.Contains(Source))
	{
		ContextSources.Add(Source);
		if (bActive)
		{
			Source->Initialize(this);
		}
		MarkContextDirty();
	}
}

void UAdaptiveMusicSubsystem::UnregisterContextSource(UAdaptiveMusicContextSource* Source)
{
	if (Source && ContextSources.Remove(Source) > 0)
	{
		Source->Deinitialize();
		MarkContextDirty();
	}
}

void UAdaptiveMusicSubsystem::CreateConfiguredContextSources()
{
	for (const TSoftClassPtr<UAdaptiveMusicContextSource>& SourceClass : UAdaptiveMusicSettings::Get()->ContextSources)
	{
		if (UClass* Class = SourceClass.LoadSynchronous())
		{
			RegisterContextSource(NewObject<UAdaptiveMusicContextSource>(this, Class));
		}
		else if (!SourceClass.IsNull())
		{
			UE_LOG(LogAdaptiveMusic, Warning, TEXT("Context source class %s could not be loaded."), *SourceClass.ToString());
		}
	}
}

void UAdaptiveMusicSubsystem::DeinitializeContextSources()
{
	for (UAdaptiveMusicContextSource* Source : ContextSources)
	{
		if (Source)
		{
			Source->Deinitialize();
		}
	}
	ContextSources.Reset();
}

// ---------------------------------------------------------------------------------------------------------
// Context
// ---------------------------------------------------------------------------------------------------------

void UAdaptiveMusicSubsystem::RebuildContext(double Now)
{
	bContextDirty = false;
	LastContextRebuildTime = Now;

	UWorld* World = GetWorld();
	APlayerController* PlayerController = World ? World->GetFirstPlayerController() : nullptr;
	APlayerState* LocalPlayerState = PlayerController ? PlayerController->PlayerState.Get() : nullptr;

	// PLAYER tags: the push component, the context sources and the subsystem's own counted tags.
	FAdaptiveMusicContextBuilder Builder;
	if (const UAdaptiveMusicPlayerComponent* PushComponent = PlayerComponent.Get())
	{
		PushComponent->AppendTags(Builder.Tags);
	}
	for (UAdaptiveMusicContextSource* Source : ContextSources)
	{
		if (Source)
		{
			Source->GatherPlayerContext(PlayerController, Builder);
		}
	}
	for (const TPair<FGameplayTag, int32>& LocalTag : LocalTags)
	{
		Builder.Tags.AddTag(LocalTag.Key);
	}

	Context.Player.Tags = MoveTemp(Builder.Tags);
	Context.Player.bPresent = true;

	// FOCUS: highest Priority among the components engaged with the local player; tie = most recently engaged.
	SelectFocus(LocalPlayerState, Now);
}

void UAdaptiveMusicSubsystem::SelectFocus(const APlayerState* LocalPlayerState, double Now)
{
	FocusComponents.RemoveAll([](const TWeakObjectPtr<UAdaptiveMusicFocusComponent>& Weak) { return !Weak.IsValid(); });

	UAdaptiveMusicFocusComponent* Best = nullptr;
	double BestSince = 0.0;

	for (const TWeakObjectPtr<UAdaptiveMusicFocusComponent>& Weak : FocusComponents)
	{
		UAdaptiveMusicFocusComponent* Component = Weak.Get();
		if (!Component)
		{
			continue;
		}

		if (!Component->IsEngagedWith(LocalPlayerState))
		{
			FocusEngagedSince.Remove(Weak);
			continue;
		}

		const double Since = FocusEngagedSince.FindOrAdd(Weak, Now);
		if (!Best || Component->Priority > Best->Priority || (Component->Priority == Best->Priority && Since > BestSince))
		{
			Best = Component;
			BestSince = Since;
		}
	}

	ActiveFocus = Best;
}

void UAdaptiveMusicSubsystem::RefreshPlayerValues()
{
	// PLAYER values: the context sources, then the push component, every tick (e.g. health changes constantly).
	// Pushed values are applied last so an explicit SetMusicValue overrides a pulled value for the same tag.
	Context.Player.Values.Reset();
	FAdaptiveMusicContextBuilder Builder;
	if (!ContextSources.IsEmpty())
	{
		const UWorld* World = GetWorld();
		APlayerController* PlayerController = World ? World->GetFirstPlayerController() : nullptr;
		for (UAdaptiveMusicContextSource* Source : ContextSources)
		{
			if (Source)
			{
				Source->GatherPlayerValues(PlayerController, Builder);
			}
		}
	}
	if (const UAdaptiveMusicPlayerComponent* PushComponent = PlayerComponent.Get())
	{
		PushComponent->AppendValues(Builder.Values);
	}
	Context.Player.Values = MoveTemp(Builder.Values);

	// FOCUS side: copied every tick so replicated values/tags are seen without waiting for a rebuild.
	Context.Focus.Reset();
	if (const UAdaptiveMusicFocusComponent* Focus = ActiveFocus.Get())
	{
		Context.Focus.bPresent = true;
		Context.Focus.Tags = Focus->GetFocusTags();
		for (const FAdaptiveMusicFocusValue& Value : Focus->GetValues())
		{
			Context.Focus.Values.Add(Value.Value, Value.Amount);
		}
		for (const TPair<FGameplayTag, float>& Override : DebugFocusValues)
		{
			Context.Focus.Values.Add(Override.Key, Override.Value);
		}
	}
	else
	{
		Context.Focus.bPresent = false;
	}
}

// ---------------------------------------------------------------------------------------------------------
// Song selection and mix evaluation
// ---------------------------------------------------------------------------------------------------------

void UAdaptiveMusicSubsystem::SelectSong(double Now)
{
	struct FCandidate
	{
		UAdaptiveMusicSongDefinition* Song = nullptr;
		int32 Priority = 0;
		double Order = 0.0; // tie break: higher = more recent
		FAdaptiveMusicTransition Transition;
		FString Reason;
	};

	TOptional<FCandidate> Best;
	auto Consider = [&Best](FCandidate&& Candidate)
	{
		if (!Candidate.Song)
		{
			return;
		}
		if (!Best.IsSet() || Candidate.Priority > Best->Priority || (Candidate.Priority == Best->Priority && Candidate.Order >= Best->Order))
		{
			Best = MoveTemp(Candidate);
		}
	};

	// 1. The active focus brings its own song.
	if (const UAdaptiveMusicFocusComponent* Focus = ActiveFocus.Get())
	{
		if (Focus->Song)
		{
			FCandidate Candidate;
			Candidate.Song = Focus->Song;
			Candidate.Priority = Focus->Priority;
			Candidate.Order = FocusEngagedSince.FindRef(ActiveFocus);
			Candidate.Transition = Focus->Transition;
			Candidate.Reason = FString::Printf(TEXT("focus %s"), *GetNameSafe(Focus->GetOwner()));
			Consider(MoveTemp(Candidate));
		}
	}

	// 2. Director song rules (active when matching or inside their release delay).
	if (DirectorConfig)
	{
		SongRuleRuntime.SetNum(DirectorConfig->SongRules.Num());
		for (int32 i = 0; i < DirectorConfig->SongRules.Num(); ++i)
		{
			const FAdaptiveMusicSongRule& Rule = DirectorConfig->SongRules[i];
			FSongRuleRuntime& Runtime = SongRuleRuntime[i];

			const bool bMatches = FAdaptiveMusicRuleEvaluator::MatchesConditions(Context.GetSide(Rule.Side), Rule.TagQuery, Rule.ValueConditions);
			if (bMatches)
			{
				Runtime.LastMatchTime = Now;
			}
			const bool bActiveNow = bMatches || (Rule.ReleaseDelay > 0.0f && (Now - Runtime.LastMatchTime) <= Rule.ReleaseDelay);

			if (!bActiveNow)
			{
				Runtime.ActiveSince = -1.0;
				continue;
			}
			if (Runtime.ActiveSince < 0.0)
			{
				Runtime.ActiveSince = Now;
			}

			if (Rule.Song)
			{
				FCandidate Candidate;
				Candidate.Song = Rule.Song;
				Candidate.Priority = Rule.Priority;
				Candidate.Order = Runtime.ActiveSince;
				Candidate.Transition = Rule.bOverrideTransition ? Rule.Transition : Rule.Song->TransitionIn;
				Candidate.Reason = FString::Printf(TEXT("song rule '%s'"), *Rule.DebugName);
				Consider(MoveTemp(Candidate));
			}
		}
	}

	// 3. Music components that ask for a song (priority from their Music State).
	MusicComponents.RemoveAll([](const TWeakObjectPtr<UAdaptiveMusicComponent>& Weak) { return !Weak.IsValid(); });
	for (const TWeakObjectPtr<UAdaptiveMusicComponent>& Weak : MusicComponents)
	{
		const UAdaptiveMusicComponent* Component = Weak.Get();
		UAdaptiveMusicSongDefinition* ComponentSong = Component ? Component->GetActiveSong() : nullptr;
		if (ComponentSong && Component->IsMusicActive())
		{
			FCandidate Candidate;
			Candidate.Song = ComponentSong;
			Candidate.Priority = Component->GetSongPriority();
			Candidate.Order = Component->GetActiveSince();
			Candidate.Transition = Component->GetSongTransition();
			Candidate.Reason = FString::Printf(TEXT("%s on %s (%s)"), *GetNameSafe(Component), *GetNameSafe(Component->GetOwner()),
				Component->State.IsValid() ? *Component->State.ToString() : TEXT("no state"));
			Consider(MoveTemp(Candidate));
		}
	}

	// 4. Overrides pushed from gameplay.
	for (const FAdaptiveMusicSongOverride& Override : SongOverrides)
	{
		FCandidate Candidate;
		Candidate.Song = Override.Song;
		Candidate.Priority = Override.Priority;
		Candidate.Order = Override.PushTime;
		Candidate.Transition = Override.Transition;
		Candidate.Reason = FString::Printf(TEXT("override #%d"), Override.Handle);
		Consider(MoveTemp(Candidate));
	}

	FAdaptiveMusicDesiredSong NewDesired;
	if (Best.IsSet())
	{
		NewDesired.Song = Best->Song;
		NewDesired.Transition = Best->Transition;
		NewDesired.Priority = Best->Priority;
		NewDesired.Reason = Best->Reason;
	}
	else if (DirectorConfig && DirectorConfig->DefaultSong)
	{
		NewDesired.Song = DirectorConfig->DefaultSong;
		NewDesired.Transition = DirectorConfig->DefaultSong->TransitionIn;
		NewDesired.Transition.StartOptions = DirectorConfig->DefaultSongStart;
		NewDesired.Reason = TEXT("default");
	}

	// Nothing asks for a song right after a level change: keep the old one while the new level's music streams in.
	const UWorld* World = GetWorld();
	const bool bHoldAcrossLevelChange = (World && World->bIsTearingDown)
		|| (Now - WorldChangedTime) < UAdaptiveMusicSettings::Get()->LevelChangeGraceSeconds;
	if (!NewDesired.Song && DesiredSong.Song && bHoldAcrossLevelChange)
	{
		return;
	}

	const bool bSongChanged = (NewDesired.Song != DesiredSong.Song);
	const UAdaptiveMusicSongDefinition* PreviousSong = DesiredSong.Song;
	DesiredSong = NewDesired;

	if (bSongChanged)
	{
		// Latch and release memory belong to the song that was running.
		RuleStates.Reset();
		UE_LOG(LogAdaptiveMusic, Log, TEXT("Desired song -> %s (%s)"), *GetNameSafe(DesiredSong.Song), *DesiredSong.Reason);
		if (DesiredSong.Song)
		{
			AddMusicEvent(EAdaptiveMusicEventKind::Song, FString::Printf(TEXT("Song -> %s  (%s, priority %d%s)"),
				*DisplayName(DesiredSong.Song), *DesiredSong.Reason, DesiredSong.Priority,
				PreviousSong ? *FString::Printf(TEXT("; was %s"), *DisplayName(PreviousSong)) : TEXT("")));
		}
		else
		{
			AddMusicEvent(EAdaptiveMusicEventKind::Song, TEXT("Song -> none  (nothing asks for music)"));
		}
		OnDesiredSongChanged.Broadcast(DesiredSong);
	}
}

bool UAdaptiveMusicSubsystem::MixEquals(const FAdaptiveMusicMixState& A, const FAdaptiveMusicMixState& B)
{
	if (A.Layers.Num() != B.Layers.Num() || A.PendingSection != B.PendingSection)
	{
		return false;
	}
	for (int32 i = 0; i < A.Layers.Num(); ++i)
	{
		const FAdaptiveMusicLayerMixState& L = A.Layers[i];
		const FAdaptiveMusicLayerMixState& R = B.Layers[i];
		if (L.bEnabled != R.bEnabled || L.VariantIndex != R.VariantIndex || L.SuppressedBy != R.SuppressedBy
			|| !FMath::IsNearlyEqual(L.CutoffHz, R.CutoffHz) || !FMath::IsNearlyEqual(L.GainDb, R.GainDb)
			|| !FMath::IsNearlyEqual(L.SuppressGainDb, R.SuppressGainDb))
		{
			return false;
		}
	}
	return true;
}

void UAdaptiveMusicSubsystem::UpdateMix(double Now)
{
	FAdaptiveMusicMixState NewMix;
	if (DesiredSong.Song)
	{
		NewMix = FAdaptiveMusicRuleEvaluator::Evaluate(*DesiredSong.Song, DirectorConfig ? &DirectorConfig->GlobalLayerRules : nullptr, Context, RuleStates, Now);

		// Layers asked for by active Music components (and their modes) are on; layers this song doesn't have are ignored.
		// Their effects then muffle (lowest cutoff wins) and change the volume (gains add up).
		auto ApplyEffect = [&NewMix, this](const FAdaptiveMusicEffect& Effect)
		{
			if (Effect.IsEmpty())
			{
				return;
			}
			for (int32 LayerIndex = 0; LayerIndex < NewMix.Layers.Num(); ++LayerIndex)
			{
				if (!Effect.OnlyLayers.IsEmpty() && !Effect.OnlyLayers.HasTagExact(DesiredSong.Song->Layers[LayerIndex].LayerTag))
				{
					continue;
				}
				FAdaptiveMusicLayerMixState& Layer = NewMix.Layers[LayerIndex];
				if (Effect.bMuffle)
				{
					Layer.CutoffHz = FMath::Min(Layer.CutoffHz, Effect.MuffleCutoffHz);
				}
				Layer.GainDb += Effect.GainDb;
			}
		};

		for (const TWeakObjectPtr<UAdaptiveMusicComponent>& Weak : MusicComponents)
		{
			const UAdaptiveMusicComponent* Component = Weak.Get();
			if (!Component || !Component->IsMusicActive())
			{
				continue;
			}
			ApplyEffect(Component->Effect);
			if (const FAdaptiveMusicMode* Mode = Component->GetActiveMode())
			{
				ApplyEffect(Mode->Effect);
			}
			for (const FGameplayTag& LayerTag : Component->GetActiveLayers())
			{
				const int32 LayerIndex = DesiredSong.Song->FindLayerIndex(LayerTag);
				if (NewMix.Layers.IsValidIndex(LayerIndex))
				{
					FAdaptiveMusicLayerMixState& Layer = NewMix.Layers[LayerIndex];
					Layer.bEnabled = true;
					if (Layer.VariantIndex == INDEX_NONE && !DesiredSong.Song->Layers[LayerIndex].Variants.IsEmpty())
					{
						Layer.VariantIndex = 0;
					}
				}
			}
		}
	}

	const bool bChanged = !MixEquals(MixState, NewMix);
	MixState = MoveTemp(NewMix);
	if (bChanged)
	{
		bStatusDirty = true;
		OnMixChanged.Broadcast(MixState);
	}
}

void UAdaptiveMusicSubsystem::Tick(float DeltaTime)
{
	MusicTime += DeltaTime;
	const double Now = MusicTime;

	UWorld* World = GetWorld();
	if (World != TrackedWorld.Get())
	{
		HandleWorldChanged(World);
	}
	UpdateHUD(bActive ? World : nullptr);
	if (!bActive || !World)
	{
		return;
	}


	if (bContextDirty || (Now - LastContextRebuildTime) >= AdaptiveMusicContextRefreshInterval)
	{
		RebuildContext(Now);
	}

	RefreshPlayerValues();
	SelectSong(Now);
	UpdateMix(Now);
	TrackChanges();
	TickPlayback(Now);
	BroadcastStatusIfChanged();

#if !UE_BUILD_SHIPPING
	if (CVarAdaptiveMusicDebug.GetValueOnGameThread() != 0)
	{
		DrawDebug();
	}
#endif
}

// ---------------------------------------------------------------------------------------------------------
// Debug
// ---------------------------------------------------------------------------------------------------------

void UAdaptiveMusicSubsystem::BuildDebugLines(TArray<FString>& OutLines) const
{
	const UAdaptiveMusicSongDefinition* Song = DesiredSong.Song;

	OutLines.Add(FString::Printf(TEXT("MUSIC song: desired=%s (%s) current=%s"),
		*GetNameSafe(Song), *DesiredSong.Reason, *GetNameSafe(PlaybackDebug.CurrentSong)));
	OutLines.Add(FString::Printf(TEXT("MUSIC driver: %s  section: %s  bar.beat: %d.%.1f"),
		Song ? (Song->Driver == EAdaptiveMusicDriver::Player ? TEXT("Player") : TEXT("Focus")) : TEXT("-"),
		*PlaybackDebug.CurrentSection.ToString(), PlaybackDebug.Bar, PlaybackDebug.Beat));

	// Focus.
	if (const UAdaptiveMusicFocusComponent* Focus = ActiveFocus.Get())
	{
		FString ValuesText;
		for (const TPair<FGameplayTag, float>& Value : Context.Focus.Values)
		{
			ValuesText += FString::Printf(TEXT("%s=%.2f "), *Value.Key.ToString(), Value.Value);
		}
		OutLines.Add(FString::Printf(TEXT("MUSIC focus: %s prio=%d tags=[%s] values=[%s]"),
			*GetNameSafe(Focus->GetOwner()), Focus->Priority, *Context.Focus.Tags.ToStringSimple(), *ValuesText.TrimEnd()));
	}
	else
	{
		OutLines.Add(TEXT("MUSIC focus: none"));
	}

	// Active Music components.
	{
		FString Active;
		int32 NumInactive = 0;
		for (const TWeakObjectPtr<UAdaptiveMusicComponent>& Weak : MusicComponents)
		{
			const UAdaptiveMusicComponent* Component = Weak.Get();
			if (!Component)
			{
				continue;
			}
			if (!Component->IsMusicActive())
			{
				++NumInactive;
				continue;
			}
			Active += FString::Printf(TEXT("%s%s"), Active.IsEmpty() ? TEXT("") : TEXT(", "), *GetNameSafe(Component->GetOwner()));
			if (!Component->GetMusicMode().IsNone())
			{
				Active += FString::Printf(TEXT(" mode=%s"), *Component->GetMusicMode().ToString());
			}
			if (const UAdaptiveMusicSongDefinition* ComponentSong = Component->GetActiveSong())
			{
				Active += FString::Printf(TEXT(" song=%s prio=%d"), *GetNameSafe(ComponentSong), Component->GetSongPriority());
			}
			const FGameplayTagContainer ActiveLayers = Component->GetActiveLayers();
			if (!ActiveLayers.IsEmpty())
			{
				Active += FString::Printf(TEXT(" layers=[%s]"), *ActiveLayers.ToStringSimple());
			}
		}
		OutLines.Add(FString::Printf(TEXT("MUSIC components: active [%s], %d inactive"), *Active, NumInactive));
	}

	// Player tags, filtered to the ones some rule actually reads.
	FGameplayTagContainer Relevant;
	auto CollectQueryTags = [&Relevant](const FGameplayTagQuery& Query)
	{
		TArray<FGameplayTag> QueryTags;
		Query.GetGameplayTagArray(QueryTags);
		for (const FGameplayTag& QueryTag : QueryTags)
		{
			Relevant.AddTag(QueryTag);
		}
	};
	if (DirectorConfig)
	{
		for (const FAdaptiveMusicLayerRule& Rule : DirectorConfig->GlobalLayerRules) { CollectQueryTags(Rule.TagQuery); }
		for (const FAdaptiveMusicSongRule& Rule : DirectorConfig->SongRules) { CollectQueryTags(Rule.TagQuery); }
	}
	if (Song)
	{
		for (const FAdaptiveMusicLayerRule& Rule : Song->LayerRules) { CollectQueryTags(Rule.TagQuery); }
	}
	FGameplayTagContainer RelevantPlayerTags;
	for (const FGameplayTag& Tag : Context.Player.Tags)
	{
		if (Relevant.HasTag(Tag))
		{
			RelevantPlayerTags.AddTag(Tag);
		}
	}
	OutLines.Add(FString::Printf(TEXT("MUSIC player tags: [%s]"), *RelevantPlayerTags.ToStringSimple()));

	// Player values (all of them: there are few, and a value no rule reads is still useful to see).
	FString PlayerValuesText;
	for (const TPair<FGameplayTag, float>& Value : Context.Player.Values)
	{
		PlayerValuesText += FString::Printf(TEXT("%s=%.2f "), *Value.Key.ToString(), Value.Value);
	}
	OutLines.Add(FString::Printf(TEXT("MUSIC player values: [%s]"), *PlayerValuesText.TrimEnd()));

	if (MixState.PendingSection.IsValid())
	{
		OutLines.Add(FString::Printf(TEXT("MUSIC section PENDING(%s): %s"),
			*StaticEnum<EAdaptiveMusicQuantization>()->GetNameStringByValue(static_cast<int64>(MixState.PendingSectionQuantization)),
			*MixState.PendingSection.ToString()));
	}

	// Layers.
	if (Song)
	{
		for (int32 i = 0; i < Song->Layers.Num() && i < MixState.Layers.Num(); ++i)
		{
			const FAdaptiveMusicLayer& Layer = Song->Layers[i];
			const FAdaptiveMusicLayerMixState& State = MixState.Layers[i];

			const FString VariantName = Layer.Variants.IsValidIndex(State.VariantIndex) ? Layer.Variants[State.VariantIndex].VariantTag.ToString() : TEXT("-");
			FString Line = FString::Printf(TEXT("MUSIC [%s] %s var=%s cutoff=%.0f gain=%.1fdB rules=[%s]"),
				*Layer.LayerTag.ToString(), State.bEnabled ? TEXT("ON ") : TEXT("off"), *VariantName,
				State.CutoffHz, State.GainDb, *FString::Join(State.TouchedByRules, TEXT(",")));

			if (State.SuppressedBy != INDEX_NONE && Song->Layers.IsValidIndex(State.SuppressedBy))
			{
				const FAdaptiveMusicLayer& Suppressor = Song->Layers[State.SuppressedBy];
				const int32 SuppressorVariant = MixState.Layers[State.SuppressedBy].VariantIndex;
				Line += FString::Printf(TEXT(" SUPPRESSED by %s(%s) %.0fdB"), *Suppressor.LayerTag.ToString(),
					Suppressor.Variants.IsValidIndex(SuppressorVariant) ? *Suppressor.Variants[SuppressorVariant].VariantTag.ToString() : TEXT("-"),
					State.SuppressGainDb);
			}
			if (PlaybackDebug.LayerPending.IsValidIndex(i) && PlaybackDebug.LayerPending[i])
			{
				Line += FString::Printf(TEXT(" PENDING(%s)"), *StaticEnum<EAdaptiveMusicQuantization>()->GetNameStringByValue(static_cast<int64>(State.Quantization)));
			}
			OutLines.Add(Line);
		}
	}
}

void UAdaptiveMusicSubsystem::DrawDebug() const
{
#if !UE_BUILD_SHIPPING
	if (!GEngine)
	{
		return;
	}

	TArray<FString> Lines;
	BuildDebugLines(Lines);
	for (int32 i = 0; i < Lines.Num(); ++i)
	{
		GEngine->AddOnScreenDebugMessage(AdaptiveMusicDebugBaseKey + i, 0.0f, FColor::Cyan, Lines[i]);
	}
#endif
}

// ---------------------------------------------------------------------------------------------------------
// Console commands (not in shipping)
// ---------------------------------------------------------------------------------------------------------

#if !UE_BUILD_SHIPPING

static FGameplayTag ParseMusicTagArg(const TArray<FString>& Args)
{
	if (Args.IsEmpty())
	{
		UE_LOG(LogAdaptiveMusic, Warning, TEXT("Missing tag argument."));
		return FGameplayTag();
	}
	const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(FName(*Args[0]), /*ErrorIfNotFound=*/false);
	if (!Tag.IsValid())
	{
		UE_LOG(LogAdaptiveMusic, Warning, TEXT("Unknown gameplay tag '%s'."), *Args[0]);
	}
	return Tag;
}

static FAutoConsoleCommandWithWorldAndArgs GAdaptiveMusicAddTagCmd(
	TEXT("AdaptiveMusic.AddTag"),
	TEXT("AdaptiveMusic.AddTag <Tag>: adds a local music context tag (counted)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (UAdaptiveMusicSubsystem* Subsystem = UAdaptiveMusicSubsystem::Get(World))
		{
			Subsystem->AddContextTag(ParseMusicTagArg(Args));
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GAdaptiveMusicRemoveTagCmd(
	TEXT("AdaptiveMusic.RemoveTag"),
	TEXT("AdaptiveMusic.RemoveTag <Tag>: removes one count of a local music context tag."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (UAdaptiveMusicSubsystem* Subsystem = UAdaptiveMusicSubsystem::Get(World))
		{
			Subsystem->RemoveContextTag(ParseMusicTagArg(Args));
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GAdaptiveMusicSetFocusValueCmd(
	TEXT("AdaptiveMusic.SetFocusValue"),
	TEXT("AdaptiveMusic.SetFocusValue <Tag> <Float>: local override of a focus-side value (e.g. Music.Value.HealthPct 0.3)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (UAdaptiveMusicSubsystem* Subsystem = UAdaptiveMusicSubsystem::Get(World))
		{
			const FGameplayTag Tag = ParseMusicTagArg(Args);
			if (Tag.IsValid() && Args.Num() >= 2)
			{
				Subsystem->SetDebugFocusValue(Tag, FCString::Atof(*Args[1]));
			}
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GAdaptiveMusicDumpCmd(
	TEXT("AdaptiveMusic.Dump"),
	TEXT("AdaptiveMusic.Dump: logs the adaptive music state."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (const UAdaptiveMusicSubsystem* Subsystem = UAdaptiveMusicSubsystem::Get(World))
		{
			TArray<FString> Lines;
			Subsystem->BuildDebugLines(Lines);
			for (const FString& Line : Lines)
			{
				UE_LOG(LogAdaptiveMusic, Log, TEXT("%s"), *Line);
			}
		}
	}));

#endif // !UE_BUILD_SHIPPING
