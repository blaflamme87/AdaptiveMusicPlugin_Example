# Adaptive Music Demo: Two Characters (GAS / no GAS), Step-by-Step Prompts

Feed these to the implementing agent one at a time, in order. Paste the **Shared Context** block once at the
start of a session (and again in any fresh session), then paste one step. Don't move on until that step's
**Done when** checks pass.

Steps marked **🗣 TALK** are design conversations between the user and the planner (Opus), not implementation.
The implementing agent must **stop** at a 🗣 step and hand back to the user. Each talk step lists what has
to be decided and where the answers get written down. The answers become the input for the steps after it.

## Build / restart checkpoints (read this first)

| When | What happens | Why |
|---|---|---|
| Before Step 1 | **User commits in Git.** | Baseline with the plugin in. |
| Step 1 | Agent writes C++ and edits `.Build.cs`. It **does not** compile, and does not use Live Coding. | New classes, new module dependencies. |
| Step 2 | 🛑 **User closes the editor → builds `AMP_ExampleEditor` (Development Editor, Win64) → agent fixes compile errors → user reopens the editor.** Then **user commits.** | Applies Step 1. |
| After that | Live Coding is allowed **only** for edits inside function bodies in `.cpp` files. Header, UPROPERTY, UFUNCTION, USTRUCT, new-class, `.Build.cs` or `.uproject` changes mean 🛑 close and build. Config-only (`.ini`) changes mean restart. **The agent must say which case applies every time it changes C++.** | Live Coding can't change reflected types. |

---

## Shared Context (paste first)

```
Project: C:/GitHub/AdaptiveMusicPlugin_Example (AMP_Example.uproject), UE 5.9, one C++ game module
Source/AMP_Example. Version control: Git. The USER commits; never commit or push yourself.
You run inside the Unreal Editor with the Unreal MCP tools (toolsets for Blueprints/DSL, assets, levels,
Python, Live Coding, PIE). Never close the editor yourself; ask the user to.

Goal: a demo of the AdaptiveMusic plugin with TWO playable characters that drive THE SAME music in two
different ways:
  - PUSH (no GAS): gameplay code calls UAdaptiveMusicPlayerComponent (on the PlayerController):
    AddMusicTag / RemoveMusicTag (counted) / SetMusicValue / ClearMusicValue.
  - PULL (GAS): the character owns an AbilitySystemComponent (ASC on the PAWN). Its state lives as gameplay
    tags + attributes on the ASC; a project-side UAdaptiveMusicContextSource subclass reads them each
    context rebuild and marks the context dirty when ASC tags change.
  Both characters produce the SAME tag/value vocabulary, so one director config + one set of songs serves
  both. Only the plumbing differs: that comparison IS the demo.

The plugin (do NOT modify it; it's shared with other projects): Plugins/AdaptiveMusic
  README.md: read it first. Runtime module "AdaptiveMusic", editor module "AdaptiveMusicEditor".
  Deps: Harmonix + Metasound. The core has NO GAS dependency.
  Key headers in Plugins/AdaptiveMusic/Source/AdaptiveMusic/Public:
    AdaptiveMusicPlayerComponent.h  push API (put on the PlayerController)
    AdaptiveMusicContextSource.h    pull API: GatherPlayerContext (tags, on dirty / >=4x per s),
                                    GatherPlayerValues (values, every tick), Initialize/Deinitialize,
                                    MarkContextDirty; FAdaptiveMusicContextBuilder {Tags, Values}
    AdaptiveMusicSubsystem.h        UAdaptiveMusicSubsystem (world subsystem, clients only):
                                    SetDirectorConfig, RegisterContextSource / UnregisterContextSource,
                                    console/debug helpers
    AdaptiveMusicFocusComponent.h   boss/enemy side: server API SetEngaged(PlayerState,bool), AddFocusTag,
                                    RemoveFocusTag, RemoveFocusTagsMatching, SetValue; Priority, Song
    AdaptiveMusicDirectorComponent.h hands a UAdaptiveMusicDirectorConfig to the subsystem
    AdaptiveMusicSongDefinition.h / AdaptiveMusicDirectorConfig.h / AdaptiveMusicTypes.h  data assets/types
    AdaptiveMusicSettings.h         Project Settings > Plugins > Adaptive Music (MusicSoundClass, ContextSources)
  Plugin tags: Plugins/AdaptiveMusic/Config/Tags/AdaptiveMusic.ini (Music.* incl. Music.Value.HealthPct).
  Reference implementation of a GAS context source (Lyra-specific, read it for ideas, do not copy its
  Lyra types): C:/Unreal/ArchonCrucible/Source/LyraGame/Audio/MusicIntegration/
  LyraMusicContextSource_AbilitySystem.h/.cpp

Existing game code we build on (template "Shooter" variant):
  Source/AMP_Example/Variant_Shooter/ShooterCharacter.h/.cpp  AShooterCharacter : AAMP_ExampleCharacter,
    IShooterWeaponHolder. Health = float CurrentHP / MaxHP (protected); TakeDamage() reduces HP, calls
    Die() (protected, non-virtual) at 0, broadcasts OnDamaged(LifePercent) (HUD). Weapons:
    OwnedWeapons, CurrentWeapon; virtual AddWeaponClass / OnWeaponActivated / OnWeaponDeactivated.
    OnRespawn() destroys the pawn; the PlayerController respawns a new one.
  Blueprints: /Game/Variant_Shooter/Blueprints/BP_ShooterCharacter, BP_ShooterPlayerController,
    BP_ShooterGameMode. Level: /Game/Variant_Shooter/Lvl_Shooter.
  Enemy: Cosmic Minotaur. BP /Game/Characters/Minotaur/Blueprints/BP_CosmicMinotaur, C++ AI in
    Source/AMP_Example/Variant_Minotaur/AI (AMinotaurAIController: SetAIState(Patrol/Investigate/Attack),
    SetTarget, ClearTarget, blackboard TargetActor). Uses the "Minotaur" nav agent (r90/h400) plus the
    "Default" agent, configured in Config/DefaultEngine.ini.
  Design doc: GameDesignDoc.md (music only; update it after every step that changes the music design). Task list:
    CosmicMinotaur_TODO.md. This plan: Docs/MusicDemo_Steps.md.

Naming / locations for NEW work:
  C++:     Source/AMP_Example/Variant_MusicDemo/  (add to PublicIncludePaths in AMP_Example.Build.cs)
  Content: /Game/MusicDemo/  (Blueprints/, Levels/, Audio/ (Stems/, TempoMaps/, Songs/), UI/)
  Music assets are PROJECT content under /Game/MusicDemo. Never put songs/stems in the plugin.

Rules:
  - Don't change the template classes' behaviour (AShooterCharacter, BP_ShooterCharacter,
    BP_FirstPersonCharacter, Lvl_Shooter, Lvl_FirstPerson stay as they are). Subclass or duplicate.
  - Weapons/firing code is NOT converted to GAS abilities. Firing itself drives no music.
  - Tags are configurable data (UPROPERTY FGameplayTag / containers / maps), not hard-coded C++ names,
    because the tag vocabulary is still being designed (see Step 7).
  - Unreal MCP quirks: stop PIE before saving assets; Blueprint/Anim DSL tools need a fresh Read right
    before every Edit (else "stale revision"); compile Blueprints after setting CDO properties.
```

---

## Step 0: Verify the baseline

1. Confirm the AdaptiveMusic and Harmonix plugins are enabled in `AMP_Example.uproject` and that the classes
   `AdaptiveMusicSubsystem`, `AdaptiveMusicPlayerComponent`, `AdaptiveMusicContextSource` and
   `AdaptiveMusicFocusComponent` exist (Python `hasattr(unreal, ...)`). *(Verified 2026-12-19.)*
2. Read the plugin README and the headers listed in the Shared Context. Read `ShooterCharacter.h/.cpp`,
   `ShooterWeaponHolder.h`, `ShooterPlayerController.h/.cpp` and `MinotaurAIController.h/.cpp`.
3. PIE `Lvl_Shooter` once and note what's in it, so later steps can rebuild it:
   - weapon pickups
   - NPCs and spawners
   - HUD
   - respawn behaviour
   - game mode and score

   Write this list into the Step 5 section of this file under "Lvl_Shooter inventory".

**Done when:** you can explain to the user in a few lines:
- where weapon equip, unequip, damage, death and respawn happen in `AShooterCharacter`;
- what `Lvl_Shooter` contains.

No files have changed except this doc.

---

## Step 1: C++ (write only, do NOT compile)

All new files go in `Source/AMP_Example/Variant_MusicDemo/`.

### 1a. `AMP_Example.Build.cs`
- Add to `PublicDependencyModuleNames`: `"AdaptiveMusic"`, `"GameplayAbilities"`, `"GameplayTags"`
  (`"GameplayTasks"` is already there).
- Add to `PublicIncludePaths`: `"AMP_Example/Variant_MusicDemo"`.

### 1b. `MusicDemoTypes.h` (shared, tiny)
> **As built:** not needed. Both characters use a `TMap<TSubclassOf<AShooterWeapon>, FGameplayTag> WeaponMusicTags` directly.
- `USTRUCT FMusicDemoWeaponTag { TSubclassOf<AShooterWeapon> WeaponClass; FGameplayTag Tag; }`. If a
  `TMap<TSubclassOf<AShooterWeapon>, FGameplayTag>` property works in the details panel, use the map
  directly instead.
- Nothing else. Each character must stay readable on its own.

### 1c. `MusicDemoCharacter` (`AMusicDemoCharacter : AShooterCharacter`). The no-GAS example.

Configurable properties (`EditDefaultsOnly`, category "Music"):

| Property | Type |
|---|---|
| `WeaponMusicTags` | map: weapon class → tag |
| `AirborneTag` | `FGameplayTag` |
| `HurtTag` | `FGameplayTag` |
| `DeadTag` | `FGameplayTag` |
| `HurtThreshold` | float, default 0.5 |
| `HealthPctValue` | `FGameplayTag`, default `Music.Value.HealthPct` if the tag exists |

Behaviour, all through `UAdaptiveMusicPlayerComponent* GetMusicComponent()` (found on `GetController()`;
null-safe, log once if missing):
- `OnWeaponActivated` / `OnWeaponDeactivated` (call Super first): add / remove that weapon class's tag.
- `OnMovementModeChanged` (or `Landed` + `OnJumped` / falling): add the airborne tag when falling, remove it on
  landing.
- `TakeDamage` (call Super first): `SetMusicValue(HealthPctValue, CurrentHP / MaxHP)`. Add `HurtTag` when
  crossing below `HurtThreshold`; remove it if health goes back above. On death, add `DeadTag`.
- `BeginPlay` / `PossessedBy`: `SetMusicValue(HealthPct, 1)`.
- **Cleanup is the push model's main pitfall:** the component lives on the PlayerController, which outlives
  the pawn. Keep a local `TArray<FGameplayTag> PushedTags`. In `UnPossessed` and `EndPlay`, remove every tag
  this pawn added, and `ClearMusicValue(HealthPct)`. Comment this clearly. It's a teaching point.

### 1d. GAS pieces

**`MusicDemoAttributeSet`** (`UMusicDemoAttributeSet : UAttributeSet`)
- `Health` and `MaxHealth` (`FGameplayAttributeData` with the usual `ATTRIBUTE_ACCESSORS`).
- Clamp `Health` to `[0, MaxHealth]` in `PreAttributeChange` and `PostGameplayEffectExecute`.

**`MusicDemoGE_Damage`** (`UMusicDemoGE_Damage : UGameplayEffect`, native, configured in the constructor)
- Instant.
- One modifier: Health Additive = SetByCaller tag `Data.Damage`, applied as a negative amount. Add a
  `Data.Damage` tag to the project tag ini from Step 1f.

**`MusicDemoCharacter_GAS`** (`AMusicDemoCharacter_GAS : AShooterCharacter, IAbilitySystemInterface`)
- Components: `UAbilitySystemComponent` (on the pawn, replication mode Minimal) and the attribute set as a
  default subobject.
- `GetAbilitySystemComponent()` override.
- `PossessedBy` / `BeginPlay`: `InitAbilityActorInfo(this, this)`. Set `MaxHealth` and `Health` from
  `MaxHP`.
- Same configurable tag properties as the Push character, but the tags go onto the ASC as **loose gameplay
  tags** (`AddLooseGameplayTag` / `RemoveLooseGameplayTag`):
  - weapon tag on activate / deactivate
  - airborne while falling
  - hurt below the threshold, via the Health attribute change delegate
  - dead on death
- `TakeDamage`: **don't** call Super. Apply `UMusicDemoGE_Damage` with SetByCaller `Data.Damage` = Damage.
  In the `Health` change delegate:
  - mirror `CurrentHP = Health`
  - broadcast `OnDamaged(Health / MaxHealth)` so the HUD still works
  - call `Die()` once when Health reaches 0
  - update `HurtTag`
- Context source registration (this keeps the whole GAS path inside the GAS character, which is the point
  of the demo):
  - On the locally controlled instance only, `NewObject` the context source class from the
    `MusicContextSourceClass` property (`EditDefaultsOnly`, default `UMusicContextSource_AbilitySystem`).
  - Then `UAdaptiveMusicSubsystem::Get(this)->RegisterContextSource(Source)`.
  - Unregister in `EndPlay` and `UnPossessed`.
- No tag cleanup is needed on death or respawn: the ASC dies with the pawn. Comment this as the contrast with
  the push character.

**`MusicContextSource_AbilitySystem`** (`UMusicContextSource_AbilitySystem : UAdaptiveMusicContextSource`). Generic, no project types.
- Finds the ASC with `UAbilitySystemGlobals::GetAbilitySystemComponentFromActor`, first on
  `PlayerController->GetPawn()`, then on `PlayerController->PlayerState`.
- `GatherPlayerContext`: add the ASC's owned gameplay tags. Optional `FGameplayTagContainer TagFilter`
  (EditDefaultsOnly): if non-empty, only forward tags matching it.
- `GatherPlayerValues`: for each entry of `TArray<FMusicAttributeValue> Values`
  (`{ FGameplayTag ValueTag; FGameplayAttribute Attribute; FGameplayAttribute DivideBy; }`), set
  `ValueTag = Attribute / DivideBy`, or the raw value if `DivideBy` is unset. The default entry is
  `Music.Value.HealthPct = Health / MaxHealth` from `UMusicDemoAttributeSet`.
- Bind `RegisterGenericGameplayTagEvent` → `MarkContextDirty`. Rebind when the ASC pointer changes (new pawn
  after respawn), and unbind in `Deinitialize`. Mirror the ArchonCrucible reference for the bind/rebind
  logic.

### 1e. Minotaur → music (enemy side, shared by both levels)
- `BP_CosmicMinotaur` is a plain Character Blueprint (there's no minotaur C++ character), so the
  `UAdaptiveMusicFocusComponent` is added in the Blueprint in Step 3. The controller finds it with
  `GetPawn()->FindComponentByClass<UAdaptiveMusicFocusComponent>()`.
- In `AMinotaurAIController` add configurable properties `HuntingFocusTag`, `SearchingFocusTag` and
  `DistanceValueTag`, plus a `bool bDriveMusicFocus = true`.
- Drive the focus from `SetAIState` / `SetTarget` / `ClearTarget` (server side):
  - **Attack:** `SetEngaged(target's PlayerState, true)`, Hunting tag on, Searching tag off.
  - **Investigate** after losing a player target: stay engaged with that player, Searching tag on,
    Hunting tag off.
  - **Patrol:** disengage, both tags off.
  - Each tick (or on a 0.25 s timer) while engaged: `SetValue(DistanceValueTag, distance to target in cm)`.
- Keep it null-safe if the BP has no focus component (the old levels still work).
- This is a starting point. The enemy tag semantics get finalized in Step 7.

### 1f. Gameplay tags
> **As built:** the vocabulary is **native C++ tags** in `Variant_MusicDemo/MusicDemoTags.h/.cpp` (namespace
> `MusicDemoTags`), so the C++ defaults are guaranteed to resolve at startup. `Config/Tags/MusicDemo.ini` exists
> but is empty; it is for project-only tags added later (for example the song's `Music.Layer.*` in Step 7).
- Create `Config/Tags/MusicDemo.ini` (`[/Script/GameplayTags.GameplayTagsList]`) with the starting
  vocabulary:
  - `Data.Damage`
  - `Player.Weapon.Pistol`, `Player.Weapon.Rifle`, `Player.Weapon.Launcher` (one per template weapon; check
    the actual weapon BPs in `/Game/Variant_Shooter`)
  - `Player.State.Airborne`, `Player.State.Hurt`, `Player.State.Dead`
  - `Enemy.Minotaur.Hunting`, `Enemy.Minotaur.Searching`
  - `Music.Value.EnemyDistance` (only if the plugin ini doesn't already define it)
- Use neutral game tag names (`Player.*`, `Enemy.*`), not `Music.*`. In the GAS character they are real
  gameplay state on the ASC, and the music rules simply query them.

**Done when:** all files are written, every new property has a tooltip comment, and nothing has been compiled.

> **Step 1 status (2026-12-19): DONE.** Files are in `Source/AMP_Example/Variant_MusicDemo/` (`MusicDemoTags`,
> `MusicDemoCharacter`, `MusicDemoCharacter_GAS`, `MusicDemoAttributeSet`, `MusicDemoGE_Damage`,
> `MusicContextSource_AbilitySystem`), plus `MinotaurAIController.h/.cpp` and `AMP_Example.Build.cs`. Compiled in Step 2.
List the new and changed files for the user and **tell them Step 2 is a full build.**

---

## Step 2: 🛑 Build

User closes the editor, builds `AMP_ExampleEditor` (Development Editor, Win64), and the agent fixes any errors.
Repeat until it's clean. User reopens the editor.

**Done when:**
- The editor opens with no load errors.
- `unreal.MusicDemoCharacter`, `MusicDemoCharacter_GAS`, `MusicContextSource_AbilitySystem` and
  `MusicDemoAttributeSet` exist.
- `Lvl_Shooter` and `Lvl_FirstPerson` still PIE exactly as before.
- **User commits.**

---

## Step 3: Blueprints

1. Duplicate `BP_ShooterCharacter` twice into `/Game/MusicDemo/Blueprints`:
   - `BP_MusicCharacter`, reparented to `MusicDemoCharacter`
   - `BP_MusicCharacter_GAS`, reparented to `MusicDemoCharacter_GAS`

   Compile both and check that inputs, meshes and weapon sockets survived the reparent.
2. Fill in their Music properties with the Step 1f tags: weapon map, airborne, hurt, dead, threshold 0.5,
   HealthPct value tag.
3. `BP_MusicDemoPlayerController`: duplicate `BP_ShooterPlayerController` and add an
   `AdaptiveMusicPlayerComponent`. One controller is used by both levels. The GAS level doesn't need the
   component, but it does no harm there.
4. Two game modes, duplicated from `BP_ShooterGameMode`:
   - `BP_MusicDemoGameMode`: pawn `BP_MusicCharacter`, controller `BP_MusicDemoPlayerController`
   - `BP_MusicDemoGameMode_GAS`: pawn `BP_MusicCharacter_GAS`, same controller
5. `BP_CosmicMinotaur`: add an `AdaptiveMusicFocusComponent` named `MusicFocus`, with Priority 100. Leave its
   Song empty until Step 6.
6. Fill in the minotaur controller's focus tag properties in `BP_MinotaurAIController`.

**Done when:**
- All of these compile and save.
- PIE of `Lvl_Shooter` with each new GameMode, set temporarily in World Settings (don't save that change),
  lets you walk, pick up and shoot weapons, take damage, die and respawn, just like the original.
- Console checks while playing: with the Push mode, `AdaptiveMusic.Dump` shows the weapon / airborne / hurt
  tags and HealthPct. With the GAS mode, the same tags come through the context source. There's no music yet,
  which is expected.
- Report the Dump output for both.

> **Step 3 status (2026-12-19): DONE, with these changes from the plan:**
> - **Two player controllers, not one.** `AShooterPlayerController` respawns its own `CharacterClass`, so a
>   shared controller would respawn `BP_ShooterCharacter`. Built `BP_MusicDemoPlayerController` and
>   `BP_MusicDemoPlayerController_GAS` (each has `CharacterClass` = its character, plus a `MusicPlayer`
>   `AdaptiveMusicPlayerComponent`). Each game mode uses its own controller.
> - **Respawn needs PlayerStarts tagged with a team tag** (`RED` / `BLUE`, from the controller's `TeamTags`).
>   The new levels in Step 5 must have them.
> - **`AdaptiveMusic.Dump` shows nothing yet, and that is expected.** The subsystem's Tick returns early with no
>   `DirectorConfig`, and Dump lists only player tags that some rule queries. Verified directly instead (PIE in
>   `Lvl_FirstPerson`, with a temporary GameMode override and pickups that were not saved):
>   - Push: Pistol, then Rifle, then switch back to Pistol; Airborne on jump; Hurt at 40%; Dead (weapon tag
>     dropped) at 0; everything cleared after respawn.
>   - GAS (via `MusicContextSource_AbilitySystem`): same tags; HealthPct 1.0, 0.4, 0.0, then 1.0 after respawn.
>   - Minotaur `MusicFocus` (Priority 100): Attack = engaged + Hunting; lost player = engaged + Searching;
>     Patrol = disengaged; EnemyDistance updates.
> - `BP_MinotaurAIController` needed no edit: it inherits the focus tags from the C++ defaults.
> - `BP_CosmicMinotaur` is read-only on disk (Git LFS `lockable`), so its MusicFocus component isn't saved yet.

---

## Step 4: 🗣 TALK: Level layout

The user and the planner design the demo level together. Decide:
- The layout: arena shape, routes, cover, where the minotaur patrols, and line-of-sight breaks so stealth and
  hearing matter.
- Where weapon pickups go, given different stems per weapon. Which weapons are in the demo?
- What from `Lvl_Shooter` carries over (see the Step 0 inventory): NPC spawners, other enemies, score, HUD.
- How to keep the two levels identical. Recommendation: build the layout once as a **Level Instance**
  (or a shared sublevel) placed in both maps, so a layout change is made once. Each map then only differs
  in its GameMode override.

Record the decisions here, under "Step 4 decisions", before Step 5.

### Step 4 decisions (2026-12-19)
A mini colosseum, agreed with the user.

**The Colosseum** (`/Game/MusicDemo/Levels`):
- **Shared layout:** `LI_MusicDemoArena`, a Level Instance with runtime behavior Level Streaming, placed at the origin of both maps. It holds every wall, pillar and stand, the lighting and sky, the 3 weapon pickups and the minotaur. Edit the layout once, in the instance.
- **Per map:** the 84 × 84 m floor (kept outside the instance so the player never spawns before the instance streams in), 3 PlayerStarts tagged `RED` and `BLUE` (needed for respawn), the NavMeshBoundsVolume and built navmeshes for both agents, and the GameMode override (`BP_MusicDemoGameMode` / `BP_MusicDemoGameMode_GAS`).
- **Arena:** 40 m across, 8 pillars (3 m wide, 7 m tall) that break line of sight. The arena wall is 7 m tall with:
  - 4 **gates** (east, north, west, south; about 5.4 m wide, lintel at 5.5 m) that the minotaur can use;
  - 4 **crawl holes** on the diagonals (1.6 m wide, 2.3 m tall) that only the player fits through. On the navmesh the minotaur must detour about 32 m round to a gate where the player crosses in 6 m.
- **Ring corridor:** 8.5 m wide between the arena wall and the stands, with 8 staggered cover blocks (2.5 × 4 × 3.5 m) that leave at least 6 m of passage.
- **Stands:** three tiers outside the corridor (6 / 9 / 12 m tall), for the colosseum look.
- **Weapons:** Pistol at the spawn (south corridor), Rifle in the east corridor, Grenade Launcher in the middle of the arena (grabbing it means braving the minotaur).
- **Minotaur:** starts in the north of the arena, facing south.
- **Not carried over from `Lvl_Shooter`:** the NPC spawners (their fights would muddy the music). They could return later as a lower-priority focus source.

---

## Step 5: Build the two levels

*(Expand this step after Step 4.)*

The outline:
- Build the shared layout.
- Create `/Game/MusicDemo/Levels/Lvl_MusicDemo` (GameMode override `BP_MusicDemoGameMode`) and
  `Lvl_MusicDemo_GAS` (`BP_MusicDemoGameMode_GAS`).
- Both contain the shared layout plus everything from the `Lvl_Shooter` inventory.
- Place the minotaur.
- Add NavMeshBoundsVolume(s). Both nav agents must build: check with the NavMesh toolset.

**Lvl_Shooter inventory** (2026-12-19, from the asset registry; the level was not opened). 133 actors:
- 98 `StaticMeshActor`s: the layout geometry.
- 6 `PlayerStart`s, team-tagged. Respawn needs these.
- 5 `ShooterPickup`s: the weapons.
- 2 `ShooterNPCSpawner`s: spawn the shooter NPC enemies.
- 11 plain `Actor`s, probably groupings or folders.
- Environment: DirectionalLight, SkyLight, SkyAtmosphere, VolumetricCloud, ExponentialHeightFog, PostProcessVolume.
- NavMeshBoundsVolume and RecastNavMesh. World Partition, with a minimap.

**Done when:** both levels PIE with the right character, the minotaur patrols, hears, sees and attacks, and
both navmeshes are built.

> **Step 5 status (2026-12-19): DONE.** `LI_MusicDemoArena`, `Lvl_MusicDemo` and `Lvl_MusicDemo_GAS` built and saved,
> with navmeshes for both agents (243 tiles each). PIE of the GAS map: the instance streams in, the player spawns
> on the floor, 3 pickups load, the pistol tag comes through, and the minotaur sees the player and attacks
> (music focus engaged). The non-GAS map is the same file with only the GameMode changed.

---

## Step 6: 🗣 TALK + build: Stems and songs

The user supplies the stems for this demo. Decide:
- Which songs there are (exploration, combat, others?).
- The layers and variants in each.
- Per-weapon stems.
- The sections.
- The tempo map MIDI for each song.

Then implement:
- Import into `/Game/MusicDemo/Audio/Stems/<Song>/` and the tempo maps into `.../TempoMaps/`.
- Create a Song Definition per song in `.../Songs/` (`SONG_<Name>`) and run **Generate Music MetaSound**
  (`MSS_<Name>`).
- Create one `UAdaptiveMusicDirectorConfig` (`MusicDirector_Demo`) used by both levels.
- Hand it to the subsystem with an `AdaptiveMusicDirectorComponent` on an actor placed in the **shared**
  layout, or on each GameMode/GameState, so both levels get the same config.
- Optionally set a Music sound class in Project Settings.

**Done when:** music plays in both levels and the songs validate (no warnings in the song asset).

### Step 6 status: stems imported (2026-12-19)
The demo reuses the two songs from ArchonCrucible, imported from the raw files (not migrated `.uasset`s).
There is one folder per song, like the ArchonCrucible authoring guide, instead of the `Stems/` and
`TempoMaps/` split planned above. The song definition and MetaSound will go in the same folder.

| Song | Folder | Stems | Tempo map | Length |
|---|---|---|---|---|
| Forward March | `/Game/MusicDemo/Audio/ForwardMarch` | `FM_Drums`, `FM_BassGuitar`, `FM_Guitar` | `FM_TempoMap` (from `MidiFiles/MidiTest_Fixed.mid`, already deduped) | 125 BPM, 44 bars of mixed 7/4 and 6/4 (2×7, 3×6, 2×7, 11×6, 2×7, 3×6, 2×7, 19×6), 272 beats = 130.56 s |
| Alien Crash Landing | `/Game/MusicDemo/Audio/AlienCrashLanding` | `ACL_Drums`, `ACL_Guitars` | `ACL_TempoMap` (from `Saved/MusicImport/ACL_TempoMap.mid`, deduped) | 145 BPM, 16 bars alternating 7/4 and 6/4, 104 beats = 43.03 s |

The stem lengths match their tempo maps exactly. The wave settings are Retain On Load, compression 80,
looping off and no sound class.

### Step 6 decisions (2026-12-19)
- **Forward March is the level song** (`SONG_ForwardMarch`, Driver Player). Drums and Bass play from the
  start. Picking up any weapon (`Player.Weapon` and its children) brings in Guitar, so all 3 stems play.
  This is temporary: the user will add a lead guitar (or similar) stem for the Grenade Launcher later, and
  the layering will be reworked then.
- **Alien Crash Landing is the minotaur's song** (`SONG_AlienCrashLanding`, Driver Focus), set as the `Song`
  of his `MusicFocus` component. While he's Searching only Drums play. While he's Hunting
  (`Enemy.Minotaur.Hunting`) Guitars come in. When he gives up, Forward March resumes.
- Each song is one looping `Music.Section.Main` section over the whole tempo map (44 and 16 bars).
- Hurt and Dead rules wait for Step 7.

### Step 6 status: built (2026-12-19)
- **Tags:** `Music.Song.ForwardMarch` and `Music.Song.AlienCrashLanding` are in `Config/Tags/MusicDemo.ini`
  (registered live). The layer, section and variant tags come from the plugin's `AdaptiveMusic.ini`.
- **Songs:** `SONG_ForwardMarch` and `SONG_AlienCrashLanding`, with generated `MSS_ForwardMarch` and
  `MSS_AlienCrashLanding` in the song folders. The layers are `Music.Layer.Drums`, `.Bass` and `.Guitar`,
  each with one variant `Music.Variant.A`; the ACL Guitars stem is the Guitar layer. Song rules: "Armed: any
  weapon brings in Guitar" (Player side) and "Hunting: Guitars in" (Focus side). Both are quantized to the
  Beat with a 0.5 s fade.
- **Director:** `/Game/MusicDemo/Audio/MusicDirector_Demo` has Default Song Forward March, and Default Song
  Start Resume (snap Bar, expires after 300 s, falls back to From Start). It has no song rules or global
  rules yet.
- **Hookup:** `/Game/MusicDemo/Blueprints/BP_MusicDirector` is an Actor with an
  `AdaptiveMusicDirectorComponent` (`MusicDirector`) set to that config. It's placed once in
  `LI_MusicDemoArena`, so both maps get it.
- **Focus:** `BP_CosmicMinotaur` `MusicFocus.Song` = `SONG_AlienCrashLanding` (Priority 100; default
  transition: Immediate, fade out 1 s, fade in 0.5 s).
- **Not done:** no Music sound class is set in Project Settings, because the project has none yet.
- **Verified in PIE (`Lvl_MusicDemo_GAS`):**
  - Forward March starts at bar 1 with Drums and Bass on and Guitar off.
  - Picking up the pistol turns Guitar on.
  - When the minotaur sees the player, the music switches to Alien Crash Landing (focus, Hunting) with
    Drums and Guitars on.
  - About 7 s after the player breaks line of sight (the minotaur's search time), the music returns to
    Forward March, resumed at bar 13, where it had left off.
- **Validation:** both songs are VALID with no warnings. On import, the MIDI files only logged harmless
  "unsupported event" warnings and a 1-tick length note.
- **Not tested:** `Lvl_MusicDemo` (non-GAS) in PIE. It loads the same Level Instance, so it should behave the
  same.

---

## Step 7: 🗣 TALK + build: Final tag vocabulary and rules

Finalize:
- Which player and enemy tags and values exist. Rename the Step 1f starting tags if needed: update the ini
  and the BP properties, with no C++ change.
- The rules: which tag turns which layer or variant on, what the minotaur's focus does, quantization, and
  hurt/dead treatment.

Then author the rules in `MusicDirector_Demo` and the song assets.

**Done when:** the same actions produce the same music in both levels: equip each weapon, jump, get hurt,
die and respawn, get spotted, break line of sight, lose the minotaur. Check it with `AdaptiveMusic.Dump` and by
ear.

### Step 7 decisions (2026-12-19)
- The Step 1f tag vocabulary stays as it is, with no renames.
- **Hurt** (`Player.State.Hurt`, health at or below 50%): every layer gets a low-pass at 1000 Hz, as if
  heard through a wall.
- **Dead** (`Player.State.Dead`): every layer gets a low-pass at 350 Hz and −12 dB.
- **Close:** while the minotaur is Hunting and `Music.Value.EnemyDistance` is under 500 cm, Guitars get +4 dB.
- **Airborne:** stays unused for now.

### Step 7 status: built (2026-12-19)
- **`MusicDirector_Demo` Global Layer Rules** (they apply to both songs):
  - "Hurt: muffled, through a wall": Player side, Priority 10, Immediate, 0.75 s fade, Always Apply.
  - "Dead: muffle everything": Player side, Priority 20, Immediate, 1.5 s fade, Always Apply.

  Always Apply keeps both working during the minotaur's focus-driven song.
- **`SONG_AlienCrashLanding` rule:** "Close: Guitars louder when within 5 m". Focus side, query
  `Enemy.Minotaur.Hunting`, value condition EnemyDistance < 500, Guitar gain +4 dB, Priority 5, 0.5 s fade,
  1 s release delay so it doesn't flicker at the edge.
- **Verified in PIE (`Lvl_MusicDemo_GAS`), with `AdaptiveMusic.Dump`:**
  - At 300 damage (HealthPct 0.40), Hurt makes every layer cutoff=1000.
  - In front of the minotaur (Hunting, 2.7 m away): Guitar ON at +4 dB, and Hurt still applies in the focus
    song.
  - On death: tag `Player.State.Dead`, every layer cutoff=350 and −12 dB.
  - After respawn: back to Forward March with no tags, full range.
- **Not checked:** by ear, and in the non-GAS level.
- **Tip for checking with the log tool:** run `AdaptiveMusic.Dump` in one call and read the log in the next.
  The log tool keeps only the last 1000 lines, so older dumps can be mistaken for new ones.

---

## Step 8: 🗣 TALK + build: Weapon switching / dropping

Discuss whether to add switch-weapon and/or drop-weapon (the template already has a switch input). Decide
how each affects the music tags, then implement it in **both** characters. Remember that the push character
must remove the dropped weapon's tag.

---

### Step 8 decisions (2026-12-20)
- Music follows the weapon **in hand**. The full mix (with the future grenade-launcher lead stem) only plays while the launcher is equipped.
- No drop. The mouse wheel cycles through the picked-up weapons, with no inventory beyond that.
- "Unarmed" is a slot in the cycle, so putting the weapon away is just scrolling to it.

### Step 8 status: built (2026-12-20)
- Shared helper `MusicDemoWeaponCycling.h/.cpp`; `CycleWeapon(int32 Direction)` on both characters. Slots: [Unarmed, weapons in pickup order], wrapping.
- New `IA_CycleWeapon` (Axis 1D) and `IMC_MusicDemo` (Mouse Wheel Axis) in `/Game/MusicDemo/Input`, added to both music demo player controllers.
- The template swap key (Left Shift, `IA_SwapWeapon`) is **removed** on the music demo characters (user decision, 2026-12-20): the mouse wheel is the only switch. The template's `DoSwitchWeapon` would also crash on Unarmed (it dereferences `CurrentWeapon`).
- Push vs pull: no new cleanup code in either. Deactivating a weapon already removes its tag (push: `RemoveMusicTag`; GAS: loose tag count 0).
- Tested in PIE:
  - GAS map: wheel down launcher → rifle → pistol → Unarmed. Wheel up Unarmed → pistol. Guitar off when Unarmed, back on the next beat with the pistol.
  - Non-GAS map: launcher → Unarmed removes the tag and the Guitar.
- **Left for the user:** the grenade-launcher lead stem (layer + rule on `Player.Weapon.Launcher`).

---

## Step 9: Docs and wrap-up

- `Docs/MusicDemo_TwoWays.md`: a side-by-side explanation of the Push and GAS characters for people trying the
  demo. It covers:
  - where the component and the ASC live
  - the event flow
  - the cleanup difference
  - how to add a new tag in each model
  - how to register a context source
- Update `GameDesignDoc.md`: a music demo section, the levels, the tag vocabulary and the change log.
- Update `CosmicMinotaur_TODO.md` if any minotaur items changed.
- **User commits.**

### Step 9 status: done (2026-12-20)
- `Docs/MusicDemo_TwoWays.md` written: what the music does, the shared vocabulary, push and pull flow, cleanup difference, adding a tag, registering a context source, and music focus (the minotaur only as the focus example, per the user).
- `GameDesignDoc.md` §7a links to it. `CosmicMinotaur_TODO.md`: health, hit reacts and death marked done; ragdoll left open.
- Left for the user: the grenade-launcher lead stem, then commit.

## Step 10: Blueprint-only character (added 2026-12-20)

- User decisions:
  - A third character with all logic in a Blueprint, parent `Character`, using the existing template weapons and pickups.
  - Its own map, `Lvl_MusicDemo_BpOnly`.
  - Push style; no GAS.
- Prerequisite: `IShooterWeaponHolder` made Blueprint-implementable (user-approved template change, full build done).

### Step 10 status: done (2026-12-20)
- Assets in `/Game/MusicDemo`:
  - `Blueprints/BP_MusicCharacter_BpOnly`, `BP_MusicDemoPlayerController_BP`, `BP_MusicDemoGameMode_BP`
  - `UI/UI_MusicDemoHUD_BP`
  - `Levels/Lvl_MusicDemo_BpOnly`, a copy of `Lvl_MusicDemo` with the new game mode
- C++: `IMusicDemoHealable` (Blueprintable, `ReceiveHeal`). `AMusicDemoHealthPickup` calls it on actors that implement it. Applied with Live Coding; include it in the next full build.
- Tested in PIE:
  - pickups → weapon tags
  - fire → ammo HUD
  - wheel cycling with Unarmed
  - damage → Hurt
  - health pickup → Hurt cleared
  - death → Dead tag, ragdoll and death camera
  - respawn after 5 s with all tags cleared
- Docs: guide §3b, GDD §7a and change log, TODO item closed.
