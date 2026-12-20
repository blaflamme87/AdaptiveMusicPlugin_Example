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
  Design doc: GameDesignDoc.md (update it after every step that changes design). Task list:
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
- `USTRUCT FMusicDemoWeaponTag { TSubclassOf<AShooterWeapon> WeaponClass; FGameplayTag Tag; }`. If a
  `TMap<TSubclassOf<AShooterWeapon>, FGameplayTag>` property works in the details panel, use the map
  directly instead.
- Nothing else. Each character must stay readable on its own.

### 1c. `MusicDemoCharacter_Push` (`AMusicDemoCharacter_Push : AShooterCharacter`). The no-GAS example.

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
List the new and changed files for the user and **tell them Step 2 is a full build.**

---

## Step 2: 🛑 Build

User closes the editor, builds `AMP_ExampleEditor` (Development Editor, Win64), and the agent fixes any errors.
Repeat until it's clean. User reopens the editor.

**Done when:**
- The editor opens with no load errors.
- `unreal.MusicDemoCharacter_Push`, `MusicDemoCharacter_GAS`, `MusicContextSource_AbilitySystem` and
  `MusicDemoAttributeSet` exist.
- `Lvl_Shooter` and `Lvl_FirstPerson` still PIE exactly as before.
- **User commits.**

---

## Step 3: Blueprints

1. Duplicate `BP_ShooterCharacter` twice into `/Game/MusicDemo/Blueprints`:
   - `BP_MusicCharacter_Push`, reparented to `MusicDemoCharacter_Push`
   - `BP_MusicCharacter_GAS`, reparented to `MusicDemoCharacter_GAS`

   Compile both and check that inputs, meshes and weapon sockets survived the reparent.
2. Fill in their Music properties with the Step 1f tags: weapon map, airborne, hurt, dead, threshold 0.5,
   HealthPct value tag.
3. `BP_MusicDemoPlayerController`: duplicate `BP_ShooterPlayerController` and add an
   `AdaptiveMusicPlayerComponent`. One controller is used by both levels. The GAS level doesn't need the
   component, but it does no harm there.
4. Two game modes, duplicated from `BP_ShooterGameMode`:
   - `BP_MusicDemoGameMode_Push`: pawn `BP_MusicCharacter_Push`, controller `BP_MusicDemoPlayerController`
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

---

## Step 5: Build the two levels

*(Expand this step after Step 4.)*

The outline:
- Build the shared layout.
- Create `/Game/MusicDemo/Levels/Lvl_MusicDemo_Push` (GameMode override `BP_MusicDemoGameMode_Push`) and
  `Lvl_MusicDemo_GAS` (`BP_MusicDemoGameMode_GAS`).
- Both contain the shared layout plus everything from the `Lvl_Shooter` inventory.
- Place the minotaur.
- Add NavMeshBoundsVolume(s). Both nav agents must build: check with the NavMesh toolset.

**Lvl_Shooter inventory** (filled in by Step 0):
- …

**Done when:** both levels PIE with the right character, the minotaur patrols, hears, sees and attacks, and
both navmeshes are built.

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

---

## Step 8: 🗣 TALK + build: Weapon switching / dropping

Discuss whether to add switch-weapon and/or drop-weapon (the template already has a switch input). Decide
how each affects the music tags, then implement it in **both** characters. Remember that the push character
must remove the dropped weapon's tag.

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
