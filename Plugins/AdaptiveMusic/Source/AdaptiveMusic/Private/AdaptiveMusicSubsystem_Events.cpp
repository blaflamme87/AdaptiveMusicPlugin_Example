// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

// The music log (what changed and why) and the music HUD widget that shows it.

#include "AdaptiveMusicSubsystem.h"

#include "AdaptiveMusicComponent.h"
#include "AdaptiveMusicDirectorConfig.h"
#include "AdaptiveMusicHUDWidget.h"
#include "AdaptiveMusicSettings.h"
#include "AdaptiveMusicSongDefinition.h"
#include "Blueprint/UserWidget.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Sound/SoundWave.h"

static TAutoConsoleVariable<int32> CVarAdaptiveMusicHUD(
	TEXT("AdaptiveMusic.HUD"),
	-1,
	TEXT("Music HUD: 1 = show, 0 = hide, -1 = use Project Settings > Adaptive Music > Show Music HUD."),
	ECVF_Default);

namespace AdaptiveMusicEvents
{
	/** How many log lines are kept. */
	constexpr int32 MaxEvents = 40;
	/** A muffle below this cutoff counts as muffled. */
	constexpr float OpenCutoffHz = 19999.0f;
}

FString UAdaptiveMusicSubsystem::DisplayName(const UObject* Object)
{
	if (!Object)
	{
		return TEXT("none");
	}
	if (const AActor* Actor = Cast<AActor>(Object))
	{
		return Actor->GetActorNameOrLabel();
	}
	FString Name = Object->GetName();
	Name.RemoveFromStart(TEXT("SONG_"));
	return Name;
}

FString UAdaptiveMusicSubsystem::LayerName(const FGameplayTag& LayerTag)
{
	FString Name = LayerTag.ToString();
	int32 Dot = INDEX_NONE;
	if (Name.FindLastChar(TEXT('.'), Dot))
	{
		Name.RightChopInline(Dot + 1);
	}
	return Name;
}

void UAdaptiveMusicSubsystem::AddMusicEvent(EAdaptiveMusicEventKind Kind, const FString& Text)
{
	FAdaptiveMusicEvent& Event = RecentEvents.AddDefaulted_GetRef();
	Event.Time = MusicTime;
	Event.Kind = Kind;
	Event.Text = Text;
	if (RecentEvents.Num() > AdaptiveMusicEvents::MaxEvents)
	{
		RecentEvents.RemoveAt(0, RecentEvents.Num() - AdaptiveMusicEvents::MaxEvents);
	}
	UE_LOG(LogAdaptiveMusic, Verbose, TEXT("[event] %s"), *Text);
	bStatusDirty = true;
	OnMusicEvent.Broadcast(RecentEvents.Last());
}

FAdaptiveMusicStatus UAdaptiveMusicSubsystem::GetMusicStatus() const
{
	FAdaptiveMusicStatus Status;
	Status.MusicTime = MusicTime;
	Status.PlayingSong = CurrentPlayer.Song;
	Status.WantedSong = DesiredSong.Song;
	Status.Reason = DesiredSong.Reason;
	Status.Priority = DesiredSong.Priority;
	Status.Section = PlaybackDebug.CurrentSection;
	Status.Bar = PlaybackDebug.Bar;
	Status.PlayerTags = Context.Player.Tags;

	if (DelayedStart.bActive)
	{
		Status.NextSong = DelayedStart.Song.Get();
		Status.NextSongWhen = FString::Printf(TEXT("after its stinger (%.1f s)"), FMath::Max(0.0, DelayedStart.StartTime - MusicTime));
	}
	else if (UAdaptiveMusicSongDefinition* Next = PendingSwitch.Song.Get())
	{
		Status.NextSong = Next;
		const UEnum* Enum = StaticEnum<EAdaptiveMusicQuantization>();
		Status.NextSongWhen = FString::Printf(TEXT("on the next %s"),
			Enum ? *Enum->GetDisplayNameTextByValue(static_cast<int64>(PendingSwitch.Transition.Quantization)).ToString() : TEXT("beat"));
	}

	const UAdaptiveMusicSongDefinition* Song = DesiredSong.Song;
	if (Song && MixState.Layers.Num() == Song->Layers.Num())
	{
		for (int32 i = 0; i < Song->Layers.Num(); ++i)
		{
			const FAdaptiveMusicLayerMixState& Mix = MixState.Layers[i];
			FAdaptiveMusicLayerStatus& Layer = Status.Layers.AddDefaulted_GetRef();
			Layer.LayerTag = Song->Layers[i].LayerTag;
			Layer.Name = LayerName(Layer.LayerTag);
			Layer.bOn = Mix.bEnabled;
			Layer.bPending = PlaybackDebug.LayerPending.IsValidIndex(i) && PlaybackDebug.LayerPending[i];
			Layer.CutoffHz = Mix.CutoffHz;
			Layer.GainDb = Mix.GainDb;
			Layer.Cause = Mix.bEnabled ? DescribeLayerCause(i) : FString();
		}
	}

	for (const TWeakObjectPtr<UAdaptiveMusicComponent>& Weak : MusicComponents)
	{
		UAdaptiveMusicComponent* Component = Weak.Get();
		if (!Component)
		{
			continue;
		}
		if (!Component->IsMusicActive())
		{
			++Status.NumIdleComponents;
			continue;
		}
		FAdaptiveMusicRequestStatus& Request = Status.Requests.AddDefaulted_GetRef();
		Request.Component = Component;
		Request.Owner = DisplayName(Component->GetOwner());
		Request.Mode = Component->GetMusicMode();
		Request.State = Component->State;
		Request.Song = Component->GetActiveSong();
		Request.Priority = Request.Song ? Component->GetSongPriority() : 0;
		Request.Layers = Component->GetActiveLayers();
		Request.bWins = Request.Song && Request.Song == DesiredSong.Song && Request.Priority == DesiredSong.Priority;
	}
	Status.Requests.Sort([](const FAdaptiveMusicRequestStatus& A, const FAdaptiveMusicRequestStatus& B)
	{
		if ((A.Song != nullptr) != (B.Song != nullptr))
		{
			return A.Song != nullptr;
		}
		return A.Priority > B.Priority;
	});
	return Status;
}

void UAdaptiveMusicSubsystem::BroadcastStatusIfChanged()
{
	const UAdaptiveMusicSongDefinition* Next = DelayedStart.bActive ? DelayedStart.Song.Get() : PendingSwitch.Song.Get();
	if (Next != TrackedNextSong.Get())
	{
		TrackedNextSong = Next;
		bStatusDirty = true;
	}
	if (!bStatusDirty)
	{
		return;
	}
	bStatusDirty = false;
	if (OnMusicStatusChanged.IsBound())
	{
		OnMusicStatusChanged.Broadcast(GetMusicStatus());
	}
}

FString UAdaptiveMusicSubsystem::StemName(int32 LayerIndex) const
{
	const UAdaptiveMusicSongDefinition* Song = DesiredSong.Song;
	if (!Song || !Song->Layers.IsValidIndex(LayerIndex))
	{
		return FString();
	}
	const FAdaptiveMusicLayer& Layer = Song->Layers[LayerIndex];
	const int32 Variant = MixState.Layers.IsValidIndex(LayerIndex) ? MixState.Layers[LayerIndex].VariantIndex : 0;
	if (Layer.Variants.IsValidIndex(Variant) && Layer.Variants[Variant].Wave)
	{
		return Layer.Variants[Variant].Wave->GetName();
	}
	return LayerName(Layer.LayerTag);
}

FString UAdaptiveMusicSubsystem::DescribeComponentCause(const UAdaptiveMusicComponent& Component, bool bEnded) const
{
	const FString Who = DisplayName(Component.GetOwner());
	const FAdaptiveMusicMode* Mode = Component.GetActiveMode();

	// The owner tags that switched it on: the mode's first (most specific), then the activation tags.
	TArray<FString> TagNames;
	auto AddMatches = [&Component, &TagNames](const FGameplayTagContainer& Wanted)
	{
		if (Wanted.IsEmpty())
		{
			return;
		}
		for (const FGameplayTag& Tag : Component.GetOwnerTags().Filter(Wanted))
		{
			TagNames.AddUnique(Tag.ToString());
		}
	};
	if (Mode)
	{
		AddMatches(Mode->OwnerTags);
	}
	if (Component.Activation == EAdaptiveMusicActivation::WhileOwnerHasTags)
	{
		AddMatches(Component.ActivationTags);
	}

	if (TagNames.IsEmpty())
	{
		const FString ModeText = Mode ? FString::Printf(TEXT(" [%s]"), *Mode->Name.ToString()) : FString();
		return bEnded ? FString::Printf(TEXT("%s%s stopped asking"), *Who, *ModeText) : FString::Printf(TEXT("%s%s asks for it"), *Who, *ModeText);
	}
	const FString Tags = FString::Join(TagNames, TEXT(" + "));
	return bEnded ? FString::Printf(TEXT("%s lost %s"), *Who, *Tags) : FString::Printf(TEXT("%s has %s"), *Who, *Tags);
}

FString UAdaptiveMusicSubsystem::DescribeRuleCause(const FString& RuleName, bool bEnded) const
{
	const FAdaptiveMusicLayerRule* Rule = nullptr;
	if (const UAdaptiveMusicSongDefinition* Song = DesiredSong.Song)
	{
		Rule = Song->LayerRules.FindByPredicate([&RuleName](const FAdaptiveMusicLayerRule& R) { return R.DebugName == RuleName; });
	}
	if (!Rule && DirectorConfig)
	{
		Rule = DirectorConfig->GlobalLayerRules.FindByPredicate([&RuleName](const FAdaptiveMusicLayerRule& R) { return R.DebugName == RuleName; });
	}

	// The player tags the rule's query matched (a rule on Player.Weapon matches Player.Weapon.Launcher).
	TArray<FString> TagNames;
	if (Rule)
	{
		TArray<FGameplayTag> QueryTags;
		Rule->TagQuery.GetGameplayTagArray(QueryTags);
		const FGameplayTagContainer Read = FGameplayTagContainer::CreateFromArray(QueryTags);
		for (const FGameplayTag& Tag : Context.Player.Tags.Filter(Read))
		{
			TagNames.Add(Tag.ToString());
		}
	}

	if (TagNames.IsEmpty())
	{
		return bEnded ? FString::Printf(TEXT("rule \"%s\" stopped applying"), *RuleName) : FString::Printf(TEXT("rule \"%s\""), *RuleName);
	}
	const FString Tags = FString::Join(TagNames, TEXT(" + "));
	return bEnded ? FString::Printf(TEXT("%s was removed (rule \"%s\")"), *Tags, *RuleName) : FString::Printf(TEXT("%s (rule \"%s\")"), *Tags, *RuleName);
}

FString UAdaptiveMusicSubsystem::DescribeLayerCause(int32 LayerIndex, bool bEnded) const
{
	const UAdaptiveMusicSongDefinition* Song = DesiredSong.Song;
	if (!Song || !MixState.Layers.IsValidIndex(LayerIndex) || !Song->Layers.IsValidIndex(LayerIndex))
	{
		return FString();
	}

	TArray<FString> Causes;
	for (const FString& RuleName : MixState.Layers[LayerIndex].TouchedByRules)
	{
		Causes.Add(DescribeRuleCause(RuleName, bEnded));
	}
	const FGameplayTag LayerTag = Song->Layers[LayerIndex].LayerTag;
	for (const TWeakObjectPtr<UAdaptiveMusicComponent>& Weak : MusicComponents)
	{
		const UAdaptiveMusicComponent* Component = Weak.Get();
		if (Component && Component->IsMusicActive() && Component->GetActiveLayers().HasTagExact(LayerTag))
		{
			Causes.Add(DescribeComponentCause(*Component, bEnded));
		}
	}
	if (Causes.IsEmpty() && Song->Layers[LayerIndex].bStartEnabled)
	{
		Causes.Add(TEXT("it is on by default"));
	}
	return FString::Join(Causes, TEXT(" and "));
}

bool UAdaptiveMusicSubsystem::IsTagUsedByRules(const FGameplayTag& Tag) const
{
	FGameplayTagContainer Read;
	auto Collect = [&Read](const FGameplayTagQuery& Query)
	{
		TArray<FGameplayTag> QueryTags;
		Query.GetGameplayTagArray(QueryTags);
		for (const FGameplayTag& QueryTag : QueryTags)
		{
			Read.AddTag(QueryTag);
		}
	};
	if (DirectorConfig)
	{
		for (const FAdaptiveMusicLayerRule& Rule : DirectorConfig->GlobalLayerRules) { Collect(Rule.TagQuery); }
		for (const FAdaptiveMusicSongRule& Rule : DirectorConfig->SongRules) { Collect(Rule.TagQuery); }
	}
	if (const UAdaptiveMusicSongDefinition* Song = DesiredSong.Song)
	{
		for (const FAdaptiveMusicLayerRule& Rule : Song->LayerRules) { Collect(Rule.TagQuery); }
	}
	// A rule on Player.Weapon also reads Player.Weapon.Pistol.
	return Tag.MatchesAny(Read);
}

void UAdaptiveMusicSubsystem::TrackCauses()
{
	// Logged before the song is picked, so the log reads cause first, then what the music did.
	// Player music tags (push components, context sources such as GAS, console tags).
	const FGameplayTagContainer& PlayerTags = Context.Player.Tags;
	if (bTrackedPlayerTags)
	{
		for (const FGameplayTag& Tag : PlayerTags)
		{
			if (!TrackedPlayerTags.HasTagExact(Tag))
			{
				if (IsTagUsedByRules(Tag)) AddMusicEvent(EAdaptiveMusicEventKind::TagAdded, FString::Printf(TEXT("+ tag %s"), *Tag.ToString()));
			}
		}
		for (const FGameplayTag& Tag : TrackedPlayerTags)
		{
			if (!PlayerTags.HasTagExact(Tag))
			{
				if (IsTagUsedByRules(Tag)) AddMusicEvent(EAdaptiveMusicEventKind::TagRemoved, FString::Printf(TEXT("- tag %s"), *Tag.ToString()));
			}
		}
	}
	TrackedPlayerTags = PlayerTags;
	bTrackedPlayerTags = true;

	// Music components turning on/off or changing mode.
	TSet<TWeakObjectPtr<UAdaptiveMusicComponent>> Seen;
	for (const TWeakObjectPtr<UAdaptiveMusicComponent>& Weak : MusicComponents)
	{
		const UAdaptiveMusicComponent* Component = Weak.Get();
		if (!Component)
		{
			continue;
		}
		Seen.Add(Weak);
		const bool bComponentActive = Component->IsMusicActive();
		const FString State = bComponentActive ? (TEXT("on:") + Component->GetMusicMode().ToString()) : FString(TEXT("off"));
		FString* Previous = TrackedComponents.Find(Weak);
		if (Previous && *Previous != State)
		{
			const FString Who = FString::Printf(TEXT("%s on %s"), *Component->GetName(), *DisplayName(Component->GetOwner()));
			const bool bWasActive = Previous->StartsWith(TEXT("on:"));
			if (bComponentActive && bWasActive)
			{
				const FName Mode = Component->GetMusicMode();
				AddMusicEvent(EAdaptiveMusicEventKind::Request, FString::Printf(TEXT("%s: mode %s"), *Who, Mode.IsNone() ? TEXT("none") : *Mode.ToString()));
			}
			else if (bComponentActive)
			{
				FString What;
				if (const UAdaptiveMusicSongDefinition* WantedSong = Component->GetActiveSong())
				{
					What = FString::Printf(TEXT("asks for %s (priority %d)"), *DisplayName(WantedSong), Component->GetSongPriority());
				}
				const FGameplayTagContainer WantedLayers = Component->GetActiveLayers();
				if (!WantedLayers.IsEmpty())
				{
					TArray<FString> Names;
					for (const FGameplayTag& LayerTag : WantedLayers)
					{
						Names.Add(LayerName(LayerTag));
					}
					What += FString::Printf(TEXT("%sasks for %s"), What.IsEmpty() ? TEXT("") : TEXT(", "), *FString::Join(Names, TEXT(" + ")));
				}
				if (!Component->GetMusicMode().IsNone())
				{
					What += FString::Printf(TEXT(" [%s]"), *Component->GetMusicMode().ToString());
				}
				AddMusicEvent(EAdaptiveMusicEventKind::Request, FString::Printf(TEXT("%s on: %s"), *Who, *What));
			}
			else
			{
				AddMusicEvent(EAdaptiveMusicEventKind::Request, FString::Printf(TEXT("%s off"), *Who));
			}
		}
		TrackedComponents.Add(Weak, State);
	}
	for (auto It = TrackedComponents.CreateIterator(); It; ++It)
	{
		if (!Seen.Contains(It.Key()))
		{
			It.RemoveCurrent();
		}
	}

}

void UAdaptiveMusicSubsystem::TrackChanges()
{
	using namespace AdaptiveMusicEvents;

	const UAdaptiveMusicSongDefinition* Song = DesiredSong.Song;

	// Layers and effects of the wanted song. A new song only takes a snapshot (its song event says enough).
	const int32 NumLayers = (Song && MixState.Layers.Num() == Song->Layers.Num()) ? Song->Layers.Num() : 0;
	float CutoffHz = 20000.0f;
	float GainDb = -1000.0f;
	for (int32 i = 0; i < NumLayers; ++i)
	{
		const FAdaptiveMusicLayerMixState& Layer = MixState.Layers[i];
		if (Layer.bEnabled)
		{
			CutoffHz = FMath::Min(CutoffHz, Layer.CutoffHz);
			GainDb = FMath::Max(GainDb, Layer.GainDb);
		}
	}
	if (GainDb < -999.0f)
	{
		GainDb = 0.0f;
	}

	if (TrackedMixSong.Get() != Song || TrackedLayerOn.Num() != NumLayers)
	{
		TrackedMixSong = Song;
		TrackedLayerOn.SetNum(NumLayers);
		TrackedLayerCause.SetNum(NumLayers);
		TrackedLayerEndCause.SetNum(NumLayers);
		for (int32 i = 0; i < NumLayers; ++i)
		{
			TrackedLayerOn[i] = MixState.Layers[i].bEnabled;
			TrackedLayerCause[i] = DescribeLayerCause(i);
			TrackedLayerEndCause[i] = DescribeLayerCause(i, /*bEnded*/ true);
		}
		TrackedCutoffHz = CutoffHz;
		TrackedGainDb = GainDb;
	}
	else
	{
		for (int32 i = 0; i < NumLayers; ++i)
		{
			const bool bOn = MixState.Layers[i].bEnabled;
			const FString Cause = DescribeLayerCause(i);
			if (bOn != TrackedLayerOn[i])
			{
				const FString Name = StemName(i);
				if (bOn)
				{
					AddMusicEvent(EAdaptiveMusicEventKind::LayerOn, FString::Printf(TEXT("%s added because %s"), *Name,
						Cause.IsEmpty() ? TEXT("something asked for it") : *Cause));
				}
				else
				{
					// A rule that switches the layer off is the reason; otherwise whatever had it on went away.
					const FString OffCause = !Cause.IsEmpty() ? Cause
						: (!TrackedLayerEndCause[i].IsEmpty() ? TrackedLayerEndCause[i] : FString(TEXT("nothing asks for it")));
					AddMusicEvent(EAdaptiveMusicEventKind::LayerOff, FString::Printf(TEXT("%s removed because %s"), *Name, *OffCause));
				}
				TrackedLayerOn[i] = bOn;
			}
			if (bOn)
			{
				TrackedLayerCause[i] = Cause;
				TrackedLayerEndCause[i] = DescribeLayerCause(i, /*bEnded*/ true);
			}
		}

		const bool bWasMuffled = TrackedCutoffHz < OpenCutoffHz;
		const bool bMuffled = CutoffHz < OpenCutoffHz;
		if (bMuffled != bWasMuffled || (bMuffled && !FMath::IsNearlyEqual(CutoffHz, TrackedCutoffHz, 1.0f)))
		{
			AddMusicEvent(EAdaptiveMusicEventKind::Effect, bMuffled
				? FString::Printf(TEXT("Muffled to %.0f Hz"), CutoffHz)
				: FString(TEXT("Muffle off")));
		}
		if (!FMath::IsNearlyEqual(GainDb, TrackedGainDb, 0.1f))
		{
			AddMusicEvent(EAdaptiveMusicEventKind::Effect, FString::Printf(TEXT("Volume %+.1f dB"), GainDb));
		}
		TrackedCutoffHz = CutoffHz;
		TrackedGainDb = GainDb;
	}

}

void UAdaptiveMusicSubsystem::UpdateHUD(UWorld* World)
{
	const int32 Forced = CVarAdaptiveMusicHUD.GetValueOnGameThread();
	const bool bWant = World && (Forced >= 0 ? Forced > 0 : UAdaptiveMusicSettings::Get()->bShowMusicHUD);

	UUserWidget* Widget = HUDWidget.Get();
	if (Widget && (!bWant || Widget->GetWorld() != World))
	{
		Widget->RemoveFromParent();
		HUDWidget.Reset();
		Widget = nullptr;
	}
	if (!bWant || Widget)
	{
		return;
	}

	APlayerController* PlayerController = World->GetFirstPlayerController();
	if (!PlayerController || !PlayerController->IsLocalController() || !PlayerController->GetLocalPlayer())
	{
		return;	// try again next tick
	}

	UClass* WidgetClass = nullptr;
	const FSoftClassPath& ClassPath = UAdaptiveMusicSettings::Get()->MusicHUDWidgetClass;
	if (ClassPath.IsValid())
	{
		WidgetClass = ClassPath.TryLoadClass<UUserWidget>();
	}
	if (!WidgetClass)
	{
		WidgetClass = UAdaptiveMusicHUDWidget::StaticClass();
	}

	if (UUserWidget* NewWidget = CreateWidget<UUserWidget>(PlayerController, WidgetClass))
	{
		NewWidget->AddToViewport(/*ZOrder*/ 50);
		HUDWidget = NewWidget;
	}
}
