# AMP_Example — Game Design Document (Adaptive Music)

*Living document. Last updated: 2026-12-21.*
This GDD only covers the **Adaptive Music Plugin**: how the example project uses it, what drives the music, and the songs and rules. Non-music gameplay (enemy AI, combat, animation, art, navigation, controls) is in [`Docs/Gameplay_Reference.md`](Docs/Gameplay_Reference.md), and tasks are in [`CosmicMinotaur_TODO.md`](CosmicMinotaur_TODO.md). Sections marked **TBD** are open design questions.

---

## 1. Overview

| | |
|---|---|
| **Project** | `AMP_Example` (Unreal Engine 5.9), the example project for the Adaptive Music Plugin |
| **Plugin** | `Plugins/AdaptiveMusic` (with Harmonix), installed and enabled |
| **Demo maps** | `Lvl_MusicDemo`, `Lvl_MusicDemo_GAS` and `Lvl_MusicDemo_BpOnly` (`/Game/MusicDemo/Levels`), identical layouts |
| **What it shows** | The same adaptive music driven three ways (C++ push, GAS pull, Blueprint-only push), with an enemy that takes over the music through **music focus** |
| **Docs** | Step plan [`Docs/MusicDemo_Steps.md`](Docs/MusicDemo_Steps.md); user guide [`Docs/MusicDemo_TwoWays.md`](Docs/MusicDemo_TwoWays.md) |

---

## 2. Three ways to wire the music
All three characters drive the **same** songs and rules with the same tags.

| Character | Parent | How music state gets to the plugin |
|---|---|---|
| `BP_MusicCharacter` | C++ `AMusicDemoCharacter` (no GAS) | **Push:** sets tags and values on the `AdaptiveMusicPlayerComponent` on the PlayerController |
| `BP_MusicCharacter_GAS` | C++ `AMusicDemoCharacter_GAS` | **Pull:** keeps state as gameplay tags and attributes on its ability system; the project-side `MusicContextSource_AbilitySystem` pulls them into the music |
| `BP_MusicCharacter_BpOnly` | `Character` (no project C++) | **Push from a Blueprint graph:** the same tags, set and cleared in Blueprint |

- Each character has its own player controller and game mode (`BP_MusicDemoGameMode` / `_GAS` / `_BP`), set as the GameMode override of its map. The Blueprint-only one also has its own HUD.
- On respawn the new pawn starts with clean music state (tested for the Blueprint-only character, whose graph clears its tags on death).

---

## 3. What drives the music

### 3.1 Player tags and values
| Tag / value | Set when | Music effect |
|---|---|---|
| `Player.Weapon.*` | A weapon is **in hand** (not just owned). The mouse wheel cycles Unarmed → picked-up weapons; Unarmed removes the tag | Forward March adds Guitar while any weapon is held |
| `Player.Weapon.Launcher` | The grenade launcher is in hand | Planned: brings in its lead stem (§6) |
| `Player.State.Hurt` | Health ≤ 50% (cleared above 50%, for example by a health pickup) | Muffles all music to 1000 Hz |
| `Player.State.Dead` | The player dies (cleared on respawn) | Muffles to 350 Hz and −12 dB |
| `Player.State.Airborne` | In the air | In the vocabulary, not used by a rule yet |
| `Music.Value.HealthPct` | Every health change | Available to rules |

- Weapon tags are looked up by walking up the weapon's class chain, so the demo's child weapons (`/Game/MusicDemo/Weapons`) use the template weapons' tags.
- Firing doesn't drive the music; only the weapon in hand does.

### 3.2 Enemy music focus (the minotaur)
The minotaur takes over the music with an `AdaptiveMusicFocusComponent` (`MusicFocus`, priority 100) while he's engaged with the player:

| His AI state | Focus tag | Music |
|---|---|---|
| Patrol | (no focus) | Level song |
| Investigate (searching) | `Enemy.Minotaur.Searching` | Alien Crash Landing: Drums |
| Attack (hunting) | `Enemy.Minotaur.Hunting` | Alien Crash Landing: Drums + Guitars |

- He also sends `Music.Value.EnemyDistance`. A rule gives his Guitars +4 dB while he's hunting within 5 m.
- When he gives up, or dies (his controller is destroyed, which releases the focus), the level song resumes where it left off.
- The Fire Spiders share his AI but have **Drive Music Focus** off, so they don't change the music.
- Possible later: the template's NPC spawners as a lower-priority focus source (left out of the demo maps so far, because their fights would muddy the music).

---

## 4. Songs and rules
Songs and stems are project content under `/Game/MusicDemo/Audio`, both from ArchonCrucible.

| Song | Role | Stems | Tempo |
|---|---|---|---|
| **Forward March** (`SONG_ForwardMarch`) | Level song | `FM_Drums`, `FM_BassGuitar`, `FM_Guitar` (`FM_TempoMap`) | 125 BPM, 44 bars |
| **Alien Crash Landing** | Minotaur focus song | `ACL_Drums`, `ACL_Guitars` (`ACL_TempoMap`) | 145 BPM, 16 bars |

- **Forward March:** Drums and Bass always play; Guitar joins with any weapon in hand. A grenade-launcher lead stem is planned.
- **Alien Crash Landing:** Drums while he searches, plus Guitars while he hunts.
- **Director:** `MusicDirector_Demo` resumes the level song after the fight. `BP_MusicDirector` (placed in `LI_MusicDemoArena`) hands it to the music.
- **Rules:** Hurt and Dead muffling apply during both songs; the close-range Guitar boost applies to the minotaur's song.

---

## 5. The demo level and the music
The layout (`LI_MusicDemoArena`, a Level Instance in all three maps) is set up so the music changes happen in a readable order:
- **Weapons:** Pistol at the spawn (south corridor), Rifle in the east corridor, Grenade Launcher in the middle of the arena. Picking them up brings in the weapon stems; the launcher (and its planned lead) means braving the minotaur.
- **Minotaur:** starts in the north of the arena. The arena has only 2 gates (east and west), about 62 m on foot from the spawn, so the level song plays for a while before he takes over. 8 pillars break his line of sight, which causes Hunting ↔ Searching changes.
- **Health pickups** (`BP_HealthPickup`, 150 HP, 20 s respawn) let the player clear `Player.State.Hurt`, so the muffle can be heard coming and going.

---

## 6. Open design questions / not yet built
- **TODO (user): grenade-launcher lead stem.** Record it, then add it to `SONG_ForwardMarch` as a new layer (off by default) with a rule on `Player.Weapon.Launcher`, so the full mix only plays while the launcher is in hand.
- Final tag vocabulary (`Player.State.Airborne` has no rule yet).
- A light GAS-pull Blueprint variant (an ASC component plus loose tags, with a Blueprint context source that's polled or calls `Mark Context Dirty`). Attribute sets and effects would still need C++.
- Whether more of the minotaur's fight should be heard in the music (for example a stinger on his shield charge or when he's below half health). **TBD**.

---

## 7. Change log (music only)
Earlier non-music entries are in [`Docs/Gameplay_Reference.md`](Docs/Gameplay_Reference.md).

- **2026-12-19**
  - AdaptiveMusic plugin (with Harmonix) installed and verified loading.
  - Music demo planned: GAS-pull and push characters, two levels, a shared tag vocabulary (`Docs/MusicDemo_Steps.md`).
  - Step 1 C++: push character, GAS character with attribute set, damage effect and ability-system context source, native tag vocabulary, and the minotaur's music focus hookup (Hunting/Searching focus tags, EnemyDistance value).
  - Step 3 Blueprints in `/Game/MusicDemo/Blueprints`: the two characters, their player controllers and game modes, and the `MusicFocus` component (priority 100) on the minotaur. Tags verified in PIE for both characters and the minotaur focus.
  - Renamed the non-GAS assets and C++ class to drop "Push" (`AMusicDemoCharacter_Push` → `AMusicDemoCharacter`, CoreRedirect added).
  - Music demo levels built around the shared Level Instance `LI_MusicDemoArena`.
  - Stems imported (Forward March, Alien Crash Landing); songs, director config and `BP_MusicDirector` built and working in PIE.
  - Step 7 rules: Hurt and Dead muffling, and the minotaur's close-range Guitar boost. Verified in PIE.
- **2026-12-20**
  - Health pickups, which clear `Player.State.Hurt`. Tested on both maps.
  - Step 8 weapon cycling: music follows the weapon in hand; Unarmed drops Forward March's Guitar. Tested on both maps.
  - Step 9 guide written: `Docs/MusicDemo_TwoWays.md`.
  - Blueprint-only music character `BP_MusicCharacter_BpOnly` and map `Lvl_MusicDemo_BpOnly`: all music tag push and cleanup in the graph. Template change (user-approved): `IShooterWeaponHolder` made Blueprint-implementable so it can use the weapons. Tested in PIE: weapon tags, Hurt, healing, Dead, respawn with tags cleared.
  - Colosseum reduced to 2 arena gates (east and west); the walk from the spawn to the arena is now about 62 m.
- **2026-12-21**
  - GDD trimmed to music-only, at the user's request. Everything else moved to `Docs/Gameplay_Reference.md`.
