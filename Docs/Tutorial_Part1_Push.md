# Adaptive Music Tutorial, Part 1: Songs, Level Music, Enemies, and Pushing the Player's State (Blueprint and C++)

This tutorial adds the **Adaptive Music** plugin to a game that already works. By the end, the music follows the
player and the enemies:

- the level plays its own song, **Gnawing Truth**;
- the guitars come in when the player holds a weapon, and go palm-muted when they crouch;
- the music is muffled while the player is hurt, and more while dead;
- the Fire Spiders add a solo guitar while they hunt the player;
- the minotaur brings in his own song, **Sawing Truth**, with a lead-in stinger and an outro stinger.

Part 1 covers two of the demo's three characters. They both **push** their state to the music: the
**Blueprint-only** character (`Lvl_MusicDemo_BpOnly`) and the **C++** character (`Lvl_MusicDemo`). They call the same
functions, so every step shows the Blueprint version and the C++ version together. Part 2 does the **GAS**
character (`Lvl_MusicDemo_GAS`), which needs almost no music code.

| | Blueprint only | C++ |
|---|---|---|
| Level | `Lvl_MusicDemo_BpOnly` | `Lvl_MusicDemo` |
| Character | `BP_MusicCharacter_BpOnly` (parent: engine `Character`) | `BP_MusicCharacter` → C++ `AMusicDemoCharacter` |
| Player controller | `BP_MusicDemoPlayerController_BP` | `BP_MusicDemoPlayerController` |

---

## 0. Where we start

The game is complete without music: three weapons (mouse wheel cycles Unarmed → each weapon picked up), crouch (C or
Left Ctrl toggles), health pickups, death and respawn, the minotaur and four Fire Spiders in the arena.

The plugin is enabled (Edit > Plugins > Audio > Adaptive Music). Nothing uses it yet.

The game already has the **gameplay tags** the music will react to. They are native tags in
`Source/AMP_Example/Variant_MusicDemo/MusicDemoTags.h/.cpp`:

| Tag | Meaning |
|---|---|
| `Player.Weapon.Pistol` / `.Rifle` / `.Launcher` (parent `Player.Weapon`) | The weapon in hand |
| `Player.State.Airborne` | Jumping or falling |
| `Player.State.Crouching` | Crouched |
| `Player.State.Hurt` | Health at or below half, and alive |
| `Player.State.Dead` | Dead, waiting to respawn |
| `Enemy.Hunting` | An enemy is attacking the player (minotaur and spiders) |
| `Enemy.Minotaur.Searching` | The minotaur lost the player and is searching |
| `Enemy.Minotaur.Enraged` | The minotaur is fighting at or below half health |

The enemies already put their tags on their own ability system: the minotaur's AI controller
(`AMinotaurAIController`) sets them, and the spiders' controller is a child of it. The player characters don't set
any tags yet; that's what this part adds.

The stems and tempo maps are imported under `/Game/MusicDemo/Audio`:

| Folder | Stems | Tempo maps |
|---|---|---|
| `GnawingTruth` | `GT_Drums`, `GT_BassGuitar`, `GT_HeavyGuitars`, `GT_MutedHeavyGuitars`, `GT_SoloGuitar` | `GT_TempoMap` (94 BPM, 4/4, 24 bars) |
| `SawingTruth` | `ST_Drums`, `ST_BassGuitar`, `ST_HeavyGuitars`, `ST_SoloGuitars`, stingers `ST_Stinger`, `ST_OutroStinger` | `ST_TempoMap` (94 BPM, 4/4, 12 bars), `ST_StingerTempoMap`, `ST_OutroStingerTempoMap` |

---

# Part A: Shared setup (no code)

Everything in Part A is shared by all three characters, Part 2 included.

## A1. Add the project's music tags

The plugin ships a few example tags: layers (`Music.Layer.Drums`, `Bass`, `Guitar`, `Lead`...), variants
(`Music.Variant.A`, `B`) and sections (`Music.Section.Main`...). This project needs four more.

Project Settings > Project > **Gameplay Tags** > Add New Gameplay Tag, source `MusicDemo.ini`
(`Config/Tags/MusicDemo.ini`):

| Tag | Comment |
|---|---|
| `Music.Song.GnawingTruth` | Music demo level song (Gnawing Truth). |
| `Music.Song.SawingTruth` | Music demo minotaur song (Sawing Truth). |
| `Music.Layer.Solo` | Sawing Truth's solo guitars (grenade launcher only; the spiders' Lead never reaches it). |
| `Music.Variant.PalmMuted` | Palm-muted take of a guitar layer (Gnawing Truth, while the player crouches). |

> **Talking point:** Sawing Truth's solo gets its own layer, **Solo**, instead of reusing **Lead**. The spiders ask for
> Lead, so with a separate layer they can never bring in the minotaur song's solo. Only the grenade launcher does.

## A2. Song 1: Gnawing Truth (the level song)

1. In `/Game/MusicDemo/Audio/GnawingTruth`, right-click > Miscellaneous > **Data Asset** > *Adaptive Music Song
   Definition*. Name it `SONG_GnawingTruth`.
2. Fill it in:

   | Field | Value |
   |---|---|
   | Song Tag | `Music.Song.GnawingTruth` (optional; the plugin doesn't use it) |
   | Tempo Map | `GT_TempoMap` |
   | Bpm / Beats Per Bar / Beat Type | 94 / 4 / 4 (they only describe the song) |
   | Sections | one: Section Tag `Music.Section.Main`, Start Bar 1, Length Bars 24, Loop on |
   | Start Section | `Music.Section.Main` |

3. **Layers.** Add four. Each one has a Layer Tag, Start Enabled, and its Variants (Variant Tag + Wave):

   | Layer Tag | Start Enabled | Variants |
   |---|---|---|
   | `Music.Layer.Drums` | on | `Music.Variant.A` = `GT_Drums` |
   | `Music.Layer.Bass` | on | `Music.Variant.A` = `GT_BassGuitar` |
   | `Music.Layer.Guitar` | off | `Music.Variant.A` = `GT_HeavyGuitars`, `Music.Variant.PalmMuted` = `GT_MutedHeavyGuitars` |
   | `Music.Layer.Lead` | off | `Music.Variant.A` = `GT_SoloGuitar` |

   Default Variant stays `Music.Variant.A` on every layer.
4. **Transition In > Start Options:** Mode **Resume**, Resume Expire Seconds **300**. Resume Snap stays **Section**.
   After the minotaur fight, Gnawing Truth comes back in at the start of the section it was in. It has only one
   section, so that's from the top.
5. **Save.** The plugin generates the song's music MetaSound, `MSS_GnawingTruth`, next to it (a notification says
   so).

> **Talking point:** the song is purely musical. It doesn't know about weapons, crouching or enemies. Drums and Bass
> start enabled; Guitar and Lead stay off until something in the game asks for them.

## A3. Song 2: Sawing Truth (the minotaur's song, with stingers)

1. In `/Game/MusicDemo/Audio/SawingTruth`, create another *Adaptive Music Song Definition*: `SONG_SawingTruth`.
2. Fill it in:

   | Field | Value |
   |---|---|
   | Song Tag | `Music.Song.SawingTruth` |
   | Tempo Map | `ST_TempoMap` |
   | Bpm / Beats Per Bar / Beat Type | 94 / 4 / 4 |
   | Sections | one: `Music.Section.Main`, Start Bar 1, Length Bars **12**, Loop on |
   | Start Section | `Music.Section.Main` |

3. **Layers:**

   | Layer Tag | Start Enabled | Variant A |
   |---|---|---|
   | `Music.Layer.Drums` | on | `ST_Drums` |
   | `Music.Layer.Bass` | on | `ST_BassGuitar` |
   | `Music.Layer.Guitar` | off | `ST_HeavyGuitars` |
   | `Music.Layer.Solo` | off | `ST_SoloGuitars` |

4. Transition In stays at its defaults (Mode **From Start**): every fight starts the song from the top.
5. **Start Stinger:** Sound `ST_Stinger`, Tempo Map `ST_StingerTempoMap`, Wait For Stinger on. This is a one-bar
   lead-in; the song comes in on the downbeat after it.
6. **Finish Stinger:** Sound `ST_OutroStinger`, Tempo Map `ST_OutroStingerTempoMap`, Wait For Stinger on. It plays when
   the minotaur stops asking for his song, and Gnawing Truth waits for it (about 4.5 s).
7. **Save** (generates `MSS_SawingTruth`).

> **Talking point:** a finish stinger only plays when the music drops to a lower-priority song, or to silence. Wait
> For Stinger uses the stinger's own tempo map to know how long to wait, so the next song lands on a downbeat.

## A4. Music States (song priorities)

Project Settings > Plugins > Adaptive Music > **Music States**. The plugin ships four, and the demo uses them as they
are:

| State | Priority |
|---|---|
| `Music.State.Explore` | 0 |
| `Music.State.Puzzle` | 50 |
| `Music.State.Combat` | 75 |
| `Music.State.Boss` | 100 |

The level song is Explore, the minotaur's is Boss. Of all the songs being asked for, the highest priority wins.
(Tools > **Music Overview** shows the same table at the top, and you can edit it there.)

## A5. Level music

1. In `/Game/MusicDemo/Audio`, create a *Data Asset* > *Adaptive Music Level Settings*: `LM_MusicDemo`. Song =
   `SONG_GnawingTruth`, State = `Music.State.Explore`.
2. Project Settings > Adaptive Music > **Level Music**: add three entries, each mapping one level to `LM_MusicDemo`:
   `Lvl_MusicDemo`, `Lvl_MusicDemo_GAS`, `Lvl_MusicDemo_BpOnly`.

**Try it:** play any of the three levels. Gnawing Truth plays: Drums and Bass only, because nothing turns the other
layers on yet.

## A6. Turn on the Music HUD (optional, good for recording)

Project Settings > Adaptive Music > Debug > **Show Music HUD** on. A short feed in the top-right corner says what the
music just did and why. The console command `AdaptiveMusic.HUD 0/1` toggles it while playing.

## A7. The player's Music component

The player's music reactions live on an **Adaptive Music** component on the **player controller**. The controller
stays for the whole session, while the pawn dies and respawns.

Do this on both `BP_MusicDemoPlayerController_BP` and `BP_MusicDemoPlayerController` (Part 2 does the `_GAS` one):

1. Open the controller Blueprint > Add Component > **Adaptive Music** (it's named `AdaptiveMusic`).
2. Add five **Entries**. Every one is When = **Owner Has Tags**:

   | Name | Tags | Asks for | Other |
   |---|---|---|---|
   | Armed | `Player.Weapon` | Layers: `Music.Layer.Guitar` | |
   | Launcher | `Player.Weapon.Launcher` | Layers: `Music.Layer.Solo` | |
   | Crouched | `Player.State.Crouching` | Variants: Layer `Music.Layer.Guitar`, Variant `Music.Variant.PalmMuted` | |
   | Hurt | `Player.State.Hurt` | Effect: Muffle on, Muffle Cutoff Hz 1000 | |
   | Dead | `Player.State.Dead` | Effect: Muffle on, Muffle Cutoff Hz 400 | Quantization **Immediate** |

3. Compile and save.

Notes for the video:
- **Armed** uses the parent tag `Player.Weapon`, so any weapon in hand matches.
- **Launcher** asks for the Solo layer. Gnawing Truth has no Solo layer, so it only does something during Sawing
  Truth. Layers a song doesn't have are ignored.
- **Crouched** doesn't turn the guitar on. It only changes which take the Guitar layer plays while something else
  (Armed) has it on. Sawing Truth has no PalmMuted take, so it does nothing there.
- **Dead** is Immediate so the muffle doesn't wait for the next beat.
- Entries add up; nothing is "first match wins".

Nothing happens yet in game: the controller's tags come from its pawn's ability system, and these two characters
don't have one. They will **push** their tags instead (Part B).

---

# Part B: Push the player's state (Blueprint and C++ side by side)

The idea: when something changes (weapon, health, crouch, jump), the character calls **Add Music Tag** /
**Remove Music Tag** on the Music component of its controller.

Two rules shape all the code:
- **Tags are counted.** Every Add needs exactly one Remove. So the character remembers what it has pushed
  (`PushedTags`) and only pushes when the state really changes.
- **Cleanup is the character's job.** The controller (and its component) outlives the pawn. Anything the pawn pushed
  would stay after it dies. So the pawn removes everything it pushed when it's unpossessed or destroyed.

**C++ only, once:** the game module needs the plugin's module. In `Source/AMP_Example/AMP_Example.Build.cs`, add
`"AdaptiveMusic"` to `PublicDependencyModuleNames`:

```csharp
			// Music demo (Variant_MusicDemo + minotaur music targets)
			"AdaptiveMusic",
			"GameplayAbilities",
			"GameplayTags"
```

All the C++ in Part B changes `MusicDemoCharacter.h` and `.cpp` (in `Source/AMP_Example/Variant_MusicDemo`). Header
changes need a full build: close the editor, build, reopen. You can build once at the end of Part B (or Part C).

## B1. The tag settings (variables / properties)

What to push for each state. Making them settings keeps the tag names out of the code.

**Blueprint** (`BP_MusicCharacter_BpOnly`, category `Music`):

| Variable | Type | Default |
|---|---|---|
| `WeaponMusicTags` | Map: `ShooterWeapon` **Class Reference** → `Gameplay Tag` | `BP_ShooterWeapon_Pistol` → `Player.Weapon.Pistol`, `BP_ShooterWeapon_Rifle` → `Player.Weapon.Rifle`, `BP_ShooterWeapon_GrenadeLauncher` → `Player.Weapon.Launcher` |
| `AirborneTag` | Gameplay Tag | `Player.State.Airborne` |
| `CrouchTag` | Gameplay Tag | `Player.State.Crouching` |
| `HurtTag` | Gameplay Tag | `Player.State.Hurt` |
| `DeadTag` | Gameplay Tag | `Player.State.Dead` |
| `HurtThreshold` | Float | 0.5 |
| `PushedTags` | Gameplay Tag Container | (empty) |
| `AdaptiveMusic` | `Adaptive Music Component` Object Reference | (none) |

**C++** (`MusicDemoCharacter.h`). Includes and a forward declaration at the top:

```cpp
#include "GameplayTagContainer.h"
...
class UAdaptiveMusicComponent;
```

The settings, in the `protected:` section:

```cpp
	/** Music tag pushed while a weapon of this class (or a child class) is held. Set the weapon Blueprints here. */
	UPROPERTY(EditDefaultsOnly, Category = "Music", meta = (ForceInlineRow))
	TMap<TSubclassOf<AShooterWeapon>, FGameplayTag> WeaponMusicTags;

	/** Pushed while the character is jumping or falling. */
	UPROPERTY(EditDefaultsOnly, Category = "Music")
	FGameplayTag AirborneTag;

	/** Pushed while the character is crouched. */
	UPROPERTY(EditDefaultsOnly, Category = "Music")
	FGameplayTag CrouchTag;

	/** Pushed while health is at or below HurtThreshold (and the character is alive). */
	UPROPERTY(EditDefaultsOnly, Category = "Music")
	FGameplayTag HurtTag;

	/** Pushed when the character dies. Cleared when the dead pawn is destroyed and a new one spawns. */
	UPROPERTY(EditDefaultsOnly, Category = "Music")
	FGameplayTag DeadTag;

	/** Health fraction (0-1) at or below which HurtTag is pushed. */
	UPROPERTY(EditDefaultsOnly, Category = "Music", meta = (ClampMin = 0, ClampMax = 1))
	float HurtThreshold = 0.5f;
```

And the bookkeeping, in a `private:` section at the end of the class:

```cpp
private:
	/** Every tag this pawn currently has pushed onto the controller's music component. */
	FGameplayTagContainer PushedTags;

	/** The component we pushed into. Kept so EndPlay can clean up after the controller link is gone. */
	TWeakObjectPtr<UAdaptiveMusicComponent> CachedMusicComponent;

	bool bWarnedNoMusicComponent = false;
```

Default the state tags in the constructor (`MusicDemoCharacter.cpp`; add `#include "MusicDemoTags.h"`):

```cpp
AMusicDemoCharacter::AMusicDemoCharacter()
{
	AirborneTag = MusicDemoTags::Player_State_Airborne;
	CrouchTag = MusicDemoTags::Player_State_Crouching;
	GetCharacterMovement()->GetNavAgentPropertiesRef().bCanCrouch = true;
	HurtTag = MusicDemoTags::Player_State_Hurt;
	DeadTag = MusicDemoTags::Player_State_Dead;
}
```

After the build, fill **Weapon Music Tags** in `BP_MusicCharacter`'s Class Defaults (Music category), the same three
rows as the Blueprint table.

> **Talking point:** the map's keys are the **template** weapons (`/Game/Variant_Shooter/...`). The demo's weapons
> (`/Game/MusicDemo/Weapons`) are child Blueprints of them, and the lookup in B4 walks up the class chain, so they
> match.

## B2. Find the controller's Music component

**Blueprint:** done in **Event Possessed** (B8): `Get Component By Class` (Target = New Controller, Component Class =
`Adaptive Music Component`), then **Set AdaptiveMusic**.

**C++:** a helper that also remembers the component for cleanup, and warns once if the controller has none.

Header (`protected:`):

```cpp
	/** Finds the music component on our controller. Returns null (and warns once) if there isn't one. */
	UAdaptiveMusicComponent* GetMusicComponent();
```

`.cpp` (includes: `AdaptiveMusicComponent.h`, `GameFramework/Controller.h`):

```cpp
DEFINE_LOG_CATEGORY_STATIC(LogMusicDemo, Log, All);

UAdaptiveMusicComponent* AMusicDemoCharacter::GetMusicComponent()
{
	if (AController* PC = GetController())
	{
		if (UAdaptiveMusicComponent* Music = PC->FindComponentByClass<UAdaptiveMusicComponent>())
		{
			CachedMusicComponent = Music;
			return Music;
		}

		if (!bWarnedNoMusicComponent)
		{
			bWarnedNoMusicComponent = true;
			UE_LOG(LogMusicDemo, Warning, TEXT("%s: controller %s has no Music component, so music tags will not be pushed."),
				*GetName(), *PC->GetName());
		}
	}

	// Not possessed (or no component): fall back to whatever we pushed into before, for cleanup.
	return CachedMusicComponent.Get();
}
```

## B3. SetPushedTag: push a tag once, remove it once

The one function everything else calls. It turns a tag on or off, and does nothing if it's already in that state.

**Blueprint:** new function `SetPushedTag`, inputs `Tag` (Gameplay Tag) and `On` (Boolean):

- **Branch** on all three (**AND**):
  - `Is Gameplay Tag Valid (Tag)`
  - `Is Valid (AdaptiveMusic)`
  - `Has Tag (PushedTags, Tag, Exact Match = true)` **!=** `On`
- True → **Branch** on `On`:
  - True: `AdaptiveMusic` → **Add Music Tag** (Tag), then **Add Gameplay Tag** (PushedTags, Tag)
  - False: `AdaptiveMusic` → **Remove Music Tag** (Tag), then **Remove Gameplay Tag** (PushedTags, Tag)

Comment: *The music player counts adds and removes, so each tag is pushed once and removed once. PushedTags remembers
what we pushed.*

**C++:** header (`protected:`):

```cpp
	/** Turns a pushed tag on or off. Safe to call repeatedly: each tag is pushed at most once. */
	void SetPushedTag(const FGameplayTag& Tag, bool bOn);
```

`.cpp`:

```cpp
void AMusicDemoCharacter::SetPushedTag(const FGameplayTag& Tag, bool bOn)
{
	if (!Tag.IsValid() || PushedTags.HasTagExact(Tag) == bOn)
	{
		return;
	}

	UAdaptiveMusicComponent* Music = GetMusicComponent();
	if (!Music)
	{
		return;
	}

	// The Music component counts adds/removes, so we must pair them exactly. PushedTags guarantees that.
	if (bOn)
	{
		Music->AddMusicTag(Tag);
		PushedTags.AddTag(Tag);
	}
	else
	{
		Music->RemoveMusicTag(Tag);
		PushedTags.RemoveTag(Tag);
	}
}
```

## B4. Weapon in hand

Find the weapon's tag, then push it when the weapon is activated and remove it when it's deactivated. Cycling to
Unarmed deactivates the old weapon, so the tag goes away by itself.

**Blueprint:** new **pure** function `FindWeaponTag`, input `Weapon` (ShooterWeapon Object Reference), output `Tag`
(Gameplay Tag), local variable `NoTag` (Gameplay Tag, empty):

- If `Is Valid (Weapon)`:
  - **For Each Loop** over `Keys (WeaponMusicTags)`: if `Class Is Child Of (Get Class (Weapon), Array Element)` →
    **Return** `Find (WeaponMusicTags, Array Element)`.
  - After the loop (Completed): Return `NoTag`.
- Else: Return `NoTag`.

Comment: *Child classes count: BP_MusicDemoWeapon_Rifle is a child of BP_ShooterWeapon_Rifle.*

Then the two `ShooterWeaponHolder` interface events:
- **Event On Weapon Activated**: after the existing nodes (HUD, anim classes, `LinkArmsAnim`) add
  `SetPushedTag (Tag = FindWeaponTag(Weapon), On = true)`.
- **Event On Weapon Deactivated** (new event): `SetPushedTag (Tag = FindWeaponTag(Weapon), On = false)`.

**C++:** header (`protected:` for the helper, `public:` for the overrides):

```cpp
	/** Returns the music tag for a weapon, walking up its class hierarchy. */
	FGameplayTag FindWeaponTag(const AShooterWeapon* Weapon) const;
```

```cpp
	//~Begin IShooterWeaponHolder interface
	virtual void OnWeaponActivated_Implementation(AShooterWeapon* Weapon) override;
	virtual void OnWeaponDeactivated_Implementation(AShooterWeapon* Weapon) override;
	//~End IShooterWeaponHolder interface
```

`.cpp`:

```cpp
FGameplayTag AMusicDemoCharacter::FindWeaponTag(const AShooterWeapon* Weapon) const
{
	if (!Weapon)
	{
		return FGameplayTag();
	}

	// Walk up the class chain so a child Blueprint of BP_ShooterWeapon_Rifle still counts as the rifle.
	for (UClass* Class = Weapon->GetClass(); Class; Class = Class->GetSuperClass())
	{
		if (const FGameplayTag* Found = WeaponMusicTags.Find(Class))
		{
			return *Found;
		}
	}
	return FGameplayTag();
}

void AMusicDemoCharacter::OnWeaponActivated_Implementation(AShooterWeapon* Weapon)
{
	Super::OnWeaponActivated_Implementation(Weapon);
	SetPushedTag(FindWeaponTag(Weapon), true);
}

void AMusicDemoCharacter::OnWeaponDeactivated_Implementation(AShooterWeapon* Weapon)
{
	Super::OnWeaponDeactivated_Implementation(Weapon);
	SetPushedTag(FindWeaponTag(Weapon), false);
}
```

## B5. Health: Hurt and Dead

One function works out both tags from the current health. Call it whenever health changes.

**Blueprint:** new function `PushHealth`:
- `SetPushedTag (HurtTag, On = NOT IsDead AND Clamp(SafeDivide(CurrentHP, MaxHP), 0, 1) <= HurtThreshold)`
  (clamp with `FMax(0, …)` then `FMin(1, …)`).
- `SetPushedTag (DeadTag, On = IsDead)`.

Call it in three places:
- **Event AnyDamage**: on the existing **Branch** `CurrentHP <= 0`, the True pin already calls `Die`. Wire the
  **False** pin to `PushHealth`.
- **Die** function: add `PushHealth` after `Activate (DeathCamera)`, before `Set Life Span`.
- **ReceiveHeal** function: add `PushHealth` after `UpdateHUDLife`, before the Return.

**C++:** header:

```cpp
	/** Pushes the hurt/dead tags for the current health. */
	void PushHealth();                      // protected

	virtual float TakeDamage(float Damage, struct FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;   // public
```

`.cpp`:

```cpp
void AMusicDemoCharacter::PushHealth()
{
	// Before BeginPlay the base class hasn't filled CurrentHP yet (it reads as 0 = "dead").
	if (!HasActorBegunPlay())
	{
		return;
	}

	const float HealthPct = MaxHP > 0.f ? FMath::Clamp(CurrentHP / MaxHP, 0.f, 1.f) : 0.f;
	const bool bDead = IsDead();

	SetPushedTag(HurtTag, !bDead && HealthPct <= HurtThreshold);
	SetPushedTag(DeadTag, bDead);
}

float AMusicDemoCharacter::TakeDamage(float Damage, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	// The base class owns health and death. We only report the result.
	const float Applied = Super::TakeDamage(Damage, DamageEvent, EventInstigator, DamageCauser);
	PushHealth();
	return Applied;
}
```

And in the existing `Heal`, after the `OnDamaged.Broadcast(...)` line:

```cpp
	// Same HUD update the base class does after damage, then tell the music (clears Hurt above the threshold).
	OnDamaged.Broadcast(MaxHP > 0.f ? CurrentHP / MaxHP : 0.f);
	PushHealth();
```

> **Talking point:** in C++, `AShooterCharacter::TakeDamage` handles death itself, so one call after `Super` covers
> both Hurt and Dead. The Blueprint character has its own `Die`, so it calls `PushHealth` there.

## B6. Crouching

**Blueprint:**
- New **Event On Start Crouch**: `SetPushedTag (CrouchTag, On = true)`. Comment: *Music: crouched switches the Guitar to
  its palm-muted take (the controller's Crouched entry).*
- **Event On End Crouch** already has the jump-after-stand logic. Add `SetPushedTag (CrouchTag, On = false)` at the
  start, before the `JumpAfterStand` branch.

**C++:** header (`protected:`, next to `OnCrouchPressed`):

```cpp
	virtual void OnStartCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust) override;
	virtual void OnEndCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust) override;
```

`.cpp`:

```cpp
void AMusicDemoCharacter::OnStartCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
	Super::OnStartCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);
	if (GetController())
	{
		SetPushedTag(CrouchTag, true);
	}
}

void AMusicDemoCharacter::OnEndCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
	Super::OnEndCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);
	if (GetController())
	{
		SetPushedTag(CrouchTag, false);
	}
}
```

## B7. Airborne

No entry uses `Player.State.Airborne` yet, but the character reports it, so a future "jump" entry just works.

**Blueprint:** new **Event On Movement Mode Changed**: `SetPushedTag (AirborneTag, On = Is Falling (CharacterMovement))`.

**C++:** header (`protected:`):

```cpp
	virtual void OnMovementModeChanged(EMovementMode PrevMovementMode, uint8 PreviousCustomMode = 0) override;
```

`.cpp`:

```cpp
void AMusicDemoCharacter::OnMovementModeChanged(EMovementMode PrevMovementMode, uint8 PreviousCustomMode)
{
	Super::OnMovementModeChanged(PrevMovementMode, PreviousCustomMode);

	if (GetController())
	{
		SetPushedTag(AirborneTag, GetCharacterMovement() && GetCharacterMovement()->IsFalling());
	}
}
```

## B8. When the character is possessed

A new pawn starts at full health, maybe in the air, maybe already holding a weapon. Push that starting state.

**Blueprint:** **Event Possessed** already calls `UpdateHUDLife`. Before it, add:
1. **Set AdaptiveMusic** = `Get Component By Class (Target = New Controller, Component Class = Adaptive Music
   Component)` (from B2).
2. `PushHealth`.
3. `SetPushedTag (AirborneTag, Is Falling (CharacterMovement))`.
4. If `Is Valid (CurrentWeapon)`: `SetPushedTag (FindWeaponTag (CurrentWeapon), true)`.

**C++:** header (`protected:`):

```cpp
	//~Begin APawn / AActor interface
	virtual void BeginPlay() override;
	virtual void PossessedBy(AController* NewController) override;
	virtual void UnPossessed() override;
	virtual void EndPlay(EEndPlayReason::Type EndPlayReason) override;
	virtual void OnMovementModeChanged(EMovementMode PrevMovementMode, uint8 PreviousCustomMode = 0) override;
	//~End APawn / AActor interface
```

(Move the B7 declaration into this block.) `.cpp`:

```cpp
void AMusicDemoCharacter::BeginPlay()
{
	Super::BeginPlay();

	// Pawns placed in the level can be possessed before BeginPlay; push health now that it is valid.
	if (GetController())
	{
		PushHealth();
	}
}

void AMusicDemoCharacter::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);

	// A fresh pawn starts at full health, on the ground (or not), holding whatever it already has.
	bWarnedNoMusicComponent = false;
	PushHealth();
	SetPushedTag(AirborneTag, GetCharacterMovement() && GetCharacterMovement()->IsFalling());
	if (CurrentWeapon)
	{
		SetPushedTag(FindWeaponTag(CurrentWeapon), true);
	}
}
```

> **Talking point:** C++ needs the extra `BeginPlay` push because a pawn placed in the level can be possessed before
> its BeginPlay, when `PushHealth` still skips (B5). The Blueprint character sets its health in its own BeginPlay and
> is always spawned, so it doesn't need this.

## B9. Cleanup: take back everything we pushed

The controller outlives the pawn. Without this step, a dead pawn's `Player.State.Dead` would stay on the controller
and muffle the music forever after respawning.

**Blueprint:** new function `ClearAllPushedMusic`, local variable `Empty` (Gameplay Tag Container):
- If `Is Valid (AdaptiveMusic)`: **For Each Loop** over `Break Gameplay Tag Container (PushedTags)` →
  `AdaptiveMusic` → **Remove Music Tag** (Array Element).
- **Set PushedTags** = `Empty`.
- **Set AdaptiveMusic** = none.

Comment: *The controller (and its music player) outlives this pawn, so take back everything we pushed.*

Call it from two new events: **Event Unpossessed** and **Event End Play**.

**C++:** header (`protected:`):

```cpp
	/** Removes everything this pawn pushed. */
	void ClearAllPushedMusic();
```

`.cpp`:

```cpp
void AMusicDemoCharacter::ClearAllPushedMusic()
{
	UAdaptiveMusicComponent* Music = GetMusicComponent();
	if (Music)
	{
		for (const FGameplayTag& Tag : PushedTags)
		{
			Music->RemoveMusicTag(Tag);
		}
	}
	PushedTags.Reset();
	CachedMusicComponent.Reset();
}

void AMusicDemoCharacter::UnPossessed()
{
	// Clean up BEFORE Super: Super clears our Controller, and the music component lives on it.
	// The PlayerController survives this pawn; without this, our tags would leak into the next life.
	ClearAllPushedMusic();

	Super::UnPossessed();
}

void AMusicDemoCharacter::EndPlay(EEndPlayReason::Type EndPlayReason)
{
	// Usually UnPossessed already did this. This covers pawns destroyed while still possessed.
	ClearAllPushedMusic();

	Super::EndPlay(EndPlayReason);
}
```

> **Talking point:** order matters in `UnPossessed`: after `Super`, `GetController()` is null and the component can't
> be found (the cached pointer is the safety net). In Blueprint, **Event Unpossessed** runs after the controller is
> gone, which is why the Blueprint keeps the component in the `AdaptiveMusic` variable.

## B10. Build and test the player

1. **Blueprint:** compile and save `BP_MusicCharacter_BpOnly`.
2. **C++:** close the editor, build, reopen. Fill **Weapon Music Tags** on `BP_MusicCharacter` (B1). (Or do Part C's
   C++ first and build once.)
3. Play `Lvl_MusicDemo_BpOnly`, then `Lvl_MusicDemo`. Both should behave the same:

| Do | Hear (Music HUD says) |
|---|---|
| Start, unarmed | Gnawing Truth: Drums + Bass |
| Pick up the pistol (spawn corridor) | Heavy Guitars come in (Armed) |
| Crouch with a weapon out | The guitars switch to the palm-muted take; stand up and they switch back |
| Mouse wheel to Unarmed | The guitars drop out |
| Take damage below half health | Everything muffled (Hurt, 1000 Hz) |
| Grab a green health pickup | The muffle lifts |
| Die | Heavier muffle at once (Dead, 400 Hz) |
| Respawn | Clean again: no muffle, no guitars until you hold a weapon |

The respawn row is the cleanup test. If the music stays muffled after respawning, B9 is missing or runs too late.

Tools > **Music Overview > Level** while playing shows the controller's entries live (ON), and the console's
`AdaptiveMusic.Debug 1` lists the player's tags.

---

# Part C: Enemies

Enemies have their own Music components. Unlike the player's, an enemy's component plays only for its **targets**:
the players it's after. The AI controller adds the player it fights as a target and removes them when it gives up or
dies. In multiplayer, each player hears only the enemies after them.

The enemies already set their state tags (`Enemy.Hunting`, `Enemy.Minotaur.Searching`, `Enemy.Minotaur.Enraged`) on
their ability system. Their Music components read those tags by themselves: that's the GAS **pull** approach, and
Part 2 uses it for the player too.

## C1. Music targets in the minotaur's AI controller (C++)

`Source/AMP_Example/Variant_Minotaur/AI/MinotaurAIController.h/.cpp`. The spiders' controller is a child of this
one, so they get it too. Needs `"AdaptiveMusic"` in Build.cs (Part B) and a full build.

Header, in the `protected:` section before the state tags:

```cpp
	// --- Adaptive music -------------------------------------------------------------------------------
	// The controller knows nothing about songs. While fighting a player it sets state tags on the pawn (below)
	// and makes that player the target of every Music component on the pawn, so the music plays for the
	// player it is after (each player in multiplayer hears only the enemies after them).

	/** Make the player being fought the target of the pawn's Music components. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Minotaur|AI|Music")
	bool bTargetMusicAtPlayer = true;
```

Also in `protected:`, after `UpdateFightState`:

```cpp
	/** Makes NewPlayer (or nobody) the target of the pawn's Music components. */
	void SetMusicTargetPlayer(APlayerState* NewPlayer);
```

In `private:`, after `CurrentTarget`:

```cpp
	/** Player the pawn's Music components play for. Survives the player's respawn (PlayerState persists). */
	TWeakObjectPtr<APlayerState> MusicTargetPlayer;
```

And a forward declaration with the others at the top: `class APlayerState;`.

`.cpp` includes: `AdaptiveMusicComponent.h`, `GameFramework/PlayerState.h`. The new function:

```cpp
void AMinotaurAIController::SetMusicTargetPlayer(APlayerState* NewPlayer)
{
	if (!bTargetMusicAtPlayer)
	{
		NewPlayer = nullptr;
	}
	APlayerState* OldPlayer = MusicTargetPlayer.Get();
	if (OldPlayer == NewPlayer)
	{
		return;
	}
	MusicTargetPlayer = NewPlayer;

	const APawn* MyPawn = GetPawn();
	if (!MyPawn)
	{
		return;
	}
	TInlineComponentArray<UAdaptiveMusicComponent*> MusicComponents(MyPawn);
	for (UAdaptiveMusicComponent* Music : MusicComponents)
	{
		if (OldPlayer)
		{
			Music->RemoveMusicTarget(OldPlayer);
		}
		if (NewPlayer)
		{
			Music->AddMusicTarget(NewPlayer);
		}
	}
}
```

Call it from `UpdateFightState`:

```cpp
void AMinotaurAIController::UpdateFightState()
{
	const APawn* TargetPawn = Cast<APawn>(CurrentTarget.Get());
	if (CurrentState == EMinotaurAIState::Attack)
	{
		// SetAIState(Attack) is called after CurrentTarget is set, so this is the one we're fighting.
		bFightingPlayer = TargetPawn && TargetPawn->IsPlayerControlled();
		if (bFightingPlayer)
		{
			SetMusicTargetPlayer(TargetPawn->GetPlayerState());
		}
	}
	else if (CurrentState == EMinotaurAIState::Patrol)
	{
		bFightingPlayer = false;
	}
	// Investigate keeps bFightingPlayer (and the music target): searching for a player it was fighting still counts.
	// A noise heard while patrolling investigates without touching the music.
	if (!bFightingPlayer)
	{
		SetMusicTargetPlayer(nullptr);
	}
	UpdateStateTags();
}
```

And from `OnUnPossess` (the enemy died), right after `ClearStateTags();`:

```cpp
	// Clear the state tags before losing the pawn (its ability system and Music component live on it).
	ClearStateTags();
	SetMusicTargetPlayer(nullptr);
```

> **Talking point:** the target is the **player state**, not the pawn. If the player dies and respawns mid-fight, the
> player state is the same, so the minotaur's music still plays for them.
>
> **Blueprint version:** a Blueprint enemy does the same with the component's **Add Music Target** / **Remove Music
> Target** nodes (Target = the player's pawn, controller or player state), e.g. from its perception events. A trigger
> box works the same way: Add on begin overlap, Remove on end overlap.

## C2. The minotaur's Music component

`BP_CosmicMinotaur` (`/Game/Characters/Minotaur/Blueprints`) > Add Component > **Adaptive Music**. Three entries,
all When = **Owner Has Tags**:

| Name | Tags | Asks for | Other |
|---|---|---|---|
| Fighting | `Enemy.Hunting`, `Enemy.Minotaur.Searching` | Song `SONG_SawingTruth`, State `Music.State.Boss` | |
| Hunting | `Enemy.Hunting` | Layers: `Music.Layer.Guitar` | Hold For **2** s |
| Enraged | `Enemy.Minotaur.Enraged` | Layers: `Music.Layer.Guitar`; Effect: Gain dB **+3** | |

- **Fighting** keeps Sawing Truth playing while he hunts *or* searches. Boss (100) beats the level's Explore (0).
- **Hunting**'s Hold For keeps the guitars in for 2 s after he loses sight of the player behind a pillar, so a
  glimpse doesn't flicker them out and back in.
- **Enraged** is a stand-in: louder guitars until there's a real intense take.

## C3. The Fire Spiders' Music component

`BP_FireSpider` (`/Game/Characters/FireSpider/Blueprints`) > Add Component > **Adaptive Music**. One entry:

| Name | When | Tags | Asks for |
|---|---|---|---|
| Hunting | Owner Has Tags | `Enemy.Hunting`, `Enemy.Minotaur.Searching` | Layers: `Music.Layer.Lead` |

Only Gnawing Truth has a Lead layer, so the spiders add its solo guitar and never Sawing Truth's (that's the Solo
layer from A1).

## C4. Build and test the enemies

After the build, play any of the two levels (`Lvl_MusicDemo_GAS` works too, once Part 2 is done):

| Do | Hear |
|---|---|
| Let a Fire Spider see you | Gnawing Truth's Solo Guitar comes in; it goes when no spider is after you |
| Walk into the arena until the minotaur sees you | One-bar lead-in stinger, then Sawing Truth on the downbeat, with Heavy Guitars |
| Break line of sight behind a pillar | The guitars stay 2 s, then drop; Sawing Truth keeps going while he searches |
| Hold the grenade launcher during the fight | Sawing Truth's Solo Guitars (the player's Launcher entry) |
| Get him below half health | Guitars +3 dB (Enraged) |
| Lose him, or kill him | Outro stinger, then Gnawing Truth comes back in from the top |

Music Overview > Level, while playing, shows each enemy's **Plays for** (the player while it fights you, nobody
otherwise). If an enemy's entries never apply, check that the target is set (C1).

---

## What's next

**Part 2: GAS pull.** The GAS character already keeps its state as tags on its ability system, so its controller's
Music component reads them by itself. Part 2 adds the component to `BP_MusicDemoPlayerController_GAS`, explains
where the tags come from, and compares the two approaches.

Adding a new music reaction later, for push characters:
1. Define the tag (C++ `UE_DEFINE_GAMEPLAY_TAG` or `Config/Tags/MusicDemo.ini`).
2. `SetPushedTag(Tag, true/false)` where the state changes, and make sure every on has an off.
3. Add an entry to the player controllers' Music components (or edit them all at once from the Music Overview).
