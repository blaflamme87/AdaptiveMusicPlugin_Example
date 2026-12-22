// Music demo: the shared gameplay-tag vocabulary used by BOTH demo characters and the minotaur.
//
// These are native tags (registered from C++), so the C++ defaults below can rely on them existing
// at startup. Extra tags that only designers/rules need can go in Config/Tags/MusicDemo.ini.

#pragma once

#include "NativeGameplayTags.h"

namespace MusicDemoTags
{
	/** SetByCaller key the damage GameplayEffect reads its magnitude from (GAS character only). */
	AMP_EXAMPLE_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_Damage);

	/** Which weapon the player is holding. Each one drives its own stem. */
	AMP_EXAMPLE_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Player_Weapon);
	AMP_EXAMPLE_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Player_Weapon_Pistol);
	AMP_EXAMPLE_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Player_Weapon_Rifle);
	AMP_EXAMPLE_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Player_Weapon_Launcher);

	/** Player state flags. */
	AMP_EXAMPLE_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Player_State_Airborne);
	AMP_EXAMPLE_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Player_State_Hurt);
	AMP_EXAMPLE_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Player_State_Dead);

	/** Minotaur state tags (set on its ability system by the AI controller; its Music component's modes follow them). */
	AMP_EXAMPLE_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Enemy_Minotaur_Hunting);
	AMP_EXAMPLE_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Enemy_Minotaur_Searching);
	AMP_EXAMPLE_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Enemy_Minotaur_Enraged);

	/** Distance (cm) from the minotaur to the player it is engaged with. Not part of the plugin. */
	AMP_EXAMPLE_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Music_Value_EnemyDistance);
}
