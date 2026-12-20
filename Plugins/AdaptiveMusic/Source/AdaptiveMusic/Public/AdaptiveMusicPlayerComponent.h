// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#pragma once

#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"

#include "AdaptiveMusicPlayerComponent.generated.h"

/** A counted music tag replicated to the owning client. */
USTRUCT()
struct FAdaptiveMusicReplicatedTag
{
	GENERATED_BODY()

	UPROPERTY()
	FGameplayTag Tag;

	UPROPERTY()
	int32 Count = 0;
};

/** A music value replicated to the owning client. */
USTRUCT()
struct FAdaptiveMusicReplicatedValue
{
	GENERATED_BODY()

	UPROPERTY()
	FGameplayTag Tag;

	UPROPERTY()
	float Value = 0.0f;
};

/**
 * Put this on the PlayerController. Gameplay code pushes music tags and values into it and the music
 * system reads them as the PLAYER side of its context.
 *
 * - Calls made on the owning client stay local.
 * - Calls made on the server (the owner is a remote player) replicate to the owning client only.
 * - Tags are counted: two AddMusicTag calls need two RemoveMusicTag calls.
 */
UCLASS(Blueprintable, ClassGroup = (Music), meta = (BlueprintSpawnableComponent))
class ADAPTIVEMUSIC_API UAdaptiveMusicPlayerComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAdaptiveMusicPlayerComponent(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	//~UActorComponent interface
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	//~End of UActorComponent interface

	//~UObject interface
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	//~End of UObject interface

	UFUNCTION(BlueprintCallable, Category = "Music")
	void AddMusicTag(FGameplayTag Tag);

	UFUNCTION(BlueprintCallable, Category = "Music")
	void RemoveMusicTag(FGameplayTag Tag);

	UFUNCTION(BlueprintCallable, Category = "Music")
	void AddMusicTags(const FGameplayTagContainer& Tags);

	UFUNCTION(BlueprintCallable, Category = "Music")
	void RemoveMusicTags(const FGameplayTagContainer& Tags);

	UFUNCTION(BlueprintPure, Category = "Music")
	bool HasMusicTag(FGameplayTag Tag) const;

	UFUNCTION(BlueprintCallable, Category = "Music")
	void SetMusicValue(FGameplayTag ValueTag, float Amount);

	UFUNCTION(BlueprintCallable, Category = "Music")
	void ClearMusicValue(FGameplayTag ValueTag);

	/** Adds every tag with a positive count (local and replicated) to OutTags. */
	void AppendTags(FGameplayTagContainer& OutTags) const;

	/** Adds every value (local and replicated) to OutValues. */
	void AppendValues(TMap<FGameplayTag, float>& OutValues) const;

private:
	/** True when this component lives on the machine that plays the owner's music (the owning client, a listen server's host, standalone). */
	bool IsLocalOwner() const;
	bool HasAuthorityOnOwner() const;
	void NotifyChanged();
	void RebuildReplicatedTags();
	void RebuildReplicatedValues();

	UFUNCTION()
	void OnRep_ReplicatedTags();

	UFUNCTION()
	void OnRep_ReplicatedValues();

	/** Counted state of calls made on the local machine. */
	TMap<FGameplayTag, int32> LocalTagCounts;
	TMap<FGameplayTag, float> LocalValues;

	/** Server only, for a remote owner: the state that is mirrored into the replicated arrays. */
	TMap<FGameplayTag, int32> ServerTagCounts;
	TMap<FGameplayTag, float> ServerValues;

	UPROPERTY(ReplicatedUsing = OnRep_ReplicatedTags)
	TArray<FAdaptiveMusicReplicatedTag> ReplicatedTags;

	UPROPERTY(ReplicatedUsing = OnRep_ReplicatedValues)
	TArray<FAdaptiveMusicReplicatedValue> ReplicatedValues;

	bool bRegistered = false;
};
