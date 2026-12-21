// Music demo: lets a Blueprint-only character take health pickups.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "MusicDemoHealable.generated.h"

UINTERFACE(MinimalAPI, Blueprintable)
class UMusicDemoHealable : public UInterface
{
	GENERATED_BODY()
};

/**
 *  Implement this on any player character (C++ or Blueprint) that health pickups should heal.
 *  The C++ demo characters are healed directly; this is for characters that aren't.
 */
class AMP_EXAMPLE_API IMusicDemoHealable
{
	GENERATED_BODY()

public:
	/** Restore up to Amount HP. Return how much was actually restored (0 if full health or dead). */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Music Demo|Health")
	float ReceiveHeal(float Amount);
};
