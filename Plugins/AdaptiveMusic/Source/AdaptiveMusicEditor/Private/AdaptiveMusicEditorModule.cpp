// Copyright Epic Games, Inc. All Rights Reserved.

#include "AdaptiveMusicEditorLibrary.h"
#include "AdaptiveMusicEditorLog.h"
#include "AdaptiveMusicSettings.h"
#include "AdaptiveMusicSongDefinition.h"
#include "Containers/Ticker.h"
#include "Misc/CoreMisc.h"
#include "Sound/SoundWave.h"
#include "UObject/ObjectSaveContext.h"
#include "UObject/Package.h"
#include "UObject/UObjectHash.h"
#include "ContentBrowserMenuContexts.h"
#include "Framework/Notifications/NotificationManager.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Docking/TabManager.h"
#include "Modules/ModuleManager.h"
#include "SAdaptiveMusicOverview.h"
#include "Styling/AppStyle.h"
#include "ToolMenus.h"
#include "Widgets/Docking/SDockTab.h"
#include "Widgets/Notifications/SNotificationList.h"
#include "WorkspaceMenuStructure.h"
#include "WorkspaceMenuStructureModule.h"

#define LOCTEXT_NAMESPACE "AdaptiveMusicEditor"

namespace AdaptiveMusicEditor
{
	static void Notify(const FString& Message, bool bSuccess)
	{
		FNotificationInfo Info(FText::FromString(Message));
		Info.ExpireDuration = bSuccess ? 5.0f : 10.0f;
		Info.bUseLargeFont = false;
		TSharedPtr<SNotificationItem> Item = FSlateNotificationManager::Get().AddNotification(Info);
		if (Item.IsValid())
		{
			Item->SetCompletionState(bSuccess ? SNotificationItem::CS_Success : SNotificationItem::CS_Fail);
		}
	}

	static void GenerateSelectedSongs(const FToolMenuContext& MenuContext, bool bForce)
	{
		const UContentBrowserAssetContextMenuContext* Context = MenuContext.FindContext<UContentBrowserAssetContextMenuContext>();
		if (!Context)
		{
			return;
		}

		TArray<FString> Lines;
		bool bAllOk = true;
		for (UAdaptiveMusicSongDefinition* Song : Context->LoadSelectedObjects<UAdaptiveMusicSongDefinition>())
		{
			FString Message;
			const bool bOk = UAdaptiveMusicEditorLibrary::GenerateSongMetaSound(Song, bForce, Message);
			bAllOk &= bOk;
			if (bOk)
			{
				UE_LOG(LogAdaptiveMusicEditor, Log, TEXT("%s"), *Message);
			}
			else
			{
				UE_LOG(LogAdaptiveMusicEditor, Error, TEXT("%s"), *Message);
			}
			Lines.Add(Message);
		}
		if (!Lines.IsEmpty())
		{
			Notify(FString::Join(Lines, TEXT("\n")), bAllOk);
		}
	}

	static void RegenerateAllSongs()
	{
		TArray<FString> Report;
		int32 NumFailed = 0;
		const int32 NumGenerated = UAdaptiveMusicEditorLibrary::RegenerateAllSongsWithReport(/*bForce*/ false, Report, NumFailed);
		if (Report.IsEmpty())
		{
			Notify(TEXT("Adaptive Music: no song assets found."), true);
			return;
		}
		Report.Insert(FString::Printf(TEXT("Adaptive Music: %d generated, %d up to date, %d failed."),
			NumGenerated, Report.Num() - NumGenerated - NumFailed, NumFailed), 0);
		Notify(FString::Join(Report, TEXT("\n")), NumFailed == 0);
	}
}

class FAdaptiveMusicEditorModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		FGlobalTabmanager::Get()->RegisterNomadTabSpawner(AdaptiveMusicOverview::TabName, FOnSpawnTab::CreateStatic(&AdaptiveMusicOverview::SpawnTab))
			.SetDisplayName(LOCTEXT("OverviewTab", "Music Overview"))
			.SetTooltipText(LOCTEXT("OverviewTab_Tooltip", "Every Adaptive Music component in the project or level, in one table."))
			.SetGroup(WorkspaceMenu::GetMenuStructure().GetToolsCategory())
			.SetIcon(FSlateIcon(FAppStyle::GetAppStyleSetName(), "ClassIcon.AmbientSound"));

		UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FAdaptiveMusicEditorModule::RegisterMenus));

		PackageSavedHandle = UPackage::PackageSavedWithContextEvent.AddRaw(this, &FAdaptiveMusicEditorModule::OnPackageSaved);
	}

	virtual void ShutdownModule() override
	{
		UPackage::PackageSavedWithContextEvent.Remove(PackageSavedHandle);
		if (RegenerateTickerHandle.IsValid())
		{
			FTSTicker::GetCoreTicker().RemoveTicker(RegenerateTickerHandle);
			RegenerateTickerHandle.Reset();
		}
		if (FSlateApplication::IsInitialized())
		{
			FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(AdaptiveMusicOverview::TabName);
		}
		if (UObjectInitialized())
		{
			UToolMenus::UnRegisterStartupCallback(this);
			UToolMenus::UnregisterOwner(this);
		}
	}

private:
	FDelegateHandle PackageSavedHandle;
	FTSTicker::FDelegateHandle RegenerateTickerHandle;
	/** Songs saved since the last check; their MetaSound is regenerated on the next tick if it is out of date. */
	TArray<TWeakObjectPtr<UAdaptiveMusicSongDefinition>> SavedSongs;

	/** A song with nothing to build from yet (no tempo map, or no stem waves) is left alone instead of failing loudly. */
	static bool HasSomethingToGenerate(const UAdaptiveMusicSongDefinition& Song)
	{
		if (!Song.TempoMap)
		{
			return false;
		}
		for (const FAdaptiveMusicLayer& Layer : Song.Layers)
		{
			for (const FAdaptiveMusicLayerVariant& Variant : Layer.Variants)
			{
				if (Variant.Wave)
				{
					return true;
				}
			}
		}
		return false;
	}

	void OnPackageSaved(const FString& Filename, UPackage* Package, FObjectPostSaveContext SaveContext)
	{
		if (!Package || SaveContext.IsProceduralSave() || IsRunningCommandlet() || !UAdaptiveMusicSettings::Get()->bRegenerateMetaSoundOnSave)
		{
			return;
		}
		ForEachObjectWithPackage(Package, [this](UObject* Object)
		{
			if (UAdaptiveMusicSongDefinition* Song = Cast<UAdaptiveMusicSongDefinition>(Object))
			{
				SavedSongs.AddUnique(Song);
			}
			return true;
		}, /*bIncludeNestedObjects*/ false);

		// Not during the save itself: the generator saves the song again (and its MetaSound).
		if (!SavedSongs.IsEmpty() && !RegenerateTickerHandle.IsValid())
		{
			RegenerateTickerHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateRaw(this, &FAdaptiveMusicEditorModule::RegenerateSavedSongs));
		}
	}

	bool RegenerateSavedSongs(float /*DeltaTime*/)
	{
		RegenerateTickerHandle.Reset();
		const TArray<TWeakObjectPtr<UAdaptiveMusicSongDefinition>> Songs = MoveTemp(SavedSongs);
		SavedSongs.Reset();

		TArray<FString> Lines;
		bool bAllOk = true;
		for (const TWeakObjectPtr<UAdaptiveMusicSongDefinition>& Weak : Songs)
		{
			UAdaptiveMusicSongDefinition* Song = Weak.Get();
			if (!Song || !HasSomethingToGenerate(*Song) || !UAdaptiveMusicEditorLibrary::IsSongMetaSoundOutOfDate(Song))
			{
				continue;
			}
			FString Message;
			const bool bOk = UAdaptiveMusicEditorLibrary::GenerateSongMetaSound(Song, /*bForce*/ false, Message);
			bAllOk &= bOk;
			UE_LOG(LogAdaptiveMusicEditor, Log, TEXT("Regenerated on save: %s"), *Message);
			Lines.Add(Message);
		}
		if (!Lines.IsEmpty())
		{
			AdaptiveMusicEditor::Notify(FString::Join(Lines, TEXT("\n")), bAllOk);
		}
		return false;	// one shot
	}

	static FToolUIAction MakeAction(bool bForce)
	{
		FToolUIAction Action;
		Action.ExecuteAction = FToolMenuExecuteAction::CreateLambda([bForce](const FToolMenuContext& Context)
		{
			AdaptiveMusicEditor::GenerateSelectedSongs(Context, bForce);
		});
		return Action;
	}

	void RegisterMenus()
	{
		FToolMenuOwnerScoped OwnerScoped(this);

		// Content Browser: right-click a song asset.
		if (UToolMenu* AssetMenu = UE::ContentBrowser::ExtendToolMenu_AssetContextMenu(UAdaptiveMusicSongDefinition::StaticClass()))
		{
			FToolMenuSection& Section = AssetMenu->FindOrAddSection("GetAssetActions");
			Section.AddMenuEntry(
				"AdaptiveMusic_GenerateMetaSound",
				LOCTEXT("GenerateMetaSound", "Generate Music MetaSound"),
				LOCTEXT("GenerateMetaSound_Tooltip", "Build MSS_<Song> next to the song from its layers and variants (skipped when already up to date)."),
				FSlateIcon(FAppStyle::GetAppStyleSetName(), "ClassIcon.MetaSoundSource"),
				MakeAction(/*bForce*/ false));
			Section.AddMenuEntry(
				"AdaptiveMusic_ForceGenerateMetaSound",
				LOCTEXT("ForceGenerateMetaSound", "Force Regenerate Music MetaSound"),
				LOCTEXT("ForceGenerateMetaSound_Tooltip", "Rebuild MSS_<Song> even if the stem list did not change."),
				FSlateIcon(FAppStyle::GetAppStyleSetName(), "ClassIcon.MetaSoundSource"),
				MakeAction(/*bForce*/ true));
		}

		// Tools > Adaptive Music > Regenerate All Songs.
		if (UToolMenu* ToolsMenu = UToolMenus::Get()->ExtendMenu("LevelEditor.MainMenu.Tools"))
		{
			FToolMenuSection& Section = ToolsMenu->FindOrAddSection("AdaptiveMusic", LOCTEXT("AdaptiveMusicSection", "Adaptive Music"));
			Section.AddSubMenu(
				"AdaptiveMusic",
				LOCTEXT("AdaptiveMusicMenu", "Adaptive Music"),
				LOCTEXT("AdaptiveMusicMenu_Tooltip", "Adaptive music tools."),
				FNewToolMenuDelegate::CreateLambda([](UToolMenu* SubMenu)
				{
					FToolMenuSection& SubSection = SubMenu->AddSection("AdaptiveMusicActions");
					SubSection.AddMenuEntry(
						"AdaptiveMusic_Overview",
						LOCTEXT("OpenOverview", "Music Overview"),
						LOCTEXT("OpenOverview_Tooltip", "Every Adaptive Music component in the project (Global) or the level (Level, live while playing), in one table."),
						FSlateIcon(FAppStyle::GetAppStyleSetName(), "ClassIcon.AmbientSound"),
						FUIAction(FExecuteAction::CreateLambda([]() { FGlobalTabmanager::Get()->TryInvokeTab(AdaptiveMusicOverview::TabName); })));
					SubSection.AddMenuEntry(
						"AdaptiveMusic_RegenerateAll",
						LOCTEXT("RegenerateAll", "Regenerate All Songs"),
						LOCTEXT("RegenerateAll_Tooltip", "Generate the music MetaSound of every song whose stem list changed; up-to-date songs are skipped."),
						FSlateIcon(),
						FUIAction(FExecuteAction::CreateStatic(&AdaptiveMusicEditor::RegenerateAllSongs)));
				}));
		}
	}
};

IMPLEMENT_MODULE(FAdaptiveMusicEditorModule, AdaptiveMusicEditor)

#undef LOCTEXT_NAMESPACE
