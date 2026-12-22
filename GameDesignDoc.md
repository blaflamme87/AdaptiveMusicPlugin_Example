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
| **What it shows** | The player's state reaching the music two ways, **push** (from C++ or from a Blueprint graph) and **GAS pull**, plus **Music components** on actors that request songs or add layers |
| **Docs** | Step plan [`Docs/MusicDemo_Steps.md`](Docs/MusicDemo_Steps.md); user guide [`Docs/MusicDemo_TwoWays.md`](Docs/MusicDemo_TwoWays.md) |

---

## 2. Two ways to wire the player's music: push and pull
There are two ways: **push** (your code sets tags and values) and **pull** (the plugin reads them from GAS). The Blueprint-only character is the push way, done in Blueprint instead of C++. All three characters drive the **same** songs and rules with the same tags.

- **Decision (2026-12-21):** keep both push and pull for now; trim later if it simplifies the project and plugin. **Prefer GAS wherever possible**: it keeps the wiring simplest.

| Character | Parent | How music state gets to the plugin |
|---|---|---|
| `BP_MusicCharacter` | C++ `AMusicDemoCharacter` (no GAS) | **Push:** sets tags and values on the `AdaptiveMusicPlayerComponent` on the PlayerController |
| `BP_MusicCharacter_GAS` | C++ `AMusicDemoCharacter_GAS` | **Pull:** keeps state as gameplay tags and attributes on its ability system; the project-side `MusicContextSource_AbilitySystem` pulls them into the music |
| `BP_MusicCharacter_BpOnly` | `Character` (no project C++) | **Push from a Blueprint graph:** the same tags, set and cleared in Blueprint |

- Each character has its own player controller and game mode (`BP_MusicDemoGameMode` / `_GAS` / `_BP`), set as the GameMode override of its map. The Blueprint-only one also has its own HUD.
- On respawn the new pawn starts with clean music state (tested for the Blueprint-only character, whose graph clears its tags on death).

---

## 3. What drives the music
**Music components** (plugin redesign, see [`Docs/AdaptiveMusic_Redesign.md`](Docs/AdaptiveMusic_Redesign.md)): any actor can have one. While active it asks for a song (priority from its Music State: Explore 0, Puzzle 50, Combat 75, Boss 100) or turns on layers of the playing song.
- **Level song:** `BP_MusicDirector`'s `LevelMusic` component asks for Gnawing Truth as Explore, always.
- **Fire Spiders:** each has an ability system component and a `Music` component (While Owner Has Tags: `Enemy.Hunting` / `Enemy.Minotaur.Searching`, which their shared AI controller sets) that turns on the **Lead** layer (Solo Guitar) while the spider is fighting or searching for the player. It stays on while any spider is, and goes off when the last one gives up or dies. Only Gnawing Truth has a Lead layer, so spiders never bring in Sawing Truth's solo.
- The tags and rules below still work alongside the components.


### 3.1 Player tags and values
| Tag / value | Set when | Music effect |
|---|---|---|
| `Player.Weapon.*` | A weapon is **in hand** (not just owned). The mouse wheel cycles Unarmed → picked-up weapons; Unarmed removes the tag | Gnawing Truth adds Heavy Guitars while any weapon is held |
| `Player.Weapon.Launcher` | The grenade launcher is in hand | Sawing Truth (minotaur) adds its Solo Guitars |
| `Player.State.Hurt` | Health ≤ 50% (cleared above 50%, for example by a health pickup) | Muffles all music to 1000 Hz |
| `Player.State.Dead` | The player dies (cleared on respawn) | Muffles to 350 Hz and −12 dB |
| `Player.State.Airborne` | In the air | In the vocabulary, not used by a rule yet |
| `Music.Value.HealthPct` | Every health change | Available to rules |

- Weapon tags are looked up by walking up the weapon's class chain, so the demo's child weapons (`/Game/MusicDemo/Weapons`) use the template weapons' tags.
- Firing doesn't drive the music; only the weapon in hand does.

### 3.2 The minotaur (Music component driven by GAS tags)
The minotaur's AI controller has no music code. While he fights the player, it puts **state tags** on his ability system component. His `Music` component turns those tags into music: Song = Sawing Truth, State = `Music.State.Boss`, Activation = **While Owner Has Tags** (Hunting or Searching).

| His AI state | State tags on his ability system | Music mode | Music |
|---|---|---|---|
| Patrol | (none) | (inactive) | Level song |
| Investigate (searching for the player) | `Enemy.Minotaur.Searching` | Searching | Sawing Truth: Drums + Bass |
| Attack (hunting) | `Enemy.Hunting` | Hunting | Sawing Truth: Drums + Bass + Heavy Guitars |
| Fighting at ≤ 50% health | + `Enemy.Minotaur.Enraged` | Enraged | Drums + Bass + Heavy Guitars, +3 dB (stand-in for a more intense take) |
| (any of the above) with the grenade launcher in hand | | | + Solo Guitars (song rule on `Player.Weapon.Launcher`) |

- Each mode is picked by its own **Owner Tags**; the first matching mode in the list wins, so Enraged is listed first.
- When he gives up, or dies (the tags clear on unpossess), the level song resumes where it left off.
- The Fire Spiders share his AI controller (so they get the same `Enemy.Minotaur.*` state tags) but their Music component only adds the Lead layer.
- The old music focus and its close-range Guitar boost (`Music.Value.EnemyDistance`) are no longer used by the minotaur.
- Possible later: the template's NPC spawners as a lower-priority music source (left out of the demo maps so far, because their fights would muddy the music).

---

## 4. Songs and rules
Songs and stems are project content under `/Game/MusicDemo/Audio` (source files in `Music_Stems/`).

| Song | Role | Stems (layer) | Tempo |
|---|---|---|---|
| **Gnawing Truth** (`SONG_GnawingTruth`) | Level / explore song | `GT_Drums` (Drums), `GT_BassGuitar` (Bass), `GT_HeavyGuitars` (Guitar), `GT_SoloGuitar` (Lead) (`GT_TempoMap`) | 94 BPM, 4/4, 24 bars |
| **Sawing Truth** (`SONG_SawingTruth`) | Minotaur song (Boss) | `ST_Drums` (Drums), `ST_BassGuitar` (Bass), `ST_HeavyGuitars` (Guitar), `ST_SoloGuitars` (Solo) (`ST_TempoMap`) | 94 BPM, 4/4, 12 bars |

- **Gnawing Truth:** Drums and Bass always (unarmed); Heavy Guitars join with any weapon in hand (song rule); the Solo Guitar plays while any Fire Spider is after the player (spider Music components). Resumes where it left off after the minotaur.
- **Sawing Truth:** starts from the top each fight. Drums and Bass while he searches; Heavy Guitars while he hunts or is enraged (his Music component's modes); Solo Guitars **only** while the player holds the grenade launcher (song rule on its own `Music.Layer.Solo` layer, so spiders can't trigger it).
- Forward March and Alien Crash Landing (from ArchonCrucible) are still in the project but no longer used by the demo.
- **Director:** `BP_MusicDirector` (placed in `LI_MusicDemoArena`) asks for the level song with its `LevelMusic` component and hands `MusicDirector_Demo` (the Hurt and Dead rules) to the music. The level song resumes where it left off after the fight.
- **Rules:** Hurt and Dead muffling apply during both songs.

---

## 5. The demo level and the music
The layout (`LI_MusicDemoArena`, a Level Instance in all three maps) is set up so the music changes happen in a readable order:
- **Weapons:** Pistol at the spawn (south corridor), Rifle in the east corridor, Grenade Launcher in the middle of the arena. Picking them up brings in the weapon stems; the launcher (and its planned lead) means braving the minotaur.
- **Minotaur:** starts in the north of the arena. The arena has only 2 gates (east and west), about 62 m on foot from the spawn, so the level song plays for a while before he takes over. 8 pillars break his line of sight, which causes Hunting ↔ Searching changes.
- **Health pickups** (`BP_HealthPickup`, 150 HP, 20 s respawn) let the player clear `Player.State.Hurt`, so the muffle can be heard coming and going.

---

## 6. Open design questions / not yet built
- Final tag vocabulary (`Player.State.Airborne` has no rule yet).
- A light GAS-pull Blueprint variant (an ASC component plus loose tags, with a Blueprint context source that's polled or calls `Mark Context Dirty`). Attribute sets and effects would still need C++.
- Whether more of the minotaur's fight should be heard in the music (for example a stinger on his shield charge). His below-half-health Enraged mode exists; it needs a real intense take instead of +3 dB. **TBD**.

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
  - Adaptive Music redesign, Phases 1 and 2 (`Docs/AdaptiveMusic_Redesign.md`): the music manager now lives on the game instance, so music carries on through level changes. New Music component and Music States priorities. The level song now comes from a Music component, and Fire Spiders add a Lead layer (stand-in stem) to Forward March while they fight the player. Forward March resumes where it left off after the minotaur. Tested in PIE.
  - Decision: keep both push (C++ or Blueprint) and GAS pull for the player's music; GAS is preferred wherever possible. The Blueprint-only character counts as push, not a third way.
  - Adaptive Music redesign, Phase 3: Music component **modes** and **effects**, plus GAS-tag-driven activation and modes (While Owner Has Tags, mode Owner Tags). The minotaur now has an ability system component and a Music component; his AI only sets `Enemy.Minotaur.Hunting/Searching/Enraged` tags. Alien Crash Landing's focus rules were removed. Tested in PIE: Hunting (Guitar on), Searching, Enraged at 390 HP (+3 dB), death (Forward March resumed). Music States priorities fixed in `DefaultGame.ini` (the map had been written in an array format and loaded empty); verified after a restart (Boss 100 over Explore 0).
  - New songs from `Music_Stems/`: **Gnawing Truth** (level song) and **Sawing Truth** (minotaur). Gnawing Truth: Drums + Bass unarmed, Heavy Guitars with a weapon, Solo while spiders hunt the player. Sawing Truth: Heavy Guitars while he hunts, Solo with the grenade launcher. Fire Spiders now use GAS tags too (ability system component + While Owner Has Tags). Tested in PIE.
- **2026-12-22**
  - Stingers (redesign Phase 4): songs have optional Start and Finish stingers. A finish stinger only plays when the music drops to a lower-priority song or silence. Sawing Truth now opens with a one-bar lead-in stinger (`ST_Stinger`); the song comes in on the downbeat after it.
  - Music HUD (top-right): a short feed of what the music just did and why, e.g. "GT_HeavyGuitars added because Player.Weapon.Pistol (rule …)". Newest on top, up to 5 lines, each gone after 5 s. On in the demo (`bShowMusicHUD`); console `AdaptiveMusic.HUD 0/1`.
  - `Enemy.Minotaur.Hunting` renamed to **`Enemy.Hunting`** (the fire spiders use it too). A tag redirect in `Config/DefaultGameplayTags.ini` updates assets saved with the old name.
