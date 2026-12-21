// Music demo, PULL style: a generic AdaptiveMusic context source that reads any AbilitySystemComponent.

#pragma once

#include "CoreMinimal.h"
#include "AdaptiveMusicContextSource.h"
#include "AttributeSet.h"
#include "GameplayTagContainer.h"
#include "MusicContextSource_AbilitySystem.generated.h"

class UAbilitySystemComponent;

/** Maps a GAS attribute (optionally divided by another one) to a music value. */
USTRUCT(BlueprintType)
struct FMusicAttributeValue
{
	GENERATED_BODY()

	/** Music value tag that receives the number, e.g. Music.Value.HealthPct. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music", meta = (Categories = "Music.Value"))
	FGameplayTag ValueTag;

	/** Attribute to read. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music")
	FGameplayAttribute Attribute;

	/** Optional: divide Attribute by this one (e.g. Health / MaxHealth for a 0-1 fraction). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music")
	FGameplayAttribute DivideBy;
};

/**
 *  PULL: the music system asks this source for the player's tags and values, and the source reads them off
 *  the player's AbilitySystemComponent. The character never calls into the music system itself.
 *
 *  - Tags: every gameplay tag the ASC owns (optionally filtered by TagFilter). Loose tags, tags granted by
 *    effects and abilities all count. A tag change marks the music context dirty so it rebuilds next tick.
 *  - Values: each entry in Values, read every tick.
 *
 *  Nothing here knows about this project: it looks for the ASC on the pawn, then on the PlayerState (Lyra style).
 *  Register it at runtime (AMusicDemoCharacter_GAS does) or list it in Project Settings > Adaptive Music > Context Sources.
 */
UCLASS(Blueprintable, EditInlineNew)
class AMP_EXAMPLE_API UMusicContextSource_AbilitySystem : public UAdaptiveMusicContextSource
{
	GENERATED_BODY()

public:
	UMusicContextSource_AbilitySystem();

	/** If not empty, only ASC tags matching one of these (or their children) reach the music. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music")
	FGameplayTagContainer TagFilter;

	/** Attributes turned into music values every tick. Defaults to HealthPct = Health / MaxHealth. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Music")
	TArray<FMusicAttributeValue> Values;

	//~Begin UAdaptiveMusicContextSource interface
	virtual void Deinitialize() override;
	virtual void GatherPlayerContext_Implementation(APlayerController* PlayerController, FAdaptiveMusicContextBuilder& Builder) override;
	virtual void GatherPlayerValues_Implementation(APlayerController* PlayerController, FAdaptiveMusicContextBuilder& Builder) override;
	//~End UAdaptiveMusicContextSource interface

protected:
	/** Finds the ASC for a player: pawn first, then PlayerState. */
	UAbilitySystemComponent* FindAbilitySystem(const APlayerController* PlayerController) const;

	/** (Re)binds the tag-changed event when the player's ASC changes, e.g. after a respawn. */
	void BindToAbilitySystem(UAbilitySystemComponent* ASC);
	void UnbindFromAbilitySystem();

	void OnTagChanged(const FGameplayTag Tag, int32 NewCount);

private:
	TWeakObjectPtr<UAbilitySystemComponent> BoundASC;
	FDelegateHandle TagChangedHandle;
};
