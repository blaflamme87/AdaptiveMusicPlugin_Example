// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#pragma once

#include "GameplayTagContainer.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "UObject/Object.h"

#include "AdaptiveMusicContextSource.generated.h"

class APlayerController;
class UAdaptiveMusicSubsystem;

/**
 * What a context source adds to the PLAYER side of the music context. Tags are rebuilt whenever the context is
 * dirty (and at least 4 times a second); values are re-gathered every tick.
 */
USTRUCT(BlueprintType)
struct FAdaptiveMusicContextBuilder
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category = "Music")
	FGameplayTagContainer Tags;

	UPROPERTY(BlueprintReadWrite, Category = "Music")
	TMap<FGameplayTag, float> Values;

	void AddTag(const FGameplayTag& Tag)
	{
		if (Tag.IsValid())
		{
			Tags.AddTag(Tag);
		}
	}

	void AddTags(const FGameplayTagContainer& InTags) { Tags.AppendTags(InTags); }

	void SetValue(const FGameplayTag& ValueTag, float Amount)
	{
		if (ValueTag.IsValid())
		{
			Values.Add(ValueTag, Amount);
		}
	}
};

UCLASS()
class ADAPTIVEMUSIC_API UAdaptiveMusicContextBuilderLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "Music|Context")
	static void AddTag(UPARAM(ref) FAdaptiveMusicContextBuilder& Builder, FGameplayTag Tag) { Builder.AddTag(Tag); }

	UFUNCTION(BlueprintCallable, Category = "Music|Context")
	static void AddTags(UPARAM(ref) FAdaptiveMusicContextBuilder& Builder, const FGameplayTagContainer& Tags) { Builder.AddTags(Tags); }

	UFUNCTION(BlueprintCallable, Category = "Music|Context")
	static void SetValue(UPARAM(ref) FAdaptiveMusicContextBuilder& Builder, FGameplayTag ValueTag, float Amount) { Builder.SetValue(ValueTag, Amount); }
};

/**
 * Optional "pull" hook: a source that is asked for player-side music tags/values. Sources are listed in
 * UAdaptiveMusicSettings::ContextSources (created per world on clients) or registered at runtime with
 * UAdaptiveMusicSubsystem::RegisterContextSource. Most projects only need UAdaptiveMusicPlayerComponent (push).
 */
UCLASS(Abstract, Blueprintable, EditInlineNew)
class ADAPTIVEMUSIC_API UAdaptiveMusicContextSource : public UObject
{
	GENERATED_BODY()

public:
	/** Called when the source is attached to a music subsystem. Subclasses bind their signals here. */
	virtual void Initialize(UAdaptiveMusicSubsystem* InSubsystem);

	/** Called before the subsystem goes away. Subclasses unbind here (the base class clears the subsystem). */
	virtual void Deinitialize();

	/** Adds the player's TAGS to Builder. Called when the context is dirty (and at least every 0.25 s). */
	UFUNCTION(BlueprintNativeEvent, Category = "Music")
	void GatherPlayerContext(APlayerController* PlayerController, UPARAM(ref) FAdaptiveMusicContextBuilder& Builder);

	/** Adds the player's VALUES to Builder. Called every tick. */
	UFUNCTION(BlueprintNativeEvent, Category = "Music")
	void GatherPlayerValues(APlayerController* PlayerController, UPARAM(ref) FAdaptiveMusicContextBuilder& Builder);

	virtual UWorld* GetWorld() const override;

protected:
	/** Tells the music system to rebuild its context on the next tick. */
	UFUNCTION(BlueprintCallable, Category = "Music")
	void MarkContextDirty();

	UFUNCTION(BlueprintPure, Category = "Music")
	UAdaptiveMusicSubsystem* GetMusicSubsystem() const { return OwningSubsystem.Get(); }

private:
	TWeakObjectPtr<UAdaptiveMusicSubsystem> OwningSubsystem;
};
