// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#include "AdaptiveMusicSubsystem.h"

#include "AdaptiveMusicComponent.h"
#include "AdaptiveMusicLevelSettings.h"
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
	bActive = NewWorld && NewWorld->IsGameWorld() && NewWorld->GetNetMode() != NM_DedicatedServer;
	UE_LOG(LogAdaptiveMusic, Log, TEXT("Music subsystem %s in %s (NetMode %d)"), bActive ? TEXT("active") : TEXT("inactive"),
		*GetNameSafe(NewWorld), NewWorld ? static_cast<int32>(NewWorld->GetNetMode()) : -1);

	WorldChangedTime = MusicTime;
	MusicComponents.RemoveAll([](const TWeakObjectPtr<UAdaptiveMusicComponent>& Weak) { return !Weak.IsValid(); });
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
	MusicComponents.Reset();
	OnDesiredSongChanged.Clear();
	OnMixChanged.Clear();
	OnSongChanged.Clear();
	OnSectionChanged.Clear();

	Super::Deinitialize();
}

bool UAdaptiveMusicSubsystem::IsTickable() const
{
	// Ticks without a world to notice the next one, and to play out the level-change grace period.
	return !IsTemplate();
}

TStatId UAdaptiveMusicSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UAdaptiveMusicSubsystem, STATGROUP_Tickables);
}

// ---------------------------------------------------------------------------------------------------------
// Music components and the local player
// ---------------------------------------------------------------------------------------------------------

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

APlayerController* UAdaptiveMusicSubsystem::GetLocalPlayerController() const
{
	const UWorld* World = GetWorld();
	APlayerController* PlayerController = World ? World->GetFirstPlayerController() : nullptr;
	return (PlayerController && PlayerController->IsLocalController()) ? PlayerController : nullptr;
}

void UAdaptiveMusicSubsystem::RefreshLocalPlayer()
{
	MusicComponents.RemoveAll([](const TWeakObjectPtr<UAdaptiveMusicComponent>& Weak) { return !Weak.IsValid(); });

	// The player is always part of the music: their tags are read every tick (ability system, player state,
	// controller), plus the tags pushed into the Music components of their own things.
	FGameplayTagContainer Tags;
	if (const APlayerController* PlayerController = GetLocalPlayerController())
	{
		Tags = UAdaptiveMusicComponent::GatherActorTags(PlayerController);
		for (const TWeakObjectPtr<UAdaptiveMusicComponent>& Weak : MusicComponents)
		{
			const UAdaptiveMusicComponent* Component = Weak.Get();
			const APlayerState* OwningPlayer = Component ? Component->GetOwningPlayer() : nullptr;
			if (Component && (Component->GetOwner() == PlayerController || (OwningPlayer && OwningPlayer == PlayerController->PlayerState)))
			{
				Tags.AppendTags(Component->GetOwnerTags());
			}
		}
	}
	if (!Tags.HasAllExact(LocalPlayerTags) || !LocalPlayerTags.HasAllExact(Tags))
	{
		LocalPlayerTags = MoveTemp(Tags);
		bStatusDirty = true;
	}
}

UAdaptiveMusicLevelSettings* UAdaptiveMusicSubsystem::GetLevelMusic() const
{
	return LevelMusic.Get();
}

void UAdaptiveMusicSubsystem::RefreshLevelMusic()
{
	FString Source;
	UAdaptiveMusicLevelSettings* Found = UAdaptiveMusicLevelSettings::FindForWorld(GetWorld(), &Source);
	if (Found != LevelMusic.Get() || Source != LevelMusicSource)
	{
		LevelMusic = Found;
		LevelMusicSource = Source;
		bStatusDirty = true;
		if (Found)
		{
			AddMusicEvent(EAdaptiveMusicEventKind::Info, FString::Printf(TEXT("Level music is %s (%s), from %s"),
				*GetNameSafe(Found), Found->Song ? *DisplayName(Found->Song) : TEXT("no song"), *Source));
		}
		else
		{
			AddMusicEvent(EAdaptiveMusicEventKind::Info, TEXT("This level has no level music"));
		}
	}
}

// ---------------------------------------------------------------------------------------------------------
// Song selection and mix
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

	// The level's own song (Adaptive Music Level Settings). Oldest possible order: on equal priority any Adaptive Music
	// component entry wins over it.
	if (const UAdaptiveMusicLevelSettings* Level = LevelMusic.Get(); Level && Level->Song)
	{
		FCandidate Candidate;
		Candidate.Song = Level->Song;
		Candidate.Priority = Level->GetPriority();
		Candidate.Order = -1.0e18;
		Candidate.Transition = Level->GetTransition();
		Candidate.Reason = FString::Printf(TEXT("it is the level music (%s, from %s)"), *GetNameSafe(Level), *LevelMusicSource);
		if (Level->State.IsValid())
		{
			Candidate.Reason += FString::Printf(TEXT(", %s"), *LayerName(Level->State));
		}
		Consider(MoveTemp(Candidate));
	}

	// Every entry that applies, of every Music component playing for the local player, may ask for a song.
	const APlayerController* LocalPlayer = GetLocalPlayerController();
	for (const TWeakObjectPtr<UAdaptiveMusicComponent>& Weak : MusicComponents)
	{
		const UAdaptiveMusicComponent* Component = Weak.Get();
		if (!Component || !Component->HasActiveEntries() || !Component->IsForPlayer(LocalPlayer))
		{
			continue;
		}
		for (int32 EntryIndex = 0; EntryIndex < Component->Entries.Num(); ++EntryIndex)
		{
			const FAdaptiveMusicEntry& Entry = Component->Entries[EntryIndex];
			if (!Entry.Song || !Component->IsEntryActive(EntryIndex))
			{
				continue;
			}
			FCandidate Candidate;
			Candidate.Song = Entry.Song;
			Candidate.Priority = Component->GetEntryPriority(EntryIndex);
			Candidate.Order = Component->GetEntryActiveSince(EntryIndex);
			Candidate.Transition = Component->GetEntryTransition(EntryIndex);
			Candidate.Reason = Entry.State.IsValid()
				? FString::Printf(TEXT("%s, %s"), *DescribeEntryCause(*Component, EntryIndex), *LayerName(Entry.State))
				: DescribeEntryCause(*Component, EntryIndex);
			Consider(MoveTemp(Candidate));
		}
	}

	FAdaptiveMusicDesiredSong NewDesired;
	if (Best.IsSet())
	{
		NewDesired.Song = Best->Song;
		NewDesired.Transition = Best->Transition;
		NewDesired.Priority = Best->Priority;
		NewDesired.Reason = Best->Reason;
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
	DesiredSong = NewDesired;

	if (bSongChanged)
	{
		UE_LOG(LogAdaptiveMusic, Log, TEXT("Desired song -> %s (%s)"), *GetNameSafe(DesiredSong.Song), *DesiredSong.Reason);
		if (DesiredSong.Song)
		{
			AddMusicEvent(EAdaptiveMusicEventKind::Song, FString::Printf(TEXT("%s plays because %s, priority %d"),
				*DisplayName(DesiredSong.Song), *DesiredSong.Reason, DesiredSong.Priority));
		}
		else
		{
			AddMusicEvent(EAdaptiveMusicEventKind::Song, TEXT("Music stops because nothing asks for a song"));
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
	LayerAskers.Reset();
	EffectAskers.Reset();
	LayerOffAskers.Reset();
	VariantAskers.Reset();
	TArray<bool> JumpStillAsked;
	JumpStillAsked.Init(false, JumpRequests.Num());

	const UAdaptiveMusicSongDefinition* Song = DesiredSong.Song;
	if (Song)
	{
		const int32 NumLayers = Song->Layers.Num();
		const bool bSameSong = MixSong.Get() == Song && MixState.Layers.Num() == NumLayers;

		// 1. The song's defaults. A layer keeps the timing of whoever changed it last, so it also turns off on their beat.
		NewMix.Layers.SetNum(NumLayers);
		LayerAskers.SetNum(NumLayers);
		LayerOffAskers.SetNum(NumLayers);
		VariantAskers.SetNum(NumLayers);
		// The winning variant request per layer: priority, then most recent.
		TArray<int32> VariantChoice;
		TArray<int32> VariantPriority;
		TArray<double> VariantSince;
		TArray<const FAdaptiveMusicEntry*> VariantEntry;
		VariantChoice.Init(INDEX_NONE, NumLayers);
		VariantPriority.Init(0, NumLayers);
		VariantSince.Init(0.0, NumLayers);
		VariantEntry.Init(nullptr, NumLayers);
		for (int32 LayerIndex = 0; LayerIndex < NumLayers; ++LayerIndex)
		{
			const FAdaptiveMusicLayer& Layer = Song->Layers[LayerIndex];
			FAdaptiveMusicLayerMixState& State = NewMix.Layers[LayerIndex];
			State.bEnabled = Layer.bStartEnabled;
			State.VariantIndex = Layer.DefaultVariant.IsValid() ? Song->FindVariantIndex(LayerIndex, Layer.DefaultVariant) : INDEX_NONE;
			if (State.VariantIndex == INDEX_NONE && !Layer.Variants.IsEmpty())
			{
				State.VariantIndex = 0;
			}
			State.CutoffHz = Layer.DefaultCutoffHz;
			State.GainDb = Layer.DefaultGainDb;
			if (bSameSong)
			{
				State.Quantization = MixState.Layers[LayerIndex].Quantization;
				State.FadeTime = MixState.Layers[LayerIndex].FadeTime;
			}
		}

		// 2. Layers and effects asked for by the entries that apply (Music components playing for the local player).
		// Layers the song doesn't have are ignored; muffles take the lowest cutoff, volume changes add up.
		const APlayerController* LocalPlayer = GetLocalPlayerController();
		for (const TWeakObjectPtr<UAdaptiveMusicComponent>& Weak : MusicComponents)
		{
			const UAdaptiveMusicComponent* Component = Weak.Get();
			if (!Component || !Component->HasActiveEntries() || !Component->IsForPlayer(LocalPlayer))
			{
				continue;
			}
			for (int32 EntryIndex = 0; EntryIndex < Component->Entries.Num(); ++EntryIndex)
			{
				const FAdaptiveMusicEntry& Entry = Component->Entries[EntryIndex];
				if (!Component->IsEntryActive(EntryIndex) || !Entry.AppliesInSong(Song))
				{
					continue;
				}
				const FAsker Asker{ Component, EntryIndex };
				for (const FGameplayTag& LayerTag : Entry.Layers)
				{
					const int32 LayerIndex = Song->FindLayerIndex(LayerTag);
					if (!NewMix.Layers.IsValidIndex(LayerIndex))
					{
						continue;
					}
					FAdaptiveMusicLayerMixState& State = NewMix.Layers[LayerIndex];
					State.bEnabled = true;
					if (State.VariantIndex == INDEX_NONE && !Song->Layers[LayerIndex].Variants.IsEmpty())
					{
						State.VariantIndex = 0;
					}
					State.Quantization = Entry.Quantization;
					State.FadeTime = Entry.FadeTime;
					LayerAskers[LayerIndex].Add(Asker);
				}
				if (!Entry.Effect.IsEmpty())
				{
					for (int32 LayerIndex = 0; LayerIndex < NumLayers; ++LayerIndex)
					{
						if (!Entry.Effect.OnlyLayers.IsEmpty() && !Entry.Effect.OnlyLayers.HasTagExact(Song->Layers[LayerIndex].LayerTag))
						{
							continue;
						}
						FAdaptiveMusicLayerMixState& State = NewMix.Layers[LayerIndex];
						if (Entry.Effect.bMuffle)
						{
							State.CutoffHz = FMath::Min(State.CutoffHz, Entry.Effect.MuffleCutoffHz);
						}
						State.GainDb += Entry.Effect.GainDb;
						State.Quantization = Entry.Quantization;
						State.FadeTime = Entry.FadeTime;
					}
					EffectAskers.Add(Asker);
				}
				for (const FGameplayTag& LayerTag : Entry.LayersOff)
				{
					const int32 LayerIndex = Song->FindLayerIndex(LayerTag);
					if (LayerOffAskers.IsValidIndex(LayerIndex))
					{
						LayerOffAskers[LayerIndex].Add(Asker);
					}
				}
				for (const FAdaptiveMusicVariantChoice& Choice : Entry.Variants)
				{
					const int32 LayerIndex = Song->FindLayerIndex(Choice.Layer);
					const int32 VariantIndex = NewMix.Layers.IsValidIndex(LayerIndex) ? Song->FindVariantIndex(LayerIndex, Choice.Variant) : INDEX_NONE;
					if (VariantIndex == INDEX_NONE)
					{
						continue;
					}
					const int32 Priority = Component->GetEntryPriority(EntryIndex);
					const double Since = Component->GetEntryActiveSince(EntryIndex);
					if (!VariantEntry[LayerIndex] || Priority > VariantPriority[LayerIndex]
						|| (Priority == VariantPriority[LayerIndex] && Since >= VariantSince[LayerIndex]))
					{
						VariantChoice[LayerIndex] = VariantIndex;
						VariantPriority[LayerIndex] = Priority;
						VariantSince[LayerIndex] = Since;
						VariantEntry[LayerIndex] = &Entry;
						VariantAskers[LayerIndex] = Asker;
					}
				}
				if (Entry.GoToSection.IsValid() && Song->FindSection(Entry.GoToSection))
				{
					const int32 Found = JumpRequests.IndexOfByPredicate([&](const FJumpRequest& Request)
					{
						return Request.Component.Get() == Component && Request.EntryIndex == EntryIndex && Request.Song.Get() == Song;
					});
					if (Found != INDEX_NONE)
					{
						JumpStillAsked[Found] = true;
					}
					else
					{
						// A new start: jump once (kept while the entry applies so the jump can wait for its beat).
						FJumpRequest& Request = JumpRequests.AddDefaulted_GetRef();
						Request.Component = Component;
						Request.EntryIndex = EntryIndex;
						Request.Song = Song;
						Request.Section = Entry.GoToSection;
						Request.Quantization = Entry.Quantization;
						Request.Time = Now;
						JumpStillAsked.Add(true);
						// Playback never restarts the section that's already playing, so don't claim a jump then.
						const bool bAlreadyThere = PlaybackDebug.CurrentSong.Get() == Song && PlaybackDebug.CurrentSection == Entry.GoToSection;
						if (bAlreadyThere)
						{
							AddMusicEvent(EAdaptiveMusicEventKind::Info, FString::Printf(TEXT("Already in %s, no jump (%s)"),
								*LayerName(Entry.GoToSection), *DescribeEntryCause(*Component, EntryIndex)));
						}
						else
						{
							AddMusicEvent(EAdaptiveMusicEventKind::Section, FString::Printf(TEXT("Jump to %s because %s"),
								*LayerName(Entry.GoToSection), *DescribeEntryCause(*Component, EntryIndex)));
						}
					}
				}
			}
		}

		// Variants: the winning request, else the layer's default. Its timing applies only when the variant changes.
		for (int32 LayerIndex = 0; LayerIndex < NumLayers; ++LayerIndex)
		{
			FAdaptiveMusicLayerMixState& State = NewMix.Layers[LayerIndex];
			if (VariantChoice[LayerIndex] != INDEX_NONE)
			{
				State.VariantIndex = VariantChoice[LayerIndex];
				if (!bSameSong || MixState.Layers[LayerIndex].VariantIndex != State.VariantIndex)
				{
					State.Quantization = VariantEntry[LayerIndex]->Quantization;
					State.FadeTime = VariantEntry[LayerIndex]->FadeTime;
				}
			}
		}

		// Layers Off win over any entry that turns a layer on.
		for (int32 LayerIndex = 0; LayerIndex < NumLayers; ++LayerIndex)
		{
			if (LayerOffAskers[LayerIndex].IsEmpty())
			{
				continue;
			}
			FAdaptiveMusicLayerMixState& State = NewMix.Layers[LayerIndex];
			State.bEnabled = false;
			const FAsker& First = LayerOffAskers[LayerIndex][0];
			if (const UAdaptiveMusicComponent* OffComponent = First.Component.Get(); OffComponent && OffComponent->Entries.IsValidIndex(First.EntryIndex)
				&& (!bSameSong || MixState.Layers[LayerIndex].bEnabled))
			{
				State.Quantization = OffComponent->Entries[First.EntryIndex].Quantization;
				State.FadeTime = OffComponent->Entries[First.EntryIndex].FadeTime;
			}
		}

		// 3. Suppression: a variant can silence other layers while it plays (Variant > Suppress Layers). A suppressed
		// layer keeps its own state, so it returns exactly as it was.
		const TArray<FAdaptiveMusicLayerMixState> BeforeSuppression = NewMix.Layers;
		for (int32 SuppressorIndex = 0; SuppressorIndex < NumLayers; ++SuppressorIndex)
		{
			const FAdaptiveMusicLayerMixState& Suppressor = BeforeSuppression[SuppressorIndex];
			const FAdaptiveMusicLayer& SuppressorLayer = Song->Layers[SuppressorIndex];
			if (!Suppressor.bEnabled || !SuppressorLayer.Variants.IsValidIndex(Suppressor.VariantIndex))
			{
				continue;
			}
			const FAdaptiveMusicLayerVariant& Variant = SuppressorLayer.Variants[Suppressor.VariantIndex];
			if (Variant.SuppressLayers.IsEmpty())
			{
				continue;
			}
			for (int32 TargetIndex = 0; TargetIndex < NumLayers; ++TargetIndex)
			{
				if (TargetIndex == SuppressorIndex || !Song->Layers[TargetIndex].LayerTag.MatchesAny(Variant.SuppressLayers))
				{
					continue;
				}
				FAdaptiveMusicLayerMixState& Target = NewMix.Layers[TargetIndex];
				// Lowest SuppressGainDb wins when several variants hit one layer.
				if (Target.SuppressedBy == INDEX_NONE || Variant.SuppressGainDb < Target.SuppressGainDb)
				{
					Target.SuppressGainDb = Variant.SuppressGainDb;
					Target.SuppressedBy = SuppressorIndex;
					// The change belongs to the suppressor: use its quantization and fade.
					Target.Quantization = Suppressor.Quantization;
					Target.FadeTime = Suppressor.FadeTime;
				}
			}
		}
	}

	// Section jumps: drop the ones whose entry stopped (or whose song isn't wanted any more); the newest one left is
	// the pending jump (playback acts on it once, at its quantization).
	for (int32 Index = JumpRequests.Num() - 1; Index >= 0; --Index)
	{
		if (!JumpStillAsked.IsValidIndex(Index) || !JumpStillAsked[Index])
		{
			JumpRequests.RemoveAt(Index);
		}
	}
	const FJumpRequest* Newest = nullptr;
	for (const FJumpRequest& Request : JumpRequests)
	{
		if (Request.Song.Get() == Song && (!Newest || Request.Time >= Newest->Time))
		{
			Newest = &Request;
		}
	}
	if (Newest)
	{
		NewMix.PendingSection = Newest->Section;
		NewMix.PendingSectionQuantization = Newest->Quantization;
	}

	MixSong = Song;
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

	RefreshLocalPlayer();
	RefreshLevelMusic();
	TrackCauses();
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

	OutLines.Add(FString::Printf(TEXT("MUSIC song: desired=%s (%s, priority %d) current=%s"),
		*GetNameSafe(Song), *DesiredSong.Reason, DesiredSong.Priority, *GetNameSafe(PlaybackDebug.CurrentSong)));
	OutLines.Add(FString::Printf(TEXT("MUSIC section: %s  bar.beat: %d.%.1f"), *PlaybackDebug.CurrentSection.ToString(), PlaybackDebug.Bar, PlaybackDebug.Beat));

	// Music components with entries that apply, for the local player.
	const APlayerController* LocalPlayer = GetLocalPlayerController();
	int32 NumIdle = 0;
	for (const TWeakObjectPtr<UAdaptiveMusicComponent>& Weak : MusicComponents)
	{
		const UAdaptiveMusicComponent* Component = Weak.Get();
		if (!Component)
		{
			continue;
		}
		if (!Component->HasActiveEntries() || !Component->IsForPlayer(LocalPlayer))
		{
			++NumIdle;
			continue;
		}
		TArray<FString> Names;
		for (const FName& Name : Component->GetActiveEntryNames())
		{
			Names.Add(Name.ToString());
		}
		OutLines.Add(FString::Printf(TEXT("MUSIC component %s on %s: [%s]"), *Component->GetName(), *GetNameSafe(Component->GetOwner()),
			*FString::Join(Names, TEXT(", "))));
	}
	OutLines.Add(FString::Printf(TEXT("MUSIC components idle: %d"), NumIdle));
	OutLines.Add(FString::Printf(TEXT("MUSIC player tags: [%s]"), *LocalPlayerTags.ToStringSimple()));

	// Layers.
	if (Song)
	{
		for (int32 i = 0; i < Song->Layers.Num() && i < MixState.Layers.Num(); ++i)
		{
			const FAdaptiveMusicLayer& Layer = Song->Layers[i];
			const FAdaptiveMusicLayerMixState& State = MixState.Layers[i];

			const FString VariantName = Layer.Variants.IsValidIndex(State.VariantIndex) ? Layer.Variants[State.VariantIndex].VariantTag.ToString() : TEXT("-");
			FString Line = FString::Printf(TEXT("MUSIC [%s] %s var=%s cutoff=%.0f gain=%.1fdB because=%s"),
				*Layer.LayerTag.ToString(), State.bEnabled ? TEXT("ON ") : TEXT("off"), *VariantName,
				State.CutoffHz, State.GainDb, *DescribeLayerCause(i));

			if (State.SuppressedBy != INDEX_NONE && Song->Layers.IsValidIndex(State.SuppressedBy))
			{
				Line += FString::Printf(TEXT(" SUPPRESSED by %s %.0fdB"), *Song->Layers[State.SuppressedBy].LayerTag.ToString(), State.SuppressGainDb);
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
