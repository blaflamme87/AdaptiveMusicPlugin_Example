# Adaptive Music Demo: Two Ways to Drive the Same Music

This project shows the **AdaptiveMusic** plugin (`Plugins/AdaptiveMusic`) driven two different ways from gameplay:

| | No GAS (push) | GAS (pull) | Blueprint only (push) |
|---|---|---|---|
| Level | `Lvl_MusicDemo` | `Lvl_MusicDemo_GAS` | `Lvl_MusicDemo_BpOnly` |
| Character | `BP_MusicCharacter` → C++ `AMusicDemoCharacter` | `BP_MusicCharacter_GAS` → C++ `AMusicDemoCharacter_GAS` | `BP_MusicCharacter_BpOnly` → engine `Character` |
| Who talks to the music | The character **calls** the music component | A context source **reads** the character's ability system | The character's **graph calls** the music component |

All three levels share one arena (`LI_MusicDemoArena`), one director config and the same two songs. All three characters produce the **same tags and values**, so the music behaves identically. Only the plumbing differs, and that difference is the point of the demo. The Blueprint-only version is the push approach with no project C++ in the character (§3b).

The C++ is in `Source/AMP_Example/Variant_MusicDemo`, and the content is in `/Game/MusicDemo`. The plugin itself is unchanged.

---

## 1. What the music does

**Forward March** (`SONG_ForwardMarch`, driven by the player) is the level song:
- Drums and Bass always play.
- Holding any weapon (`Player.Weapon`) brings in the Guitar.
- Planned: a lead stem that plays only while the grenade launcher is in hand (`Player.Weapon.Launcher`).

**Alien Crash Landing** (`SONG_AlienCrashLanding`, driven by a focus) is the minotaur's song (see §6):
- Drums play while he's engaged with you.
- Guitars come in while he's hunting you, and get 4 dB louder within 5 m.

**Global rules** (in `MusicDirector_Demo`, applied to both songs with `bAlwaysApply`):
- Hurt (≤ 50% health): everything is low-passed to 1000 Hz, as if heard through a wall.
- Dead: low-passed to 350 Hz and 12 dB quieter.

When the focus song ends, Forward March **resumes** where it left off (director `DefaultSongStart = Resume`, snapped to the bar).

## 2. Shared vocabulary

Both characters produce exactly these. The music assets only know about tags and values, never about characters.

| Tag / value | Meaning | Who sets it |
|---|---|---|
| `Player.Weapon.Pistol` / `.Rifle` / `.Launcher` | Weapon **in hand** (not just owned) | Player |
| `Player.State.Airborne` | Jumping or falling | Player |
| `Player.State.Hurt` | Health ≤ 50% and alive | Player |
| `Player.State.Dead` | Dead, waiting to respawn | Player |
| `Music.Value.HealthPct` | Health 0–1 | Player |
| `Enemy.Hunting` / `Enemy.Minotaur.Searching` | Focus state | Enemy (focus) |
| `Music.Value.EnemyDistance` | cm from the enemy to its engaged player | Enemy (focus) |

The C++ tags are in `MusicDemoTags.h/.cpp`. The song tags are in `Config/Tags/MusicDemo.ini`. Weapon tags are a map on each character Blueprint (`WeaponMusicTags`); the lookup walks up the class chain, so child weapon Blueprints inherit their parent's tag.

---

## 3. No GAS: push

```
Gameplay event ──► AMusicDemoCharacter ──► UAdaptiveMusicPlayerComponent (on the PlayerController)
                   AddMusicTag / RemoveMusicTag / SetMusicValue
```

- **Where the music state lives:** in `UAdaptiveMusicPlayerComponent`, on the **PlayerController** (`BP_MusicDemoPlayerController`). The character finds it with `GetController()->FindComponentByClass<>()`.
- **Event flow:**
  - Weapon equipped or put away → `OnWeaponActivated` / `OnWeaponDeactivated` → add or remove the weapon tag.
  - Movement mode changes → Airborne on or off.
  - `TakeDamage` / `Heal` → `PushHealth()`: sets `HealthPct`, then Hurt and Dead.
- **Tag counting:** the player component **counts** adds and removes, so every add needs exactly one matching remove. The character keeps a `PushedTags` container and only pushes a tag if its state actually changes (`SetPushedTag`).
- **Cleanup is your job.** The controller (and its music component) outlives the pawn. When the pawn dies and respawns, anything it pushed would stay on the controller forever. So:
  - `UnPossessed()` calls `ClearAllPushedMusic()` **before** `Super` (afterwards, the controller is gone).
  - `EndPlay()` calls it again, for pawns destroyed while still possessed.
  - It removes every tag in `PushedTags` and clears `HealthPct`.

## 3b. Blueprint only: push from a graph

The same push approach as §3, with all the logic in `BP_MusicCharacter_BpOnly`, whose parent is the engine's `Character` class. It uses the same weapons and pickups as the other two characters.

- **Plays with:**
  - `BP_MusicDemoGameMode_BP` (parent `GameModeBase`);
  - `BP_MusicDemoPlayerController_BP` (parent `PlayerController`): holds the `MusicPlayer` component, adds the input mapping contexts, creates the HUD and respawns the character;
  - `UI_MusicDemoHUD_BP`: a Blueprint copy of the template's ammo and life widget. The template widget's update events can't be called from Blueprints.
- **Music functions in the graph**, one for one with the C++ push character:
  - `SetPushedTag`, `PushHealth`, `FindWeaponTag`, `ClearAllPushedMusic`.
  - `MusicPlayer` is cached in **Event Possessed**, with **Get Component By Class** on the new controller.
- **Event flow:**
  - Weapon equipped or put away → the `ShooterWeaponHolder` interface events `OnWeaponActivated` / `OnWeaponDeactivated` → weapon tag on or off.
  - **On Movement Mode Changed** → Airborne.
  - **Event AnyDamage** and `ReceiveHeal` → health, then `PushHealth`.
- **Weapons:**
  - The character implements `ShooterWeaponHolder` in Blueprint: attach meshes, recoil, ammo HUD, aim trace, add weapon.
  - Its `Weapons` array and `CycleWeapon` give the same mouse-wheel cycling, with Unarmed as a slot.
- **Health pickups:** the character implements `MusicDemoHealable` (`ReceiveHeal`). The pickup heals any actor with that interface.
- **Cleanup:** the same rule as §3. **Event Unpossessed** and **Event End Play** both call `ClearAllPushedMusic`.
- **Death:**
  - Ragdoll and death camera; Dead is pushed.
  - **Set Life Span** destroys the character after `RespawnTime` (5 s).
  - The controller's `HandlePawnDestroyed` spawns a new one at a random PlayerStart.

## 4. GAS: pull

```
Gameplay event ──► AMusicDemoCharacter_GAS ──► its AbilitySystemComponent (loose tags, Health attribute)
                                                         ▲
UAdaptiveMusicSubsystem ── asks ──► UMusicContextSource_AbilitySystem ── reads ──┘
```

- **Where the music state lives:** on the character's own **AbilitySystemComponent** (on the pawn):
  - loose gameplay tags for weapon, Airborne, Hurt and Dead;
  - `UMusicDemoAttributeSet` for `Health` / `MaxHealth`.
  The character never calls the music system.
- **Event flow:**
  - Same gameplay events as the push character, but they set ASC loose tags (`SetMusicTag`, count 1 or 0).
  - Damage and healing go through a gameplay effect (`MusicDemoGE_Damage`, SetByCaller `Data.Damage`). `OnHealthChanged` sets Hurt and Dead.
- **The context source** (`MusicContextSource_AbilitySystem`) is generic: it knows nothing about this project's characters.
  - `GatherPlayerContext`: finds the ASC (on the pawn, otherwise the PlayerState) and adds its owned tags. An optional `TagFilter` limits which tags reach the music.
  - It binds the ASC's generic tag-changed event and calls `MarkContextDirty()`, so a tag change reaches the music on the next tick.
  - `GatherPlayerValues` (every tick): turns attributes into values. The `Values` list defaults to `HealthPct = Health / MaxHealth`.
  - It rebinds on every gather, so it follows the player to each new pawn after a respawn.
- **Cleanup is free.** The ASC lives on the pawn, so its tags die with it, and the next pawn's ASC starts clean. Nothing to remove on death.

## 5. Side by side

| | Push (no GAS) | Pull (GAS) |
|---|---|---|
| State lives on | PlayerController's music component | Pawn's ASC |
| Character knows about music? | Yes | No |
| Tag change reaches music | Immediately (direct call) | Next tick (context marked dirty) |
| Values (health) | Pushed when they change | Read every tick |
| Death / respawn cleanup | Must remove everything it pushed | None: the ASC dies with the pawn |
| Typical fit | Small projects, no GAS (`Lvl_MusicDemo_BpOnly` shows it with no C++) | Projects already on GAS (Lyra-style) |

### Adding a new music tag
1. Define the tag (C++ `UE_DEFINE_GAMEPLAY_TAG` or `Config/Tags/MusicDemo.ini`).
2. Make it **happen**:
   - **Push:** call `SetPushedTag(Tag, true/false)` where the state changes, in C++ or in the Blueprint character's graph. Make sure every on has an off, or it stays on.
   - **GAS:** add or remove it on the ASC (loose tag, or granted by an effect or ability). The context source picks it up with no extra code, unless `TagFilter` excludes it.
3. Use it in a song or director **rule** (Player side), e.g. a layer on or off, or a gain or cutoff change.

### Registering a context source
Two ways, both on `UAdaptiveMusicSubsystem`:
- **At runtime** (this demo): `AMusicDemoCharacter_GAS` creates the source in `NotifyControllerChanged` when it's locally player-controlled, calls `RegisterContextSource`, and calls `UnregisterContextSource` when unpossessed. The class is set on the Blueprint (`MusicContextSourceClass`).
- **Project-wide:** list the class under **Project Settings > Plugins > Adaptive Music > Context Sources**. It's always active, and no character code is needed.

The music is per local player: only the pawn a local player is driving feeds the music.

---

## 6. Music focus: an enemy takes over the music

A **focus** is anything that can take over the music for the players it's engaged with: here, the minotaur. The same setup works for any boss or set-piece.

**Setup:**
- Add `UAdaptiveMusicFocusComponent` to the enemy (on `BP_CosmicMinotaur` it's called `MusicFocus`).
- Set its `Song` to a song whose **Driver** is `Focus` (`SONG_AlienCrashLanding`), and a `Priority` (the highest-priority engaged focus wins).

**Driving it** (server side; here from the AI controller, `AMinotaurAIController::UpdateMusicFocus`):

| AI does | Focus calls | Music result |
|---|---|---|
| Spots the player | `SetEngaged(PlayerState, true)`, `AddFocusTag(Hunting)` | Focus song takes over, Guitars in |
| Every 0.25 s while engaged | `SetValue(EnemyDistance, cm)` | Close rule: Guitars +4 dB under 5 m |
| Loses sight, searches | stays engaged, `Searching` on, `Hunting` off | Guitars out, Drums keep going |
| Gives up (back to patrol) | `SetEngaged(PlayerState, false)`, both tags off | Level song resumes where it left off |
| Dies | the controller is unpossessed → disengaged | Level song resumes |

**Notes:**
- In a focus-driven song, **Focus-side** rules read the focus's tags and values. Player-side rules are ignored unless marked `bAlwaysApply`. That's how Hurt and Dead still muffle the minotaur's song.
- Focus state replicates, so in multiplayer each client hears the focus engaged with *its own* player.
- Engagement is per player: a focus can be engaged with one player and not another.
- `bDriveMusicFocus` on the AI controller turns this off per enemy. The Fire Spiders reuse the minotaur's AI with it **off**, so they don't change the music.

---

## 7. Try it

- **Play** `Lvl_MusicDemo` (push), `Lvl_MusicDemo_GAS` (pull) or `Lvl_MusicDemo_BpOnly` (push, Blueprint only). They should sound the same.
- **Weapons:** the mouse wheel cycles Unarmed → each picked-up weapon. Unarmed drops the Guitar.
- **Health:** take hits for Hurt; green pickups heal 150 HP and lift it.
- **Console commands:**
  - `AdaptiveMusic.Dump`: prints the current song, focus, player tags and values, and each layer's state and active rules to the log.
  - `AdaptiveMusic.SetFocusValue <Tag> <Float>`: overrides a focus value locally, for testing rules.
- More detail: the plugin's `README.md`, the build log in `Docs/MusicDemo_Steps.md`, and §2–§4 of `GameDesignDoc.md`.
