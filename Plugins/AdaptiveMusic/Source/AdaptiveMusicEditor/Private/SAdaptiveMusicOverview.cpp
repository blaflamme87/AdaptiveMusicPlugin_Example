// Copyright Epic Games, Inc. All Rights Reserved.

#include "SAdaptiveMusicOverview.h"

#include "AdaptiveMusicComponent.h"
#include "AdaptiveMusicSettings.h"
#include "AdaptiveMusicSongDefinition.h"
#include "AdaptiveMusicLevelSettings.h"
#include "AdaptiveMusicSubsystem.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AttributeSet.h"
#include "Editor.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/InheritableComponentHandler.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/World.h"
#include "Framework/Notifications/NotificationManager.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "IDetailsView.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "PropertyEditorModule.h"
#include "PropertyPath.h"
#include "SGameplayTagCombo.h"
#include "ScopedTransaction.h"
#include "Sound/SoundBase.h"
#include "Styling/AppStyle.h"
#include "Subsystems/AssetEditorSubsystem.h"
#include "UObject/UObjectIterator.h"
#include "Widgets/Docking/SDockTab.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SNumericEntryBox.h"
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/Input/SSegmentedControl.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SExpandableArea.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSplitter.h"
#include "Widgets/Notifications/SNotificationList.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Views/SHeaderRow.h"
#include "Widgets/Views/SListView.h"
#include "Widgets/Views/STableRow.h"

#define LOCTEXT_NAMESPACE "AdaptiveMusicOverview"

const FName AdaptiveMusicOverview::TabName(TEXT("AdaptiveMusicOverview"));

namespace AdaptiveMusicOverviewPrivate
{
	enum class EViewMode : uint8
	{
		Global,
		Level
	};

	namespace Columns
	{
		static const FName Bookmark(TEXT("Bookmark"));
		static const FName Owner(TEXT("Owner"));
		static const FName Entry(TEXT("Entry"));
		static const FName When(TEXT("When"));
		static const FName Song(TEXT("Song"));
		static const FName Priority(TEXT("Priority"));
		static const FName Transition(TEXT("Transition"));
		static const FName Layers(TEXT("Layers"));
		static const FName Effect(TEXT("Effect"));
		static const FName Live(TEXT("Live"));
		static const FName PlaysFor(TEXT("PlaysFor"));
	}

	/** One Music component found by a view. */
	struct FFoundComponent
	{
		TWeakObjectPtr<UAdaptiveMusicComponent> Component;
		/** Global view: the Blueprint that owns the template. Level view: the owner's Blueprint class, if any. */
		TWeakObjectPtr<UBlueprint> Blueprint;
		FString OwnerName;
		FString ComponentName;
	};

	/** One row: an entry of a component (or the component itself when it has no entries). */
	struct FRow
	{
		TWeakObjectPtr<UAdaptiveMusicComponent> Component;
		TWeakObjectPtr<UBlueprint> Blueprint;
		FString OwnerName;
		FString ComponentName;
		int32 EntryIndex = INDEX_NONE;
		bool bFirstOfComponent = false;

		const FAdaptiveMusicEntry* GetEntry() const
		{
			const UAdaptiveMusicComponent* Music = Component.Get();
			return (Music && Music->Entries.IsValidIndex(EntryIndex)) ? &Music->Entries[EntryIndex] : nullptr;
		}
	};
	using FRowPtr = TSharedPtr<FRow>;

	static FString CleanComponentName(const UObject* Object)
	{
		FString Name = GetNameSafe(Object);
		Name.RemoveFromEnd(TEXT("_GEN_VARIABLE"));
		return Name;
	}

	/** "Music.Layer.Guitar" -> "Guitar" when the tag starts with Prefix. */
	static FString ShortTag(const FGameplayTag& Tag, const TCHAR* Prefix)
	{
		FString Name = Tag.ToString();
		Name.RemoveFromStart(Prefix);
		return Name;
	}

	static FString JoinTags(const FGameplayTagContainer& Tags, const TCHAR* Prefix, const TCHAR* Separator = TEXT(", "))
	{
		TArray<FString> Names;
		for (const FGameplayTag& Tag : Tags)
		{
			Names.Add(ShortTag(Tag, Prefix));
		}
		return FString::Join(Names, Separator);
	}

	static const TCHAR* CompareSymbol(EAdaptiveMusicCompare Compare)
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

	static FString DescribeWhen(const FAdaptiveMusicEntry& Entry)
	{
		FString Text;
		switch (Entry.When)
		{
		case EAdaptiveMusicWhen::Always:       Text = TEXT("Always"); break;
		case EAdaptiveMusicWhen::OwnerHasTags: Text = Entry.Tags.IsEmpty() ? FString(TEXT("Has (no tags set)")) : FString::Printf(TEXT("Has %s"), *JoinTags(Entry.Tags, TEXT(""), TEXT(" or "))); break;
		case EAdaptiveMusicWhen::Manual:       Text = TEXT("Manual"); break;
		}
		if (!Entry.BlockedByTags.IsEmpty())
		{
			Text += FString::Printf(TEXT(", not %s"), *JoinTags(Entry.BlockedByTags, TEXT(""), TEXT(" or ")));
		}
		for (const FAdaptiveMusicAttributeCheck& Check : Entry.AttributeChecks)
		{
			Text += FString::Printf(TEXT(", %s %s %g"), Check.Attribute.IsValid() ? *Check.Attribute.GetName() : TEXT("(attribute)"), CompareSymbol(Check.Compare), Check.Value);
			if (Check.Of.IsValid())
			{
				Text += FString::Printf(TEXT(" of %s"), *Check.Of.GetName());
			}
		}
		if (!Entry.OnlyInLevels.IsEmpty())
		{
			TArray<FString> Levels;
			for (const TSoftObjectPtr<UWorld>& Level : Entry.OnlyInLevels)
			{
				Levels.Add(Level.GetAssetName());
			}
			Text += FString::Printf(TEXT(", in %s"), *FString::Join(Levels, TEXT(" or ")));
		}
		if (Entry.HoldFor > 0.0f)
		{
			Text += FString::Printf(TEXT(", hold %gs"), Entry.HoldFor);
		}
		return Text;
	}

	static FString DescribeSong(const FAdaptiveMusicEntry& Entry)
	{
		FString Text;
		if (Entry.Song)
		{
			Text = Entry.Song->GetName();
			if (Entry.State.IsValid())
			{
				Text += FString::Printf(TEXT(" (%s)"), *ShortTag(Entry.State, TEXT("Music.State.")));
			}
		}
		if (Entry.GoToSection.IsValid())
		{
			Text += FString::Printf(TEXT("%sgo to %s"), Text.IsEmpty() ? TEXT("") : TEXT(", "), *ShortTag(Entry.GoToSection, TEXT("Music.Section.")));
		}
		return Text;
	}

	/** "Next bar, fade 1s / 0.5s, resume, stinger X" */
	static FString DescribeTransition(const FAdaptiveMusicTransition& Transition)
	{
		TArray<FString> Parts;
		switch (Transition.Quantization)
		{
		case EAdaptiveMusicQuantization::Immediate:  Parts.Add(TEXT("Immediate")); break;
		case EAdaptiveMusicQuantization::Beat:       Parts.Add(TEXT("Next beat")); break;
		case EAdaptiveMusicQuantization::Bar:        Parts.Add(TEXT("Next bar")); break;
		case EAdaptiveMusicQuantization::Phrase:     Parts.Add(TEXT("Next phrase")); break;
		case EAdaptiveMusicQuantization::SectionEnd: Parts.Add(TEXT("Section end")); break;
		}
		Parts.Add(FString::Printf(TEXT("fade %gs / %gs"), Transition.FadeOutTime, Transition.FadeInTime));
		const FAdaptiveMusicStartOptions& Start = Transition.StartOptions;
		switch (Start.Mode)
		{
		case EAdaptiveMusicStartMode::FromStart: break;
		case EAdaptiveMusicStartMode::Resume:    Parts.Add(TEXT("resume")); break;
		case EAdaptiveMusicStartMode::Section:   Parts.Add(FString::Printf(TEXT("at %s"), *ShortTag(Start.Section, TEXT("Music.Section.")))); break;
		case EAdaptiveMusicStartMode::Bar:       Parts.Add(FString::Printf(TEXT("at bar %d"), Start.Bar)); break;
		}
		if (Transition.Stinger)
		{
			Parts.Add(FString::Printf(TEXT("stinger %s"), *Transition.Stinger->GetName()));
		}
		return FString::Join(Parts, TEXT(", "));
	}

	/** The transition an entry's song switches in with, and where it comes from. Empty when the entry asks for no song. */
	static FString DescribeEntryTransition(const UAdaptiveMusicComponent& Music, int32 EntryIndex)
	{
		const FAdaptiveMusicEntry* Entry = Music.Entries.IsValidIndex(EntryIndex) ? &Music.Entries[EntryIndex] : nullptr;
		if (!Entry || !Entry->Song)
		{
			return FString();
		}
		return FString::Printf(TEXT("%s (%s)"), *DescribeTransition(Music.GetEntryTransition(EntryIndex)),
			Entry->bOverrideTransition ? TEXT("entry override") : TEXT("song's Transition In"));
	}

	/** "+Guitar, -Drums, Guitar: PalmMuted" */
	static FString DescribeLayers(const FAdaptiveMusicEntry& Entry)
	{
		TArray<FString> Parts;
		for (const FGameplayTag& Tag : Entry.Layers)
		{
			Parts.Add(TEXT("+") + ShortTag(Tag, TEXT("Music.Layer.")));
		}
		for (const FGameplayTag& Tag : Entry.LayersOff)
		{
			Parts.Add(TEXT("-") + ShortTag(Tag, TEXT("Music.Layer.")));
		}
		for (const FAdaptiveMusicVariantChoice& Choice : Entry.Variants)
		{
			Parts.Add(FString::Printf(TEXT("%s: %s"), *ShortTag(Choice.Layer, TEXT("Music.Layer.")), *ShortTag(Choice.Variant, TEXT("Music.Variant."))));
		}
		return FString::Join(Parts, TEXT(", "));
	}

	static FString DescribeEffect(const FAdaptiveMusicEntry& Entry)
	{
		const FAdaptiveMusicEffect& Effect = Entry.Effect;
		TArray<FString> Parts;
		if (Effect.bMuffle)
		{
			Parts.Add(FString::Printf(TEXT("Muffle %.0f Hz"), Effect.MuffleCutoffHz));
		}
		if (!FMath::IsNearlyZero(Effect.GainDb))
		{
			Parts.Add(FString::Printf(TEXT("%+.1f dB"), Effect.GainDb));
		}
		if (!Parts.IsEmpty() && !Effect.OnlyLayers.IsEmpty())
		{
			Parts.Add(FString::Printf(TEXT("only %s"), *JoinTags(Effect.OnlyLayers, TEXT("Music.Layer."))));
		}
		if (!Entry.OnlyInSongs.IsEmpty() && (!Parts.IsEmpty() || !Entry.Layers.IsEmpty() || !Entry.LayersOff.IsEmpty() || !Entry.Variants.IsEmpty() || Entry.GoToSection.IsValid()))
		{
			TArray<FString> Songs;
			for (const UAdaptiveMusicSongDefinition* Song : Entry.OnlyInSongs)
			{
				Songs.Add(GetNameSafe(Song));
			}
			Parts.Add(FString::Printf(TEXT("in %s"), *FString::Join(Songs, TEXT(" or "))));
		}
		return FString::Join(Parts, TEXT(", "));
	}

	static FString PlayerName(const APlayerState* Player)
	{
		if (!Player)
		{
			return FString();
		}
		// The player at this editor is "You"; others by their player name.
		if (const APlayerController* Controller = Player->GetPlayerController(); Controller && Controller->IsLocalController())
		{
			return TEXT("You");
		}
		const FString Name = Player->GetPlayerName();
		return Name.IsEmpty() ? Player->GetName() : Name;
	}

	/** The template a placed or spawned component was made from, and the Blueprint that owns it. */
	static UAdaptiveMusicComponent* FindBlueprintTemplate(const UAdaptiveMusicComponent* Instance, UBlueprint*& OutBlueprint)
	{
		OutBlueprint = nullptr;
		if (!Instance || Instance->IsTemplate())
		{
			return nullptr;
		}
		UAdaptiveMusicComponent* Archetype = Cast<UAdaptiveMusicComponent>(Instance->GetArchetype());
		if (!Archetype || Archetype == UAdaptiveMusicComponent::StaticClass()->GetDefaultObject())
		{
			return nullptr;
		}
		// SCS and inherited templates live under the generated class; native ones under its default object.
		UBlueprintGeneratedClass* GeneratedClass = Archetype->GetTypedOuter<UBlueprintGeneratedClass>();
		if (!GeneratedClass)
		{
			if (const AActor* OuterDefault = Cast<AActor>(Archetype->GetOuter()); OuterDefault && OuterDefault->HasAnyFlags(RF_ClassDefaultObject))
			{
				GeneratedClass = Cast<UBlueprintGeneratedClass>(OuterDefault->GetClass());
			}
		}
		OutBlueprint = GeneratedClass ? Cast<UBlueprint>(GeneratedClass->ClassGeneratedBy) : nullptr;
		return OutBlueprint ? Archetype : nullptr;
	}

	static void Notify(const FText& Message, bool bSuccess)
	{
		FNotificationInfo Info(Message);
		Info.ExpireDuration = 4.0f;
		if (TSharedPtr<SNotificationItem> Item = FSlateNotificationManager::Get().AddNotification(Info))
		{
			Item->SetCompletionState(bSuccess ? SNotificationItem::CS_Success : SNotificationItem::CS_Fail);
		}
	}

	/**
	 * Bookmarks, per user (Saved/Config/.../EditorPerProjectUserSettings.ini). The Global view bookmarks Blueprints,
	 * the Level view bookmarks actors. In the Level view a row also counts as bookmarked when its Blueprint is, so
	 * actors spawned while playing show up too.
	 */
	enum class EBookmark : uint8 { None, Actor, Blueprint };

	namespace Bookmarks
	{
		static const TCHAR* Section = TEXT("AdaptiveMusic.Overview");

		static TSet<FString>& Get()
		{
			static TSet<FString> Keys;
			static bool bLoaded = false;
			if (!bLoaded && GConfig)
			{
				bLoaded = true;
				TArray<FString> Saved;
				GConfig->GetArray(Section, TEXT("Bookmarks"), Saved, GEditorPerProjectIni);
				Keys.Append(Saved);
			}
			return Keys;
		}

		static void Save()
		{
			if (GConfig)
			{
				TArray<FString> Sorted = Get().Array();
				Sorted.Sort();
				GConfig->SetArray(Section, TEXT("Bookmarks"), Sorted, GEditorPerProjectIni);
				GConfig->Flush(false, GEditorPerProjectIni);
			}
		}

		static FString BlueprintKey(const UBlueprint* Blueprint)
		{
			return Blueprint ? FString(TEXT("Blueprint:")) + Blueprint->GetPathName() : FString();
		}

		/** "Actor:<level package>/<actor label>": the same in the editor and while playing. */
		static FString ActorKey(const AActor* Actor)
		{
			const UWorld* World = Actor ? Actor->GetWorld() : nullptr;
			if (!World)
			{
				return FString();
			}
			return FString::Printf(TEXT("Actor:%s/%s"), *UWorld::RemovePIEPrefix(World->GetOutermost()->GetName()), *Actor->GetActorLabel());
		}
	}

	class SAdaptiveMusicOverview;

	class SOverviewRow : public SMultiColumnTableRow<FRowPtr>
	{
	public:
		SLATE_BEGIN_ARGS(SOverviewRow) {}
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs, const TSharedRef<STableViewBase>& OwnerTable, FRowPtr InRow, TWeakPtr<SAdaptiveMusicOverview> InOverview);
		virtual TSharedRef<SWidget> GenerateWidgetForColumn(const FName& ColumnName) override;

	private:
		FText GetCellText(FName ColumnName) const;
		FSlateColor GetCellColor(FName ColumnName) const;

		FRowPtr Row;
		TWeakPtr<SAdaptiveMusicOverview> Overview;
	};

	/**
	 * Music States table: State | Priority, highest first. Edits go straight to Project Settings > Adaptive Music
	 * (Config/DefaultGame.ini).
	 */
	class SMusicStatesTable : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SMusicStatesTable) {}
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs)
		{
			ChildSlot
			[
				SAssignNew(RowsBox, SVerticalBox)
			];
			Rebuild();
			SettingsChangedHandle = GetMutableDefault<UAdaptiveMusicSettings>()->OnSettingChanged().AddSP(this, &SMusicStatesTable::OnSettingsChanged);
		}

		virtual ~SMusicStatesTable() override
		{
			if (UObjectInitialized())
			{
				GetMutableDefault<UAdaptiveMusicSettings>()->OnSettingChanged().Remove(SettingsChangedHandle);
			}
		}

		int32 NumStates() const { return GetDefault<UAdaptiveMusicSettings>()->MusicStates.Num(); }

	private:
		static FString StateName(const FGameplayTag& Tag)
		{
			return Tag.IsValid() ? ShortTag(Tag, TEXT("Music.State.")) : FString(TEXT("(none)"));
		}

		void Rebuild()
		{
			bRebuildPending = false;
			RowsBox->ClearChildren();

			TArray<TPair<FGameplayTag, int32>> States;
			for (const TPair<FGameplayTag, int32>& Pair : GetDefault<UAdaptiveMusicSettings>()->MusicStates)
			{
				States.Add(Pair);
			}
			States.Sort([](const TPair<FGameplayTag, int32>& A, const TPair<FGameplayTag, int32>& B)
			{
				return A.Value != B.Value ? A.Value > B.Value : A.Key.ToString() < B.Key.ToString();
			});

			// Header.
			RowsBox->AddSlot()
			.AutoHeight()
			.Padding(4.0f, 2.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f)
				[
					SNew(STextBlock).Font(FAppStyle::GetFontStyle("BoldFont")).Text(LOCTEXT("StatesCol_State", "State"))
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SBox).WidthOverride(110.0f)
					[
						SNew(STextBlock).Font(FAppStyle::GetFontStyle("BoldFont")).Text(LOCTEXT("StatesCol_Priority", "Priority"))
						.ToolTipText(LOCTEXT("StatesCol_Priority_Tip", "When several songs are asked for, the one with the highest priority plays."))
					]
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SBox).WidthOverride(28.0f)
				]
			];

			for (const TPair<FGameplayTag, int32>& State : States)
			{
				const FGameplayTag KeyTag = State.Key;
				RowsBox->AddSlot()
				.AutoHeight()
				.Padding(4.0f, 1.0f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.FillWidth(1.0f)
					.VAlign(VAlign_Center)
					[
						SNew(SGameplayTagCombo)
						.Filter(TEXT("Music.State"))
						.Tag(KeyTag)
						.OnTagChanged(this, &SMusicStatesTable::OnStateTagChanged, KeyTag)
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					[
						SNew(SBox)
						.WidthOverride(110.0f)
						[
							SNew(SNumericEntryBox<int32>)
							.AllowSpin(true)
							.MinSliderValue(0)
							.MaxSliderValue(200)
							.Value_Lambda([KeyTag]() -> TOptional<int32>
							{
								const int32* Priority = GetDefault<UAdaptiveMusicSettings>()->MusicStates.Find(KeyTag);
								return Priority ? TOptional<int32>(*Priority) : TOptional<int32>();
							})
							.OnValueChanged(this, &SMusicStatesTable::OnPriorityChanged, KeyTag, false)
							.OnValueCommitted_Lambda([this, KeyTag](int32 Value, ETextCommit::Type) { OnPriorityChanged(Value, KeyTag, true); })
						]
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					.Padding(4.0f, 0.0f, 0.0f, 0.0f)
					[
						SNew(SButton)
						.ButtonStyle(FAppStyle::Get(), "SimpleButton")
						.ToolTipText(FText::Format(LOCTEXT("RemoveState_Tip", "Remove {0} from the table (it then counts as priority 0)."), FText::FromString(StateName(KeyTag))))
						.OnClicked(this, &SMusicStatesTable::OnRemoveClicked, KeyTag)
						[
							SNew(SImage)
							.Image(FAppStyle::GetBrush("Icons.Delete"))
							.ColorAndOpacity(FSlateColor::UseForeground())
						]
					]
				];
			}

			// Add a state: pick a Music.State tag that isn't in the table yet.
			RowsBox->AddSlot()
			.AutoHeight()
			.Padding(4.0f, 4.0f, 4.0f, 2.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				.Padding(0.0f, 0.0f, 6.0f, 0.0f)
				[
					SNew(STextBlock)
					.Text(LOCTEXT("AddState", "Add state:"))
					.ColorAndOpacity(FSlateColor::UseSubduedForeground())
				]
				+ SHorizontalBox::Slot()
				.FillWidth(1.0f)
				.VAlign(VAlign_Center)
				[
					SNew(SGameplayTagCombo)
					.Filter(TEXT("Music.State"))
					.Tag(FGameplayTag())
					.OnTagChanged(this, &SMusicStatesTable::OnAddState)
				]
			];
		}

		/** Writes the table to Project Settings and tells everyone that listens (Project Settings, this table). */
		void Commit(UAdaptiveMusicSettings* Settings)
		{
			FProperty* Property = UAdaptiveMusicSettings::StaticClass()->FindPropertyByName(GET_MEMBER_NAME_CHECKED(UAdaptiveMusicSettings, MusicStates));
			FPropertyChangedEvent Event(Property, EPropertyChangeType::ValueSet);
			Settings->PostEditChangeProperty(Event);
			Settings->TryUpdateDefaultConfigFile();
		}

		void OnPriorityChanged(int32 Value, FGameplayTag MusicTag, bool bCommit)
		{
			UAdaptiveMusicSettings* Settings = GetMutableDefault<UAdaptiveMusicSettings>();
			if (int32* Priority = Settings->MusicStates.Find(MusicTag))
			{
				*Priority = Value;
				if (bCommit)
				{
					Commit(Settings);
				}
			}
		}

		void OnStateTagChanged(const FGameplayTag NewTag, FGameplayTag OldTag)
		{
			UAdaptiveMusicSettings* Settings = GetMutableDefault<UAdaptiveMusicSettings>();
			if (NewTag == OldTag || !Settings->MusicStates.Contains(OldTag))
			{
				return;
			}
			if (Settings->MusicStates.Contains(NewTag))
			{
				Notify(FText::Format(LOCTEXT("StateExists", "{0} is already in the Music States table."), FText::FromString(StateName(NewTag))), false);
				RequestRebuild();
				return;
			}
			const int32 Priority = Settings->MusicStates.FindAndRemoveChecked(OldTag);
			if (NewTag.IsValid())
			{
				Settings->MusicStates.Add(NewTag, Priority);
			}
			Commit(Settings);
		}

		void OnAddState(const FGameplayTag NewTag)
		{
			UAdaptiveMusicSettings* Settings = GetMutableDefault<UAdaptiveMusicSettings>();
			if (!NewTag.IsValid())
			{
				return;
			}
			if (Settings->MusicStates.Contains(NewTag))
			{
				Notify(FText::Format(LOCTEXT("StateExists", "{0} is already in the Music States table."), FText::FromString(StateName(NewTag))), false);
				RequestRebuild();
				return;
			}
			Settings->MusicStates.Add(NewTag, 0);
			Commit(Settings);
		}

		FReply OnRemoveClicked(FGameplayTag ReplyTag)
		{
			UAdaptiveMusicSettings* Settings = GetMutableDefault<UAdaptiveMusicSettings>();
			if (Settings->MusicStates.Remove(ReplyTag) > 0)
			{
				Commit(Settings);
			}
			return FReply::Handled();
		}

		void OnSettingsChanged(UObject*, FPropertyChangedEvent& Event)
		{
			// Only the Music States table; while a priority is being dragged the rows stay (their values update live).
			if (Event.GetMemberPropertyName() == GET_MEMBER_NAME_CHECKED(UAdaptiveMusicSettings, MusicStates) || Event.GetPropertyName() == NAME_None)
			{
				RequestRebuild();
			}
		}

		/** Rebuilds next frame, not inside the callback of a widget that the rebuild would destroy. */
		void RequestRebuild()
		{
			if (!bRebuildPending)
			{
				bRebuildPending = true;
				RegisterActiveTimer(0.0f, FWidgetActiveTimerDelegate::CreateLambda([this](double, float)
				{
					Rebuild();
					return EActiveTimerReturnType::Stop;
				}));
			}
		}

		TSharedPtr<SVerticalBox> RowsBox;
		FDelegateHandle SettingsChangedHandle;
		bool bRebuildPending = false;
	};

	class SAdaptiveMusicOverview : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SAdaptiveMusicOverview) {}
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs);
		virtual ~SAdaptiveMusicOverview() override;

		EViewMode GetMode() const { return Mode; }

		/** Whether the row's actor (Level view) or Blueprint is bookmarked. */
		EBookmark GetBookmark(const FRow& Row) const;
		/** Bookmarks or un-bookmarks the row's actor (Level view) or Blueprint (Global view). */
		void ToggleBookmark(const FRow& Row);

		/** The world the Level view shows: the running game while playing, else the editor level. */
		static UWorld* GetLevelWorld()
		{
			if (!GEditor)
			{
				return nullptr;
			}
			if (GEditor->PlayWorld)
			{
				return GEditor->PlayWorld;
			}
			return GEditor->GetEditorWorldContext().World();
		}

	private:
		// ---- Gathering ----
		void Rescan();
		void GatherGlobal(TArray<FFoundComponent>& Out) const;
		void GatherLevel(TArray<FFoundComponent>& Out) const;
		void RebuildRows();
		bool PassesFilter(const FRow& Row) const;

		// ---- UI ----
		void BuildColumns();
		TSharedRef<ITableRow> OnGenerateRow(FRowPtr Item, const TSharedRef<STableViewBase>& OwnerTable);
		void OnSelectionChanged(FRowPtr Item, ESelectInfo::Type SelectInfo);
		void OnRowDoubleClicked(FRowPtr Item);
		void OnModeChanged(EViewMode NewMode);
		void OnFilterChanged(const FText& Text);
		void OnComponentPropertiesChanged(const FPropertyChangedEvent& Event);
		FReply OnRefreshClicked();
		FReply OnApplyToBlueprintClicked();
		bool CanApplyToBlueprint() const;
		FText GetHeaderText() const;
		FText GetDetailsTitle() const;
		FText GetLiveStatusText() const;
		EActiveTimerReturnType OnTimer(double InCurrentTime, float InDeltaTime);
		void SelectComponent(UAdaptiveMusicComponent* Component);
		/** Expands one entry of the selected component in the details panel and scrolls to it. */
		void ShowEntry(int32 EntryIndex);

		EViewMode Mode = EViewMode::Global;
		FString FilterText;
		bool bBookmarkedOnly = false;

		TArray<FFoundComponent> Found;
		/** For the Level view: what was found last, to notice spawns, deaths and Play starting or stopping. */
		TArray<TWeakObjectPtr<UAdaptiveMusicComponent>> FoundSignature;
		TArray<int32> FoundEntryCounts;
		TWeakObjectPtr<UWorld> FoundWorld;

		TArray<FRowPtr> Rows;
		TSharedPtr<SListView<FRowPtr>> ListView;
		TSharedPtr<SHeaderRow> HeaderRow;
		TSharedPtr<IDetailsView> DetailsView;
		TSharedPtr<SMusicStatesTable> StatesTable;
		TWeakObjectPtr<UAdaptiveMusicComponent> SelectedComponent;
		int32 SelectedEntryIndex = INDEX_NONE;
		FDelegateHandle EndPIEHandle;
	};

	// ---------------------------------------------------------------------------------------------------------------
	// Row
	// ---------------------------------------------------------------------------------------------------------------

	void SOverviewRow::Construct(const FArguments& InArgs, const TSharedRef<STableViewBase>& OwnerTable, FRowPtr InRow, TWeakPtr<SAdaptiveMusicOverview> InOverview)
	{
		Row = InRow;
		Overview = InOverview;
		SMultiColumnTableRow<FRowPtr>::Construct(FSuperRowType::FArguments().Padding(FMargin(0.0f, 2.0f)), OwnerTable);
	}

	TSharedRef<SWidget> SOverviewRow::GenerateWidgetForColumn(const FName& ColumnName)
	{
		if (ColumnName == Columns::Bookmark)
		{
			if (!Row->bFirstOfComponent)
			{
				return SNullWidget::NullWidget;
			}
			auto GetState = [this]()
			{
				const TSharedPtr<SAdaptiveMusicOverview> Pinned = Overview.Pin();
				return Pinned ? Pinned->GetBookmark(*Row) : EBookmark::None;
			};
			return SNew(SBox)
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Center)
				[
					SNew(SButton)
					.ButtonStyle(FAppStyle::Get(), "SimpleButton")
					.ContentPadding(FMargin(1.0f))
					.ToolTipText_Lambda([this, GetState]()
					{
						const TSharedPtr<SAdaptiveMusicOverview> Pinned = Overview.Pin();
						const bool bLevel = Pinned && Pinned->GetMode() == EViewMode::Level;
						switch (GetState())
						{
						case EBookmark::Actor:
							return LOCTEXT("Bookmark_Actor", "Bookmarked. Click to remove the bookmark.");
						case EBookmark::Blueprint:
							return bLevel
								? LOCTEXT("Bookmark_ViaBlueprint", "Bookmarked through its Blueprint (remove it in the Global view). Click to also bookmark this actor.")
								: LOCTEXT("Bookmark_Blueprint", "Bookmarked: this Blueprint and, in the Level view, every actor made from it. Click to remove the bookmark.");
						default:
							return bLevel
								? LOCTEXT("Bookmark_AddActor", "Bookmark this actor, to see it with \"Bookmarked only\". To include actors spawned while playing, bookmark their Blueprint in the Global view.")
								: LOCTEXT("Bookmark_AddBlueprint", "Bookmark this Blueprint, to see it (and, in the Level view, its actors) with \"Bookmarked only\".");
						}
					})
					.OnClicked_Lambda([this]()
					{
						if (const TSharedPtr<SAdaptiveMusicOverview> Pinned = Overview.Pin())
						{
							Pinned->ToggleBookmark(*Row);
						}
						return FReply::Handled();
					})
					[
						SNew(SImage)
						.Image_Lambda([GetState]()
						{
							return FAppStyle::GetBrush(GetState() == EBookmark::None ? "Icons.Star.Outline" : "Icons.Star");
						})
						.ColorAndOpacity_Lambda([this, GetState]()
						{
							const TSharedPtr<SAdaptiveMusicOverview> Pinned = Overview.Pin();
							switch (GetState())
							{
							case EBookmark::Actor:
								return FSlateColor(FLinearColor(1.0f, 0.75f, 0.1f));
							case EBookmark::Blueprint:
								// Dimmer in the Level view: bookmarked through the Blueprint, not this actor.
								return FSlateColor(FLinearColor(1.0f, 0.75f, 0.1f, Pinned && Pinned->GetMode() == EViewMode::Level ? 0.45f : 1.0f));
							default:
								return FSlateColor::UseSubduedForeground();
							}
						})
					]
				];
		}

		const bool bBold = ColumnName == Columns::Owner || ColumnName == Columns::Live;
		return SNew(SBox)
			.Padding(FMargin(4.0f, 0.0f))
			.VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text(this, &SOverviewRow::GetCellText, ColumnName)
				.ColorAndOpacity(this, &SOverviewRow::GetCellColor, ColumnName)
				.Font(bBold ? FAppStyle::GetFontStyle("BoldFont") : FAppStyle::GetFontStyle("NormalFont"))
				.ToolTipText(this, &SOverviewRow::GetCellText, ColumnName)
			];
	}

	FText SOverviewRow::GetCellText(FName ColumnName) const
	{
		const UAdaptiveMusicComponent* Music = Row->Component.Get();
		if (!Music)
		{
			return ColumnName == Columns::Owner ? LOCTEXT("Gone", "(gone)") : FText::GetEmpty();
		}

		if (ColumnName == Columns::Owner)
		{
			if (!Row->bFirstOfComponent)
			{
				return FText::GetEmpty();
			}
			return Row->ComponentName == TEXT("AdaptiveMusic")
				? FText::FromString(Row->OwnerName)
				: FText::FromString(FString::Printf(TEXT("%s . %s"), *Row->OwnerName, *Row->ComponentName));
		}

		if (ColumnName == Columns::PlaysFor)
		{
			if (!Row->bFirstOfComponent || Music->IsTemplate())
			{
				return FText::GetEmpty();
			}
			TArray<FString> Players;
			if (const APlayerState* Owner = Music->GetOwningPlayer())
			{
				Players.Add(FString::Printf(TEXT("%s (own)"), *PlayerName(Owner)));
			}
			for (const APlayerState* Target : Music->GetMusicTargets())
			{
				Players.AddUnique(PlayerName(Target));
			}
			return Players.IsEmpty() ? LOCTEXT("Nobody", "nobody") : FText::FromString(FString::Join(Players, TEXT(", ")));
		}

		const FAdaptiveMusicEntry* Entry = Row->GetEntry();
		if (!Entry)
		{
			return ColumnName == Columns::Entry ? LOCTEXT("NoEntries", "(no entries)") : FText::GetEmpty();
		}

		if (ColumnName == Columns::Entry)
		{
			return Entry->Name.IsNone() ? FText::FromString(FString::Printf(TEXT("Entry %d"), Row->EntryIndex)) : FText::FromName(Entry->Name);
		}
		if (ColumnName == Columns::When)
		{
			return FText::FromString(DescribeWhen(*Entry));
		}
		if (ColumnName == Columns::Song)
		{
			return FText::FromString(DescribeSong(*Entry));
		}
		if (ColumnName == Columns::Priority)
		{
			if (!Entry->Song)
			{
				return FText::GetEmpty();
			}
			const int32 Priority = Music->GetEntryPriority(Row->EntryIndex);
			return Entry->bOverridePriority
				? FText::FromString(FString::Printf(TEXT("%d (override)"), Priority))
				: FText::AsNumber(Priority);
		}
		if (ColumnName == Columns::Transition)
		{
			return FText::FromString(DescribeEntryTransition(*Music, Row->EntryIndex));
		}
		if (ColumnName == Columns::Layers)
		{
			return FText::FromString(DescribeLayers(*Entry));
		}
		if (ColumnName == Columns::Effect)
		{
			return FText::FromString(DescribeEffect(*Entry));
		}
		if (ColumnName == Columns::Live)
		{
			if (Music->IsTemplate() || !Music->HasBegunPlay())
			{
				return FText::GetEmpty();
			}
			if (!Music->IsEntryActive(Row->EntryIndex))
			{
				return FText::GetEmpty();
			}
			const UWorld* World = Music->GetWorld();
			const UAdaptiveMusicSubsystem* Subsystem = UAdaptiveMusicSubsystem::Get(Music);
			const APlayerController* LocalPlayer = World ? World->GetFirstPlayerController() : nullptr;
			if (Subsystem && Entry->Song && Music->IsForPlayer(LocalPlayer))
			{
				const FAdaptiveMusicDesiredSong& Desired = Subsystem->GetDesiredSong();
				if (Desired.Song == Entry->Song && Desired.Priority == Music->GetEntryPriority(Row->EntryIndex))
				{
					return LOCTEXT("Wins", "ON, wins");
				}
			}
			return LOCTEXT("On", "ON");
		}
		return FText::GetEmpty();
	}

	FSlateColor SOverviewRow::GetCellColor(FName ColumnName) const
	{
		const UAdaptiveMusicComponent* Music = Row->Component.Get();
		if (!Music)
		{
			return FSlateColor::UseSubduedForeground();
		}
		if (ColumnName == Columns::Live)
		{
			return FLinearColor(0.3f, 1.0f, 0.4f);
		}
		// In the Level view, entries that don't apply right now are dimmed while playing.
		const TSharedPtr<SAdaptiveMusicOverview> Pinned = Overview.Pin();
		if (Pinned && Pinned->GetMode() == EViewMode::Level && Music->HasBegunPlay() && ColumnName != Columns::Owner && ColumnName != Columns::PlaysFor
			&& !Music->IsEntryActive(Row->EntryIndex))
		{
			return FSlateColor::UseSubduedForeground();
		}
		return FSlateColor::UseForeground();
	}

	// ---------------------------------------------------------------------------------------------------------------
	// Overview
	// ---------------------------------------------------------------------------------------------------------------

	void SAdaptiveMusicOverview::Construct(const FArguments& InArgs)
	{
		FPropertyEditorModule& PropertyEditor = FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor");

		FDetailsViewArgs DetailsArgs;
		DetailsArgs.bHideSelectionTip = true;
		DetailsArgs.bAllowSearch = true;
		DetailsArgs.NameAreaSettings = FDetailsViewArgs::HideNameArea;
		DetailsArgs.bShowOptions = false;
		DetailsView = PropertyEditor.CreateDetailView(DetailsArgs);
		// Only the Music component's own settings (not activation, replication, tags...).
		DetailsView->SetIsPropertyVisibleDelegate(FIsPropertyVisible::CreateLambda([](const FPropertyAndParent& PropertyAndParent)
		{
			const FProperty* Root = PropertyAndParent.ParentProperties.IsEmpty() ? &PropertyAndParent.Property : PropertyAndParent.ParentProperties.Last();
			return Root && Root->GetOwnerClass() == UAdaptiveMusicComponent::StaticClass();
		}));
		DetailsView->OnFinishedChangingProperties().AddSP(this, &SAdaptiveMusicOverview::OnComponentPropertiesChanged);

		if (GConfig)
		{
			GConfig->GetBool(Bookmarks::Section, TEXT("bBookmarkedOnly"), bBookmarkedOnly, GEditorPerProjectIni);
		}

		HeaderRow = SNew(SHeaderRow);
		BuildColumns();

		ChildSlot
		[
			SNew(SVerticalBox)

			// Toolbar: view, search, refresh, apply.
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(4.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				[
					SNew(SSegmentedControl<EViewMode>)
					.Value_Lambda([this]() { return Mode; })
					.OnValueChanged(this, &SAdaptiveMusicOverview::OnModeChanged)
					+ SSegmentedControl<EViewMode>::Slot(EViewMode::Global)
						.Text(LOCTEXT("GlobalView", "Global"))
						.ToolTip(LOCTEXT("GlobalView_Tip", "Every Blueprint in the project with an Adaptive Music component. Edits change the Blueprint."))
					+ SSegmentedControl<EViewMode>::Slot(EViewMode::Level)
						.Text(LOCTEXT("LevelView", "Level"))
						.ToolTip(LOCTEXT("LevelView_Tip", "The actors in the open level with an Adaptive Music component; the running game while playing (updates live)."))
				]
				+ SHorizontalBox::Slot()
				.FillWidth(1.0f)
				.Padding(8.0f, 0.0f)
				.VAlign(VAlign_Center)
				[
					SNew(SSearchBox)
					.HintText(LOCTEXT("Search", "Filter by owner, entry, tag, song..."))
					.OnTextChanged(this, &SAdaptiveMusicOverview::OnFilterChanged)
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				.Padding(0.0f, 0.0f, 8.0f, 0.0f)
				[
					SNew(SCheckBox)
					.IsChecked_Lambda([this]() { return bBookmarkedOnly ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
					.OnCheckStateChanged_Lambda([this](ECheckBoxState State)
					{
						bBookmarkedOnly = State == ECheckBoxState::Checked;
						if (GConfig)
						{
							GConfig->SetBool(Bookmarks::Section, TEXT("bBookmarkedOnly"), bBookmarkedOnly, GEditorPerProjectIni);
							GConfig->Flush(false, GEditorPerProjectIni);
						}
						RebuildRows();
					})
					.ToolTipText(LOCTEXT("BookmarkedOnly_Tip", "Show only bookmarked rows (click the star at the start of a row). In the Level view this includes actors made from bookmarked Blueprints."))
					[
						SNew(STextBlock)
						.Text(LOCTEXT("BookmarkedOnly", "Bookmarked only"))
					]
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.Padding(2.0f, 0.0f)
				[
					SNew(SButton)
					.Text(LOCTEXT("ApplyToBlueprint", "Apply to Blueprint"))
					.ToolTipText(LOCTEXT("ApplyToBlueprint_Tip", "Copy the selected instance's entries to its Blueprint (keeps changes made while playing). Save the Blueprint afterwards."))
					.Visibility_Lambda([this]() { return Mode == EViewMode::Level ? EVisibility::Visible : EVisibility::Collapsed; })
					.IsEnabled(this, &SAdaptiveMusicOverview::CanApplyToBlueprint)
					.OnClicked(this, &SAdaptiveMusicOverview::OnApplyToBlueprintClicked)
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.Padding(2.0f, 0.0f)
				[
					SNew(SButton)
					.Text(LOCTEXT("Refresh", "Refresh"))
					.ToolTipText(LOCTEXT("Refresh_Tip", "Find the Adaptive Music components again."))
					.OnClicked(this, &SAdaptiveMusicOverview::OnRefreshClicked)
				]
			]

			// What the view shows; while playing, what the music does.
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(8.0f, 0.0f, 8.0f, 4.0f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(STextBlock)
					.Text(this, &SAdaptiveMusicOverview::GetHeaderText)
					.ColorAndOpacity(FSlateColor::UseSubduedForeground())
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(STextBlock)
					.Text(this, &SAdaptiveMusicOverview::GetLiveStatusText)
					.Visibility_Lambda([this]() { return GetLiveStatusText().IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible; })
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(STextBlock)
					.ColorAndOpacity(FLinearColor(1.0f, 0.75f, 0.1f))
					.Visibility_Lambda([this]() { return bBookmarkedOnly ? EVisibility::Visible : EVisibility::Collapsed; })
					.Text_Lambda([this]()
					{
						int32 Shown = 0;
						const UAdaptiveMusicComponent* Last = nullptr;
						for (const FRowPtr& Row : Rows)
						{
							if (Row->Component.Get() != Last)
							{
								Last = Row->Component.Get();
								++Shown;
							}
						}
						return Shown == 0 && FilterText.IsEmpty()
							? LOCTEXT("NoBookmarks", "Bookmarked only: nothing bookmarked here yet. Untick it and click the star at the start of a row.")
							: FText::Format(LOCTEXT("BookmarksShown", "Bookmarked only: showing {0} of {1}."), Shown, Found.Num());
					})
				]
			]

			// Music States priorities.
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(4.0f, 0.0f)
			[
				SNew(SExpandableArea)
				.InitiallyCollapsed(false)
				.AreaTitle_Lambda([this]()
				{
					return FText::Format(LOCTEXT("MusicStates", "Music States ({0}): song priorities, highest wins. Same as Project Settings > Adaptive Music."),
						StatesTable.IsValid() ? StatesTable->NumStates() : 0);
				})
				.BodyContent()
				[
					SNew(SBox)
					.MaxDesiredHeight(180.0f)
					[
						SNew(SScrollBox)
						+ SScrollBox::Slot()
						[
							SAssignNew(StatesTable, SMusicStatesTable)
						]
					]
				]
			]

			// Table | details.
			+ SVerticalBox::Slot()
			.FillHeight(1.0f)
			.Padding(4.0f)
			[
				SNew(SSplitter)
				.Orientation(Orient_Horizontal)
				+ SSplitter::Slot()
				.Value(0.68f)
				[
					SNew(SBorder)
					.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
					.Padding(0.0f)
					[
						SAssignNew(ListView, SListView<FRowPtr>)
						.ListItemsSource(&Rows)
						.OnGenerateRow(this, &SAdaptiveMusicOverview::OnGenerateRow)
						.OnSelectionChanged(this, &SAdaptiveMusicOverview::OnSelectionChanged)
						.OnMouseButtonDoubleClick(this, &SAdaptiveMusicOverview::OnRowDoubleClicked)
						.SelectionMode(ESelectionMode::Single)
						.HeaderRow(HeaderRow)
					]
				]
				+ SSplitter::Slot()
				.Value(0.32f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot()
					.AutoHeight()
					.Padding(6.0f, 4.0f)
					[
						SNew(STextBlock)
						.Font(FAppStyle::GetFontStyle("BoldFont"))
						.Text(this, &SAdaptiveMusicOverview::GetDetailsTitle)
						.AutoWrapText(true)
					]
					+ SVerticalBox::Slot()
					.FillHeight(1.0f)
					[
						DetailsView.ToSharedRef()
					]
				]
			]
		];

		Rescan();
		RegisterActiveTimer(0.25f, FWidgetActiveTimerDelegate::CreateSP(this, &SAdaptiveMusicOverview::OnTimer));
		EndPIEHandle = FEditorDelegates::EndPIE.AddLambda([this](bool) { DetailsView->SetObject(nullptr); SelectedComponent.Reset(); });
	}

	SAdaptiveMusicOverview::~SAdaptiveMusicOverview()
	{
		FEditorDelegates::EndPIE.Remove(EndPIEHandle);
	}

	void SAdaptiveMusicOverview::BuildColumns()
	{
		HeaderRow->ClearColumns();
		auto Add = [this](FName Id, const FText& Label, float Fill, const FText& Tip)
		{
			HeaderRow->AddColumn(SHeaderRow::Column(Id).DefaultLabel(Label).FillWidth(Fill).DefaultTooltip(Tip));
		};
		HeaderRow->AddColumn(SHeaderRow::Column(Columns::Bookmark)
			.FixedWidth(26.0f)
			.HAlignHeader(HAlign_Center)
			.DefaultTooltip(LOCTEXT("Col_Bookmark_Tip", "Bookmarks: click a row's star, then tick \"Bookmarked only\" to see just those."))
			.HeaderContent()
			[
				SNew(SImage)
				.Image(FAppStyle::GetBrush("Icons.Star"))
				.ColorAndOpacity(FSlateColor::UseSubduedForeground())
			]);
		Add(Columns::Owner, LOCTEXT("Col_Owner", "Owner"), 1.7f, LOCTEXT("Col_Owner_Tip", "Blueprint (Global) or actor (Level) with the Adaptive Music component. Double-click to open it."));
		if (Mode == EViewMode::Level)
		{
			Add(Columns::PlaysFor, LOCTEXT("Col_PlaysFor", "Plays for"), 0.9f, LOCTEXT("Col_PlaysFor_Tip", "The players it plays for: its owning player, plus its music targets."));
			Add(Columns::Live, LOCTEXT("Col_Live", "Now"), 0.6f, LOCTEXT("Col_Live_Tip", "ON = the entry applies right now; wins = its song is the one playing for you."));
		}
		Add(Columns::Entry, LOCTEXT("Col_Entry", "Entry"), 0.9f, LOCTEXT("Col_Entry_Tip", "Entry name (shown in the music HUD)."));
		Add(Columns::When, LOCTEXT("Col_When", "When"), 1.8f, LOCTEXT("Col_When_Tip", "When the entry applies."));
		Add(Columns::Song, LOCTEXT("Col_Song", "Song (State)"), 1.3f, LOCTEXT("Col_Song_Tip", "Song it asks for and its Music State; \"go to\" = section it jumps to."));
		Add(Columns::Priority, LOCTEXT("Col_Priority", "Priority"), 0.6f, LOCTEXT("Col_Priority_Tip", "Song priority (from Music States, or the entry's override). Highest wins."));
		Add(Columns::Transition, LOCTEXT("Col_Transition", "Transition"), 1.3f, LOCTEXT("Col_Transition_Tip", "How the music switches to this song: when (quantization), fades, where it starts, stinger. From the entry's override, or else the song's Transition In."));
		Add(Columns::Layers, LOCTEXT("Col_Layers", "Layers"), 1.0f, LOCTEXT("Col_Layers_Tip", "+ layers it turns on, - layers it turns off, Layer: Variant = variant it plays."));
		Add(Columns::Effect, LOCTEXT("Col_Effect", "Effect"), 1.1f, LOCTEXT("Col_Effect_Tip", "Muffle / volume change."));
	}

	void SAdaptiveMusicOverview::Rescan()
	{
		Found.Reset();
		if (Mode == EViewMode::Global)
		{
			GatherGlobal(Found);
		}
		else
		{
			GatherLevel(Found);
		}
		Found.Sort([](const FFoundComponent& A, const FFoundComponent& B)
		{
			return A.OwnerName != B.OwnerName ? A.OwnerName < B.OwnerName : A.ComponentName < B.ComponentName;
		});

		FoundSignature.Reset();
		FoundEntryCounts.Reset();
		for (const FFoundComponent& Item : Found)
		{
			FoundSignature.Add(Item.Component);
			FoundEntryCounts.Add(Item.Component.IsValid() ? Item.Component->Entries.Num() : 0);
		}
		FoundWorld = Mode == EViewMode::Level ? GetLevelWorld() : nullptr;
		RebuildRows();
	}

	void SAdaptiveMusicOverview::GatherGlobal(TArray<FFoundComponent>& Out) const
	{
		// Blueprints that use the plugin's classes reference its script package; load those and look at their components.
		TSet<UBlueprint*> Blueprints;
		IAssetRegistry& AssetRegistry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
		TArray<FName> Referencers;
		AssetRegistry.GetReferencers(FName(TEXT("/Script/AdaptiveMusic")), Referencers);
		for (const FName& PackageName : Referencers)
		{
			TArray<FAssetData> Assets;
			AssetRegistry.GetAssetsByPackageName(PackageName, Assets);
			for (const FAssetData& Asset : Assets)
			{
				if (Asset.IsInstanceOf(UBlueprint::StaticClass()))
				{
					if (UBlueprint* Blueprint = Cast<UBlueprint>(Asset.GetAsset()))
					{
						Blueprints.Add(Blueprint);
					}
				}
			}
		}
		// Plus loaded Blueprints that aren't saved yet.
		for (TObjectIterator<UBlueprint> It; It; ++It)
		{
			if (!It->HasAnyFlags(RF_Transient | RF_ClassDefaultObject) && It->GetOutermost() != GetTransientPackage())
			{
				Blueprints.Add(*It);
			}
		}

		for (UBlueprint* Blueprint : Blueprints)
		{
			TSet<UAdaptiveMusicComponent*> Seen;
			auto AddTemplate = [&](UAdaptiveMusicComponent* Template, const FString& ComponentName)
			{
				if (Template && !Seen.Contains(Template))
				{
					Seen.Add(Template);
					Out.Add({ Template, Blueprint, Blueprint->GetName(), ComponentName });
				}
			};
			if (Blueprint->SimpleConstructionScript)
			{
				for (USCS_Node* Node : Blueprint->SimpleConstructionScript->GetAllNodes())
				{
					if (Node)
					{
						AddTemplate(Cast<UAdaptiveMusicComponent>(Node->ComponentTemplate), Node->GetVariableName().ToString());
					}
				}
			}
			// Components inherited from a parent Blueprint and changed in this one.
			if (const UInheritableComponentHandler* Inherited = Blueprint->GetInheritableComponentHandler(false))
			{
				TArray<UActorComponent*> Templates;
				Inherited->GetAllTemplates(Templates);
				for (UActorComponent* Template : Templates)
				{
					AddTemplate(Cast<UAdaptiveMusicComponent>(Template), CleanComponentName(Template));
				}
			}
			// Components created in a C++ parent.
			if (Blueprint->GeneratedClass)
			{
				if (const AActor* Default = Cast<AActor>(Blueprint->GeneratedClass->GetDefaultObject(false)))
				{
					TInlineComponentArray<UAdaptiveMusicComponent*> Natives(Default);
					for (UAdaptiveMusicComponent* Native : Natives)
					{
						AddTemplate(Native, CleanComponentName(Native));
					}
				}
			}
		}
	}

	void SAdaptiveMusicOverview::GatherLevel(TArray<FFoundComponent>& Out) const
	{
		const UWorld* World = GetLevelWorld();
		if (!World)
		{
			return;
		}
		for (TObjectIterator<UAdaptiveMusicComponent> It; It; ++It)
		{
			UAdaptiveMusicComponent* Music = *It;
			AActor* Owner = Music ? Music->GetOwner() : nullptr;
			if (!IsValid(Music) || Music->IsTemplate() || !IsValid(Owner) || Music->GetWorld() != World)
			{
				continue;
			}
			UBlueprint* Blueprint = Cast<UBlueprint>(Owner->GetClass()->ClassGeneratedBy);
			Out.Add({ Music, Blueprint, Owner->GetActorLabel(), CleanComponentName(Music) });
		}
	}

	bool SAdaptiveMusicOverview::PassesFilter(const FRow& Row) const
	{
		if (bBookmarkedOnly && GetBookmark(Row) == EBookmark::None)
		{
			return false;
		}
		if (FilterText.IsEmpty())
		{
			return true;
		}
		FString Haystack = Row.OwnerName + TEXT(" ") + Row.ComponentName;
		if (const FAdaptiveMusicEntry* Entry = Row.GetEntry())
		{
			Haystack += TEXT(" ") + Entry->Name.ToString() + TEXT(" ") + DescribeWhen(*Entry) + TEXT(" ") + DescribeSong(*Entry)
				+ TEXT(" ") + DescribeLayers(*Entry) + TEXT(" ") + DescribeEffect(*Entry);
		}
		return Haystack.Contains(FilterText);
	}

	void SAdaptiveMusicOverview::RebuildRows()
	{
		Rows.Reset();
		for (const FFoundComponent& Item : Found)
		{
			const UAdaptiveMusicComponent* Music = Item.Component.Get();
			if (!Music)
			{
				continue;
			}
			const int32 NumEntries = FMath::Max(1, Music->Entries.Num());
			bool bFirst = true;
			for (int32 Index = 0; Index < NumEntries; ++Index)
			{
				FRowPtr Row = MakeShared<FRow>();
				Row->Component = Item.Component;
				Row->Blueprint = Item.Blueprint;
				Row->OwnerName = Item.OwnerName;
				Row->ComponentName = Item.ComponentName;
				Row->EntryIndex = Music->Entries.IsEmpty() ? INDEX_NONE : Index;
				if (!PassesFilter(*Row))
				{
					continue;
				}
				Row->bFirstOfComponent = bFirst;
				bFirst = false;
				Rows.Add(Row);
			}
		}
		if (ListView)
		{
			ListView->RequestListRefresh();
			// Keep the selected entry selected (or the first row of its component if the entry went away).
			if (const UAdaptiveMusicComponent* Selected = SelectedComponent.Get())
			{
				FRowPtr Best;
				for (const FRowPtr& Row : Rows)
				{
					if (Row->Component.Get() == Selected)
					{
						if (!Best.IsValid() || Row->EntryIndex == SelectedEntryIndex)
						{
							Best = Row;
						}
						if (Row->EntryIndex == SelectedEntryIndex)
						{
							break;
						}
					}
				}
				if (Best.IsValid())
				{
					ListView->SetSelection(Best, ESelectInfo::Direct);
				}
			}
		}
	}

	EBookmark SAdaptiveMusicOverview::GetBookmark(const FRow& Row) const
	{
		const TSet<FString>& Keys = Bookmarks::Get();
		const UAdaptiveMusicComponent* Music = Row.Component.Get();
		if (Mode == EViewMode::Level && Music && Keys.Contains(Bookmarks::ActorKey(Music->GetOwner())))
		{
			return EBookmark::Actor;
		}
		if (Keys.Contains(Bookmarks::BlueprintKey(Row.Blueprint.Get())))
		{
			return Mode == EViewMode::Global ? EBookmark::Actor : EBookmark::Blueprint;
		}
		return EBookmark::None;
	}

	void SAdaptiveMusicOverview::ToggleBookmark(const FRow& Row)
	{
		const UAdaptiveMusicComponent* Music = Row.Component.Get();
		if (!Music)
		{
			return;
		}
		const FString Key = Mode == EViewMode::Level ? Bookmarks::ActorKey(Music->GetOwner()) : Bookmarks::BlueprintKey(Row.Blueprint.Get());
		if (Key.IsEmpty())
		{
			return;
		}
		TSet<FString>& Keys = Bookmarks::Get();
		if (Keys.Remove(Key) == 0)
		{
			Keys.Add(Key);
		}
		Bookmarks::Save();
		if (bBookmarkedOnly)
		{
			RebuildRows();
		}
	}

	TSharedRef<ITableRow> SAdaptiveMusicOverview::OnGenerateRow(FRowPtr Item, const TSharedRef<STableViewBase>& OwnerTable)
	{
		return SNew(SOverviewRow, OwnerTable, Item, SharedThis(this));
	}

	void SAdaptiveMusicOverview::SelectComponent(UAdaptiveMusicComponent* Component)
	{
		if (SelectedComponent.Get() != Component)
		{
			SelectedComponent = Component;
			DetailsView->SetObject(Component);
		}
	}

	void SAdaptiveMusicOverview::OnSelectionChanged(FRowPtr Item, ESelectInfo::Type SelectInfo)
	{
		if (Item.IsValid())
		{
			SelectComponent(Item->Component.Get());
			// Only when the user picks a row, not when the list keeps its selection after a refresh.
			if (SelectInfo != ESelectInfo::Direct)
			{
				SelectedEntryIndex = Item->EntryIndex;
				ShowEntry(Item->EntryIndex);
			}
		}
	}

	void SAdaptiveMusicOverview::ShowEntry(int32 EntryIndex)
	{
		const UAdaptiveMusicComponent* Music = SelectedComponent.Get();
		if (!Music || !Music->Entries.IsValidIndex(EntryIndex))
		{
			return;
		}
		FArrayProperty* EntriesProperty = CastField<FArrayProperty>(UAdaptiveMusicComponent::StaticClass()->FindPropertyByName(GET_MEMBER_NAME_CHECKED(UAdaptiveMusicComponent, Entries)));
		if (!EntriesProperty)
		{
			return;
		}
		// Path Entries > Entries[EntryIndex]. The details panel builds its rows when it gets the object, so wait a frame.
		TSharedRef<FPropertyPath> Path = FPropertyPath::CreateEmpty();
		Path->AddProperty(FPropertyInfo(static_cast<FProperty*>(EntriesProperty)));
		Path->AddProperty(FPropertyInfo(EntriesProperty->Inner, EntryIndex));
		RegisterActiveTimer(0.0f, FWidgetActiveTimerDelegate::CreateLambda([this, Path](double, float)
		{
			if (DetailsView.IsValid())
			{
				DetailsView->ScrollPropertyIntoView(*Path, /*bExpandProperty*/ true);
				DetailsView->HighlightProperty(*Path);
			}
			return EActiveTimerReturnType::Stop;
		}));
	}

	void SAdaptiveMusicOverview::OnRowDoubleClicked(FRowPtr Item)
	{
		UAdaptiveMusicComponent* Music = Item.IsValid() ? Item->Component.Get() : nullptr;
		if (!Music || !GEditor)
		{
			return;
		}
		AActor* Owner = Music->GetOwner();
		if (Mode == EViewMode::Level && Owner && Owner->GetWorld() == GEditor->GetEditorWorldContext().World())
		{
			GEditor->SelectNone(false, true);
			GEditor->SelectActor(Owner, true, true);
			GEditor->MoveViewportCamerasToActor(*Owner, false);
		}
		else if (UBlueprint* Blueprint = Item->Blueprint.Get())
		{
			GEditor->GetEditorSubsystem<UAssetEditorSubsystem>()->OpenEditorForAsset(Blueprint);
		}
	}

	void SAdaptiveMusicOverview::OnModeChanged(EViewMode NewMode)
	{
		if (Mode == NewMode)
		{
			return;
		}
		Mode = NewMode;
		SelectedComponent.Reset();
		DetailsView->SetObject(nullptr);
		BuildColumns();
		Rescan();
	}

	void SAdaptiveMusicOverview::OnFilterChanged(const FText& Text)
	{
		FilterText = Text.ToString();
		RebuildRows();
	}

	void SAdaptiveMusicOverview::OnComponentPropertiesChanged(const FPropertyChangedEvent& Event)
	{
		// A Blueprint's template changed: dirty the Blueprint and update the actors made from it.
		if (UAdaptiveMusicComponent* Music = SelectedComponent.Get(); Music && Music->IsTemplate())
		{
			for (const FFoundComponent& Item : Found)
			{
				if (Item.Component.Get() == Music)
				{
					if (UBlueprint* Blueprint = Item.Blueprint.Get())
					{
						Blueprint->MarkPackageDirty();
						FBlueprintEditorUtils::PostEditChangeBlueprintActors(Blueprint, /*bComponentEditChange*/ true);
					}
					break;
				}
			}
		}
		// Entries may have been added or removed.
		RebuildRows();
	}

	FReply SAdaptiveMusicOverview::OnRefreshClicked()
	{
		Rescan();
		return FReply::Handled();
	}

	bool SAdaptiveMusicOverview::CanApplyToBlueprint() const
	{
		UBlueprint* Blueprint = nullptr;
		return FindBlueprintTemplate(SelectedComponent.Get(), Blueprint) != nullptr;
	}

	FReply SAdaptiveMusicOverview::OnApplyToBlueprintClicked()
	{
		const UAdaptiveMusicComponent* Instance = SelectedComponent.Get();
		UBlueprint* Blueprint = nullptr;
		UAdaptiveMusicComponent* Template = FindBlueprintTemplate(Instance, Blueprint);
		if (!Template || !Blueprint)
		{
			return FReply::Handled();
		}

		const FScopedTransaction Transaction(LOCTEXT("ApplyToBlueprint_Transaction", "Apply Music Entries to Blueprint"));
		Template->Modify();
		Template->Entries = Instance->Entries;
		Template->CheckInterval = Instance->CheckInterval;
		Template->PostEditChange();
		Blueprint->MarkPackageDirty();
		FBlueprintEditorUtils::PostEditChangeBlueprintActors(Blueprint, /*bComponentEditChange*/ true);

		Notify(FText::Format(LOCTEXT("Applied", "Applied {0} entries to {1}. Save it to keep them."), Instance->Entries.Num(), FText::FromString(Blueprint->GetName())), true);
		return FReply::Handled();
	}

	FText SAdaptiveMusicOverview::GetHeaderText() const
	{
		int32 NumComponents = 0;
		for (const FFoundComponent& Item : Found)
		{
			NumComponents += Item.Component.IsValid() ? 1 : 0;
		}
		if (Mode == EViewMode::Global)
		{
			return FText::Format(LOCTEXT("GlobalHeader", "{0} Adaptive Music components in Blueprints. Click a row to open that entry on the right; double-click to open the Blueprint."), NumComponents);
		}
		const UWorld* World = FoundWorld.Get();
		const bool bPlaying = World && World->IsGameWorld();
		FString LevelMusicSource;
		const UAdaptiveMusicLevelSettings* LevelMusic = UAdaptiveMusicLevelSettings::FindForWorld(World, &LevelMusicSource);
		const FText LevelMusicText = LevelMusic
			? FText::Format(LOCTEXT("LevelMusicLine", "Level music: {0} ({1}), from {2}. Transition: {3} ({4})."), FText::FromString(LevelMusic->GetName()),
				FText::FromString(LevelMusic->Song ? LevelMusic->Song->GetName() : FString(TEXT("no song"))), FText::FromString(LevelMusicSource),
				FText::FromString(DescribeTransition(LevelMusic->GetTransition())),
				LevelMusic->bOverrideTransition ? LOCTEXT("LevelTransitionOverride", "level asset override") : LOCTEXT("LevelTransitionSong", "song's Transition In"))
			: LOCTEXT("NoLevelMusicLine", "No level music (Project Settings > Adaptive Music > Level Music).");
		return FText::Format(bPlaying
				? LOCTEXT("LevelHeaderPlay", "{0} Adaptive Music components in the running game ({1}). Updates live; changes are lost when Play stops unless you Apply to Blueprint.\n{2}")
				: LOCTEXT("LevelHeaderEdit", "{0} Adaptive Music components in {1}. Press Play to see them update live.\n{2}"),
			NumComponents, FText::FromString(World ? World->GetMapName() : FString(TEXT("no level"))), LevelMusicText);
	}

	FText SAdaptiveMusicOverview::GetDetailsTitle() const
	{
		const UAdaptiveMusicComponent* Selected = SelectedComponent.Get();
		if (!Selected)
		{
			return LOCTEXT("NoSelection", "Select a row to edit its Adaptive Music component.");
		}
		for (const FFoundComponent& Item : Found)
		{
			if (Item.Component.Get() == Selected)
			{
				return FText::FromString(FString::Printf(TEXT("%s . %s%s"), *Item.OwnerName, *Item.ComponentName,
					Selected->IsTemplate() ? TEXT(" (Blueprint)") : TEXT(" (this actor only)")));
			}
		}
		return FText::FromString(CleanComponentName(Selected));
	}

	FText SAdaptiveMusicOverview::GetLiveStatusText() const
	{
		if (Mode != EViewMode::Level)
		{
			return FText::GetEmpty();
		}
		const UWorld* World = FoundWorld.Get();
		const UAdaptiveMusicSubsystem* Subsystem = (World && World->IsGameWorld()) ? UAdaptiveMusicSubsystem::Get(World) : nullptr;
		if (!Subsystem)
		{
			return FText::GetEmpty();
		}
		const FAdaptiveMusicDesiredSong& Desired = Subsystem->GetDesiredSong();
		const FString Song = Desired.Song
			? FString::Printf(TEXT("Playing %s because %s, priority %d."), *Desired.Song->GetName(), *Desired.Reason, Desired.Priority)
			: FString(TEXT("No song."));
		const FString Tags = Subsystem->GetLocalPlayerTags().ToStringSimple();
		return FText::FromString(FString::Printf(TEXT("%s  Player tags: %s"), *Song, Tags.IsEmpty() ? TEXT("(none)") : *Tags));
	}

	EActiveTimerReturnType SAdaptiveMusicOverview::OnTimer(double InCurrentTime, float InDeltaTime)
	{
		if (Mode != EViewMode::Level)
		{
			return EActiveTimerReturnType::Continue;
		}
		// Rescan when Play starts or stops, or when components appear, go away or change their entry count.
		bool bChanged = FoundWorld.Get() != GetLevelWorld();
		if (!bChanged)
		{
			TArray<FFoundComponent> Now;
			GatherLevel(Now);
			Now.Sort([](const FFoundComponent& A, const FFoundComponent& B)
			{
				return A.OwnerName != B.OwnerName ? A.OwnerName < B.OwnerName : A.ComponentName < B.ComponentName;
			});
			bChanged = Now.Num() != FoundSignature.Num();
			for (int32 Index = 0; !bChanged && Index < Now.Num(); ++Index)
			{
				bChanged = Now[Index].Component != FoundSignature[Index]
					|| (Now[Index].Component.IsValid() && Now[Index].Component->Entries.Num() != FoundEntryCounts[Index]);
			}
		}
		if (bChanged)
		{
			if (FoundWorld.Get() != GetLevelWorld())
			{
				SelectedComponent.Reset();
				DetailsView->SetObject(nullptr);
			}
			Rescan();
		}
		return EActiveTimerReturnType::Continue;
	}
}

TSharedRef<SDockTab> AdaptiveMusicOverview::SpawnTab(const FSpawnTabArgs& Args)
{
	return SNew(SDockTab)
		.TabRole(ETabRole::NomadTab)
		.Label(LOCTEXT("TabLabel", "Music Overview"))
		[
			SNew(AdaptiveMusicOverviewPrivate::SAdaptiveMusicOverview)
		];
}

#undef LOCTEXT_NAMESPACE
