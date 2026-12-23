// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

// The music log (what changed and why), the music status snapshot, and the music HUD widget that shows it.

#include "AdaptiveMusicSubsystem.h"

#include "AdaptiveMusicComponent.h"
#include "AdaptiveMusicHUDWidget.h"
#include "AdaptiveMusicSettings.h"
#include "AdaptiveMusicSongDefinition.h"
#include "Blueprint/UserWidget.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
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

	static const TCHAR* CompareText(EAdaptiveMusicCompare Compare)
	{
		switch (Compare)
		{
		case EAdaptiveMusicCompare::Less:           return TEXT("<");
		case EAdaptiveMusicCompare::LessOrEqual:    return TEXT("<=");
		case EAdaptiveMusicCompare::Greater:        return TEXT(">");
		case EAdaptiveMusicCompare::GreaterOrEqual: return TEXT(">=");
		}
		return TEXT("?");
	}

	/** "Health < 0.3 of MaxHealth and ..." */
	static FString DescribeAttributeChecks(const FAdaptiveMusicEntry& Entry)
	{
		TArray<FString> Parts;
		for (const FAdaptiveMusicAttributeCheck& Check : Entry.AttributeChecks)
		{
			if (!Check.Attribute.IsValid())
			{
				continue;
			}
			FString Part = FString::Printf(TEXT("%s %s %g"), *Check.Attribute.GetName(), CompareText(Check.Compare), Check.Value);
			if (Check.Of.IsValid())
			{
				Part += FString::Printf(TEXT(" of %s"), *Check.Of.GetName());
			}
			Parts.Add(Part);
		}
		return FString::Join(Parts, TEXT(" and "));
	}

	static FString JoinTags(const FGameplayTagContainer& Tags)
	{
		TArray<FString> Names;
		for (const FGameplayTag& Tag : Tags)
		{
			Names.Add(Tag.ToString());
		}
		return FString::Join(Names, TEXT(" + "));
	}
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

// ---------------------------------------------------------------------------------------------------------
// Status
// ---------------------------------------------------------------------------------------------------------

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
	Status.PlayerTags = LocalPlayerTags;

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

	const APlayerController* LocalPlayer = GetLocalPlayerController();
	for (const TWeakObjectPtr<UAdaptiveMusicComponent>& Weak : MusicComponents)
	{
		UAdaptiveMusicComponent* Component = Weak.Get();
		if (!Component)
		{
			continue;
		}
		if (!Component->HasActiveEntries() || !Component->IsForPlayer(LocalPlayer))
		{
			++Status.NumIdleComponents;
			continue;
		}
		FAdaptiveMusicRequestStatus& Request = Status.Requests.AddDefaulted_GetRef();
		Request.Component = Component;
		Request.Owner = DisplayName(Component->GetOwner());
		Request.Entries = Component->GetActiveEntryNames();
		for (int32 EntryIndex = 0; EntryIndex < Component->Entries.Num(); ++EntryIndex)
		{
			if (!Component->IsEntryActive(EntryIndex))
			{
				continue;
			}
			const FAdaptiveMusicEntry& Entry = Component->Entries[EntryIndex];
			Request.Layers.AppendTags(Entry.Layers);
			const int32 EntryPriority = Component->GetEntryPriority(EntryIndex);
			if (Entry.Song && (!Request.Song || EntryPriority > Request.Priority))
			{
				Request.Song = Entry.Song;
				Request.State = Entry.State;
				Request.Priority = EntryPriority;
			}
		}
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

// ---------------------------------------------------------------------------------------------------------
// Causes
// ---------------------------------------------------------------------------------------------------------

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

FString UAdaptiveMusicSubsystem::DescribeEntryCause(const UAdaptiveMusicComponent& Component, int32 EntryIndex, bool bEnded) const
{
	using namespace AdaptiveMusicEvents;

	if (!Component.Entries.IsValidIndex(EntryIndex))
	{
		return FString();
	}
	const FAdaptiveMusicEntry& Entry = Component.Entries[EntryIndex];

	// The local player's own things read as "Player".
	const APlayerController* LocalPlayer = GetLocalPlayerController();
	const APlayerState* OwningPlayer = Component.GetOwningPlayer();
	const bool bLocalPlayersOwn = LocalPlayer && (Component.GetOwner() == LocalPlayer || (OwningPlayer && OwningPlayer == LocalPlayer->PlayerState));
	const FString Who = bLocalPlayersOwn ? FString(TEXT("Player")) : DisplayName(Component.GetOwner());
	const FString EntryName = Entry.Name.IsNone() ? FString::Printf(TEXT("entry %d"), EntryIndex) : Entry.Name.ToString();

	FString What;
	switch (Entry.When)
	{
	case EAdaptiveMusicWhen::OwnerHasTags:
	{
		FGameplayTagContainer Matched = Component.GetEntryMatchedTags(EntryIndex);
		const FString Tags = JoinTags(Matched.IsEmpty() ? Entry.Tags : Matched);
		What = bEnded ? FString::Printf(TEXT("%s lost %s"), *Who, *Tags) : FString::Printf(TEXT("%s has %s"), *Who, *Tags);
		break;
	}
	case EAdaptiveMusicWhen::Manual:
		What = bEnded ? FString::Printf(TEXT("%s was deactivated"), *Who) : FString::Printf(TEXT("%s is active"), *Who);
		break;
	case EAdaptiveMusicWhen::Always:
	default:
		What = bEnded ? FString::Printf(TEXT("%s stopped asking"), *Who) : FString::Printf(TEXT("%s asks for it"), *Who);
		break;
	}

	const FString Checks = DescribeAttributeChecks(Entry);
	if (!Checks.IsEmpty())
	{
		What += bEnded ? FString::Printf(TEXT(" (or no longer %s)"), *Checks) : FString::Printf(TEXT(" and %s"), *Checks);
	}
	return FString::Printf(TEXT("%s (%s)"), *What, *EntryName);
}

FString UAdaptiveMusicSubsystem::DescribeAskers(const TArray<FAsker>& Askers, bool bEnded) const
{
	TArray<FString> Causes;
	for (const FAsker& Asker : Askers)
	{
		if (const UAdaptiveMusicComponent* Component = Asker.Component.Get())
		{
			Causes.AddUnique(DescribeEntryCause(*Component, Asker.EntryIndex, bEnded));
		}
	}
	return FString::Join(Causes, TEXT(" and "));
}

FString UAdaptiveMusicSubsystem::VariantStemName(int32 LayerIndex, int32 VariantIndex) const
{
	const UAdaptiveMusicSongDefinition* Song = DesiredSong.Song;
	if (!Song || !Song->Layers.IsValidIndex(LayerIndex) || !Song->Layers[LayerIndex].Variants.IsValidIndex(VariantIndex))
	{
		return FString();
	}
	const FAdaptiveMusicLayerVariant& Variant = Song->Layers[LayerIndex].Variants[VariantIndex];
	return Variant.Wave ? Variant.Wave->GetName() : Variant.VariantTag.ToString();
}

FString UAdaptiveMusicSubsystem::DescribeLayerCause(int32 LayerIndex, bool bEnded) const
{
	const UAdaptiveMusicSongDefinition* Song = DesiredSong.Song;
	if (!Song || !Song->Layers.IsValidIndex(LayerIndex))
	{
		return FString();
	}

	TArray<FString> Causes;
	if (LayerAskers.IsValidIndex(LayerIndex))
	{
		for (const FAsker& Asker : LayerAskers[LayerIndex])
		{
			if (const UAdaptiveMusicComponent* Component = Asker.Component.Get())
			{
				Causes.AddUnique(DescribeEntryCause(*Component, Asker.EntryIndex, bEnded));
			}
		}
	}
	if (Causes.IsEmpty() && Song->Layers[LayerIndex].bStartEnabled)
	{
		Causes.Add(TEXT("it is on by default"));
	}
	return FString::Join(Causes, TEXT(" and "));
}

bool UAdaptiveMusicSubsystem::IsTagReadByEntries(const FGameplayTag& Tag) const
{
	for (const TWeakObjectPtr<UAdaptiveMusicComponent>& Weak : MusicComponents)
	{
		if (const UAdaptiveMusicComponent* Component = Weak.Get())
		{
			for (const FAdaptiveMusicEntry& Entry : Component->Entries)
			{
				// A tag read as Player.Weapon also covers Player.Weapon.Launcher.
				if ((Entry.When == EAdaptiveMusicWhen::OwnerHasTags && Tag.MatchesAny(Entry.Tags)) || Tag.MatchesAny(Entry.BlockedByTags))
				{
					return true;
				}
			}
		}
	}
	return false;
}

void UAdaptiveMusicSubsystem::TrackCauses()
{
	// Logged before the song is picked, so the log reads cause first, then what the music did.

	// The local player's tags that some entry reads.
	if (bTrackedPlayerTags)
	{
		for (const FGameplayTag& Tag : LocalPlayerTags)
		{
			if (!TrackedPlayerTags.HasTagExact(Tag) && IsTagReadByEntries(Tag))
			{
				AddMusicEvent(EAdaptiveMusicEventKind::TagAdded, FString::Printf(TEXT("+ tag %s"), *Tag.ToString()));
			}
		}
		for (const FGameplayTag& Tag : TrackedPlayerTags)
		{
			if (!LocalPlayerTags.HasTagExact(Tag) && IsTagReadByEntries(Tag))
			{
				AddMusicEvent(EAdaptiveMusicEventKind::TagRemoved, FString::Printf(TEXT("- tag %s"), *Tag.ToString()));
			}
		}
	}
	TrackedPlayerTags = LocalPlayerTags;
	bTrackedPlayerTags = true;

	// Entries of Music components playing for the local player, starting or stopping.
	const APlayerController* LocalPlayer = GetLocalPlayerController();
	TSet<TWeakObjectPtr<UAdaptiveMusicComponent>> Seen;
	for (const TWeakObjectPtr<UAdaptiveMusicComponent>& Weak : MusicComponents)
	{
		const UAdaptiveMusicComponent* Component = Weak.Get();
		if (!Component)
		{
			continue;
		}
		Seen.Add(Weak);
		const bool bForUs = Component->IsForPlayer(LocalPlayer);
		TArray<FString> ActiveNames;
		for (int32 EntryIndex = 0; EntryIndex < Component->Entries.Num(); ++EntryIndex)
		{
			if (bForUs && Component->IsEntryActive(EntryIndex))
			{
				ActiveNames.Add(FString::FromInt(EntryIndex));
			}
		}
		const FString State = FString::Join(ActiveNames, TEXT(","));
		FString* Previous = TrackedComponents.Find(Weak);
		if (Previous && *Previous != State)
		{
			TArray<FString> Was;
			Previous->ParseIntoArray(Was, TEXT(","));
			for (int32 EntryIndex = 0; EntryIndex < Component->Entries.Num(); ++EntryIndex)
			{
				const FString Key = FString::FromInt(EntryIndex);
				const bool bNow = ActiveNames.Contains(Key);
				if (bNow != Was.Contains(Key))
				{
					AddMusicEvent(EAdaptiveMusicEventKind::Request, FString::Printf(TEXT("%s: %s"),
						bNow ? TEXT("on") : TEXT("off"), *DescribeEntryCause(*Component, EntryIndex, !bNow)));
				}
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

	// Who asks for the effects now (for "Muffled ... because ...").
	TArray<FString> EffectCauses;
	TArray<FString> EffectEndCauses;
	for (const FAsker& Asker : EffectAskers)
	{
		if (const UAdaptiveMusicComponent* Component = Asker.Component.Get())
		{
			EffectCauses.AddUnique(DescribeEntryCause(*Component, Asker.EntryIndex));
			EffectEndCauses.AddUnique(DescribeEntryCause(*Component, Asker.EntryIndex, /*bEnded*/ true));
		}
	}
	const FString EffectCause = FString::Join(EffectCauses, TEXT(" and "));

	if (TrackedMixSong.Get() != Song || TrackedLayerOn.Num() != NumLayers)
	{
		TrackedMixSong = Song;
		TrackedLayerOn.SetNum(NumLayers);
		TrackedLayerCause.SetNum(NumLayers);
		TrackedLayerEndCause.SetNum(NumLayers);
		TrackedLayerVariant.SetNum(NumLayers);
		TrackedVariantEndCause.SetNum(NumLayers);
		TrackedLayerOffEndCause.SetNum(NumLayers);
		for (int32 i = 0; i < NumLayers; ++i)
		{
			TrackedLayerOn[i] = MixState.Layers[i].bEnabled;
			TrackedLayerCause[i] = DescribeLayerCause(i);
			TrackedLayerEndCause[i] = DescribeLayerCause(i, /*bEnded*/ true);
			TrackedLayerVariant[i] = MixState.Layers[i].VariantIndex;
			TrackedVariantEndCause[i] = VariantAskers.IsValidIndex(i) ? DescribeAskers({ VariantAskers[i] }, /*bEnded*/ true) : FString();
			TrackedLayerOffEndCause[i] = LayerOffAskers.IsValidIndex(i) ? DescribeAskers(LayerOffAskers[i], /*bEnded*/ true) : FString();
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
			const bool bTurnedOff = LayerOffAskers.IsValidIndex(i) && !LayerOffAskers[i].IsEmpty();
			if (bOn != TrackedLayerOn[i])
			{
				const FString Name = StemName(i);
				if (bOn)
				{
					// Back after a Layers Off ended, or turned on by an entry (or by default).
					const FString Why = !TrackedLayerOffEndCause[i].IsEmpty() ? TrackedLayerOffEndCause[i] : Cause;
					AddMusicEvent(EAdaptiveMusicEventKind::LayerOn, FString::Printf(TEXT("%s %s because %s"), *Name,
						!TrackedLayerOffEndCause[i].IsEmpty() ? TEXT("back") : TEXT("added"), Why.IsEmpty() ? TEXT("something asked for it") : *Why));
				}
				else
				{
					const FString Why = bTurnedOff ? DescribeAskers(LayerOffAskers[i]) : TrackedLayerEndCause[i];
					AddMusicEvent(EAdaptiveMusicEventKind::LayerOff, FString::Printf(TEXT("%s removed because %s"), *Name,
						!Why.IsEmpty() ? *Why : TEXT("nothing asks for it")));
				}
				TrackedLayerOn[i] = bOn;
			}
			if (bOn)
			{
				TrackedLayerCause[i] = Cause;
				TrackedLayerEndCause[i] = DescribeLayerCause(i, /*bEnded*/ true);
			}
			TrackedLayerOffEndCause[i] = bTurnedOff ? DescribeAskers(LayerOffAskers[i], /*bEnded*/ true) : FString();

			// Variant switches ("GT_Guitar_PalmMuted replaces GT_Guitar because ...").
			const int32 Variant = MixState.Layers[i].VariantIndex;
			const bool bAsked = VariantAskers.IsValidIndex(i) && VariantAskers[i].Component.IsValid();
			if (Variant != TrackedLayerVariant[i])
			{
				// Only worth a line when it's heard.
				if (bOn)
				{
					const FString Why = bAsked ? DescribeAskers({ VariantAskers[i] }) : TrackedVariantEndCause[i];
					AddMusicEvent(EAdaptiveMusicEventKind::Variant, FString::Printf(TEXT("%s replaces %s because %s"),
						*VariantStemName(i, Variant), *VariantStemName(i, TrackedLayerVariant[i]), Why.IsEmpty() ? TEXT("it is the default") : *Why));
				}
				TrackedLayerVariant[i] = Variant;
			}
			TrackedVariantEndCause[i] = bAsked ? DescribeAskers({ VariantAskers[i] }, /*bEnded*/ true) : FString();
		}

		const bool bWasMuffled = TrackedCutoffHz < OpenCutoffHz;
		const bool bMuffled = CutoffHz < OpenCutoffHz;
		if (bMuffled != bWasMuffled || (bMuffled && !FMath::IsNearlyEqual(CutoffHz, TrackedCutoffHz, 1.0f)))
		{
			if (bMuffled)
			{
				AddMusicEvent(EAdaptiveMusicEventKind::Effect, FString::Printf(TEXT("Muffled to %.0f Hz because %s"), CutoffHz,
					EffectCause.IsEmpty() ? TEXT("a layer default") : *EffectCause));
			}
			else
			{
				AddMusicEvent(EAdaptiveMusicEventKind::Effect, FString::Printf(TEXT("Muffle off because %s"),
					TrackedEffectCause.IsEmpty() ? TEXT("nothing asks for it") : *TrackedEffectCause));
			}
		}
		if (!FMath::IsNearlyEqual(GainDb, TrackedGainDb, 0.1f))
		{
			AddMusicEvent(EAdaptiveMusicEventKind::Effect, EffectCause.IsEmpty()
				? FString::Printf(TEXT("Volume %+.1f dB because %s"), GainDb, TrackedEffectCause.IsEmpty() ? TEXT("nothing asks for it") : *TrackedEffectCause)
				: FString::Printf(TEXT("Volume %+.1f dB because %s"), GainDb, *EffectCause));
		}
		TrackedCutoffHz = CutoffHz;
		TrackedGainDb = GainDb;
	}
	if (!EffectEndCauses.IsEmpty())
	{
		TrackedEffectCause = FString::Join(EffectEndCauses, TEXT(" and "));
	}
}

// ---------------------------------------------------------------------------------------------------------
// HUD
// ---------------------------------------------------------------------------------------------------------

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
