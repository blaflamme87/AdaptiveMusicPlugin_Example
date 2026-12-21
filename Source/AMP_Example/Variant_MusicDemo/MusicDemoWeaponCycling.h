// Music demo: weapon cycling shared by both music demo characters (GAS and no GAS).
//
// The template AShooterCharacter only cycles forward through owned weapons and can't put them away.
// The music demo cycles through slots: [Unarmed, weapon 1, weapon 2, ...] in pickup order, both ways,
// so the music can be heard reacting to "armed" vs "unarmed" vs a specific weapon.

#pragma once

#include "CoreMinimal.h"

class ACharacter;
class AShooterWeapon;
class USkeletalMeshComponent;

namespace MusicDemoWeaponCycling
{
	/**
	 *  Returns the weapon to equip after stepping Direction slots (+1 next, -1 previous) from Current.
	 *  Slot 0 is "unarmed" and returns nullptr. Wraps around both ways.
	 *  Returns Current unchanged if nothing is owned.
	 */
	AShooterWeapon* GetCycleTarget(const TArray<AShooterWeapon*>& OwnedWeapons, AShooterWeapon* Current, int32 Direction);

	/**
	 *  Puts the character's anim classes back to the ones set on its Blueprint defaults.
	 *  The template swaps them for the weapon's anim classes on equip; this undoes that when unarmed.
	 */
	void RestoreDefaultAnimClasses(ACharacter* Character, USkeletalMeshComponent* FirstPersonMesh);
}
