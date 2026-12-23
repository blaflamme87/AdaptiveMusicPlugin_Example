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
#include "ScopedTransaction.h"
#include "Styling/AppStyle.h"
#include "Subsystems/AssetEditorSubsystem.h"
#include "UObject/UObjectIterator.h"
#include "Widgets/Docking/SDockTab.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/Input/SSegmentedControl.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SExpandableArea.h"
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
		static const FName Owner(TEXT("Owner"));
		static const FName Entry(TEXT("Entry"));
		static const FName When(TEXT("When"));
		static const FName Song(TEXT("Song"));
		static const FName Priority(TEXT("Priority"));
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

	class SAdaptiveMusicOverview : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SAdaptiveMusicOverview) {}
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs);
		virtual ~SAdaptiveMusicOverview() override;

		EViewMode GetMode() const { return Mode; }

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
		void OnSettingsChanged(const FPropertyChangedEvent& Event);
		FReply OnRefreshClicked();
		FReply OnApplyToBlueprintClicked();
		bool CanApplyToBlueprint() const;
		FText GetHeaderText() const;
		FText GetDetailsTitle() const;
		FText GetLiveStatusText() const;
		EActiveTimerReturnType OnTimer(double InCurrentTime, float InDeltaTime);
		void SelectComponent(UAdaptiveMusicComponent* Component);

		EViewMode Mode = EViewMode::Global;
		FString FilterText;

		TArray<FFoundComponent> Found;
		/** For the Level view: what was found last, to notice spawns, deaths and Play starting or stopping. */
		TArray<TWeakObjectPtr<UAdaptiveMusicComponent>> FoundSignature;
		TArray<int32> FoundEntryCounts;
		TWeakObjectPtr<UWorld> FoundWorld;

		TArray<FRowPtr> Rows;
		TSharedPtr<SListView<FRowPtr>> ListView;
		TSharedPtr<SHeaderRow> HeaderRow;
		TSharedPtr<IDetailsView> DetailsView;
		TSharedPtr<IDetailsView> SettingsView;
		TWeakObjectPtr<UAdaptiveMusicComponent> SelectedComponent;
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

		FDetailsViewArgs SettingsArgs;
		SettingsArgs.bHideSelectionTip = true;
		SettingsArgs.bAllowSearch = false;
		SettingsArgs.NameAreaSettings = FDetailsViewArgs::HideNameArea;
		SettingsArgs.bShowOptions = false;
		SettingsView = PropertyEditor.CreateDetailView(SettingsArgs);
		SettingsView->SetIsPropertyVisibleDelegate(FIsPropertyVisible::CreateLambda([](const FPropertyAndParent& PropertyAndParent)
		{
			const FProperty* Root = PropertyAndParent.ParentProperties.IsEmpty() ? &PropertyAndParent.Property : PropertyAndParent.ParentProperties.Last();
			return Root && Root->GetFName() == GET_MEMBER_NAME_CHECKED(UAdaptiveMusicSettings, MusicStates);
		}));
		SettingsView->SetObject(GetMutableDefault<UAdaptiveMusicSettings>());
		SettingsView->OnFinishedChangingProperties().AddSP(this, &SAdaptiveMusicOverview::OnSettingsChanged);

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
			]

			// Music States priorities.
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(4.0f, 0.0f)
			[
				SNew(SExpandableArea)
				.InitiallyCollapsed(true)
				.AreaTitle(LOCTEXT("MusicStates", "Music States (song priorities, Project Settings > Adaptive Music)"))
				.BodyContent()
				[
					SettingsView.ToSharedRef()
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
			// Keep the selected component selected.
			if (const UAdaptiveMusicComponent* Selected = SelectedComponent.Get())
			{
				for (const FRowPtr& Row : Rows)
				{
					if (Row->Component.Get() == Selected)
					{
						ListView->SetSelection(Row, ESelectInfo::Direct);
						break;
					}
				}
			}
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
		}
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

	void SAdaptiveMusicOverview::OnSettingsChanged(const FPropertyChangedEvent& Event)
	{
		GetMutableDefault<UAdaptiveMusicSettings>()->TryUpdateDefaultConfigFile();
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
			return FText::Format(LOCTEXT("GlobalHeader", "{0} Adaptive Music components in Blueprints. Select a row to edit its component on the right; double-click to open the Blueprint."), NumComponents);
		}
		const UWorld* World = FoundWorld.Get();
		const bool bPlaying = World && World->IsGameWorld();
		FString LevelMusicSource;
		const UAdaptiveMusicLevelSettings* LevelMusic = UAdaptiveMusicLevelSettings::FindForWorld(World, &LevelMusicSource);
		const FText LevelMusicText = LevelMusic
			? FText::Format(LOCTEXT("LevelMusicLine", "Level music: {0} ({1}), from {2}."), FText::FromString(LevelMusic->GetName()),
				FText::FromString(LevelMusic->Song ? LevelMusic->Song->GetName() : FString(TEXT("no song"))), FText::FromString(LevelMusicSource))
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
