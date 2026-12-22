// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#include "AdaptiveMusicHUDWidget.h"

#include "AdaptiveMusicSongDefinition.h"
#include "AdaptiveMusicSubsystem.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "GameFramework/Actor.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AdaptiveMusicHUDWidget)

namespace AdaptiveMusicHUD
{
	const FLinearColor Title(0.35f, 0.85f, 1.0f);
	const FLinearColor Bright(0.95f, 0.95f, 0.95f);
	const FLinearColor Dim(0.55f, 0.55f, 0.6f);
	const FLinearColor LayerOn(0.45f, 1.0f, 0.45f);
	const FLinearColor LayerOff(0.32f, 0.32f, 0.36f);
	const FLinearColor Muffled(1.0f, 0.7f, 0.3f);
	const FLinearColor Pending(1.0f, 0.95f, 0.4f);

	static FLinearColor EventColor(EAdaptiveMusicEventKind Kind)
	{
		switch (Kind)
		{
		case EAdaptiveMusicEventKind::Song:       return FLinearColor(0.4f, 0.85f, 1.0f);
		case EAdaptiveMusicEventKind::Stinger:    return FLinearColor(1.0f, 0.5f, 1.0f);
		case EAdaptiveMusicEventKind::LayerOn:    return FLinearColor(0.45f, 1.0f, 0.45f);
		case EAdaptiveMusicEventKind::LayerOff:   return FLinearColor(1.0f, 0.5f, 0.4f);
		case EAdaptiveMusicEventKind::Effect:     return FLinearColor(1.0f, 0.75f, 0.3f);
		case EAdaptiveMusicEventKind::TagAdded:   return FLinearColor(0.8f, 1.0f, 0.65f);
		case EAdaptiveMusicEventKind::TagRemoved: return FLinearColor(0.85f, 0.65f, 0.65f);
		case EAdaptiveMusicEventKind::Request:    return FLinearColor(0.65f, 0.75f, 1.0f);
		default:                                  return FLinearColor(0.7f, 0.7f, 0.7f);
		}
	}

}

TSharedRef<SWidget> UAdaptiveMusicHUDWidget::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildTree();
	}
	return Super::RebuildWidget();
}

UTextBlock* UAdaptiveMusicHUDWidget::MakeText(UVerticalBox* Parent, const FLinearColor& Color, int32 SizeDelta)
{
	UTextBlock* Text = WidgetTree->ConstructWidget<UTextBlock>();
	FSlateFontInfo Font = Text->GetFont();
	Font.Size = FMath::Max(6, FontSize + SizeDelta);
	Text->SetFont(Font);
	Text->SetColorAndOpacity(FSlateColor(Color));
	Text->SetShadowOffset(FVector2D(1.0f, 1.0f));
	Text->SetShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.85f));
	Text->SetAutoWrapText(true);
	if (Parent)
	{
		if (UVerticalBoxSlot* BoxSlot = Parent->AddChildToVerticalBox(Text))
		{
			BoxSlot->SetPadding(FMargin(0.0f, 1.0f));
		}
	}
	return Text;
}

void UAdaptiveMusicHUDWidget::BuildTree()
{
	using namespace AdaptiveMusicHUD;

	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("Root"));
	WidgetTree->RootWidget = Root;

	USizeBox* Size = WidgetTree->ConstructWidget<USizeBox>();
	Size->SetWidthOverride(PanelWidth);
	if (UCanvasPanelSlot* CanvasSlot = Root->AddChildToCanvas(Size))
	{
		CanvasSlot->SetAnchors(FAnchors(1.0f, 0.0f));
		CanvasSlot->SetAlignment(FVector2D(1.0f, 0.0f));
		CanvasSlot->SetPosition(FVector2D(-Margin.X, Margin.Y));
		CanvasSlot->SetAutoSize(true);
	}

	UBorder* Panel = WidgetTree->ConstructWidget<UBorder>();
	Panel->SetBrushColor(FLinearColor(0.01f, 0.01f, 0.03f, 0.62f));
	Panel->SetPadding(FMargin(10.0f, 8.0f));
	Size->AddChild(Panel);

	UVerticalBox* Box = WidgetTree->ConstructWidget<UVerticalBox>();
	Panel->AddChild(Box);

	UTextBlock* TitleText = MakeText(Box, Title, -1);
	TitleText->SetText(FText::FromString(TEXT("ADAPTIVE MUSIC")));

	NowText = MakeText(Box, Bright, 2);
	WhyText = MakeText(Box, Dim);

	LayerRow = WidgetTree->ConstructWidget<UHorizontalBox>();
	if (UVerticalBoxSlot* RowSlot = Box->AddChildToVerticalBox(LayerRow))
	{
		RowSlot->SetPadding(FMargin(0.0f, 3.0f));
	}

	RequestsText = MakeText(Box, FLinearColor(0.75f, 0.8f, 1.0f));
	TagsText = MakeText(Box, FLinearColor(0.8f, 1.0f, 0.65f));

	UTextBlock* LogTitle = MakeText(Box, Title, -1);
	LogTitle->SetText(FText::FromString(TEXT("WHAT CHANGED (newest first)")));

	LogTexts.Reset();
	for (int32 i = 0; i < NumLogLines; ++i)
	{
		LogTexts.Add(MakeText(Box, Bright, -1));
	}

	SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UAdaptiveMusicHUDWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (UAdaptiveMusicSubsystem* Music = UAdaptiveMusicSubsystem::Get(this))
	{
		BoundSubsystem = Music;
		Music->OnMusicStatusChanged.AddUniqueDynamic(this, &ThisClass::HandleMusicStatus);
		Music->OnMusicEvent.AddUniqueDynamic(this, &ThisClass::HandleMusicEvent);

		// Start from the current state; from now on the delegates keep it up to date.
		Log = Music->GetRecentMusicEvents();
		HandleMusicStatus(Music->GetMusicStatus());
		RefreshLog();
	}
}

void UAdaptiveMusicHUDWidget::NativeDestruct()
{
	if (UAdaptiveMusicSubsystem* Music = BoundSubsystem.Get())
	{
		Music->OnMusicStatusChanged.RemoveDynamic(this, &ThisClass::HandleMusicStatus);
		Music->OnMusicEvent.RemoveDynamic(this, &ThisClass::HandleMusicEvent);
	}
	BoundSubsystem.Reset();

	Super::NativeDestruct();
}

void UAdaptiveMusicHUDWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	LogRefreshAccumulator += InDeltaTime;
	if (LogRefreshAccumulator >= 0.5f)
	{
		LogRefreshAccumulator = 0.0f;
		RefreshLog();
	}
}

void UAdaptiveMusicHUDWidget::HandleMusicEvent(const FAdaptiveMusicEvent& Event)
{
	Log.Add(Event);
	if (Log.Num() > 40)
	{
		Log.RemoveAt(0, Log.Num() - 40);
	}
	RefreshLog();
}

void UAdaptiveMusicHUDWidget::HandleMusicStatus(const FAdaptiveMusicStatus& Status)
{
	using namespace AdaptiveMusicHUD;

	if (!NowText)
	{
		return;
	}

	// What plays now, and where.
	FString NowLine;
	if (Status.PlayingSong)
	{
		NowLine = FString::Printf(TEXT("%s   bar %d"), *UAdaptiveMusicSubsystem::DisplayName(Status.PlayingSong), Status.Bar);
		if (Status.Section.IsValid())
		{
			NowLine += FString::Printf(TEXT("   %s"), *UAdaptiveMusicSubsystem::LayerName(Status.Section));
		}
	}
	else
	{
		NowLine = TEXT("(silence)");
	}
	if (Status.NextSong)
	{
		NowLine += FString::Printf(TEXT("   >> %s %s"), *UAdaptiveMusicSubsystem::DisplayName(Status.NextSong), *Status.NextSongWhen);
	}
	NowText->SetText(FText::FromString(NowLine));

	WhyText->SetText(FText::FromString(Status.WantedSong
		? FString::Printf(TEXT("why: %s, priority %d"), *Status.Reason, Status.Priority)
		: FString(TEXT("why: nothing asks for a song"))));

	// Layers of the wanted song: on (green), off (grey), muffled (orange), waiting for the beat (yellow).
	if (LayerSong.Get() != Status.WantedSong || LayerTexts.Num() != Status.Layers.Num())
	{
		LayerSong = Status.WantedSong;
		LayerRow->ClearChildren();
		LayerTexts.Reset();
		for (int32 i = 0; i < Status.Layers.Num(); ++i)
		{
			UTextBlock* Text = MakeText(nullptr, LayerOff);
			Text->SetAutoWrapText(false);
			if (UHorizontalBoxSlot* RowSlot = LayerRow->AddChildToHorizontalBox(Text))
			{
				RowSlot->SetPadding(FMargin(0.0f, 0.0f, 10.0f, 0.0f));
			}
			LayerTexts.Add(Text);
		}
	}
	for (int32 i = 0; i < Status.Layers.Num(); ++i)
	{
		const FAdaptiveMusicLayerStatus& Layer = Status.Layers[i];
		FString Label = Layer.Name;
		FLinearColor Color = Layer.bOn ? LayerOn : LayerOff;
		if (Layer.bOn && Layer.CutoffHz < 19999.0f)
		{
			Label += TEXT(" ~");
			Color = Muffled;
		}
		if (Layer.bOn && !FMath::IsNearlyZero(Layer.GainDb, 0.05f))
		{
			Label += FString::Printf(TEXT(" %+.0fdB"), Layer.GainDb);
		}
		if (Layer.bPending)
		{
			Label += TEXT("...");
			Color = Pending;
		}
		LayerTexts[i]->SetText(FText::FromString(Label));
		LayerTexts[i]->SetColorAndOpacity(FSlateColor(Color));
	}

	// Everything asking for music right now (Music components), strongest song first.
	FString RequestsBlock = TEXT("asking:");
	for (const FAdaptiveMusicRequestStatus& Request : Status.Requests)
	{
		FString Line = Request.Owner;
		if (!Request.Mode.IsNone())
		{
			Line += FString::Printf(TEXT(" [%s]"), *Request.Mode.ToString());
		}
		if (Request.Song)
		{
			const FString StateName = Request.State.IsValid() ? UAdaptiveMusicSubsystem::LayerName(Request.State) : FString(TEXT("priority"));
			Line = FString::Printf(TEXT("%s %d  %s -> %s%s"), *StateName, Request.Priority, *Line,
				*UAdaptiveMusicSubsystem::DisplayName(Request.Song), Request.bWins ? TEXT("  (wins)") : TEXT(""));
		}
		for (const FGameplayTag& LayerTag : Request.Layers)
		{
			const bool bInSong = Status.Layers.ContainsByPredicate([&LayerTag](const FAdaptiveMusicLayerStatus& Layer) { return Layer.LayerTag == LayerTag; });
			Line += FString::Printf(TEXT(" +%s%s"), *UAdaptiveMusicSubsystem::LayerName(LayerTag), bInSong ? TEXT("") : TEXT(" (not in this song)"));
		}
		RequestsBlock += TEXT("\n  ") + Line;
	}
	if (Status.Requests.IsEmpty())
	{
		RequestsBlock += TEXT(" nobody");
	}
	if (Status.NumIdleComponents > 0)
	{
		RequestsBlock += FString::Printf(TEXT("\n  (%d more Music components idle)"), Status.NumIdleComponents);
	}
	RequestsText->SetText(FText::FromString(RequestsBlock));

	TagsText->SetText(FText::FromString(FString::Printf(TEXT("player tags: %s"),
		Status.PlayerTags.IsEmpty() ? TEXT("none") : *Status.PlayerTags.ToStringSimple())));
}

void UAdaptiveMusicHUDWidget::RefreshLog()
{
	using namespace AdaptiveMusicHUD;

	const UAdaptiveMusicSubsystem* Music = BoundSubsystem.Get();
	const double Now = Music ? Music->GetMusicTime() : 0.0;
	for (int32 i = 0; i < LogTexts.Num(); ++i)
	{
		UTextBlock* Text = LogTexts[i];
		const int32 EventIndex = Log.Num() - 1 - i;
		if (!Log.IsValidIndex(EventIndex))
		{
			Text->SetText(FText::GetEmpty());
			continue;
		}
		const FAdaptiveMusicEvent& Event = Log[EventIndex];
		const double Age = FMath::Max(0.0, Now - Event.Time);
		FLinearColor Color = EventColor(Event.Kind);
		Color.A = FMath::Clamp(1.0f - static_cast<float>(Age) / LogLineLifetime, 0.25f, 1.0f);
		Text->SetColorAndOpacity(FSlateColor(Color));
		Text->SetText(FText::FromString(FString::Printf(TEXT("%3.0fs  %s"), Age, *Event.Text)));
	}
}
