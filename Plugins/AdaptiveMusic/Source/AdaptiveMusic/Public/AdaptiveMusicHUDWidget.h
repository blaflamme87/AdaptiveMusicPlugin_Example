// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#pragma once

#include "AdaptiveMusicSubsystem.h"
#include "Blueprint/UserWidget.h"

#include "AdaptiveMusicHUDWidget.generated.h"

class UAdaptiveMusicSongDefinition;
class UHorizontalBox;
class UTextBlock;
class UVerticalBox;

/**
 * Corner read-out of the adaptive music, built in code (no Widget Blueprint needed). Shows what plays and why, the
 * song's layers (on, off, muffled), every Music component asking for music, the player's music tags, and the latest
 * lines of the music log (song changes, stingers, layers on/off and who asked, effects, tags added/removed).
 *
 * Turn it on in Project Settings > Adaptive Music > Show Music HUD, or with the console: AdaptiveMusic.HUD 1.
 *
 * It only listens to the subsystem's OnMusicStatusChanged and OnMusicEvent delegates (no polling), so it doubles as an
 * example of how any widget or gameplay code can follow the music.
 */
UCLASS()
class ADAPTIVEMUSIC_API UAdaptiveMusicHUDWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** Width of the panel (pixels at 1080p DPI scale). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music HUD")
	float PanelWidth = 430.0f;

	/** Gap to the screen edges. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music HUD")
	FVector2D Margin = FVector2D(16.0f, 16.0f);

	/** How many log lines are shown (newest first). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music HUD", meta = (ClampMin = "1", ClampMax = "20"))
	int32 NumLogLines = 9;

	/** Log lines fade out over this many seconds. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music HUD", meta = (ClampMin = "1.0"))
	float LogLineLifetime = 20.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music HUD", meta = (ClampMin = "6", ClampMax = "24"))
	int32 FontSize = 9;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	/** Bound to UAdaptiveMusicSubsystem::OnMusicStatusChanged. */
	UFUNCTION()
	void HandleMusicStatus(const FAdaptiveMusicStatus& Status);

	/** Bound to UAdaptiveMusicSubsystem::OnMusicEvent. */
	UFUNCTION()
	void HandleMusicEvent(const FAdaptiveMusicEvent& Event);

private:
	void BuildTree();
	UTextBlock* MakeText(UVerticalBox* Parent, const FLinearColor& Color, int32 SizeDelta = 0);
	/** Redraws the log lines (their age and fade). */
	void RefreshLog();

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> NowText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> WhyText;

	UPROPERTY(Transient)
	TObjectPtr<UHorizontalBox> LayerRow;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UTextBlock>> LayerTexts;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> RequestsText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> TagsText;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UTextBlock>> LogTexts;

	/** Song the layer row was built for. */
	TWeakObjectPtr<const UAdaptiveMusicSongDefinition> LayerSong;

	/** Log lines received so far (oldest first). */
	TArray<FAdaptiveMusicEvent> Log;

	TWeakObjectPtr<UAdaptiveMusicSubsystem> BoundSubsystem;

	/** Only the log's ages and fading need a clock: redrawn twice a second. */
	float LogRefreshAccumulator = 0.0f;
};
