# Adaptive Music Demo: Three Ways to Drive the Same Music

This project shows the **AdaptiveMusic** plugin (`Plugins/AdaptiveMusic`, see its `README.md`) driven from gameplay
in three ways. All three produce the **same tags**, so the music is identical. Only the plumbing differs.

| | GAS (pull) | No GAS, C++ (push) | Blueprint only (push) |
|---|---|---|---|
| Level | `Lvl_MusicDemo_GAS` | `Lvl_MusicDemo` | `Lvl_MusicDemo_BpOnly` |
| Character | `BP_MusicCharacter_GAS` → C++ `AMusicDemoCharacter_GAS` | `BP_MusicCharacter` → C++ `AMusicDemoCharacter` | `BP_MusicCharacter_BpOnly` → engine `Character` |
| How the music learns the state | It **reads** the character's ability system | The character **calls** Add / Remove Music Tag | The character's **graph calls** Add / Remove Music Tag |
| Player controller | `BP_MusicDemoPlayerController_GAS` | `BP_MusicDemoPlayerController` | `BP_MusicDemoPlayerController_BP` |

All three levels share one arena (`LI_MusicDemoArena`) and the same two songs. The C++ is in
`Source/AMP_Example/Variant_MusicDemo`, the content in `/Game/MusicDemo`. **Prefer GAS** where you can: it needs no
music code at all.

---

## 1. What the music does

Every piece of music logic is an **entry** on an **Adaptive Music component**. Open **Tools > Music Overview** to see them
all in one table (and live while playing).

**The level** (`LM_MusicDemo`, an Adaptive Music Level Settings asset): **Gnawing Truth** (`SONG_GnawingTruth`), Music
State Explore (priority 0). Project Settings > Adaptive Music > Level Music maps all three demo levels to it.

**The player** (Adaptive Music component `AdaptiveMusic` on each of the three player controllers):

| Entry | When | Asks for |
|---|---|---|
| Armed | Owner has `Player.Weapon` (any weapon in hand) | Guitar layer |
| Launcher | Owner has `Player.Weapon.Launcher` | Solo layer (only Sawing Truth has one) |
| Crouched | Owner has `Player.State.Crouching` | Variants: Guitar → `PalmMuted` (Gnawing Truth's `GT_MutedHeavyGuitars`) |
| Hurt | Owner has `Player.State.Hurt` | Muffle to 1000 Hz |
| Dead | Owner has `Player.State.Dead` | Muffle to 400 Hz, immediately |

**The minotaur** (`BP_CosmicMinotaur`, Adaptive Music component `AdaptiveMusic`):

| Entry | When | Asks for |
|---|---|---|
| Fighting | Owner has `Enemy.Hunting` or `Enemy.Minotaur.Searching` | **Sawing Truth** (`SONG_SawingTruth`), Music State Boss (priority 100) |
| Hunting | Owner has `Enemy.Hunting`, **Hold For 2 s** | Guitar layer |
| Enraged | Owner has `Enemy.Minotaur.Enraged` | Guitar layer, +3 dB |

Hunting's Hold For keeps the guitars in for 2 s after he loses sight of you behind a pillar, so a glimpse doesn't
flicker them out and back in.

**Fire Spiders** (`BP_FireSpider`, Adaptive Music component `AdaptiveMusic`): Hunting (`Enemy.Hunting` or `Enemy.Minotaur.Searching`)
→ Lead layer. Only Gnawing Truth has a Lead layer.

What you hear:
- Gnawing Truth: Drums and Bass unarmed; Heavy Guitars with a weapon in hand, **palm-muted while you crouch**; Solo
  Guitar while any spider is after you.
- When the minotaur is after you, Sawing Truth takes over (Boss 100 beats Explore 0) after its one-bar lead-in
  stinger. Heavy Guitars while he hunts; Solo Guitars only with the grenade launcher in hand.
- When he gives up or dies, Sawing Truth's **outro stinger** (`ST_OutroStinger`) plays, then Gnawing Truth
  **comes back in** at the start of its section (it is one section, so from the top).
- Hurt and Dead muffle whatever is playing.

## 2. Shared vocabulary

| Tag | Meaning | Set by |
|---|---|---|
| `Player.Weapon.Pistol` / `.Rifle` / `.Launcher` | Weapon **in hand** (not just owned) | Player character |
| `Player.State.Hurt` | Health ≤ 50% and alive | Player character |
| `Player.State.Dead` | Dead, waiting to respawn | Player character |
| `Player.State.Airborne` | Jumping or falling (no entry uses it yet) | Player character |
| `Player.State.Crouching` | Crouched (C or Left Ctrl toggles) | Player character (`OnStartCrouch` / `OnEndCrouch`) |
| `Enemy.Hunting` / `Enemy.Minotaur.Searching` / `Enemy.Minotaur.Enraged` | Enemy state | Enemy AI controller |

The C++ tags are in `MusicDemoTags.h/.cpp`; song layer tags in `Config/Tags/MusicDemo.ini` and the plugin's tag list.
Weapon tags are a map on each character Blueprint (`WeaponMusicTags`); the lookup walks up the class chain, so child
weapon Blueprints inherit their parent's tag.

---

## 3. GAS: pull

```
Gameplay event ──► AMusicDemoCharacter_GAS ──► its AbilitySystemComponent (loose tags, Health attribute)
                                                         ▲
Player controller's Adaptive Music component ── reads every 0.1 s ┘   (controller → its pawn → the pawn's ability system)
```

- The character never talks to the music. It sets **loose tags** on its own ability system (`SetMusicTag`, count 1
  or 0) when the weapon in hand changes, when it jumps or lands, and when health changes (Hurt, Dead). Health lives
  in `UMusicDemoAttributeSet`; damage and healing go through a gameplay effect.
- The player controller's Adaptive Music component reads its pawn's tags by itself, so the entries above just work.
- **Cleanup is free:** the ability system lives on the pawn, so its tags die with it, and the next pawn starts clean.
- Entries could also read the **attributes** directly (Attribute Checks, e.g. `Health < 0.3` of `MaxHealth`).

## 4. No GAS, C++: push

```
Gameplay event ──► AMusicDemoCharacter ──► Adaptive Music component on its PlayerController
                   AddMusicTag / RemoveMusicTag
```

- The character finds the component with `GetController()->FindComponentByClass<UAdaptiveMusicComponent>()`.
- Same events as the GAS character, but it calls **Add Music Tag** / **Remove Music Tag**.
- **Tags are counted**, so every add needs exactly one remove. The character keeps a `PushedTags` container and only
  pushes a tag when its state actually changes (`SetPushedTag`).
- **Cleanup is your job.** The controller (and its Adaptive Music component) outlives the pawn, so anything the pawn pushed
  would stay after death. `UnPossessed()` calls `ClearAllPushedMusic()` **before** `Super` (afterwards the
  controller is gone), and `EndPlay()` calls it again for pawns destroyed while still possessed.

## 5. Blueprint only: push from a graph

The same push approach in `BP_MusicCharacter_BpOnly` (parent: engine `Character`), with
`BP_MusicDemoGameMode_BpOnly`, `BP_MusicDemoPlayerController_BP` (holds the `AdaptiveMusic` component, respawns the
character) and `UI_MusicDemoHUD_BP`.

- Graph functions, one for one with the C++ character: `SetPushedTag`, `PushHealth`, `FindWeaponTag`,
  `ClearAllPushedMusic`. `AdaptiveMusic` is cached in **Event Possessed** with **Get Component By Class** on the new
  controller.
- Weapon tags from the `ShooterWeaponHolder` interface events (`OnWeaponActivated` / `OnWeaponDeactivated`); Hurt and
  Dead from **Event AnyDamage** and `ReceiveHeal`; Crouching from **On Start Crouch** / **On End Crouch** (the
  `IA_Crouch` input calls Crouch / Un Crouch).
- Cleanup: **Event Unpossessed** and **Event End Play** both call `ClearAllPushedMusic`.

## 6. Side by side

| | GAS (pull) | Push (C++ or Blueprint) |
|---|---|---|
| State lives on | The pawn's ability system | The controller's Adaptive Music component |
| Character knows about music? | No | Yes |
| Tag change reaches the music | Within 0.1 s (Check Interval) | Immediately |
| Attributes (health) | Entries read them directly | Push a tag instead (Hurt) |
| Death / respawn cleanup | None | Must remove everything it pushed |

### Adding a new music reaction
1. Define the tag (C++ `UE_DEFINE_GAMEPLAY_TAG` or `Config/Tags/MusicDemo.ini`).
2. Make it happen: **GAS**: add it to the ability system (loose tag, or granted by an effect or ability). **Push**:
   `SetPushedTag(Tag, true/false)` where the state changes, and make sure every on has an off.
3. Add an entry to the player controllers' Adaptive Music component: When = Owner Has Tags, the tag, and what it asks for.
   Or edit all three at once from the Music Overview.

---

## 7. Enemies: music that plays for the player they're after

An enemy's Adaptive Music component plays only for its **targets**. The enemy AI controller (`AMinotaurAIController`, also
the parent of the spiders' controller) does two things while it fights a player, and knows nothing about songs:

| AI does | Music calls | Music result |
|---|---|---|
| Spots the player | `AddMusicTarget(player)` on the pawn's Adaptive Music components; state tag `Enemy.Hunting` | Sawing Truth takes over (minotaur) / Lead comes in (spider) |
| Loses sight, searches | `Enemy.Minotaur.Searching` instead of Hunting | Guitars out, Sawing Truth keeps going |
| Gives up | `RemoveMusicTarget(player)`; tags cleared | Gnawing Truth resumes |
| Dies | unpossessed → target removed, tags cleared | Gnawing Truth resumes |

- The state tags go on the enemy's ability system on the **server**; its entries are evaluated there and the result
  replicates, along with the targets. In multiplayer each player hears only the enemies after *them*.
- `bTargetMusicAtPlayer` on the controller turns the targeting off.
- The same pattern works for anything that isn't the player's own: a trigger box can `AddMusicTarget` the player on
  overlap and `RemoveMusicTarget` on end overlap.

---

## 8. Try it

- **Play** any of the three levels: they sound the same.
- **Weapons:** the mouse wheel cycles Unarmed → each picked-up weapon. Unarmed drops the Guitar (unless the minotaur
  is hunting you).
- **Crouch** (press C or Left Ctrl; press again, or jump, to stand) with a weapon out: the guitars go palm-muted. Crouched steps are also quieter, so
  you can sneak up on the minotaur from behind.
- **Health:** take hits for Hurt; green pickups heal 150 HP and lift it.
- **Watch it:** the Music HUD (top right) says what changed and why. **Tools > Music Overview > Level** while
  playing shows every entry live.
- **Console:** `AdaptiveMusic.Dump` logs the state; `AdaptiveMusic.Debug 1` shows it on screen; `AdaptiveMusic.HUD
  0/1` toggles the HUD.
- More: the plugin's `README.md`, `GameDesignDoc.md` §2–§4, and the redesign notes in `Docs/AdaptiveMusic_Redesign.md`.
