// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#pragma once

#include "AdaptiveMusicTypes.h"
#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"

#include "AdaptiveMusicFocusComponent.generated.h"

class APlayerState;
class UAdaptiveMusicSongDefinition;

/** A named music value (e.g. Music.Value.HealthPct) replicated from a focus component. */
USTRUCT(BlueprintType)
struct FAdaptiveMusicFocusValue
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music", meta = (Categories = "Music.Value"))
	FGameplayTag Value;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music")
	float Amount = 0.0f;
};

/**
 * Put on bosses / big enemies. Owns the music for the players it is engaged with: its replicated tags and
 * values are the FOCUS side of the music context. Ability-system tags on server-run AI often do not replicate
 * to other clients (e.g. Mixed replication), so boss state should go through here.
 * Registers itself with UAdaptiveMusicSubsystem on clients (non-dedicated).
 * No game dependencies: subclass it (or call SetValue / AddFocusTag) to feed health, phases, etc.
 */
UCLASS(Blueprintable, ClassGroup = (Music), meta = (BlueprintSpawnableComponent))
class ADAPTIVEMUSIC_API UAdaptiveMusicFocusComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAdaptiveMusicFocusComponent(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	//~UActorComponent interface
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	//~End of UActorComponent interface

	//~UObject interface
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	//~End of UObject interface

	/** Higher priority wins when several focus components are engaged with the local player. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Music")
	int32 Priority = 0;

	/** Song this focus brings (optional; song rules can also select it). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Music")
	TObjectPtr<UAdaptiveMusicSongDefinition> Song = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Music")
	FAdaptiveMusicTransition Transition;

	/** Engage every player without needing SetEngaged (arena bosses). Replicated; change at runtime with SetEngageEveryone. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Replicated, Category = "Music")
	bool bEngageEveryone = false;

	// ---- Server API ----

	/** Engages or disengages one player (e.g. when the boss notices them). */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Music")
	void SetEngaged(APlayerState* Player, bool bEngaged);

	/** Engage every player (arena bosses). */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Music")
	void SetEngageEveryone(bool bInEngageEveryone);

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Music")
	void AddFocusTag(FGameplayTag Tag);

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Music")
	void RemoveFocusTag(FGameplayTag Tag);

	/**
	 * Removes every focus tag that matches Parent, Parent itself included (e.g. Boss.Phase removes Boss.Phase.1,
	 * Boss.Phase.2, ...). Use before adding the next tag of a mutually exclusive group.
	 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Music")
	void RemoveFocusTagsMatching(FGameplayTag Parent);

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Music")
	void SetFocusTags(const FGameplayTagContainer& Tags);

	/** Sets (or adds) a named value, e.g. Music.Value.ShieldPct. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Music")
	void SetValue(FGameplayTag ValueTag, float Amount);

	// ---- Query (server and clients) ----

	/** True if this focus is engaged with the given player (or with everyone). */
	UFUNCTION(BlueprintPure, Category = "Music")
	bool IsEngagedWith(const APlayerState* Player) const;

	UFUNCTION(BlueprintPure, Category = "Music")
	bool HasFocusTag(FGameplayTag Tag) const;

	/** Finds a value; returns false if it was never set. */
	UFUNCTION(BlueprintPure, Category = "Music")
	bool GetValue(FGameplayTag ValueTag, float& OutAmount) const;

	/** The focus's current tags (replicated, so valid on clients too). */
	UFUNCTION(BlueprintPure, Category = "Music", meta = (DisplayName = "Get Focus Tags"))
	FGameplayTagContainer K2_GetFocusTags() const { return FocusTags; }

	const FGameplayTagContainer& GetFocusTags() const { return FocusTags; }
	const TArray<FAdaptiveMusicFocusValue>& GetValues() const { return Values; }

protected:
	bool HasAuthorityOnOwner() const;

private:
	UPROPERTY(Replicated)
	TArray<TObjectPtr<APlayerState>> EngagedPlayers;

	UPROPERTY(Replicated)
	FGameplayTagContainer FocusTags;

	UPROPERTY(Replicated)
	TArray<FAdaptiveMusicFocusValue> Values;
};
