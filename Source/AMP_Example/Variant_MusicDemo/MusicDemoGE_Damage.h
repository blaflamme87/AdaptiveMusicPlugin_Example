// Music demo: native instant damage GameplayEffect.

#pragma once

#include "CoreMinimal.h"
#include "GameplayEffect.h"
#include "MusicDemoGE_Damage.generated.h"

/**
 *  Instant effect that adds SetByCaller(Data.Damage) to Health.
 *  The caller passes the damage as a NEGATIVE number (see AMusicDemoCharacter_GAS::TakeDamage).
 *  Built in C++ so the demo needs no GameplayEffect Blueprint asset.
 */
UCLASS()
class AMP_EXAMPLE_API UMusicDemoGE_Damage : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UMusicDemoGE_Damage();
};
