// Music demo: lowers the first-person view while crouched.

#pragma once

#include "CoreMinimal.h"

class ACharacter;
class USceneComponent;

/**
 *  Eases the first-person arms (and the camera on their head socket) down while crouched.
 *
 *  Why it's needed: the camera rides on the first-person arms, which hang off the body mesh. When the capsule
 *  shrinks, ACharacter moves the body mesh back up so its feet stay on the floor, which cancels the drop, and the
 *  view would stay at standing height. This moves the arms down by the capsule's height change instead.
 *
 *  Plain struct: the character keeps one and calls Tick from its own Tick.
 */
struct FMusicDemoCrouchView
{
	/** How fast the view follows (FInterpTo speed). 12 is about 0.15 s to get most of the way. */
	float InterpSpeed = 12.0f;

	/** Moves Arms toward the crouched or standing height. Arms = the component the camera is attached to. */
	void Tick(const ACharacter& Character, USceneComponent* Arms, float DeltaSeconds);

private:
	/** Current offset, in Arms' parent space (cm). 0 = standing. */
	float Offset = 0.0f;
	/** Arms' relative location while standing, read on the first Tick. */
	FVector StandingLocation = FVector::ZeroVector;
	bool bHaveStandingLocation = false;
};
