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
| **What it shows** | The player's state reaching the music two ways, **push** (from C++ or from a Blueprint graph) and **GAS pull**, plus **Adaptive Music components** on actors that request songs or add layers |
| **Docs** | Step plan [`Docs/MusicDemo_Steps.md`](Docs/MusicDemo_Steps.md); user guide [`Docs/MusicDemo_TwoWays.md`](Docs/MusicDemo_TwoWays.md) |

---

## 2. Two ways to wire the player's music: push and pull
There are two ways: **push** (your code adds and removes tags on an Adaptive Music component) and **pull** (the plugin reads the player's ability system every tick). The Blueprint-only character is the push way, done in Blueprint instead of C++. All three characters drive the **same** songs and rules with the same tags.

- **Decision (2026-12-21):** keep both push and pull for now; trim later if it simplifies the project and plugin. **Prefer GAS wherever possible**: it keeps the wiring simplest.

| Character | Parent | How music state gets to the plugin |
|---|---|---|
| `BP_MusicCharacter` | C++ `AMusicDemoCharacter` (no GAS) | **Push:** adds and removes tags on the `AdaptiveMusic` component on its PlayerController |
| `BP_MusicCharacter_GAS` | C++ `AMusicDemoCharacter_GAS` | **Pull:** keeps state as gameplay tags and attributes on its ability system; the music reads them directly (no music code) |
| `BP_MusicCharacter_BpOnly` | `Character` (no project C++) | **Push from a Blueprint graph:** the same tags, set and cleared in Blueprint |

- Each character has its own player controller and game mode (`BP_MusicDemoGameMode` / `_GAS` / `_BpOnly`), set as the GameMode override of its map. The Blueprint-only one also has its own HUD.
- On respawn the new pawn starts with clean music state (tested for the Blueprint-only character, whose graph clears its tags on death).

---

## 3. What drives the music
Everything goes through **Adaptive Music components** (plugin redesign, see [`Docs/AdaptiveMusic_Redesign.md`](Docs/AdaptiveMusic_Redesign.md)). Each has a list of **entries** ("when → ask"); every entry that applies adds its request. A song's priority comes from its Music State (Explore 0, Puzzle 50, Combat 75, Boss 100). Songs are purely musical: no rules live in them.
- **Who hears it:** a component on something the player owns (their controller, pawn, a held weapon) plays for that player. An enemy's component plays for the player it targets: the minotaur's and spiders' AI controller makes the player it fights the target (`AddMusicTarget`) and removes them when it gives up or dies. In multiplayer each player hears only the enemies after them.
- **The level** (`LM_MusicDemo`, mapped to the three demo levels in Project Settings > Adaptive Music > Level Music): Gnawing Truth (Explore).
- **The player** (`AdaptiveMusic` component on each of the three player controllers):

| Entry | When | Asks for |
|---|---|---|
| Armed | Owner has `Player.Weapon` (any weapon in hand) | Guitar layer |
| Launcher | Owner has `Player.Weapon.Launcher` | Solo layer (only Sawing Truth has one) |
| Crouched | Owner has `Player.State.Crouching` | Guitar plays its palm-muted take (`Music.Variant.PalmMuted`; only Gnawing Truth has one) |
| Hurt | Owner has `Player.State.Hurt` | Muffle to 1000 Hz |
| Dead | Owner has `Player.State.Dead` | Muffle to 400 Hz (immediately) |

- **Fire Spiders:** an ability system component and an `AdaptiveMusic` component with one entry, Hunting (`Enemy.Hunting` or `Enemy.Minotaur.Searching`, set by their AI controller) → **Lead** layer (Solo Guitar). It stays on while any spider is after the player. Only Gnawing Truth has a Lead layer, so spiders never bring in Sawing Truth's solo.

### 3.1 Player tags and values
| Tag | Set when | Music effect |
|---|---|---|
| `Player.Weapon.*` | A weapon is **in hand** (not just owned). The mouse wheel cycles Unarmed → picked-up weapons; Unarmed removes the tag | Gnawing Truth adds Heavy Guitars while any weapon is held |
| `Player.Weapon.Launcher` | The grenade launcher is in hand | Sawing Truth (minotaur) adds its Solo Guitars |
| `Player.State.Hurt` | Health ≤ 50% (cleared above 50%, for example by a health pickup) | Muffles all music to 1000 Hz |
| `Player.State.Dead` | The player dies (cleared on respawn) | Muffles to 400 Hz |
| `Player.State.Airborne` | In the air | In the vocabulary, not used by a rule yet |
| `Player.State.Crouching` | Crouched (C or Left Ctrl, held) | Gnawing Truth's Heavy Guitars switch to the palm-muted take while a weapon is out |

- Weapon tags are looked up by walking up the weapon's class chain, so the demo's child weapons (`/Game/MusicDemo/Weapons`) use the template weapons' tags.
- Firing doesn't drive the music; only the weapon in hand does.
- Health is also readable directly: an entry's **Attribute Checks** can compare a GAS attribute (e.g. Health < 0.3 of MaxHealth). Not used by the demo yet.

### 3.2 The minotaur (Adaptive Music component driven by GAS tags)
The minotaur's AI controller knows nothing about songs. While he fights the player, it puts **state tags** on his ability system component and makes that player the target of his `Music` component. The component's entries turn the tags into music: **Fighting** (`Enemy.Hunting` or `Enemy.Minotaur.Searching`) → Sawing Truth as `Music.State.Boss`; **Hunting** (`Enemy.Hunting`, held 2 s after the tag drops) → Guitar layer; **Enraged** (`Enemy.Minotaur.Enraged`) → Guitar layer, +3 dB.

| His AI state | State tags on his ability system | Entries that apply | Music |
|---|---|---|---|
| Patrol | (none) | (none) | Level song |
| Investigate (searching for the player) | `Enemy.Minotaur.Searching` | Fighting | Sawing Truth: Drums + Bass |
| Attack (hunting) | `Enemy.Hunting` | Fighting, Hunting | Sawing Truth: Drums + Bass + Heavy Guitars |
| Fighting at ≤ 50% health | + `Enemy.Minotaur.Enraged` | + Enraged | Drums + Bass + Heavy Guitars, +3 dB (stand-in for a more intense take) |
| (any of the above) with the grenade launcher in hand | | (player's Launcher) | + Solo Guitars |

- Entries add up (no "first match wins"); use an entry's Blocked By Tags for "this but not that".
- When he gives up, or dies (the tags clear on unpossess), the level song comes back in at the start of the section it was in (Gnawing Truth is one section, so from the top).
- The Fire Spiders' AI controller is a child of his (so they get the same state tags and targeting), but their Adaptive Music component only adds the Lead layer.
- Possible later: the template's NPC spawners as a lower-priority music source (left out of the demo maps so far, because their fights would muddy the music).

---

## 4. Songs and rules
Songs and stems are project content under `/Game/MusicDemo/Audio` (source files in `Music_Stems/`).

| Song | Role | Stems (layer) | Tempo |
|---|---|---|---|
| **Gnawing Truth** (`SONG_GnawingTruth`) | Level / explore song | `GT_Drums` (Drums), `GT_BassGuitar` (Bass), `GT_HeavyGuitars` (Guitar), `GT_MutedHeavyGuitars` (Guitar, PalmMuted variant), `GT_SoloGuitar` (Lead) (`GT_TempoMap`) | 94 BPM, 4/4, 24 bars |
| **Sawing Truth** (`SONG_SawingTruth`) | Minotaur song (Boss) | `ST_Drums` (Drums), `ST_BassGuitar` (Bass), `ST_HeavyGuitars` (Guitar), `ST_SoloGuitars` (Solo) (`ST_TempoMap`). Stingers: start `ST_Stinger` (1 bar lead-in), finish `ST_OutroStinger` (`ST_OutroStingerTempoMap`) | 94 BPM, 4/4, 12 bars |

- **Gnawing Truth:** Drums and Bass always (unarmed); Heavy Guitars join with any weapon in hand (player's Armed entry); the Solo Guitar plays while any Fire Spider is after the player (spider Adaptive Music components). After the minotaur it comes back in at the start of its section (one section, so from the top).
- **Sawing Truth:** starts from the top each fight. Drums and Bass while he searches; Heavy Guitars while he hunts or is enraged (his entries) or while the player holds any weapon (the player's Armed entry); Solo Guitars **only** while the player holds the grenade launcher (the player's Launcher entry on its own `Music.Layer.Solo` layer, so spiders can't trigger it).
- When the minotaur gives up or dies, Sawing Truth's outro stinger plays and Gnawing Truth waits for it (about 4.5 s), then resumes.
- The level song comes from the level's music asset (`LM_MusicDemo`) and comes back in at the start of its section after the fight. Hurt and Dead muffling apply during both songs.

---

## 5. The demo level and the music
The layout (`LI_MusicDemoArena`, a Level Instance in all three maps) is set up so the music changes happen in a readable order:
- **Weapons:** Pistol at the spawn (south corridor), Rifle in the east corridor, Grenade Launcher in the middle of the arena. Picking them up brings in the weapon stems; the launcher (and its planned lead) means braving the minotaur.
- **Minotaur:** starts in the north of the arena. The arena has only 2 gates (east and west), about 62 m on foot from the spawn, so the level song plays for a while before he takes over. 8 pillars break his line of sight, which causes Hunting ↔ Searching changes.
- **Health pickups** (`BP_HealthPickup`, 150 HP, 20 s respawn) let the player clear `Player.State.Hurt`, so the muffle can be heard coming and going.

---

## 6. Open design questions / not yet built
- Final tag vocabulary (`Player.State.Airborne` has no rule yet).
- A light GAS-pull Blueprint variant (an ASC component plus loose tags; the music already reads any ability system on the player). Attribute sets and effects would still need C++.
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
  - `Enemy.Minotaur.Hunting` renamed to **`Enemy.Hunting`** (the fire spiders use it too). The spider and minotaur Blueprints were re-saved with the new tag.
  - **One Music component for everything** (redesign Phases 7–8): the director, director config, focus component, player music component, context sources, song layer rules and music values are gone. Music components hold additive entries (When: Always / Owner Has Tags / Manual, plus blocked tags, GAS attribute checks and levels; ask for a song, layers, an effect). The player's controller now carries the level song, weapon layers and Hurt/Dead muffles; enemies target the player they fight. Dead muffle is now 400 Hz (was 350 Hz −12 dB). Tested in PIE on all three maps: level song, pistol Guitar, spider Lead, minotaur Sawing Truth with stinger, launcher Solo, unarmed, Hurt 1000 Hz, Dead 400 Hz, respawn, minotaur death resuming Gnawing Truth at bar 7.
  - **Music Overview** editor tab (Tools > Music Overview): every Music component in one table, one row per entry (when, song, priority, layers, effect), with a details panel to edit. Global view = Blueprints; Level view = the open level, live during Play (which entries are on, whose song wins, who each plays for), with Apply to Blueprint to keep changes made while playing.
  - Docs updated for the new model: the plugin README (quick start first) and `Docs/MusicDemo_TwoWays.md` (now three ways, plus enemy targets).
  - Entries can now also do what the old song rules did (redesign Phase 11): **Hold For** (keep applying N seconds after the condition drops), **Layers Off**, **Variants** (switch a layer to another take), **Go To Section**.
  - **Crouching** (hold C or Left Ctrl, all three characters) sets `Player.State.Crouching`; the player's new Crouched entry switches Gnawing Truth's Heavy Guitars to the new palm-muted take (`GT_MutedHeavyGuitars`). The minotaur's Hunting entry holds for 2 s, so losing sight of the player for a moment no longer flickers the guitars. Sawing Truth got a finish stinger (`ST_OutroStinger`). Tested in PIE: crouch / stand switch the take, the hold let go 1.9 s after the tag, the outro played and Gnawing Truth resumed at bar 14 after it, and a Go To Section jump landed on the next bar.
  - Fix: after the boss fight, Gnawing Truth could resume in its last bar (bar 24 of 24), play ~2.5 s and loop back to bar 1, which sounded like the explore music restarting right after it came back. A resume that lands in the last 2 bars of a looping section now starts the section from its first bar. Tested in PIE: the fight started at bar 23, and after the outro Gnawing Truth came in from the top.
  - Resuming now goes back to the **start of the section** the song was last in by default (start of the song if it has no sections), instead of the bar it stopped on. Gnawing Truth is set to this; it is one section, so after the minotaur it comes back in from the top. Built and re-tested in PIE after the full build: fight from bar 11, Gnawing Truth came back from the top after the outro.
- **2026-12-23**
  - **Level music** now lives in a data asset, `LM_MusicDemo` (*Adaptive Music Level Settings*: Gnawing Truth, Explore), mapped to the three demo levels in Project Settings > Adaptive Music > Level Music. The player controllers no longer have a Level music entry. A game state can override it with the *Adaptive Music Level Settings Provider* interface. Tested in PIE on all three levels, plus a minotaur fight on the GAS level.
  - The music component shows as **Adaptive Music** in Add Component, and every instance is named `AdaptiveMusic` (was `MusicPlayer` on the controllers, `Music` on the enemies).
  - Cleanup: Forward March and Alien Crash Landing (the old songs from ArchonCrucible) are deleted, and so is the empty `BP_MusicDirector` (it was placed in `LI_MusicDemoArena`). The stale `MusicFocus` data on the minotaur in `Lvl_FirstPerson` and on `BP_FireSpiderAIController` is gone.
  - **Song Tag** on a song is optional now (no validation error without it).
  - Saving a song regenerates its music MetaSound when its stems or tempo map changed (Project Settings > Adaptive Music > Regenerate MetaSound On Save).
  - The plugin ships fewer example tags. The demo's own `Music.Variant.PalmMuted` moved to the project's `Config/Tags/MusicDemo.ini`.
  - **Music Overview:** the Music States are an inline table at the top (State | Priority, add / remove); clicking a row opens that entry in the details panel; a new **Transition** column shows how each entry's song switches in and whether that comes from the entry or the song; the Level header shows the level music's transition too.
  - **Music Overview bookmarks:** a star on each row and a **Bookmarked only** toggle, to see just the actors / Blueprints you're working with. Bookmarking a Blueprint also shows its spawned actors while playing.
