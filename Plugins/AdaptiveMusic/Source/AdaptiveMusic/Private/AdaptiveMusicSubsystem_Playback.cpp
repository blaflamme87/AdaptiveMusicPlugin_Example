// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

// Playback half of UAdaptiveMusicSubsystem: one MetaSound (+ music clock) per song, driven with the inputs
// the generated graph exposes (Play, Stop, Seek, SeekBar, Gains, Cutoffs, FadeTime, LoopEnabled, RegionLoop,
// RegionStartBar, RegionEndBar; output MIDI Clock). The graph is built by AdaptiveMusicEditorLibrary.cpp.

#include "AdaptiveMusicSubsystem.h"

#include "AdaptiveMusicSettings.h"
#include "AdaptiveMusicSongDefinition.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "HarmonixMetasound/Components/MusicClockComponent.h"
#include "HarmonixMidi/BarMap.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundClass.h"

namespace AdaptiveMusicPlayback
{
	// MetaSound input names (see the prototype notes).
	static const FName InputPlay(TEXT("Play"));
	static const FName InputSeek(TEXT("Seek"));
	static const FName InputSeekBar(TEXT("SeekBar"));
	static const FName InputGains(TEXT("Gains"));
	static const FName InputCutoffs(TEXT("Cutoffs"));
	static const FName InputFadeTime(TEXT("FadeTime"));
	static const FName InputLoopEnabled(TEXT("LoopEnabled"));
	static const FName InputRegionLoop(TEXT("RegionLoop"));
	static const FName InputRegionStartBar(TEXT("RegionStartBar"));
	static const FName InputRegionEndBar(TEXT("RegionEndBar"));
	static const FName OutputMidiClock(TEXT("MIDI Clock"));

	/** Gap between creating the player and sending Seek (the graph must exist before triggers reach it). */
	constexpr double SeekDelaySeconds = 0.05;
	/** Gap between Seek and the Play trigger (the prototype was tested with ~0.3 s). */
	constexpr double PlayDelaySeconds = 0.3;
	/** If the clock isn't running this long after the Play trigger, the trigger is sent again. */
	constexpr double VerifyTimeoutSeconds = 1.0;
	constexpr int32 MaxPlayKicks = 3;
	/** Extra time an outgoing player lives after its fade (spec: fade + 0.5 s). */
	constexpr double OutgoingGraceSeconds = 0.5;
	/** After a section jump the clock still reports the old bar for a moment. */
	constexpr double SectionHoldSeconds = 0.2;
	constexpr float MinFadeSeconds = 0.01f;
	constexpr float SilenceDb = -80.0f;
	constexpr double FailedStartRetrySeconds = 5.0;
	/** A resume this close to the end of a looping section (bars left, counting the resumed bar) starts the section over. */
	constexpr int32 MinResumeBarsLeft = 2;
}

bool UAdaptiveMusicSubsystem::FBoundaries::IsDue(EAdaptiveMusicQuantization Quantization) const
{
	// Nothing to wait for when there is no running clock to measure against.
	if (Quantization == EAdaptiveMusicQuantization::Immediate || !bClockRunning)
	{
		return true;
	}

	switch (Quantization)
	{
	case EAdaptiveMusicQuantization::Beat:       return bBeat;
	case EAdaptiveMusicQuantization::Bar:        return bBar;
	case EAdaptiveMusicQuantization::Phrase:     return bPhrase;
	case EAdaptiveMusicQuantization::SectionEnd: return bSectionEnd;
	default:                                 return true;
	}
}

USoundClass* UAdaptiveMusicSubsystem::GetMusicSoundClass()
{
	if (!MusicSoundClass)
	{
		const TSoftObjectPtr<USoundClass>& SoundClassPtr = UAdaptiveMusicSettings::Get()->MusicSoundClass;
		MusicSoundClass = SoundClassPtr.LoadSynchronous();
		if (!MusicSoundClass && !SoundClassPtr.IsNull() && !bWarnedMusicSoundClass)
		{
			bWarnedMusicSoundClass = true;
			UE_LOG(LogAdaptiveMusic, Warning, TEXT("Sound class %s not found; music plays on the MetaSound's own sound class."), *SoundClassPtr.ToString());
		}
	}
	return MusicSoundClass;
}

// ---------------------------------------------------------------------------------------------------------
// Per tick
// ---------------------------------------------------------------------------------------------------------

void UAdaptiveMusicSubsystem::TickPlayback(double Now)
{
	if (OutgoingPlayer.IsValid() && Now >= OutgoingPlayer.DestroyTime)
	{
		DestroyPlayer(OutgoingPlayer);
	}

	FBoundaries Boundaries;
	if (CurrentPlayer.IsValid())
	{
		UpdateStartSequence(CurrentPlayer, Now);
		Boundaries = UpdateClock(CurrentPlayer);
		UpdateSections(CurrentPlayer, Boundaries, Now);

		// The evaluated mix belongs to the desired song: only apply it to a player of that song.
		if (CurrentPlayer.Song == DesiredSong.Song)
		{
			ApplyMix(CurrentPlayer, MixState, Boundaries);
		}
	}

	UpdateSongSwitch(Now, Boundaries);
	PublishPlaybackDebug();
}

UAdaptiveMusicSubsystem::FBoundaries UAdaptiveMusicSubsystem::UpdateClock(FAdaptiveMusicPlayer& Player)
{
	FBoundaries Boundaries;
	if (!Player.Clock || !Player.Song || Player.Clock->GetState() != EMusicClockState::Running)
	{
		return Boundaries;
	}

	const FMusicTimestamp Timestamp = Player.Clock->GetCurrentTimestamp();
	int32 NewBar = FMath::Max(1, Timestamp.Bar);
	const int32 NewBeatInt = FMath::FloorToInt(Timestamp.Beat);

	// The MetaSound wraps a region when its clock reaches RegionEndBar, but the clock can report RegionEndBar
	// for a frame before the wrap shows up. Read that as the wrap itself: otherwise the section after the loop
	// flickers in for a frame (spurious section change and region resend), and a pending SectionEnd jump to that
	// very section is taken as already done and dropped (e.g. Phase1 loop -> Phase2 never happens).
	if (Player.bRegionSent && Player.bSentRegionLoop && NewBar == Player.SentRegionEnd
		&& Player.PrevBar >= Player.SentRegionStart && Player.PrevBar < Player.SentRegionEnd)
	{
		NewBar = Player.SentRegionStart;
	}

	Player.Bar = NewBar;
	Player.Beat = Timestamp.Beat;

	// Boundaries are found by comparing with the previous tick; the first reading only primes the comparison.
	// Section/Beat/Bar events therefore arrive up to one game frame (plus the clock's own latency) late.
	if (Player.PrevBar > 0)
	{
		Boundaries.bClockRunning = true;
		Boundaries.bBar = (NewBar != Player.PrevBar);
		Boundaries.bBeat = Boundaries.bBar || (NewBeatInt != Player.PrevBeatInt);

		if (Boundaries.bBar)
		{
			const int32 BarsPerPhrase = FMath::Max(1, Player.Song->BarsPerPhrase);
			Boundaries.bPhrase = (((NewBar - 1) % BarsPerPhrase) == 0);

			const FAdaptiveMusicSection* NewSection = Player.Song->BarToSection(NewBar);
			const FAdaptiveMusicSection* OldSection = Player.Song->BarToSection(Player.PrevBar);
			Boundaries.bSectionEnd = (NewBar < Player.PrevBar)	// the song or a section loop wrapped
				|| (NewSection != OldSection)
				|| (NewSection && NewBar == NewSection->StartBar);
		}
	}

	Player.PrevBar = NewBar;
	Player.PrevBeatInt = NewBeatInt;
	return Boundaries;
}

void UAdaptiveMusicSubsystem::UpdateStartSequence(FAdaptiveMusicPlayer& Player, double Now)
{
	using namespace AdaptiveMusicPlayback;

	if (!Player.Component)
	{
		return;
	}

	switch (Player.Stage)
	{
	case EAdaptiveMusicPlayerStage::WaitingForSeek:
		if (Now - Player.StageTime >= SeekDelaySeconds)
		{
			if (Player.StartBar != 1)
			{
				// Seek BEFORE Play: the prototype landed on the right bar this way (SeekBar first, then the trigger).
				Player.Component->SetIntParameter(InputSeekBar, Player.StartBar);
				Player.Component->SetTriggerParameter(InputSeek);
				Player.Stage = EAdaptiveMusicPlayerStage::WaitingForPlay;
			}
			else
			{
				Player.Component->SetTriggerParameter(InputPlay);
				++Player.KickAttempts;
				Player.Stage = EAdaptiveMusicPlayerStage::Verifying;
			}
			Player.StageTime = Now;
		}
		break;

	case EAdaptiveMusicPlayerStage::WaitingForPlay:
		if (Now - Player.StageTime >= PlayDelaySeconds)
		{
			Player.Component->SetTriggerParameter(InputPlay);
			++Player.KickAttempts;
			Player.Stage = EAdaptiveMusicPlayerStage::Verifying;
			Player.StageTime = Now;
		}
		break;

	case EAdaptiveMusicPlayerStage::Verifying:
		if (Player.Clock && Player.Clock->GetState() == EMusicClockState::Running)
		{
			Player.Stage = EAdaptiveMusicPlayerStage::Running;
		}
		else if (Now - Player.StageTime >= VerifyTimeoutSeconds)
		{
			if (Player.KickAttempts < MaxPlayKicks)
			{
				UE_LOG(LogAdaptiveMusic, Warning, TEXT("Music clock of %s is not running %.1fs after Play; sending Play again (%d/%d)."),
					*GetNameSafe(Player.Song), VerifyTimeoutSeconds, Player.KickAttempts + 1, MaxPlayKicks);
				Player.Component->SetTriggerParameter(InputPlay);
				++Player.KickAttempts;
				Player.StageTime = Now;
			}
			else
			{
				UE_LOG(LogAdaptiveMusic, Error, TEXT("Music clock of %s never started running; giving up on the start sequence."), *GetNameSafe(Player.Song));
				Player.Stage = EAdaptiveMusicPlayerStage::Running;
			}
		}
		break;

	case EAdaptiveMusicPlayerStage::Running:
	default:
		break;
	}
}

// ---------------------------------------------------------------------------------------------------------
// Sections
// ---------------------------------------------------------------------------------------------------------

void UAdaptiveMusicSubsystem::ApplyRegionForSection(FAdaptiveMusicPlayer& Player, const FAdaptiveMusicSection* Section)
{
	using namespace AdaptiveMusicPlayback;

	if (!Player.Component || !Player.Song)
	{
		return;
	}

	// The MetaSound jumps from RegionEndBar back to RegionStartBar when the clock reaches RegionEndBar.
	//  - looping section:             loop inside the section
	//  - non-looping with NextSection: jump to NextSection exactly at the end of this section
	//  - otherwise:                    no region, the song plays on linearly (and wraps via LoopEnabled)
	bool bLoop = false;
	int32 StartBar = 1;
	int32 EndBar = 1;
	if (Section)
	{
		if (Section->bLoop)
		{
			bLoop = true;
			StartBar = Section->StartBar;
			EndBar = Section->StartBar + Section->LengthBars;
		}
		else if (const FAdaptiveMusicSection* Next = Section->NextSection.IsValid() ? Player.Song->FindSection(Section->NextSection) : nullptr)
		{
			bLoop = true;
			StartBar = Next->StartBar;
			EndBar = Section->StartBar + Section->LengthBars;
		}
	}

	if (Player.bRegionSent && Player.bSentRegionLoop == bLoop && (!bLoop || (Player.SentRegionStart == StartBar && Player.SentRegionEnd == EndBar)))
	{
		return;
	}

	if (bLoop)
	{
		// Bars first, then enable.
		Player.Component->SetIntParameter(InputRegionStartBar, StartBar);
		Player.Component->SetIntParameter(InputRegionEndBar, EndBar);
	}
	Player.Component->SetBoolParameter(InputRegionLoop, bLoop);

	Player.bRegionSent = true;
	Player.bSentRegionLoop = bLoop;
	Player.SentRegionStart = StartBar;
	Player.SentRegionEnd = EndBar;
}

void UAdaptiveMusicSubsystem::UpdateSections(FAdaptiveMusicPlayer& Player, const FBoundaries& Boundaries, double Now)
{
	using namespace AdaptiveMusicPlayback;

	if (!Player.Song || Player.Bar <= 0)
	{
		return;
	}

	// 1. Which section is the clock in?
	if (Boundaries.bClockRunning && Now >= Player.SectionHoldUntil)
	{
		const FAdaptiveMusicSection* Section = Player.Song->BarToSection(Player.Bar);
		const FGameplayTag NewTag = Section ? Section->SectionTag : FGameplayTag();
		if (NewTag != Player.CurrentSection)
		{
			const FGameplayTag OldTag = Player.CurrentSection;
			Player.CurrentSection = NewTag;
			ApplyRegionForSection(Player, Section);
			OnSectionChanged.Broadcast(Player.Song, OldTag, NewTag);
		}
	}

	// 2. Section jump requested by a rule (edge triggered: acted on once per request).
	const FGameplayTag Pending = (Player.Song == DesiredSong.Song) ? MixState.PendingSection : FGameplayTag();
	if (!Pending.IsValid())
	{
		Player.HandledPendingSection = FGameplayTag();
		Player.WaitingSection = FGameplayTag();
	}
	else if (Pending != Player.HandledPendingSection)
	{
		Player.HandledPendingSection = Pending;
		Player.WaitingSection = Pending;
		Player.WaitingSectionQuantization = MixState.PendingSectionQuantization;
	}

	if (Player.WaitingSection.IsValid() && Player.Stage == EAdaptiveMusicPlayerStage::Running && Boundaries.IsDue(Player.WaitingSectionQuantization))
	{
		const FAdaptiveMusicSection* Target = Player.Song->FindSection(Player.WaitingSection);
		const FGameplayTag TargetTag = Player.WaitingSection;
		Player.WaitingSection = FGameplayTag();

		if (!Target)
		{
			UE_LOG(LogAdaptiveMusic, Warning, TEXT("%s has no section %s to go to."), *GetNameSafe(Player.Song), *TargetTag.ToString());
		}
		else if (Target->SectionTag != Player.CurrentSection)
		{
			// Set the new section's loop first so the jump can never run into the old section's end bar.
			ApplyRegionForSection(Player, Target);
			Player.Component->SetIntParameter(InputSeekBar, Target->StartBar);
			Player.Component->SetTriggerParameter(InputSeek);

			const FGameplayTag OldTag = Player.CurrentSection;
			Player.CurrentSection = Target->SectionTag;
			Player.SectionHoldUntil = Now + SectionHoldSeconds;
			Player.PrevBar = 0;	// the bar jumps: don't treat it as a boundary
			OnSectionChanged.Broadcast(Player.Song, OldTag, Target->SectionTag);
		}
	}
}

// ---------------------------------------------------------------------------------------------------------
// Mix
// ---------------------------------------------------------------------------------------------------------

void UAdaptiveMusicSubsystem::SendMix(FAdaptiveMusicPlayer& Player, float FadeTime)
{
	using namespace AdaptiveMusicPlayback;

	const UAdaptiveMusicSongDefinition* Song = Player.Song;
	if (!Song || !Player.Component || Player.AppliedMix.Layers.Num() != Song->Layers.Num())
	{
		return;
	}

	TArray<float> Gains;
	Gains.Init(0.0f, Song->GetNumStems());
	TArray<float> Cutoffs;
	Cutoffs.Reserve(Song->Layers.Num());

	for (int32 LayerIndex = 0; LayerIndex < Song->Layers.Num(); ++LayerIndex)
	{
		const FAdaptiveMusicLayer& Layer = Song->Layers[LayerIndex];
		const FAdaptiveMusicLayerMixState& State = Player.AppliedMix.Layers[LayerIndex];

		Cutoffs.Add(State.CutoffHz);

		if (!State.bEnabled || Layer.Variants.IsEmpty())
		{
			continue;
		}

		const int32 VariantIndex = Layer.Variants.IsValidIndex(State.VariantIndex) ? State.VariantIndex : 0;
		const int32 FlatIndex = Song->GetFlatIndex(LayerIndex, VariantIndex);
		if (!Gains.IsValidIndex(FlatIndex))
		{
			continue;
		}

		const float Db = State.GainDb + Layer.Variants[VariantIndex].GainDb + Song->VolumeDb + State.SuppressGainDb;
		Gains[FlatIndex] = (Db <= SilenceDb) ? 0.0f : FMath::Pow(10.0f, Db / 20.0f);
	}

	// FadeTime first: it applies to the Gains that follow.
	Player.Component->SetFloatParameter(InputFadeTime, FadeTime);
	Player.Component->SetFloatArrayParameter(InputGains, Gains);
	Player.Component->SetFloatArrayParameter(InputCutoffs, Cutoffs);
}

void UAdaptiveMusicSubsystem::ApplyMix(FAdaptiveMusicPlayer& Player, const FAdaptiveMusicMixState& Target, const FBoundaries& Boundaries)
{
	using namespace AdaptiveMusicPlayback;

	const int32 NumLayers = Player.Song ? Player.Song->Layers.Num() : 0;
	if (Target.Layers.Num() != NumLayers || Player.AppliedMix.Layers.Num() != NumLayers)
	{
		return;
	}

	FAdaptiveMusicMixState NewApplied = Player.AppliedMix;
	bool bAnyApplied = false;
	float MaxFade = 0.0f;

	for (int32 LayerIndex = 0; LayerIndex < NumLayers; ++LayerIndex)
	{
		const FAdaptiveMusicLayerMixState& Wanted = Target.Layers[LayerIndex];
		const FAdaptiveMusicLayerMixState& Applied = Player.AppliedMix.Layers[LayerIndex];
		FAdaptiveMusicLayerMixState& Out = NewApplied.Layers[LayerIndex];

		// The layer's own state: enabled, variant, cutoff, gain. Timed by the rule that changed it.
		const bool bOwnDiffers = Wanted.bEnabled != Applied.bEnabled
			|| Wanted.VariantIndex != Applied.VariantIndex
			|| !FMath::IsNearlyEqual(Wanted.CutoffHz, Applied.CutoffHz)
			|| !FMath::IsNearlyEqual(Wanted.GainDb, Applied.GainDb);
		if (bOwnDiffers && Boundaries.IsDue(Wanted.Quantization))
		{
			Out.bEnabled = Wanted.bEnabled;
			Out.VariantIndex = Wanted.VariantIndex;
			Out.CutoffHz = Wanted.CutoffHz;
			Out.GainDb = Wanted.GainDb;
			Out.Quantization = Wanted.Quantization;
			Out.FadeTime = Wanted.FadeTime;
			bAnyApplied = true;
			MaxFade = FMath::Max(MaxFade, Wanted.FadeTime);
		}

		// Suppression caused by another layer's variant. It is timed by the SUPPRESSOR's change (or, when the
		// suppression ends, by the layer that was suppressing), so the suppressor and the layers it silences
		// switch in the same update.
		const bool bSuppressDiffers = Wanted.SuppressedBy != Applied.SuppressedBy
			|| !FMath::IsNearlyEqual(Wanted.SuppressGainDb, Applied.SuppressGainDb);
		if (bSuppressDiffers)
		{
			const int32 SourceIndex = (Wanted.SuppressedBy != INDEX_NONE) ? Wanted.SuppressedBy : Applied.SuppressedBy;
			const FAdaptiveMusicLayerMixState& Source = Target.Layers.IsValidIndex(SourceIndex) ? Target.Layers[SourceIndex] : Wanted;
			if (Boundaries.IsDue(Source.Quantization))
			{
				Out.SuppressGainDb = Wanted.SuppressGainDb;
				Out.SuppressedBy = Wanted.SuppressedBy;
				bAnyApplied = true;
				MaxFade = FMath::Max(MaxFade, Source.FadeTime);
			}
		}
	}

	if (bAnyApplied)
	{
		Player.AppliedMix = MoveTemp(NewApplied);
		SendMix(Player, FMath::Max(MaxFade, MinFadeSeconds));
	}
}

void UAdaptiveMusicSubsystem::PublishPlaybackDebug()
{
	FAdaptiveMusicPlaybackDebugInfo Info;
	Info.CurrentSong = CurrentPlayer.Song;
	Info.CurrentSection = CurrentPlayer.CurrentSection;
	Info.Bar = CurrentPlayer.Bar;
	Info.Beat = CurrentPlayer.Beat;

	if (CurrentPlayer.IsValid() && CurrentPlayer.Song == DesiredSong.Song
		&& MixState.Layers.Num() == CurrentPlayer.AppliedMix.Layers.Num())
	{
		for (int32 LayerIndex = 0; LayerIndex < MixState.Layers.Num(); ++LayerIndex)
		{
			const FAdaptiveMusicLayerMixState& Wanted = MixState.Layers[LayerIndex];
			const FAdaptiveMusicLayerMixState& Applied = CurrentPlayer.AppliedMix.Layers[LayerIndex];
			const bool bPending = Wanted.bEnabled != Applied.bEnabled
				|| Wanted.VariantIndex != Applied.VariantIndex
				|| Wanted.SuppressedBy != Applied.SuppressedBy
				|| !FMath::IsNearlyEqual(Wanted.CutoffHz, Applied.CutoffHz)
				|| !FMath::IsNearlyEqual(Wanted.GainDb, Applied.GainDb)
				|| !FMath::IsNearlyEqual(Wanted.SuppressGainDb, Applied.SuppressGainDb);
			Info.LayerPending.Add(bPending);
		}
	}

	if (Info.CurrentSong != PlaybackDebug.CurrentSong || Info.CurrentSection != PlaybackDebug.CurrentSection
		|| Info.Bar != PlaybackDebug.Bar || Info.LayerPending != PlaybackDebug.LayerPending)
	{
		bStatusDirty = true;
	}
	SetPlaybackDebugInfo(Info);
}

// ---------------------------------------------------------------------------------------------------------
// Starting, switching, stopping
// ---------------------------------------------------------------------------------------------------------

int32 UAdaptiveMusicSubsystem::ResolveStartBar(const UAdaptiveMusicSongDefinition& Song, const FAdaptiveMusicStartOptions& Options, double Now, bool bAllowResume) const
{
	auto FromStart = [&Song]() -> int32
	{
		const FAdaptiveMusicSection* Section = Song.StartSection.IsValid() ? Song.FindSection(Song.StartSection) : nullptr;
		return Section ? FMath::Max(1, Section->StartBar) : 1;
	};

	EAdaptiveMusicStartMode Mode = Options.Mode;
	if (Mode == EAdaptiveMusicStartMode::Resume)
	{
		const FAdaptiveMusicRememberedPosition* Remembered = bAllowResume ? RememberedPositions.Find(TWeakObjectPtr<const UAdaptiveMusicSongDefinition>(&Song)) : nullptr;
		if (Remembered && (Now - Remembered->StopTime) <= Options.ResumeExpireSeconds)
		{
			// Only bar-granular seeks exist (SeekBar), so "exact" resumes at the start of the remembered bar.
			int32 Bar = FMath::Max(1, Remembered->Bar);
			const FAdaptiveMusicSection* Section = Song.BarToSection(Bar);
			if (!Section && Options.ResumeSnap == EAdaptiveMusicResumeSnap::Section)
			{
				Bar = 1;	// no section to go back to: the start of the song
			}
			else if (Section)
			{
				// Resuming in the last bars of a looping section plays a few seconds and then loops back to the
				// section's first bar, which sounds like the music restarted. Start at the first bar right away.
				const int32 BarsLeft = Section->StartBar + Section->LengthBars - Bar;
				if (Options.ResumeSnap == EAdaptiveMusicResumeSnap::Section || (Section->bLoop && BarsLeft <= AdaptiveMusicPlayback::MinResumeBarsLeft))
				{
					Bar = Section->StartBar;
				}
			}
			return Bar;
		}
		Mode = (Options.FallbackMode == EAdaptiveMusicStartMode::Resume) ? EAdaptiveMusicStartMode::FromStart : Options.FallbackMode;
	}

	switch (Mode)
	{
	case EAdaptiveMusicStartMode::Section:
		if (const FAdaptiveMusicSection* Section = Song.FindSection(Options.Section))
		{
			return FMath::Max(1, Section->StartBar);
		}
		UE_LOG(LogAdaptiveMusic, Warning, TEXT("Start section %s not found in %s; starting from the start."), *Options.Section.ToString(), *GetNameSafe(&Song));
		return FromStart();

	case EAdaptiveMusicStartMode::Bar:
		return FMath::Max(1, Options.Bar);

	case EAdaptiveMusicStartMode::FromStart:
	default:
		return FromStart();
	}
}

bool UAdaptiveMusicSubsystem::StartSong(UAdaptiveMusicSongDefinition* Song, const FAdaptiveMusicStartOptions& Options, float FadeInTime, double Now)
{
	using namespace AdaptiveMusicPlayback;

	UWorld* World = GetWorld();
	if (!World || !Song)
	{
		return false;
	}
	if (MixState.Layers.Num() != Song->Layers.Num())
	{
		return false;	// the mix of this song isn't evaluated yet; try again next tick
	}

	USoundBase* Sound = Song->GeneratedMetaSound.LoadSynchronous();
	if (!Sound)
	{
		UE_LOG(LogAdaptiveMusic, Error, TEXT("%s has no generated MetaSound (run the music generator); cannot play it."), *GetNameSafe(Song));
		return false;
	}

	// Not auto-destroyed and held by the player struct: the subsystem decides when it goes away.
	UAudioComponent* Component = UGameplayStatics::CreateSound2D(World, Sound, 1.0f, 1.0f, 0.0f, nullptr, /*bPersistAcrossLevelTransition*/ true, /*bAutoDestroy*/ false);
	if (!Component)
	{
		UE_LOG(LogAdaptiveMusic, Error, TEXT("Could not create an audio component for %s."), *GetNameSafe(Song));
		return false;
	}
	if (USoundClass* SoundClass = GetMusicSoundClass())
	{
		Component->SoundClassOverride = SoundClass;
	}

	FAdaptiveMusicPlayer& Player = CurrentPlayer;
	Player = FAdaptiveMusicPlayer();
	Player.Song = Song;
	Player.Component = Component;
	Player.StartBar = ResolveStartBar(*Song, Options, Now, /*bAllowResume*/ true);
	Player.AppliedMix = MixState;

	// Everything is set BEFORE playing so the first audio already has the right mix and position.
	SendMix(Player, 0.0f);
	Component->SetBoolParameter(InputLoopEnabled, true);
	Component->SetIntParameter(InputSeekBar, Player.StartBar);
	ApplyRegionForSection(Player, Song->BarToSection(Player.StartBar));

	// The clock reads the "MIDI Clock" output of this audio component.
	Player.Clock = UMusicClockComponent::CreateMetasoundDrivenMusicClock(this, Component, OutputMidiClock, /*Start*/ true, /*bPersistAcrossLevelTransition*/ true);

	if (FadeInTime > MinFadeSeconds)
	{
		Component->FadeIn(FadeInTime, 1.0f);
	}
	else
	{
		Component->Play();
	}

	Player.Stage = EAdaptiveMusicPlayerStage::WaitingForSeek;
	Player.StageTime = Now;

	UE_LOG(LogAdaptiveMusic, Log, TEXT("Started %s at bar %d (fade in %.2fs)."), *GetNameSafe(Song), Player.StartBar, FadeInTime);
	AddMusicEvent(EAdaptiveMusicEventKind::Info, Player.StartBar > 1
		? FString::Printf(TEXT("Playing %s, resumed at bar %d"), *DisplayName(Song), Player.StartBar)
		: FString::Printf(TEXT("Playing %s from the top"), *DisplayName(Song)));
	return true;
}

void UAdaptiveMusicSubsystem::RememberPosition(const FAdaptiveMusicPlayer& Player, double Now)
{
	if (Player.Song && Player.Bar > 0)
	{
		FAdaptiveMusicRememberedPosition& Remembered = RememberedPositions.FindOrAdd(TWeakObjectPtr<const UAdaptiveMusicSongDefinition>(Player.Song.Get()));
		Remembered.Bar = Player.Bar;
		Remembered.StopTime = Now;
	}
}

void UAdaptiveMusicSubsystem::DestroyPlayer(FAdaptiveMusicPlayer& Player)
{
	if (Player.Clock)
	{
		Player.Clock->Stop();
		Player.Clock->DestroyComponent();
	}
	if (Player.Component)
	{
		Player.Component->Stop();
		Player.Component->DestroyComponent();
	}
	Player = FAdaptiveMusicPlayer();
}

void UAdaptiveMusicSubsystem::DemoteToOutgoing(const FAdaptiveMusicPlayer& Previous, float FadeOutTime, double Now)
{
	using namespace AdaptiveMusicPlayback;

	if (OutgoingPlayer.IsValid())
	{
		DestroyPlayer(OutgoingPlayer);
	}

	RememberPosition(Previous, Now);
	OutgoingPlayer = Previous;

	if (OutgoingPlayer.Component)
	{
		if (FadeOutTime > MinFadeSeconds)
		{
			OutgoingPlayer.Component->FadeOut(FadeOutTime, 0.0f);
		}
		else
		{
			OutgoingPlayer.Component->Stop();
		}
	}
	OutgoingPlayer.DestroyTime = Now + FMath::Max(0.0f, FadeOutTime) + OutgoingGraceSeconds;
}

void UAdaptiveMusicSubsystem::StopAllPlayback(double Now)
{
	RememberPosition(CurrentPlayer, Now);
	DestroyPlayer(CurrentPlayer);
	DestroyPlayer(OutgoingPlayer);
	PendingSwitch = FPendingSwitch();
	DelayedStart = FDelayedStart();
	for (const TWeakObjectPtr<UAudioComponent>& Stinger : ActiveStingers)
	{
		if (UAudioComponent* Component = Stinger.Get())
		{
			Component->Stop();
		}
	}
	ActiveStingers.Reset();
	PublishPlaybackDebug();
}

void UAdaptiveMusicSubsystem::PlayStinger(const FAdaptiveMusicStinger& Stinger, const FString& Why)
{
	PlayMusicOneShot(Stinger.Sound, Stinger.VolumeDb, Why);
}

void UAdaptiveMusicSubsystem::PlayMusicOneShot(USoundBase* Sound, float VolumeDb, const FString& Why)
{
	UWorld* World = GetWorld();
	if (!Sound || !World)
	{
		return;
	}
	UAudioComponent* Component = UGameplayStatics::CreateSound2D(World, Sound, FMath::Pow(10.0f, VolumeDb / 20.0f), 1.0f, 0.0f, nullptr,
		/*bPersistAcrossLevelTransition*/ true, /*bAutoDestroy*/ true);
	if (!Component)
	{
		return;
	}
	if (USoundClass* SoundClass = GetMusicSoundClass())
	{
		Component->SoundClassOverride = SoundClass;
	}
	Component->Play();

	ActiveStingers.RemoveAll([](const TWeakObjectPtr<UAudioComponent>& Existing) { return !Existing.IsValid(); });
	ActiveStingers.Add(Component);
	UE_LOG(LogAdaptiveMusic, Log, TEXT("Stinger %s."), *GetNameSafe(Sound));
	AddMusicEvent(EAdaptiveMusicEventKind::Stinger, FString::Printf(TEXT("%s played because %s"), *GetNameSafe(Sound), *Why));
}

void UAdaptiveMusicSubsystem::UpdateDelayedStart(double Now)
{
	using namespace AdaptiveMusicPlayback;

	UAdaptiveMusicSongDefinition* Song = DelayedStart.Song.Get();
	if (!Song)
	{
		DelayedStart = FDelayedStart();
		return;
	}

	if (!DelayedStart.bStartStingerPlayed && Now >= DelayedStart.StartStingerTime)
	{
		DelayedStart.bStartStingerPlayed = true;
		PlayStinger(Song->StartStinger, FString::Printf(TEXT("%s starts"), *DisplayName(Song)));
	}
	if (Now < DelayedStart.StartTime)
	{
		return;
	}
	if (FailedSong.Get() == Song && Now < FailedSongRetryTime)
	{
		return;
	}
	// After a lead-in (a start stinger the song waited for) the song comes in on the beat at full volume: no fade-in.
	const bool bAfterLeadIn = Song->StartStinger.IsSet() && Song->StartStinger.bWaitForStinger;
	const float FadeIn = bAfterLeadIn ? 0.0f : DelayedStart.Transition.FadeInTime;
	if (!StartSong(Song, DelayedStart.Transition.StartOptions, FadeIn, Now))
	{
		FailedSong = Song;
		FailedSongRetryTime = Now + FailedStartRetrySeconds;
		return;
	}
	FailedSong.Reset();
	PlayMusicOneShot(DelayedStart.Transition.Stinger, 0.0f, FString::Printf(TEXT("of the transition to %s"), *DisplayName(Song)));

	UAdaptiveMusicSongDefinition* OldSong = DelayedStart.OldSong.Get();
	PlayingPriority = DesiredSong.Priority;
	DelayedStart = FDelayedStart();
	OnSongChanged.Broadcast(OldSong, Song);
}

void UAdaptiveMusicSubsystem::UpdateSongSwitch(double Now, const FBoundaries& CurrentBoundaries)
{
	using namespace AdaptiveMusicPlayback;

	UAdaptiveMusicSongDefinition* Desired = DesiredSong.Song;

	// A switch already under way (waiting for stingers) carries on while that song is still wanted. If the wanted
	// song changed meanwhile it is dropped; stingers already playing just ring out.
	if (DelayedStart.bActive)
	{
		if (Desired && DelayedStart.Song.Get() == Desired)
		{
			UpdateDelayedStart(Now);
			return;
		}
		DelayedStart = FDelayedStart();
	}

	// Nothing wanted: fade out whatever plays (with its finish stinger).
	if (!Desired)
	{
		PendingSwitch = FPendingSwitch();
		if (CurrentPlayer.IsValid())
		{
			UAdaptiveMusicSongDefinition* OldSong = CurrentPlayer.Song;
			const FAdaptiveMusicPlayer Previous = CurrentPlayer;
			CurrentPlayer = FAdaptiveMusicPlayer();
			if (OldSong)
			{
				PlayStinger(OldSong->FinishStinger, FString::Printf(TEXT("%s ends"), *DisplayName(OldSong)));
			}
			DemoteToOutgoing(Previous, 1.0f, Now);
			OnSongChanged.Broadcast(OldSong, nullptr);
		}
		return;
	}

	// Never start a second copy of the song that is already playing.
	if (CurrentPlayer.Song == Desired)
	{
		PlayingPriority = DesiredSong.Priority;
		PendingSwitch = FPendingSwitch();
		return;
	}

	// (Re)target: the newest desired song always wins while we wait for the boundary.
	if (PendingSwitch.Song.Get() != Desired)
	{
		PendingSwitch.Song = Desired;
	}
	PendingSwitch.Transition = DesiredSong.Transition;
	const FAdaptiveMusicTransition& Transition = PendingSwitch.Transition;

	// Quantization is measured on the CURRENT song's clock; with nothing playing the switch is immediate.
	const EAdaptiveMusicQuantization Quantization = CurrentPlayer.IsValid() ? Transition.Quantization : EAdaptiveMusicQuantization::Immediate;
	if (!CurrentBoundaries.IsDue(Quantization))
	{
		return;
	}

	if (FailedSong.Get() == Desired && Now < FailedSongRetryTime)
	{
		return;
	}

	UAdaptiveMusicSongDefinition* OldSong = CurrentPlayer.Song;

	// Stingers: the old song's finish stinger, then the new song's start stinger. Each can make the music wait.
	// The finish stinger only plays on the way down: to a lower-priority song (it ended, it didn't get interrupted).
	const bool bGoingDown = DesiredSong.Priority < PlayingPriority;
	const FAdaptiveMusicStinger* Finish = (bGoingDown && CurrentPlayer.IsValid() && OldSong && OldSong->FinishStinger.IsSet()) ? &OldSong->FinishStinger : nullptr;
	const FAdaptiveMusicStinger* Start = Desired->StartStinger.IsSet() ? &Desired->StartStinger : nullptr;
	const double StartStingerDelay = (Finish && Finish->bWaitForStinger) ? Finish->GetLengthSeconds() : 0.0;
	const double SongDelay = StartStingerDelay + ((Start && Start->bWaitForStinger) ? Start->GetLengthSeconds() : 0.0);

	if (SongDelay > MinFadeSeconds)
	{
		// The song starts later (UpdateDelayedStart). The old song fades out now, under the stingers.
		const FAdaptiveMusicTransition TransitionCopy = Transition;
		if (Finish)
		{
			PlayStinger(*Finish, FString::Printf(TEXT("%s ends"), *DisplayName(OldSong)));
		}
		if (CurrentPlayer.IsValid())
		{
			const FAdaptiveMusicPlayer Previous = CurrentPlayer;
			CurrentPlayer = FAdaptiveMusicPlayer();
			DemoteToOutgoing(Previous, TransitionCopy.FadeOutTime, Now);
		}
		PendingSwitch = FPendingSwitch();

		DelayedStart = FDelayedStart();
		DelayedStart.bActive = true;
		DelayedStart.Song = Desired;
		DelayedStart.OldSong = OldSong;
		DelayedStart.Transition = TransitionCopy;
		DelayedStart.StartStingerTime = Now + StartStingerDelay;
		DelayedStart.StartTime = Now + SongDelay;
		DelayedStart.bStartStingerPlayed = (Start == nullptr);
		UE_LOG(LogAdaptiveMusic, Log, TEXT("%s starts in %.2fs, after its stingers."), *GetNameSafe(Desired), SongDelay);
		AddMusicEvent(EAdaptiveMusicEventKind::Info, FString::Printf(TEXT("%s waits %.2f s for %s"), *DisplayName(Desired), SongDelay,
			(Finish && Start) ? TEXT("the finish + start stingers") : (Finish ? TEXT("the finish stinger") : TEXT("its lead-in stinger"))));
		UpdateDelayedStart(Now);
		return;
	}

	const FAdaptiveMusicPlayer Previous = CurrentPlayer;
	CurrentPlayer = FAdaptiveMusicPlayer();

	if (!StartSong(Desired, Transition.StartOptions, Transition.FadeInTime, Now))
	{
		// Keep the old song playing and try again later.
		CurrentPlayer = Previous;
		FailedSong = Desired;
		FailedSongRetryTime = Now + FailedStartRetrySeconds;
		return;
	}
	FailedSong.Reset();
	PlayingPriority = DesiredSong.Priority;

	if (Previous.IsValid())
	{
		DemoteToOutgoing(Previous, Transition.FadeOutTime, Now);
	}

	// Stingers that don't wait start at the same moment as the new song.
	if (Finish)
	{
		PlayStinger(*Finish, FString::Printf(TEXT("%s ends"), *DisplayName(OldSong)));
	}
	if (Start)
	{
		PlayStinger(*Start, FString::Printf(TEXT("%s starts"), *DisplayName(Desired)));
	}
	PlayMusicOneShot(Transition.Stinger, 0.0f, FString::Printf(TEXT("of the transition to %s"), *DisplayName(Desired)));

	PendingSwitch = FPendingSwitch();
	OnSongChanged.Broadcast(OldSong, Desired);
}
