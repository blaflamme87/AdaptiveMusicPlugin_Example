# Adaptive Music

Layered adaptive music for Unreal Engine 5.9, built on Harmonix. Gameplay pushes gameplay tags and values
in; rules turn them into music changes that land on the beat.

## The model: a DJ table

- A **song** is a set of **stems** that all loop together, in sync, for as long as the song plays.
- Stems are grouped into **layers** (Drums, Bass, Guitar, ...). Each layer has one or more **variants**
  (different patterns of that instrument). A layer is on or off, plays exactly one variant at a time, and
  has a low-pass cutoff and a gain trim.
- **Rules** read the music context (gameplay tags and named float values) and change the mix: turn layers
  on/off, swap variants (a gain crossfade, since every stem keeps running), filter, change gain, jump to
  a **section** of the song, or switch to another song.
- Changes are **quantized**: Immediate (default), next Beat, Bar, Phrase, or SectionEnd.
- A **focus** (a boss) can take over the music for the players it is engaged with.

Because every stem keeps playing, a layer that comes back is exactly in time, and a variant swap never
restarts anything.

## Requirements

- Unreal Engine 5.9.
- The **Harmonix** and **Metasound** engine plugins (enabled automatically as dependencies; Harmonix is
  Experimental).
- No other dependencies: no Gameplay Ability System, no game framework requirements.
- Music runs on clients only. On a dedicated server the subsystem stays inactive.

## Setup

1. **Enable the plugin** (Edit > Plugins > Audio > Adaptive Music) and restart. Optionally pick the sound
   class for music in **Project Settings > Plugins > Adaptive Music > Music Sound Class** (so your volume
   settings apply).
2. **Add `AdaptiveMusicPlayerComponent` to your PlayerController** Blueprint. This is where gameplay pushes
   music tags and values.
3. **Give the music a director config.** Create an *Adaptive Music Director Config* data asset (default song,
   song rules, global layer rules), then either:
   - add an `AdaptiveMusicDirectorComponent` to any actor in the level (or the GameState) and set its
     Director Config, or
   - call `SetDirectorConfig` on the Adaptive Music subsystem (`Get Adaptive Music Subsystem` node) from
     Blueprint, e.g. in the GameMode or level Blueprint.
4. **Author a song** (*Adaptive Music Song Definition* data asset): layers, variants, sections, tempo map.
   Then right-click it in the Content Browser > **Generate Music MetaSound**. This builds `MSS_<SongName>`
   next to the song. Write your rules in the director config (or in the song for song-only rules).
5. **Push gameplay into the music** through the player component:

   | Gameplay event | Blueprint |
   |---|---|
   | Rifle equipped | `Get Component by Class (AdaptiveMusicPlayerComponent)` > `Add Music Tag (Equipment.Weapon.Rifle)` |
   | Rifle unequipped | `... > Remove Music Tag (Equipment.Weapon.Rifle)` |
   | Health changed | `... > Set Music Value (Music.Value.HealthPct, Health / MaxHealth)` |
   | Player respawned | `... > Clear Music Value (Music.Value.HealthPct)` (optional) |

   Tags are **counted**: two `Add Music Tag` calls need two `Remove Music Tag` calls. You can call these on the
   owning client (applied locally) or on the server (replicated to the owning client only), so push from
   wherever the event happens.

Bosses: see [Focus (bosses)](#focus-bosses). Advanced pull-based input: see [Context sources](#context-sources-advanced).

## Songs

An *Adaptive Music Song Definition* contains:

- **Tempo Map**: a Harmonix MIDI file asset that provides tempo and time signature (tempo changes and mixed
  meters are supported, e.g. 7/4 + 6/4). Export one from your DAW with the song's tempo track. The MetaSound
  generator currently **requires** a tempo map. `Bpm` / `BeatsPerBar` / `BeatType` are only used to describe
  the song.
- **Layers**: `LayerTag` (e.g. `Music.Layer.Drums`), `Variants`, `bStartEnabled`, `DefaultVariant`,
  `DefaultCutoffHz`, `DefaultGainDb`, `LockTags`.
- **Variants**: `VariantTag` (e.g. `Music.Variant.A`), `Wave`, `GainDb`, and optional **suppression**:
  `SuppressLayers` + `SuppressGainDb`. While this variant is audible, the listed layers are muted (or ducked
  by that many dB). Example: a heavy guitar stem with drums baked in suppresses the Drums layer. When the
  guitar stops, the drums come back exactly where they would be.
- **Sections**: `SectionTag`, `StartBar` (1-based), `LengthBars`, `bLoop`, `NextSection`. A looping section
  repeats until a rule jumps elsewhere; a non-looping one continues into `NextSection`. `StartSection` picks
  where the song starts. Sections are always defined here (MIDI markers are not read).
- **Driver**: `Player` (player-side rules drive the song) or `Focus` (a boss owns it, see below).
- `LayerRules` (rules that only apply while this song plays), `bIgnoreGlobalRules`, `TransitionIn` (how the
  song starts when it becomes the current one), `VolumeDb`, `BarsPerPhrase` (for Phrase quantization).

**Stems.** All stems of a song must have the **same length** and be **loop-aligned** to the tempo map (export
them from the same DAW range, starting at bar 1). Every stem decodes continuously, so validation warns above
48 stems per song (Project Settings > Plugins > Adaptive Music > Stem Warning Threshold). Consider
`Loading Behavior = Retain On Load` (or Prime On Load) on stems so seeks never hit a cold decoder.

**Regenerate after changes.** The generated MetaSound is a build product of the song's stems and tempo map.
After changing layers, variants, waves or the tempo map, right-click the song > **Generate Music MetaSound**
(skips songs that are up to date) or **Force Regenerate Music MetaSound**. **Tools > Adaptive Music >
Regenerate All Songs** does every song in the project (the entry is in the Level Editor's Tools menu, near the
bottom). From code or Python: `UAdaptiveMusicEditorLibrary::GenerateSongMetaSound(Song, bForce, OutMessage)`.
Data validation warns "MetaSound out of date" when a song needs regenerating.

## Rules

Layer rules live in the director config (`GlobalLayerRules`, any song) or in a song (`LayerRules`). A rule:

- **Matches** on a `TagQuery` plus optional `ValueConditions` (`Music.Value.HealthPct <= 0.4`), read from one
  **Side**: `Player` (the local player's tags/values) or `Focus` (the engaged boss's tags/values).
- **Acts** through `Actions`: each targets layers (`TargetLayers`) and overrides any of Enabled, Variant,
  CutoffHz, GainDb. One rule can change several layers at once ("layer sets"). `GoToSection` jumps to a
  section.
- **When**: `Quantization` (Immediate, Beat, Bar, Phrase, SectionEnd) and `FadeTime`. Immediate with a fade
  of 0 is a hard "radio station" cut (a tiny ramp avoids clicks).
- **Priority**: higher wins per property when rules conflict.
- `ReleaseDelay`: keep applying for N seconds after it stops matching (no flicker).
- `bLatch`: once matched, stays applied for as long as the song plays (a boss fight never backs off).
- `bAlwaysApply`: a player-side rule that still applies in a focus-driven song (e.g. "player dead -> muffle").
- **Locks**: a layer's `LockTags` (`Music.Lock.Enable/Variant/Filter/Gain/Suppress`, or `Music.Lock` for all)
  stop rules from changing that property. A layer rule authored inside that song with `bIgnoreLocks` may
  still change it (global rules never can).

**Song rules** (director config `SongRules`) pick which song plays: when a rule matches, its `Song` becomes a
candidate with the rule's `Priority`, using the song's `TransitionIn` or the rule's own transition. The
candidates are: the engaged focus's song, matching song rules, and overrides pushed from code
(`PushSongOverride` / `PopSongOverride`). The highest priority wins (newest on ties); with no candidate the
director's `DefaultSong` plays (started with `DefaultSongStart`).

**Transitions and start options.** A transition has `Quantization`, `FadeOutTime`, `FadeInTime`, an optional
one-shot `Stinger`, and `StartOptions`: `FromStart`, `Resume` (continue where this song was last left, optional
snap to Bar or Section, forgotten after `ResumeExpireSeconds`, else `FallbackMode`), `Section`, or `Bar`.

## Focus (bosses)

Add `AdaptiveMusicFocusComponent` to the boss. Set `Priority`, optionally a `Song` (with `Driver = Focus`)
and its `Transition`. On the **server**:

- `SetEngaged(PlayerState, true/false)` when the boss notices / loses a player, or `SetEngageEveryone(true)`
  for arena bosses.
- `AddFocusTag` / `RemoveFocusTag` / `SetFocusTags` for phases and attacks (`Boss.Phase.2`,
  `Boss.Attack.Slam`). `RemoveFocusTagsMatching(Boss.Phase)` clears a whole group before adding the next
  phase; `Get Focus Tags` (BlueprintPure) reads the current set.
- `SetValue(Music.Value.HealthPct, Health / MaxHealth)`, `SetValue(Music.Value.ShieldPct, ...)`.

All of this replicates. Each client uses the highest-priority focus engaged with its own player. In a
focus-driven song, Focus-side rules drive the music and player-side rules are ignored unless they are
`bAlwaysApply`. When the focus disengages (or is destroyed), the music falls back to the song rules / default
song; use `StartOptions = Resume` on the way back to pick up where the level music left off.

The focus component has no health code of its own: feed it values from your health system (a subclass or a
few Blueprint nodes).

## Multiplayer

- Music is evaluated and played on each **client** for its own local player. Dedicated servers skip music;
  listen servers play it for the host.
- Player component calls made on the **server** replicate to the owning client only; calls on the owning
  client stay local. Either way the client's music sees them.
- Focus components replicate their engaged players, tags and values to everyone.
- Anything else the rules read must reach the client: tags that only exist on the server (for example
  server-only ability tags) need to be pushed through the player component or the focus component.

## Context sources (advanced)

If pushing is awkward (you already have the state somewhere and want the music to read it), write a **context
source**: subclass `UAdaptiveMusicContextSource` (C++ or Blueprint) and implement:

- `GatherPlayerContext(PlayerController, Builder)`: add tags with `Builder.AddTag(s)`. Called when the
  context is dirty and at least every 0.25 s. Call `MarkContextDirty()` when your state changes to react on
  the next tick.
- `GatherPlayerValues(PlayerController, Builder)`: `Builder.SetValue(...)`. Called every tick.

List the class in **Project Settings > Plugins > Adaptive Music > Context Sources** (one instance per world
on clients), or register an instance at runtime with `UAdaptiveMusicSubsystem::RegisterContextSource`.
Values pushed through the player component win over values from sources.

## GAS projects

The plugin does not depend on the Gameplay Ability System. To let rules see the local player's ability system
tags (`Status.Crouching`, `Status.Dead`, ...), add a small context source in your game module (add
`GameplayAbilities` to its Build.cs dependencies):

```cpp
// MyMusicContextSource_ASC.h
#pragma once
#include "AdaptiveMusicContextSource.h"
#include "MyMusicContextSource_ASC.generated.h"

class UAbilitySystemComponent;

UCLASS()
class UMyMusicContextSource_ASC : public UAdaptiveMusicContextSource
{
	GENERATED_BODY()
public:
	virtual void GatherPlayerContext_Implementation(APlayerController* PC, FAdaptiveMusicContextBuilder& Builder) override;
	virtual void Deinitialize() override;
private:
	void OnTagChanged(const FGameplayTag Tag, int32 NewCount) { MarkContextDirty(); }
	TWeakObjectPtr<UAbilitySystemComponent> BoundASC;
	FDelegateHandle Handle;
};

// MyMusicContextSource_ASC.cpp
#include "MyMusicContextSource_ASC.h"
#include "AbilitySystemGlobals.h"
#include "AbilitySystemComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"

void UMyMusicContextSource_ASC::GatherPlayerContext_Implementation(APlayerController* PC, FAdaptiveMusicContextBuilder& Builder)
{
	// Use PC->GetPawn() instead if your ASC lives on the pawn.
	UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(PC ? PC->PlayerState.Get() : nullptr);
	if (BoundASC.Get() != ASC)
	{
		if (UAbilitySystemComponent* Old = BoundASC.Get()) { Old->RegisterGenericGameplayTagEvent().Remove(Handle); }
		BoundASC = ASC;
		Handle = ASC ? ASC->RegisterGenericGameplayTagEvent().AddUObject(this, &ThisClass::OnTagChanged) : FDelegateHandle();
	}
	if (ASC)
	{
		Builder.AddTags(ASC->GetOwnedGameplayTags());
	}
}

void UMyMusicContextSource_ASC::Deinitialize()
{
	if (UAbilitySystemComponent* ASC = BoundASC.Get()) { ASC->RegisterGenericGameplayTagEvent().Remove(Handle); }
	BoundASC.Reset();
	Super::Deinitialize();
}
```

Then list `MyMusicContextSource_ASC` under Context Sources. Remember that with Mixed replication, loose tags
(e.g. on server-run AI) do not reach other clients: drive bosses through the focus component.

## Console commands

| Command | What it does |
|---|---|
| `AdaptiveMusic.Debug 1` | On-screen debug: song, section, bar/beat, each layer's state and the rules touching it. |
| `AdaptiveMusic.Dump` | Logs the same state once (category `LogAdaptiveMusic`). |
| `AdaptiveMusic.AddTag <Tag>` / `AdaptiveMusic.RemoveTag <Tag>` | Adds / removes a local player-side tag (counted). |
| `AdaptiveMusic.SetFocusValue <Tag> <Float>` | Local override of a focus-side value, e.g. `Music.Value.HealthPct 0.3`. |

The debug display only lists player tags that some rule actually uses.

## Troubleshooting

- **Nothing plays.** No director config: check the log for `Director config set: ...` (a director component in
  the level, or a `SetDirectorConfig` call). No `DefaultSong` and no song rule matches. On a dedicated server
  music is off by design (`Music subsystem inactive`).
- **"MetaSound out of date" / silence after editing a song.** Regenerate it (right-click > Generate Music
  MetaSound, or Tools > Adaptive Music > Regenerate All Songs).
- **Generation fails with "no TempoMap".** Assign a MIDI tempo map; songs without one are not supported by the
  generator yet.
- **A rule never fires.** `AdaptiveMusic.Dump` shows the player tags (only those used by rules), player values,
  and per layer the rules that touched it. Check the rule's Side, the song's Driver (player rules are ignored in
  a Focus-driven song unless `bAlwaysApply`), locks on the layer, and that the tag actually reaches the client.
- **Tags from the plugin's tag list are missing.** The plugin registers `Config/Tags/AdaptiveMusic.ini` at
  startup; make sure the plugin is enabled (not only present on disk).
- **Stems drift or click at the loop point.** Stems must be the same length as the tempo map's loop and
  aligned to bar 1.
