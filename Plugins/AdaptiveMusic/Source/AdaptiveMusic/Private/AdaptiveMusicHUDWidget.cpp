// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#include "AdaptiveMusicHUDWidget.h"

#include "AdaptiveMusicSubsystem.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AdaptiveMusicHUDWidget)

namespace AdaptiveMusicHUD
{
	/** Lines fade out during their last second. */
	constexpr float FadeSeconds = 1.0f;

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
		case EAdaptiveMusicEventKind::Variant:    return FLinearColor(0.55f, 1.0f, 0.85f);
		case EAdaptiveMusicEventKind::Section:    return FLinearColor(0.85f, 0.7f, 1.0f);
		default:                                  return FLinearColor(0.8f, 0.8f, 0.8f);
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

void UAdaptiveMusicHUDWidget::BuildTree()
{
	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("Root"));
	WidgetTree->RootWidget = Root;

	// Top-right corner: the shooter HUD uses the other corners.
	USizeBox* Size = WidgetTree->ConstructWidget<USizeBox>();
	Size->SetMaxDesiredWidth(MaxPanelWidth);
	if (UCanvasPanelSlot* CanvasSlot = Root->AddChildToCanvas(Size))
	{
		CanvasSlot->SetAnchors(FAnchors(1.0f, 0.0f));
		CanvasSlot->SetAlignment(FVector2D(1.0f, 0.0f));
		CanvasSlot->SetPosition(FVector2D(-Margin.X, Margin.Y));
		CanvasSlot->SetAutoSize(true);
	}

	Panel = WidgetTree->ConstructWidget<UBorder>();
	Panel->SetBrushColor(FLinearColor(0.01f, 0.01f, 0.03f, 0.55f));
	Panel->SetPadding(FMargin(12.0f, 8.0f));
	Size->AddChild(Panel);

	UVerticalBox* Box = WidgetTree->ConstructWidget<UVerticalBox>();
	Panel->AddChild(Box);

	LineTexts.Reset();
	for (int32 i = 0; i < MaxLines; ++i)
	{
		UTextBlock* Text = WidgetTree->ConstructWidget<UTextBlock>();
		FSlateFontInfo Font = Text->GetFont();
		Font.Size = FontSize;
		Text->SetFont(Font);
		Text->SetShadowOffset(FVector2D(1.0f, 1.0f));
		Text->SetShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.9f));
		Text->SetAutoWrapText(true);
		if (UVerticalBoxSlot* BoxSlot = Box->AddChildToVerticalBox(Text))
		{
			BoxSlot->SetPadding(FMargin(0.0f, 2.0f));
		}
		LineTexts.Add(Text);
	}

	SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UAdaptiveMusicHUDWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (UAdaptiveMusicSubsystem* Music = UAdaptiveMusicSubsystem::Get(this))
	{
		BoundSubsystem = Music;
		Music->OnMusicEvent.AddUniqueDynamic(this, &ThisClass::HandleMusicEvent);

		// Pick up what happened just before the widget was made (RefreshLines drops anything too old).
		for (const FAdaptiveMusicEvent& Event : Music->GetRecentMusicEvents())
		{
			HandleMusicEvent(Event);
		}
	}
	RefreshLines();
}

void UAdaptiveMusicHUDWidget::NativeDestruct()
{
	if (UAdaptiveMusicSubsystem* Music = BoundSubsystem.Get())
	{
		Music->OnMusicEvent.RemoveDynamic(this, &ThisClass::HandleMusicEvent);
	}
	BoundSubsystem.Reset();

	Super::NativeDestruct();
}

void UAdaptiveMusicHUDWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	// Only the fade and expiry need a clock.
	if (!Lines.IsEmpty())
	{
		RefreshLines();
	}
}

bool UAdaptiveMusicHUDWidget::ShouldShow(const FAdaptiveMusicEvent& Event) const
{
	switch (Event.Kind)
	{
	case EAdaptiveMusicEventKind::TagAdded:
	case EAdaptiveMusicEventKind::TagRemoved:
	case EAdaptiveMusicEventKind::Request:
	case EAdaptiveMusicEventKind::Info:
		return bShowDetailLines;
	default:
		return true;
	}
}

void UAdaptiveMusicHUDWidget::HandleMusicEvent(const FAdaptiveMusicEvent& Event)
{
	if (!ShouldShow(Event))
	{
		return;
	}
	Lines.Insert(Event, 0);
	if (Lines.Num() > MaxLines)
	{
		Lines.SetNum(MaxLines);
	}
	RefreshLines();
}

void UAdaptiveMusicHUDWidget::RefreshLines()
{
	using namespace AdaptiveMusicHUD;

	const UAdaptiveMusicSubsystem* Music = BoundSubsystem.Get();
	const double Now = Music ? Music->GetMusicTime() : 0.0;
	Lines.RemoveAll([this, Now](const FAdaptiveMusicEvent& Event) { return Now - Event.Time >= LineLifetime; });

	for (int32 i = 0; i < LineTexts.Num(); ++i)
	{
		UTextBlock* Text = LineTexts[i];
		if (!Lines.IsValidIndex(i))
		{
			Text->SetVisibility(ESlateVisibility::Collapsed);
			continue;
		}
		const FAdaptiveMusicEvent& Event = Lines[i];
		const float TimeLeft = LineLifetime - static_cast<float>(FMath::Max(0.0, Now - Event.Time));
		FLinearColor Color = EventColor(Event.Kind);
		Color.A = FMath::Clamp(TimeLeft / FadeSeconds, 0.0f, 1.0f);
		Text->SetColorAndOpacity(FSlateColor(Color));
		Text->SetShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.9f * Color.A));
		Text->SetText(FText::FromString(Event.Text));
		Text->SetVisibility(ESlateVisibility::HitTestInvisible);
	}

	if (Panel)
	{
		Panel->SetVisibility(Lines.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}
}
