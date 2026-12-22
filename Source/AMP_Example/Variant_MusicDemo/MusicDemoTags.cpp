// Music demo: shared gameplay-tag vocabulary.

#include "MusicDemoTags.h"

namespace MusicDemoTags
{
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Data_Damage, "Data.Damage", "SetByCaller magnitude for the music demo damage effect.");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Player_Weapon, "Player.Weapon", "Parent of the held-weapon music tags.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Player_Weapon_Pistol, "Player.Weapon.Pistol", "Player is holding the pistol.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Player_Weapon_Rifle, "Player.Weapon.Rifle", "Player is holding the rifle.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Player_Weapon_Launcher, "Player.Weapon.Launcher", "Player is holding the grenade launcher.");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Player_State_Airborne, "Player.State.Airborne", "Player is jumping or falling.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Player_State_Hurt, "Player.State.Hurt", "Player health is below the hurt threshold.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Player_State_Dead, "Player.State.Dead", "Player is dead and waiting to respawn.");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Enemy_Hunting, "Enemy.Hunting", "The enemy sees the player and is attacking (minotaur, fire spiders).");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Enemy_Minotaur_Searching, "Enemy.Minotaur.Searching", "Minotaur lost the player and is searching.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Enemy_Minotaur_Enraged, "Enemy.Minotaur.Enraged", "Minotaur is fighting the player at or below half health.");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Music_Value_EnemyDistance, "Music.Value.EnemyDistance", "Distance in cm from the minotaur to the engaged player.");
}
