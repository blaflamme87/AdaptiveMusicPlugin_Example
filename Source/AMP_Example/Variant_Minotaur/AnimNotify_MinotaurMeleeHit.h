// Anim notify that marks the frame a melee swing or shield bash connects.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "AnimNotify_MinotaurMeleeHit.generated.h"

class UAnimMontage;

/**
 *  Put one on an attack montage at the impact frame. `Minotaur Melee Attack` applies its damage at this notify's
 *  time instead of HitTimeFraction, and launches the target with the knockback set here (0 = no knockback).
 *  The notify itself does nothing when it fires; the task reads its time when the swing starts.
 */
UCLASS(meta = (DisplayName = "Minotaur Melee Hit"))
class AMP_EXAMPLE_API UAnimNotify_MinotaurMeleeHit : public UAnimNotify
{
	GENERATED_BODY()

public:

	/** Horizontal launch speed given to the target on a hit (away from the attacker). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hit", meta = (ClampMin = "0", Units = "cm/s"))
	float KnockbackSpeed = 0.f;

	/** Upward launch speed given to the target on a hit. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hit", meta = (ClampMin = "0", Units = "cm/s"))
	float KnockbackLift = 0.f;

	virtual FString GetNotifyName_Implementation() const override;

	/** First melee-hit notify in the montage, or null. OutTime is its time in montage seconds (before play rate). */
	static const UAnimNotify_MinotaurMeleeHit* FindInMontage(const UAnimMontage* Montage, float& OutTime);
};
