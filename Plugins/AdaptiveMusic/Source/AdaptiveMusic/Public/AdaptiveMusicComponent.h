// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#pragma once

#include "AdaptiveMusicTypes.h"
#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"

#include "AdaptiveMusicComponent.generated.h"

class APawn;
class UAdaptiveMusicSongDefinition;

/** When a Music component counts as active. */
UENUM(BlueprintType)
enum class EAdaptiveMusicActivation : uint8
{
	/** Active from the moment the actor starts playing (level music, ambience). */
	Always,
	/** Active while a locally controlled player pawn overlaps this actor (trigger boxes, rooms, hallways). */
	WhilePlayerInside,
	/** Active only between Activate Music and Deactivate Music (enemies, puzzles, scripted events). */
	Manual,
	/**
	 * Active while the owner has any of the Activation Tags. Works with the Gameplay Ability System with no code: the
	 * tags are read from the owner's ability system component (or anything on the owner, or on a pawn's player state,
	 * that implements IGameplayTagAssetInterface).
	 */
	WhileOwnerHasTags
};

/** A change to the sound of the music while a component (or one of its modes) is active: muffle and/or volume. */
USTRUCT(BlueprintType)
struct ADAPTIVEMUSIC_API FAdaptiveMusicEffect
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music", meta = (InlineEditConditionToggle))
	bool bMuffle = false;

	/** Low-pass cutoff: lower = more muffled (1000 sounds like through a wall). When several effects muffle, the lowest wins. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music", meta = (EditCondition = "bMuffle", ClampMin = "20.0", ClampMax = "20000.0", Units = "Hz"))
	float MuffleCutoffHz = 1000.0f;

	/** Volume change (added up across active effects). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music", meta = (Units = "dB"))
	float GainDb = 0.0f;

	/** Layers the effect applies to. Empty = every layer. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music", meta = (Categories = "Music.Layer"))
	FGameplayTagContainer OnlyLayers;

	bool IsEmpty() const { return !bMuffle && FMath::IsNearlyZero(GainDb); }
};

/** A named variation of a Music component (for example Searching, Hunting, Enraged), switched with Set Music Mode. */
USTRUCT(BlueprintType)
struct ADAPTIVEMUSIC_API FAdaptiveMusicMode
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music")
	FName Name;

	/**
	 * Optional: this mode is picked by itself while the owner has any of these tags (for example from its ability
	 * system component). When several modes match, the first in the list wins, so put the strongest first. A matching
	 * mode beats one set with Set Music Mode.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music")
	FGameplayTagContainer OwnerTags;

	/** Song to ask for in this mode instead of the component's Song (optional). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music")
	TObjectPtr<UAdaptiveMusicSongDefinition> Song = nullptr;

	/** Layers turned on in this mode, in addition to the component's own Layers. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music", meta = (Categories = "Music.Layer"))
	FGameplayTagContainer Layers;

	/** Effect in this mode, in addition to the component's own Effect. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music")
	FAdaptiveMusicEffect Effect;
};

/**
 * Add to any actor whose state can change the music. While it's active it can:
 *  - ask for a Song. The highest-priority active request plays; when it stops, the next-highest active request plays
 *    again (resuming where it left off). Priority comes from the component's Music State (Project Settings > Adaptive Music
 *    > Music States), or from Priority if Override Priority is ticked.
 *  - turn on Layers of whatever song is playing. Layers the playing song doesn't have are ignored.
 * Several components may ask for the same layer (three spiders hunting you): it stays on until the last one stops.
 * Optional: an Effect (muffle, volume) while active, and Modes: named variations with their own song, layers and effect.
 */
UCLASS(Blueprintable, ClassGroup = (Music), meta = (BlueprintSpawnableComponent, DisplayName = "Music"))
class ADAPTIVEMUSIC_API UAdaptiveMusicComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAdaptiveMusicComponent(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	//~UActorComponent interface
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	//~End of UActorComponent interface

	// ---- Song ----

	/** Song to play while active (optional). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Music")
	TObjectPtr<UAdaptiveMusicSongDefinition> Song = nullptr;

	/** What kind of music this is; its priority comes from the Music States table in the project settings. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Music", meta = (Categories = "Music.State"))
	FGameplayTag State;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Music", meta = (InlineEditConditionToggle))
	bool bOverridePriority = false;

	/** Priority used instead of the Music State's. Higher wins. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Music", meta = (EditCondition = "bOverridePriority"))
	int32 Priority = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Music", AdvancedDisplay, meta = (InlineEditConditionToggle))
	bool bOverrideTransition = false;

	/** How to switch to this song. Default: the song's own Transition In. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Music", AdvancedDisplay, meta = (EditCondition = "bOverrideTransition"))
	FAdaptiveMusicTransition Transition;

	// ---- Layers ----

	/** Layers to turn on in the playing song while active (for example Music.Layer.Guitar). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Music", meta = (Categories = "Music.Layer"))
	FGameplayTagContainer Layers;

	// ---- Effect and modes ----

	/** Effect on the music while active (for example a muffle while the player is hurt). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Music")
	FAdaptiveMusicEffect Effect;

	/** Named variations; switch with Set Music Mode. None selected = just the settings above. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Music|Modes")
	TArray<FAdaptiveMusicMode> Modes;

	/** Switches to a mode by name (None = no mode). An unknown name selects no mode. Call it on the server or in single player; it replicates. */
	UFUNCTION(BlueprintCallable, Category = "Music|Modes")
	void SetMusicMode(FName ModeName);

	/** The mode in use now: one picked by the owner's tags, else the one set with Set Music Mode (None = no mode). */
	UFUNCTION(BlueprintPure, Category = "Music|Modes")
	FName GetMusicMode() const;

	/** The current mode's settings, or null. */
	const FAdaptiveMusicMode* GetActiveMode() const;

	/** The song this component asks for now (the mode's song if it has one). */
	UFUNCTION(BlueprintPure, Category = "Music")
	UAdaptiveMusicSongDefinition* GetActiveSong() const;

	/** Every layer it turns on now (its own plus the mode's). */
	FGameplayTagContainer GetActiveLayers() const;

	// ---- Activation ----

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Music")
	EAdaptiveMusicActivation Activation = EAdaptiveMusicActivation::Always;

	/** While Owner Has Tags: the component is active while the owner has any of these. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Music", meta = (EditCondition = "Activation == EAdaptiveMusicActivation::WhileOwnerHasTags", EditConditionHides))
	FGameplayTagContainer ActivationTags;

	/** How often the owner's tags are checked (While Owner Has Tags, and modes with Owner Tags). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Music", AdvancedDisplay, meta = (ClampMin = "0.0", Units = "s"))
	float TagCheckInterval = 0.1f;

	/** Every tag the owner has now (its own, its components', and a pawn's player state's). */
	UFUNCTION(BlueprintPure, Category = "Music")
	FGameplayTagContainer GetOwnerTags() const;

	/** Turns the component on (Manual activation). Call it on the server or in single player; it replicates. */
	UFUNCTION(BlueprintCallable, Category = "Music")
	void ActivateMusic();

	UFUNCTION(BlueprintCallable, Category = "Music")
	void DeactivateMusic();

	UFUNCTION(BlueprintCallable, Category = "Music")
	void SetMusicActive(bool bActive);

	/** True while this component affects the music. */
	UFUNCTION(BlueprintPure, Category = "Music")
	bool IsMusicActive() const;

	/** The priority this component's song request uses (Music State table, or the override). */
	UFUNCTION(BlueprintPure, Category = "Music")
	int32 GetSongPriority() const;

	/** Music time it last became active (tie break between equal priorities: most recent wins). */
	double GetActiveSince() const { return ActiveSince; }

	/** The transition to use when switching to Song. */
	FAdaptiveMusicTransition GetSongTransition() const;

private:
	UFUNCTION()
	void OnOwnerBeginOverlap(AActor* OverlappedActor, AActor* OtherActor);

	UFUNCTION()
	void OnOwnerEndOverlap(AActor* OverlappedActor, AActor* OtherActor);

	UFUNCTION()
	void OnRep_ManualActive();

	UFUNCTION()
	void OnRep_CurrentMode();

	UPROPERTY(ReplicatedUsing = OnRep_CurrentMode)
	FName CurrentMode;

	static bool IsLocalPlayerPawn(const AActor* Actor);
	void NotifyChanged();
	void RefreshActiveSince();

	/** Manual activation state (replicated so server-driven AI works in multiplayer). */
	UPROPERTY(ReplicatedUsing = OnRep_ManualActive)
	bool bManualActive = false;

	/** Local player pawns inside (WhilePlayerInside). */
	TArray<TWeakObjectPtr<AActor>> PlayersInside;

	/** True if Activation or any mode uses the owner's tags (the component then ticks to check them). */
	bool UsesOwnerTags() const;

	/** Re-reads the owner's tags; notifies the music if the result changed. */
	void RefreshFromOwnerTags();

	/** While Owner Has Tags: the last result. */
	bool bOwnerTagsActive = false;

	/** Index of the mode picked by the owner's tags, or INDEX_NONE. */
	int32 TagModeIndex = INDEX_NONE;

	bool bWasActive = false;
	double ActiveSince = 0.0;
	bool bRegistered = false;
};
