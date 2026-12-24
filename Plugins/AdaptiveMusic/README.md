# Adaptive Music

Layered adaptive music for Unreal Engine 5.9, built on Harmonix. Anything in the game that wants to change the music
gets an **Adaptive Music component** and says, in a list of entries, *when* it wants *what*: a song, some layers, a muffle.
Changes land on the beat.

## Quick start

1. **Enable the plugin** (Edit > Plugins > Audio > Adaptive Music) and restart.
2. **Make a song.** Create an *Adaptive Music Song Definition* data asset: a MIDI tempo map, and one layer per
   instrument (`Music.Layer.Drums`, `Music.Layer.Guitar`...) with its stem wave. Turn on **Start Enabled** for the
   layers that always play. Save it: its music MetaSound (`MSS_<Song>`) is generated next to it.
3. **Check the priorities.** The plugin ships four Music States with default priorities: `Music.State.Explore` 0,
   `Music.State.Puzzle` 50, `Music.State.Combat` 75, `Music.State.Boss` 100. Change them, or add your own
   `Music.State.*` tags, in Project Settings > Plugins > Adaptive Music > **Music States**. (C++:
   `AdaptiveMusicTags::State_Explore` and so on, in `AdaptiveMusicTags.h`.)
4. **Give the level its music.** Create an *Adaptive Music Level Settings* data asset: Song = your song, State =
   `Music.State.Explore`. In Project Settings > Adaptive Music > **Level Music**, map your level to it (or set it as
   **Default Level Music** for every level). Press Play: the song plays.
5. **React to the player.** Add an *Adaptive Music* component to your PlayerController Blueprint and give it entries:

   | Name | When | Tags | Asks for |
   |---|---|---|---|
   | Armed | Owner Has Tags | `Player.Weapon` | Layers: `Music.Layer.Guitar` |
   | Hurt | Owner Has Tags | `Player.State.Hurt` | Effect: Muffle, 1000 Hz |

   The tags come from the player's ability system if you use GAS (nothing else to do), or from **Add Music Tag** /
   **Remove Music Tag** on the component if you don't.
6. **Let enemies join in.** Give the enemy an Adaptive Music component with an entry (When = Owner Has Tags `Enemy.Hunting`,
   Song = your boss song, State = `Music.State.Boss`). When it engages a player, call **Add Music Target(player)**
   on it; when it gives up, **Remove Music Target**. Its song wins over the level song (Boss 100 > Explore 0), and
   the level song comes back when it stops asking.
7. **See it.** Tools > **Music Overview** shows the Music States and every Adaptive Music component and entry in one
   table (live while playing).
   Project Settings > Adaptive Music > **Show Music HUD** prints what the music does and why, in game.

## The model

- A **song** is a set of **stems** that loop together, in sync, for as long as the song plays. Stems are grouped
  into **layers** (Drums, Bass, Guitar...). A layer is on or off and plays one **variant** (a stem) at a time.
  Every stem keeps running, so a layer that comes back is exactly in time.
- **Songs are purely musical.** They hold no gameplay logic: which song plays and which layers are on is decided by
  Adaptive Music components.
- A level's own song comes from its **Adaptive Music Level Settings** asset (see Level music below).
- An **Adaptive Music component** can sit on any actor: the player controller or pawn (weapon layers, hurt
  muffle), an enemy, a weapon, a trigger box. It has a list of **entries**; every entry that applies adds its
  request (they add up, nothing is exclusive).
- **Song choice:** of all the entries that apply and ask for a song, the highest priority wins (from its Music
  State, or the entry's own priority). Ties go to the most recent. When the winner stops asking, the next one plays
  again.
- **Mix:** on top of the playing song's defaults, every applying entry turns on its layers and applies its effect.
  Layers the song doesn't have are ignored. Muffles take the lowest cutoff, volume changes add up.

## Level music

An *Adaptive Music Level Settings* data asset holds a level's music: **Song**, **State** (its priority comes from
Music States), and, under Advanced, a priority or transition override. It plays like any other song request, so an
enemy's higher-priority song wins over it and the level song comes back after.

Which asset a level uses, first match wins:

1. **The game state**, if it implements *Adaptive Music Level Settings Provider* (Class Settings > Interfaces) and
   its **Get Adaptive Music Level Settings** returns an asset. Use it to pick the music per game mode or in code.
   The game state exists on every machine, so clients get the same answer. It's asked every tick, so it can change
   during play; return nothing to fall back to the Project Settings.
2. Project Settings > Adaptive Music > **Level Music**: level -> asset.
3. Project Settings > Adaptive Music > **Default Level Music**.

The Music Overview's Level view shows which asset the open level uses and where it came from. The music log says it
too ("Level music is LM_Forest (Forest), from Project Settings").

## Adaptive Music components

The component's class is `UAdaptiveMusicComponent`; in Add Component it's **Adaptive Music**, and a new one is named
`AdaptiveMusic`.

### Who it plays for

- A **player's own things** play for that player automatically: the player controller, the pawn, the player state,
  and anything owned by them (a picked-up weapon whose owner is the pawn).
- **Anything else** plays for the players added with **Add Music Target** (a pawn, controller or player state):
  an enemy when it engages a player, a hallway's trigger box on overlap. **Remove Music Target** /
  **Clear Music Targets** undo it.
- With nobody to play for, a component does nothing.

### Entries

Each entry is "when -> ask":

| When | |
|---|---|
| **When** | **Always**; **Owner Has Tags** (any of **Tags**; a parent tag such as `Player.Weapon` matches its children); or **Manual** (between **Activate Music** and **Deactivate Music**) |
| **Blocked By Tags** | Never applies while the owner has any of these, e.g. "Hunting but not Enraged" |
| **Attribute Checks** | GAS attributes of the owner, e.g. `Health < 0.3` of `MaxHealth` (all must hold) |
| **Only In Levels** | Only in these maps |
| **Hold For** | Keeps applying this many seconds after its conditions stop (0 = off). Stops music flickering when a tag drops for a moment, e.g. an enemy that loses sight of the player |

| Ask | |
|---|---|
| **Song** + **State** | Song to ask for and its Music State (priority). Optional **Priority** and **Transition** overrides |
| **Layers** | Layers to turn on in whatever song plays |
| **Layers Off** | Layers to turn off, even if another entry or the song turns them on (off wins) |
| **Variants** | Layer + Variant pairs: play that variant of the layer instead of its default, e.g. `Guitar: PalmMuted` while crouched. Doesn't turn the layer on. When two entries pick variants for one layer, the higher priority entry wins, then the most recent |
| **Go To Section** | Jump to this section once, when the entry starts applying (or when a song with that section starts while it applies). Nothing happens if that section is already playing |
| **Effect** | **Muffle** (low-pass cutoff in Hz) and/or **Gain dB**, optionally only on some layers |
| **Only In Songs** | Layers, Layers Off, Variants, Go To Section and Effect only while one of these songs plays |
| **Quantization**, **Fade Time** | When these changes land (Beat by default; Immediate, Bar, Phrase, Section End). For a Go To Section entry, Bar usually sounds best |

**Name** each entry: the music HUD and log say "GT_HeavyGuitars added because Player has Player.Weapon.Pistol
(Armed)".

### Where the tags come from

The owner's tags are read every **Check Interval** (0.1 s):
- from any component that owns gameplay tags (an **ability system component**) on the owner;
- for a pawn, also from its player state; for a controller, also from its pawn and player state;
- plus the tags added with **Add Music Tag** on the component (counted: every Add needs a Remove).

So with GAS there's no music code: put loose tags (or tags granted by effects and abilities) on the ability system,
and the entries read them. Without GAS, push tags with Add Music Tag / Remove Music Tag. A pawn that pushes into its
controller's component must remove its tags when it dies, because the controller outlives it.

### Multiplayer

- Music plays on each client, for its own player. Dedicated servers skip it; listen servers play it for the host.
- A player's own things are evaluated on that player's machine. Everything else is evaluated on the **server**
  (where its tags and attributes are reliable), and only the result replicates. Call Add Music Target, Add Music
  Tag and Activate Music on the server for those.
- Targets replicate, so each client knows which enemies are after its player and hears only those.

## Songs

An *Adaptive Music Song Definition* contains:

- **Song Tag** (optional): a `Music.Song.*` name for your own code to tell songs apart. The plugin doesn't use it.
- **Tempo Map**: a Harmonix MIDI file with the song's tempo and time signature (tempo changes and mixed meters
  work). Required by the MetaSound generator. Bpm / Beats Per Bar / Beat Type only describe the song.
- **Layers**: Layer Tag, Variants, Start Enabled, Default Variant, Default Cutoff Hz, Default Gain dB.
- **Variants**: Variant Tag, Wave, Gain dB, and optional **suppression**: while this variant plays, Suppress Layers
  are muted (or ducked by Suppress Gain dB). Example: a guitar stem with drums baked in suppresses the Drums layer.
- **Sections**: Section Tag, Start Bar (1-based), Length Bars, Loop, Next Section. **Start Section** picks where the
  song starts.
- **Transition In**: how the song starts when it becomes the current one: Quantization, Fade Out / Fade In time,
  Start Options (**From Start**, **Resume** where it was last left, a **Section**, or a **Bar**).
  Resume Snap says where a resumed song comes back in: **Section** (default) = the start of the section it was
  last in, or the start of the song if it has no sections; **Bar** = the start of the bar it was last in (in the
  last 2 bars of a looping section, the start of that section, so it doesn't play a few seconds and jump back).
- **Start Stinger** / **Finish Stinger** (optional): a one-shot sound when the song starts, or when it ends and a
  lower-priority song (or silence) takes over. **Wait For Stinger** delays the next song by the stinger's length
  (from its tempo map MIDI, else the sound's duration), so a lead-in lands on the downbeat.
- Volume dB, Bars Per Phrase (for Phrase quantization).

**Stems** must all have the same length and be loop-aligned to the tempo map (export them from the same DAW range,
starting at bar 1). Validation warns above **Stem Warning Threshold** stems (48). `Loading Behavior = Retain On
Load` on stems avoids cold decoders.

**The generated MetaSound** (`MSS_<Song>`, next to the song) is built from the stems and tempo map. Saving a song
regenerates it when layers, variants, waves or the tempo map changed (a song without a tempo map or any stem wave yet
is left alone); a notification says so. Turn that off with Project Settings > Adaptive Music > **Regenerate MetaSound
On Save**. By hand: right-click the song > **Generate Music MetaSound** (skips songs that are up to date) or **Force
Regenerate**; **Tools > Adaptive Music > Regenerate All Songs** does every song. Data validation warns "MetaSound out
of date".

**Tags.** The plugin ships the four Music States and a few example tags: layers (`Music.Layer.Drums`, Bass, Guitar,
Synth, Strings, Pad, Perc, Choir, Lead, FX), variants (`Music.Variant.A`, `B`) and sections (`Music.Section.Intro`,
`Main`, `Outro`). Add your own under the same roots in Project Settings > Gameplay Tags.

## Music Overview (editor)

**Tools > Music Overview**: every Adaptive Music component in one table, one row per entry (When, Song, Priority,
Transition, Layers, Effect). Click a row to edit its component on the right, with that entry opened.
- **Music States** (at the top): the priority table, State | Priority, highest first. Change a priority, swap a
  state, remove one, or add one with **Add state**. It's the same table as Project Settings > Adaptive Music.
- **Transition** column: how the entry's song switches in (when, fades, where it starts, stinger), and where that
  comes from: the **entry override** or the **song's Transition In**.
- **Global**: every Blueprint in the project with an Adaptive Music component. Edits change the Blueprint.
- **Level**: the actors in the open level; while playing, the running game, live: which entries apply now (**ON**),
  whose song wins, who each plays for. The header shows the level music, where it came from, and its transition
  (the **level asset override** or the song's Transition In). **Apply to Blueprint** copies an instance's entries to
  its Blueprint, so tuning done while playing can be kept.
- **Bookmarks**: click the star at the start of a row to bookmark it, then tick **Bookmarked only** to see just
  those, e.g. the few things you're working on in one part of a level. The Global view bookmarks Blueprints, the Level
  view bookmarks actors. In the Level view, actors made from a bookmarked Blueprint show up too (dimmer star), which
  covers enemies spawned while playing. Bookmarks are per user (`Saved/Config/.../EditorPerProjectUserSettings.ini`).

## Debugging

| | |
|---|---|
| **Music HUD** | Project Settings > Adaptive Music > Debug > **Show Music HUD**, or `AdaptiveMusic.HUD 1/0` (-1 = back to the setting). A short feed in the top-right corner: "BossTheme plays because Ogre has Enemy.Hunting (Fighting), Boss, priority 100". Tune it in a Widget Blueprint child of `AdaptiveMusicHUDWidget` (Max Lines, Line Lifetime, Font Size, Show Detail Lines) set as **Music HUD Widget Class**. |
| `AdaptiveMusic.Debug 1` | On-screen state: song, section, bar.beat, active Adaptive Music components and entries, player tags, each layer and why it's on. |
| `AdaptiveMusic.Dump` | Logs the same once (`LogAdaptiveMusic`). |
| Delegates | On the subsystem (`Get Adaptive Music Subsystem`): **On Music Event** (every log line, with kind and text), **On Music Status Changed** (full snapshot, at most once per tick), On Song Changed, On Section Changed. **Get Music Status** / **Get Recent Music Events** on demand. |

## Project settings

Project Settings > Plugins > Adaptive Music: **Music States** (priorities), **Music Sound Class** (so your volume
settings apply), **Level Change Grace Seconds** (3 s: the old song keeps playing while the next level's Music
components load; then, with no request, it fades out), **Level Music** / **Default Level Music**, **Regenerate MetaSound On Save**, **Stem Warning
Threshold**, **Show Music HUD**, **Music HUD Widget Class**.

## Requirements

- Unreal Engine 5.9; the **Harmonix**, **Metasound**, **GameplayAbilities** and **GameplayTagsEditor** plugins
  (enabled as dependencies).
  GAS is only *used* if your actors have ability systems; tags pushed with Add Music Tag work without it.

## Troubleshooting

- **Nothing plays.** Nothing asks for a song: check the level has level music (the Music Overview's Level view shows
  it; Project Settings > Adaptive Music > Level Music, or the game state's provider), or that some Adaptive Music
  component has an entry with a Song that applies (**Music Overview > Level** while playing shows which entries are
  ON). On a dedicated server music is off by design.
- **An enemy's entries never apply.** It has no target: call Add Music Target with the player it engages (on the
  server). Music Overview shows "Plays for: nobody".
- **A tag entry never applies.** The tag must be on the owner (its ability system, or Add Music Tag on this
  component), and for server-evaluated components it must exist on the server. The Music HUD with Show Detail Lines
  lists player tag changes.
- **"MetaSound out of date" / silence after editing a song.** Save the song (or right-click > Generate Music
  MetaSound). A song with no tempo map or no stem waves isn't generated.
- **Stems drift or click at the loop point.** Stems must be as long as the tempo map's loop and aligned to bar 1.
- **A Variants or Go To Section ask does nothing.** The current song has no such variant on that layer, or no such
  section. Variants only change what an enabled layer plays.
