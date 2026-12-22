// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#pragma once

#include "AdaptiveMusicSubsystem.h"
#include "Blueprint/UserWidget.h"

#include "AdaptiveMusicHUDWidget.generated.h"

class UBorder;
class UTextBlock;

/**
 * Small corner feed of what the music just did and why, built in code (no Widget Blueprint needed). Each line is one
 * change (song switch, stinger, layer on/off, effect) with its reason. The newest line goes on top, a few lines at most,
 * and each line disappears after a few seconds.
 *
 * Turn it on in Project Settings > Adaptive Music > Show Music HUD, or with the console: AdaptiveMusic.HUD 1.
 *
 * It only listens to the subsystem's OnMusicEvent delegate (no polling), so it doubles as an example of how any widget
 * or gameplay code can follow the music. GetMusicStatus / OnMusicStatusChanged give the full picture if you need more.
 */
UCLASS()
class ADAPTIVEMUSIC_API UAdaptiveMusicHUDWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** Widest the panel gets (pixels at 1080p DPI scale); longer lines wrap. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music HUD")
	float MaxPanelWidth = 640.0f;

	/** Gap to the screen edges. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music HUD")
	FVector2D Margin = FVector2D(16.0f, 16.0f);

	/** Most lines on screen at once. The newest is on top; older ones are pushed off the bottom. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music HUD", meta = (ClampMin = "1", ClampMax = "20"))
	int32 MaxLines = 5;

	/** How long a line stays (it fades out during the last second). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music HUD", meta = (ClampMin = "0.5"))
	float LineLifetime = 5.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music HUD", meta = (ClampMin = "8", ClampMax = "40"))
	int32 FontSize = 16;

	/** Also show detail lines: music tags added/removed, Music components turning on/off or changing mode, where a song
	 *  starts (from the top / resumed at bar N) and stinger waits. Off: only what the music did, with its reason. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music HUD")
	bool bShowDetailLines = false;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	/** Bound to UAdaptiveMusicSubsystem::OnMusicEvent. */
	UFUNCTION()
	void HandleMusicEvent(const FAdaptiveMusicEvent& Event);

private:
	void BuildTree();
	bool ShouldShow(const FAdaptiveMusicEvent& Event) const;
	/** Drops expired lines and redraws the rest (fade). */
	void RefreshLines();

	UPROPERTY(Transient)
	TObjectPtr<UBorder> Panel;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UTextBlock>> LineTexts;

	/** Lines on screen, newest first. */
	TArray<FAdaptiveMusicEvent> Lines;

	TWeakObjectPtr<UAdaptiveMusicSubsystem> BoundSubsystem;
};
