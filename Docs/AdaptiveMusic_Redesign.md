# Adaptive Music: redesign plan

*Agreed with the user on 2026-12-21. This is the working plan for renovating the plugin (`Plugins/AdaptiveMusic`). The user will copy the plugin back to ArchonCrucible later, so it must stay generic (no AMP_Example dependencies). Bulldozing the old design is allowed.*

## The idea
**Anything in the game can have a Music component. While it's active, it either asks for a song or turns on layers of whatever is playing.**
- The music never remembers a history. It keeps asking: of everything active right now, which song request has the highest priority? That one plays. When it ends, the next-highest active request plays again (resuming where that song left off).
- The player is always relevant. There's no "focus" to configure; the player and the things they hold or are near just have Music components.

## Music States (priority by name)
A project setting lists **Music States**: a gameplay tag → priority table, for example:

| State | Priority |
|---|---|
| `Music.State.Explore` | 0 |
| `Music.State.Puzzle` | 50 |
| `Music.State.Boss` | 100 |

A component that asks for a song picks a state from a dropdown; its priority comes from the table (with an optional per-component override). Example: in the puzzle room Puzzle (50) beats Explore (0); the minotaur arrives and Boss (100) wins; he dies, so Puzzle plays again because you're still in the room; you leave, so Explore plays.

## The Music component (basic settings)
| Setting | Meaning |
|---|---|
| **Song** (optional) + **State** | While active, request this song at the state's priority |
| **Layers** (optional) | While active, turn on these layers of the current song. Missing layers are ignored |
| **Activation** | Always / While the player is inside (overlap) / Manual (Activate, Deactivate nodes) |

Example mapping: level actor = Explore song (Always); pistol = Guitar layer (while held); spider = lead layer (while targeting you; counted across spiders); minotaur = Boss song (while hunting you); trippy hallway = FX layers (while inside); puzzle room = Puzzle song (while inside).

## Optional extras
- **Sub-states** on a component: named variations (minotaur Searching / Hunting / Enraged) switched with one node.
- **Effects** while active: the plugin's existing muffle (cutoff) and gain (player Hurt and Dead).
- **Stingers:** optional start and finish stingers per song (and later per component or state), quantized to the beat. *The user will supply stinger sounds soon; ask again then.*

## Advanced (kept)
Tags, values, layer rules and context sources (GAS pull) stay for advanced users.

## Robustness rule
Nothing crashes on a null asset: a missing stem, song, MetaSound, stinger or state entry logs a warning and is skipped. Stand-ins from the existing stems are used until the real ones exist.

## Phases
1. **Persistent manager:** the subsystem becomes a game instance subsystem; playback (audio component and music clock) survives level travel; remembered song positions persist. Test by travelling between two maps.
2. **Music component:** Song + State priority, Layers, the three activation modes, and re-evaluating the highest active request. Convert the demo (level song, weapon Guitar, spider lead, minotaur).
3. **Sub-states and effects:** minotaur Searching / Hunting / Enraged; player Hurt / Dead.
4. **Stingers:** song start and finish stingers (ask the user for the sounds).
5. **Demo rooms:** a trippy hallway and a puzzle room in the Colosseum.
6. **Docs:** a one-page quick start first, the advanced material after.

## Unified Music component (agreed 2026-12-22, replaces the rest of the old design)
Every actor that talks to the music does it the same way: through a Music component.

- **Who it's for: the players it's interacting with** (its targets). Filled automatically for a player's own things (the pawn, and anything whose owner chain leads to it, e.g. a picked-up weapon); everything else uses `AddMusicTarget(Player)` / `RemoveMusicTarget`. An AI calls them when it engages or gives up (the server sets them, they replicate, so each client knows which AI are after *them*). A hallway's collision box calls them on overlap. No "audience" setting. A component with no targets does nothing.
- **Level music comes from the player's own Music component** (an Always entry asking for the level song at Explore). Per-level songs: an entry can be limited to certain levels.
- **Entries are additive** (every matching entry applies): **When** (Always, owner has tags (a query), owner attribute check such as Health < 30 % of MaxHealth, or Manual for things like a weapon that is equipped/holstered) → **Ask** (a song at a Music State; layers; effects: muffle, gain; optional "only in songs" / "only in levels" filters).
- **Tags** come from the owner's GAS ability system, or from `AddMusicTag` / `RemoveMusicTag` on the component for projects without GAS. **Attributes** are read from GAS directly (the plugin takes a GameplayAbilities dependency). Music values go away.
- **Multiplayer:** AI and world actors are evaluated on the server and only the active entries replicate; a player's own things are evaluated on their machine.
- **Songs are purely musical:** stems, layer tags, sections, stingers. Song layer rules go away; behavior lives on components.
- **Removed:** Focus component, Player component, context sources (and the demo's GAS context source), Director component + config, song layer rules and song rules, rule Side, song Driver, music values, song overrides.

### Music Overview (editor tool)
A plugin editor tab to see and tune every Music component in one place, without opening Blueprints.
- **Global view:** every Blueprint in the project that has a Music component, with each entry's condition, song, state, layers and effects, editable in place (writes to the Blueprint's component template, marks it dirty). The Music States priority table on top.
- **Level view:** the actors in the open level that have a Music component. **Live during PIE:** rows appear as components register (spawned enemies, picked-up weapons) and show what each one asks for right now, its targets, and which request wins, driven by the subsystem's `OnMusicEvent` / `OnMusicStatusChanged`. Changes made during PIE are lost on stop unless pushed back to the Blueprint ("apply to Blueprint" button).

### Phases
7. Runtime: the unified Music component (targets, entries, pushed tags, attributes, replication).
8. Convert the demo, delete the old classes.
9. Music Overview tool (global view, then level view, then live PIE).
10. Docs (quick start first).

## Status
- [x] Phase 1: done 2026-12-21. Tested in PIE: Forward March kept playing from `Lvl_MusicDemo_BpOnly` into `Lvl_MusicDemo` (bar 3.2 → 3.4 → 4.1 → 5.1, started once at bar 1, the new director took over 0.26 s later); travelling to a level with no director played 3 s and then stopped. No errors. Known: that stop is a hard cut (fix in Phase 2).
  - `UAdaptiveMusicSubsystem` is now a `UGameInstanceSubsystem` + `FTickableGameObject` with its own clock (`GetMusicTime`, replaces world time). It notices level travel (`HandleWorldChanged`: re-checks dedicated server, drops context sources from the old world, rebinds the rest, clears counted tags).
  - The song's audio component and music clock are created with persist-across-level-transition on.
  - `ClearDirectorConfig` keeps the song playing for `LevelChangeGraceSeconds` (new project setting, 3 s) and only then stops; the director component only clears its own config.
  - Components and console commands get the subsystem through `UAdaptiveMusicSubsystem::Get` (game instance).
  - Null stems: the MetaSound generator gives a variant with no wave a silent slot (warning) instead of failing; song validation warns instead of erroring. Runtime never dereferences stem waves.
- [x] Phase 2: done 2026-12-21. Tested in PIE on `Lvl_MusicDemo_BpOnly`: Forward March comes from the `LevelMusic` component (Explore); a spider targeting the player turns Lead on, and its death turns it off; the minotaur's focus song takes over and hands back, and Forward March resumes (bar 3, not bar 1). No new errors.
  - Asset changes: `SONG_ForwardMarch` has a `Music.Layer.Lead` layer (stand-in wave `FM_Guitar`, off by default) and its Transition In now resumes (copied from `MusicDirector_Demo`'s DefaultSongStart, because component song requests use the song's Transition In); `MSS_ForwardMarch` regenerated. `BP_FireSpider` has a `Music` component (Manual, Lead). `BP_MusicDirector` has a `LevelMusic` component (Forward March, Explore, Always). `MusicDirector_Demo`'s DefaultSong is cleared; its global Hurt/Dead rules stay until Phase 3.
  - Generator fix found on the way: with the editor's Git source control on, deleting the old MetaSound could fail half way (a staged `git rm`, then "already exists" or "building failed"). The generator no longer deletes: it moves the loaded old MetaSound to the transient package and saves the new one over the same file.
  - The project's `.gitattributes` had every `.uasset`/`.umap` as Git LFS `lockable`, which made 716 assets read-only after a commit. Locking was turned off at the user's request (`lockable` removed, read-only flags cleared).
  - New `UAdaptiveMusicComponent` (display name "Music"; `Public/AdaptiveMusicComponent.h`): Song, State (Music.State.*), optional Priority and Transition overrides, Layers (Music.Layer.*), Activation (Always / WhilePlayerInside / Manual with `ActivateMusic`, `DeactivateMusic`, `SetMusicActive`; the manual flag replicates).
  - New project setting **Music States** (`MusicStates`: tag → priority; defaults in the project's `DefaultGame.ini`: Explore 0, Puzzle 50, Combat 75, Boss 100). New plugin tags `Music.State.Explore/Puzzle/Combat/Boss`, `Music.Layer.Lead`, `Music.Layer.FX`.
  - Subsystem: registers Music components; song selection adds their requests (priority from the state; ties: most recently activated); the mix turns on their layers after the rules. The director config is optional now (no config = no song rules or global rules). When nothing asks for a song the music fades out (1 s), except within `LevelChangeGraceSeconds` of a level change or while the world tears down, when the old song is held. This replaces the Phase 1 config-clear grace and fixes its hard cut. The debug output and `AdaptiveMusic.Dump` list active Music components.
  - Project: `AMinotaurAIController::bDriveMusicComponents` (on by default) makes the pawn's Manual Music components active while attacking a player and while searching for one it fought; patrol and unpossess (death) turn them off.
  - **After the build:**
    1. Forward March: add a `Music.Layer.Lead` layer (off by default) using `FM_Guitar` as a stand-in, and regenerate its MetaSound.
    2. `BP_FireSpider`: add a Music component (Layers = Music.Layer.Lead, Activation = Manual).
    3. Level song: give `BP_MusicDirector` a Music component (Song = SONG_ForwardMarch, State = Music.State.Explore, Always) and clear `MusicDirector_Demo`'s DefaultSong (keep its global Hurt/Dead rules until Phase 3).
    4. PIE test: Forward March plays; a spider targeting the player adds the lead; it drops when the spider gives up or dies; the minotaur still takes over and gives the music back.
- [x] Phase 3: built and done 2026-12-21. PIE-tested on `Lvl_MusicDemo_BpOnly`: Hunting (ACL, Guitar on), Searching mode (layer state not dumped), giving up (Forward March back), Enraged at 390 HP (Guitar, +3 dB), death (Forward March resumed at bar 7). No new errors.
  - Music component: **Modes** (`FAdaptiveMusicMode`: Name, optional Song, extra Layers, Effect), switched with `SetMusicMode(Name)` (replicated); and an **Effect** (`FAdaptiveMusicEffect`: muffle cutoff, gain dB, optional OnlyLayers) while active. The subsystem uses the mode's song, adds the mode's layers, and applies effects after the rules (lowest cutoff wins, gains add up). The debug output shows each component's mode.
  - **GAS-driven (no music code):** new Activation **While Owner Has Tags** (`ActivationTags`, match any) and per-mode **Owner Tags** (the first matching mode wins and beats `SetMusicMode`). Tags come from `IGameplayTagAssetInterface` on the owner, its components (the ability system component) and a pawn's player state, so the plugin needs no GAS dependency. Checked every `TagCheckInterval` (0.1 s); the component only ticks when it uses tags.
  - Project: `AMinotaurAIController` no longer touches the music. While fighting a player it sets loose tags on the pawn's ability system: `Enemy.Minotaur.Hunting` while attacking, `Enemy.Minotaur.Searching` while searching for a player it fought, plus new `Enemy.Minotaur.Enraged` at or below `EnragedHealthFraction` (0.5) (checked on each state change and the tick after each hit; cleared on unpossess). `bSetStateTags` turns it off.
  - Decision: the player's Hurt and Dead stay as director global rules. The user chose (2026-12-21) to keep both push (C++ or Blueprint; the Blueprint-only character is push) and GAS pull for the player, and to trim later if that simplifies things. **Use GAS wherever possible**: it keeps the wiring simplest.
  - Bug found in testing: `MusicStates` in `DefaultGame.ini` was written as `+MusicStates=` array lines, so the map loaded empty and every state had priority 0 (the minotaur only won the tie as the newest request). Rewritten as a single-line map. Verified after a restart: the minotaur's request has `prio=100` and the level song `prio=0`.
  - **Done after the build:**
    1. `BP_CosmicMinotaur`: remove the `MusicFocus` component; add an `AbilitySystemComponent` and a `Music` component: Song = SONG_AlienCrashLanding, State = Music.State.Boss, Activation = While Owner Has Tags (Enemy.Minotaur.Hunting, Enemy.Minotaur.Searching). Modes, in this order: Enraged (Owner Tags = Enemy.Minotaur.Enraged; Layers = Music.Layer.Guitar; Effect GainDb +3 as a stand-in for a more intense take), Hunting (Owner Tags = Enemy.Minotaur.Hunting; Layers = Music.Layer.Guitar), Searching (Owner Tags = Enemy.Minotaur.Searching; no extra layers).
    2. `SONG_AlienCrashLanding`: remove its focus-tag rules (Hunting: Guitars in), now done by the modes. The close-range Guitars +4 dB rule (focus value EnemyDistance) is dropped with the focus component.
    3. PIE test: the minotaur hunting gives ACL with Guitars; losing the player gives Drums only; below 400 HP gives Enraged (Guitars, +3 dB); death hands Forward March back (resumed).
- [x] Real songs (2026-12-21, between Phases 3 and 4): imported `Music_Stems/` as `SONG_GnawingTruth` (level, Explore) and `SONG_SawingTruth` (minotaur, Boss), 94 BPM 4/4, layers Drums / Bass / Guitar (heavy guitars) / Lead (solo). Sawing Truth's solo uses its own project tag `Music.Layer.Solo` (not Lead), so the spiders' Lead requests skip it; a Player-side rule `Player.Weapon.Launcher` → Solo turns it on (its Driver is Player so the rule runs). Tested: minotaur + hunting spider without the launcher = no solo; with it = solo. Fire Spiders: their shared AI controller no longer drives Music components, so `BP_FireSpider` got an ability system component and its Music component is now While Owner Has Tags (`Enemy.Minotaur.Hunting/Searching`). PIE-tested: unarmed Drums+Bass, pistol adds Guitar, spiders add Lead (stays on while any spider hunts), minotaur gives Sawing Truth with Guitar, launcher adds Lead, death returns to Gnawing Truth.
  - Follow-up idea: the state tags are called `Enemy.Minotaur.*` but spiders use them too; a generic `Enemy.State.Hunting/Searching/Enraged` would read better (C++ default change, needs a build).
  - 2026-12-22 (user): `Enemy.Minotaur.Hunting` renamed to `Enemy.Hunting` (native tag `MusicDemoTags::Enemy_Hunting`). BP_FireSpider and BP_CosmicMinotaur were loaded through a temporary tag redirect and re-saved; the redirect is gone. Searching/Enraged unchanged. Needs a build.
- [x] Phase 4 (stingers): built and done 2026-12-22. `SONG_SawingTruth` Start Stinger = `ST_Stinger` (+ `ST_StingerTempoMap`, wait on). PIE: the minotaur targets the player → "Stinger ST_Stinger", Sawing Truth starts 2.55 s later. After a lead-in the song now starts with no fade-in (Live Coding), so it lands on the downbeat.
  - New `FAdaptiveMusicStinger` (Sound, optional TempoMap MIDI for its musical length, Wait For Stinger, VolumeDb). Songs get optional **Start Stinger** and **Finish Stinger** (category Song > Stingers). Nothing happens when Sound is empty.
  - Playback: when the music switches from song A to song B, A's finish stinger plays (**only if B is lower priority than A**, per the user: a finish stinger means the song ended, not that it was interrupted), then B's start stinger. With Wait For Stinger, the next thing waits for the stinger's length (MIDI length, else the sound's duration): A fades out at once (its Transition fade-out), and B starts when the stingers end. If the wanted song changes during that wait, the delayed start is dropped and the stingers ring out. When nothing wants a song, the playing song's finish stinger plays as it fades. Stingers use the music sound class, persist across level changes, and stop with all music. The old `FAdaptiveMusicTransition::Stinger` still works (plays with the song start).
  - **After the build:** `SONG_SawingTruth` Start Stinger = `ST_Stinger` (TempoMap `ST_StingerTempoMap`, 1 bar at 94 BPM = 2.55 s, Wait For Stinger on). PIE test: the minotaur spots the player → stinger, Gnawing Truth fades, Sawing Truth starts after 2.55 s; he loses the player during the lead-in → it's dropped cleanly.
- [x] Music HUD (2026-12-22, user request): built and PIE-tested; then slimmed down (below, needs a build).
  - The subsystem keeps a **music log** (`FAdaptiveMusicEvent`, `OnMusicEvent`, `GetRecentMusicEvents`): wanted-song changes with the reason and priority, songs starting (from the top or resumed at bar N), stingers and lead-in waits, layers on/off with who asked (rule names, Music component owners and modes), muffle/volume changes, player tags added/removed, Music components turning on/off or changing mode. `Private/AdaptiveMusicSubsystem_Events.cpp`.
  - **Delegates (per the user: everything event-driven, usable for debugging and later code):** `OnMusicEvent(FAdaptiveMusicEvent)` for every log line, and `OnMusicStatusChanged(FAdaptiveMusicStatus)`, fired at most once per tick only when something changed (playing/wanted song, next switch, bar, section, layer on/off/muffle/volume/pending, Music components, player tags). `FAdaptiveMusicStatus` is the full snapshot (playing song, wanted song, reason, priority, section, bar, next song + when, per-layer status with cause, per-request status with "wins", idle count, player tags); `GetMusicStatus()` returns it on demand. All BlueprintAssignable / BlueprintPure.
  - `UAdaptiveMusicHUDWidget` (built in code, top-right corner, input-transparent) **only listens to `OnMusicEvent`**. Slimmed down per the user (2026-12-22): a short feed, newest line on top, up to `MaxLines` (5) lines, each gone after `LineLifetime` (5 s, fades in the last second), `FontSize` 16. Each line is one change and its reason: "GT_HeavyGuitars added because Player.Weapon.Pistol (rule "Armed: …")", "GT_SoloGuitar removed because FireSpider_1 lost Enemy.Minotaur.Hunting", "SawingTruth plays because CosmicMinotaur has Enemy.Minotaur.Hunting (Boss), priority 100", "ST_Stinger played because SawingTruth starts". Layers are named by their stem (the playing variant's wave). Detail lines (tags, Music components on/off, start position, stinger waits) are hidden unless `bShowDetailLines`. All of these are EditAnywhere / BlueprintReadWrite: tune them in a Widget Blueprint child set as `MusicHUDWidgetClass`. **Needs a full build.**
  - Log order is cause first: tag and Music component changes are logged before the song is picked, then the song, stinger and layer changes. Tag lines only appear for tags some music rule reads (no jump/fall noise).
  - On/off: Project Settings > Adaptive Music > Debug > **Show Music HUD** (the demo sets it in `DefaultGame.ini`), or `AdaptiveMusic.HUD 1/0/-1`. A custom widget class can replace it (`MusicHUDWidgetClass`).
- [ ] Phase 5
- [ ] Phase 6
- [x] Phase 7 (unified Music component): built and done 2026-12-22.
  - Deleted: AdaptiveMusicDirectorComponent, AdaptiveMusicDirectorConfig, AdaptiveMusicFocusComponent, AdaptiveMusicPlayerComponent, AdaptiveMusicContextSource, AdaptiveMusicRuleEvaluator, AdaptiveMusicTags (layer locks and Music.Value.* tags); song Driver, Layer Rules, Lock Tags, Ignore Global Rules; project `MusicContextSource_AbilitySystem`, `Music.Value.EnemyDistance`.
  - `UAdaptiveMusicComponent` (Music): **Targets** (owner chain to a player = that player automatically; otherwise `AddMusicTarget` / `RemoveMusicTarget` / `ClearMusicTargets`, stored as replicated player states; no targets = silent). **Entries** (additive): When (Always / Owner Has Tags / Manual), Blocked By Tags, Attribute Checks (GameplayAttribute compared to a value, optionally divided by another attribute, e.g. Health < 0.3 of MaxHealth), Only In Levels; then Song + State (optional Priority / Transition), Layers, Effect, Only In Songs, Quantization (Beat), Fade Time. Pushed tags (`AddMusicTag` / `RemoveMusicTag`, counted, replicated). A player's own things are evaluated on their machine, everything else on the server (`ActiveEntryBits` replicates).
  - Subsystem: the local player's tags are read every tick (controller, pawn, player state, ability system, plus tags pushed into Music components of their own things). Song = highest-priority active entry with a song among the components playing for the local player (ties: most recent). Mix = song defaults, then every active entry's layers and effects (lowest cutoff, gains add), then variant suppression.
  - Project: the minotaur controller makes the player it fights the target of the pawn's Music components (`bTargetMusicAtPlayer`), state tag properties renamed `HuntingTag` / `SearchingTag` (property redirects); the push character pushes into the controller's Music component (health value dropped); the GAS character no longer registers anything. CoreRedirect: `AdaptiveMusicPlayerComponent` → `AdaptiveMusicComponent`, so the three player controllers keep their component.
- [x] Phase 8 (convert the demo): done 2026-12-22.
  - Entries: the three player controllers' `MusicPlayer` component (a Music component through the redirect): Level music (Always → SONG_GnawingTruth, Explore), Armed (`Player.Weapon` → Guitar), Launcher (`Player.Weapon.Launcher` → Solo), Hurt (`Player.State.Hurt` → muffle 1000 Hz), Dead (`Player.State.Dead` → muffle 400 Hz, Immediate). `BP_CosmicMinotaur`: Fighting (Hunting/Searching → SONG_SawingTruth, Boss), Hunting (→ Guitar), Enraged (→ Guitar, +3 dB). `BP_FireSpider`: Hunting (Hunting/Searching → Lead). `BP_FireSpiderAIController` is a child of `AMinotaurAIController`, so spiders target the player with no extra work.
  - `BP_MusicDirector` lost its `LevelMusic` component (the actor is empty now; still placed in `LI_MusicDemoArena`). `BP_MusicCharacter_BpOnly`: Set/Clear Music Value nodes and the `HealthPctValue` variable removed; it compiles clean.
  - PIE on `Lvl_MusicDemo_GAS`: every step logged with the right cause (see the GDD change log). `Lvl_MusicDemo` and `Lvl_MusicDemo_BpOnly`: level song, pistol Guitar, Hurt muffle.

- [x] Phase 9 (Music Overview tool): built and tested 2026-12-22. Global view lists the 5 Blueprints and their entries; selecting a row shows the component (header "BP_X . Music (Blueprint)"); Music States expands. Level view in PIE on `Lvl_MusicDemo_GAS`: live ON / ON, wins, Plays for (the local player shows as "You"), inactive entries dimmed, status line with the song and player tags. Apply to Blueprint copied a changed PIE spider entry into `BP_FireSpider` (then restored). Not yet tried by hand: editing a value in the details panel (Global), double-click to open or frame.
  - `AdaptiveMusicEditor/Private/SAdaptiveMusicOverview.h/.cpp`, a nomad tab "Music Overview": Tools > Adaptive Music > Music Overview (also Window > Tools).
  - Table, one row per entry: Owner, Entry, When (tags, blocked tags, attribute checks, levels), Song (State), Priority (from Music States or the override), Layers, Effect. A filter box. Selecting a row shows that component's Music settings in a details panel on the right (only the Music properties); double-click opens the Blueprint (Global) or selects and frames the actor (Level, editor world).
  - **Global:** Blueprints that reference `/Script/AdaptiveMusic` (asset registry) plus loaded ones; their SCS templates, inherited overrides and C++-created components. Edits dirty the Blueprint and update its placed actors.
  - **Level:** Music components in the editor level, or the running game while playing; rescans every 0.25 s when components spawn or die, Play starts or stops, or an entry count changes. Extra columns: Plays for (own player + targets) and Now (ON / ON, wins); entries that don't apply are dimmed. A status line shows the song playing, why, and the player's tags. **Apply to Blueprint** copies the selected instance's entries to the template it came from (undoable; save the Blueprint).
  - A collapsible Music States section edits the priority table (saved to the project's DefaultGame.ini).

- [x] Phase 10 (docs): 2026-12-22. Plugin `README.md` rewritten around Music components with a quick start first (enable, song, Music States, player entries, tags, enemies with targets, Music Overview / HUD), then the model, entries, tags, multiplayer, songs, the overview, debugging, settings and troubleshooting. `Docs/MusicDemo_TwoWays.md` rewritten for the demo's entries and the three ways (GAS pull, C++ push, Blueprint push) plus enemy targets.
  - Gap noted in the README: entries can't switch a layer's variant or jump to a section (the old rules could). Closed by Phase 11.

- [x] Phase 11 (old-rule gaps, user request 2026-12-22: "I want everything, 1-4"): built and PIE-tested 2026-12-22 on `Lvl_MusicDemo_GAS`.
  - Tests: crouch → "GT_MutedHeavyGuitars replaces GT_HeavyGuitars because Player has Player.State.Crouching (Crouched)", stand → back. Minotaur Hunting (Hold For 2 s) let go 1.9 s after its tag was removed. Go To Section: with Gnawing Truth split in memory into Main 1–12 / Phase2 13–24 (reloaded from disk afterwards), a Manual entry jumped from bar 4 to Phase2 on the next bar. Layers Off: not tried in PIE (no demo entry uses it).
  - Fix found in testing (Live Coding): playback never restarts the section already playing, but the log said "Jump to Main" anyway. It now logs "Already in Main, no jump (…)" as a detail line instead.
  - Done after the build: `CrouchAction` = `IA_Crouch` on BP_MusicCharacter / _GAS; BpOnly graph crouch (IA_Crouch → Crouch / Un Crouch, On Start / End Crouch → `SetPushedTag(CrouchTag)`, Can Crouch on); "Crouched" entry on the 3 player controllers; `GT_MutedHeavyGuitars` (user's stem) as Gnawing Truth's Guitar `PalmMuted` variant, MetaSound regenerated; Sawing Truth Finish Stinger = `ST_OutroStinger` + `ST_OutroStingerTempoMap` (user's files, wait on; Gnawing Truth waits 4.53 s then resumes); minotaur Hunting Hold For 2 s. `BPC_PlayerNoise` (footsteps) added to the 3 music characters with a crouched scale (see `Docs/Gameplay_Reference.md` §2.1).
  - Fix after user report (Live Coding, `ResolveStartBar`): a Resume landing in the last `MinResumeBarsLeft` (2) bars of a looping section now starts the section over. Before, Gnawing Truth resumed at bar 24/24 after the boss outro and looped to bar 1 ~2.5 s later, which sounded like a restart. PIE: fight from bar 23 → after the outro, "Playing GnawingTruth from the top".
  - User request 2026-12-22: Resume Snap default None → **Section** (header; built, verified: new Start Options default to Section, PIE fight from bar 11 → Gnawing Truth from the top); Section with no section at the remembered bar now goes to bar 1 (.cpp, Live Coded). `SONG_GnawingTruth` was explicitly Bar; set to Section and saved.
  - Idea: `FAdaptiveMusicLayerStatus` has no variant field, so Get Music Status can't say which take a layer plays (the log does).
  - Entry fields: **Hold For** (s; keeps an entry applying after its conditions drop, `ApplyHold` in the component, so it also holds on the server for replicated bits), **Layers Off** (off wins over any on), **Variants** (`FAdaptiveMusicVariantChoice` Layer + Variant; picks what an enabled layer plays, never turns it on; conflicts: higher entry priority, then most recent), **Go To Section** (jumps once when the entry starts applying, or when a song with that section starts while it applies; uses the entry's Quantization).
  - Log/HUD: new event kinds Variant ("FM_PalmMuted replaces GT_HeavyGuitars because …") and Section ("Jump to Chorus because …"); layer lines name the Layers Off entry ("… removed because …" / "… back because … ended"). Music Overview: When shows "hold Ns", Song shows "go to X", Layers shows "+Guitar, -Drums, Guitar: PalmMuted".
  - Demo: crouch (`Player.State.Crouching`, C or Left Ctrl, `IA_Crouch` in `IMC_MusicDemo`) on both C++ characters (`CrouchAction`, `CrouchTag`; GAS sets a loose tag, push pushes into the controller's Music component).

## Todo (cleanup)
- [ ] Rename the player controllers' `MusicPlayer` component to `Music` (BP_MusicDemoPlayerController, _BP, _GAS; the BpOnly character's graph casts to it).
- [ ] Remove the stale `MusicFocus` instance data on the minotaur placed in `Lvl_FirstPerson`.
- [ ] Delete the now-empty `BP_MusicDirector` (placed in `LI_MusicDemoArena`), or give it a new job.
- [ ] Music Overview ideas: clicking a row could expand that entry in the details panel; the Music States map could be a small inline table instead of a collapsed map.
