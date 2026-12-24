# AMP_Example — Gameplay Reference

*Reference notes for the example project's non-music gameplay: the player, the enemies' AI, combat, animation and art, the world and controls. Moved out of `GameDesignDoc.md` on 2026-12-21, because the GDD now only covers the Adaptive Music Plugin.*
Task tracking lives in [`CosmicMinotaur_TODO.md`](../CosmicMinotaur_TODO.md). Section numbers are kept from the old GDD, so older references still match. This file isn't kept up to date with every change.

---

## 2. Player

**Blueprint:** `BP_FirstPersonCharacter` (parent C++ `AMP_ExampleCharacter`)

| Stat | Value |
|---|---|
| Max walk speed | 600 cm/s |
| Jump Z velocity | 420 cm/s |
| Height (nav agent) | ~192 cm, uses the **Default** nav agent |
| Health | **None yet**. Minotaur hits call `ApplyDamage`, but nothing listens |

**Crouch view (music demo characters, 2026-12-23).** The first-person camera sits on the arms' `head` socket, and the arms hang off the body mesh. When crouching, `ACharacter` moves the body mesh back up by the capsule's height change so the feet stay on the floor, which cancelled the drop, so the view stayed at standing height. The three music demo characters now ease the arms (and camera) down by that change (96 → 40 half height = 56 cm) and back up when standing: `FMusicDemoCrouchView` (`Source/AMP_Example/Variant_MusicDemo/MusicDemoCrouchView.*`), ticked by `AMusicDemoCharacter` and `AMusicDemoCharacter_GAS`; Event Tick in `BP_MusicCharacter_BpOnly` (variables in its Crouch category; `CrouchViewSpeed` 12 ≈ 0.15 s). The template character is unchanged. Tested in PIE after the full build, all three characters (`Lvl_MusicDemo`, `_GAS`, `_BpOnly`): First Person Camera world Z 161.9 standing → ~106 crouched → 161.9 standing again.

**Crouch is a toggle (2026-12-23).** C / Left Ctrl toggles crouch. Jumping while crouched stands up and jumps: `ACharacter` can't jump while crouched, and a jump press that fails is cleared at the end of that movement update, so the stand-up has to happen first. C++ characters: an extra Jump binding stands up at once (`UnCrouch()` + `CharacterMovement->UnCrouch(false)`), so the base class's jump goes through the same frame. `BP_MusicCharacter_BpOnly` can't call the immediate stand-up, so it sets `JumpAfterStand`, and On End Crouch waits a tick (Delay Until Next Tick) and jumps. Tested in PIE with real key presses on all three: C, release → stays crouched; Space → standing and rising (~+270 cm/s); C, C → standing.

### 2.1 Noise (stealth hook)
Component `BPC_PlayerNoise` (`/Game/FirstPerson/Blueprints`) reports AI hearing events for the player. It is on `BP_FirstPersonCharacter` and on the three music demo characters (`BP_MusicCharacter`, `_GAS`, `_BpOnly`, component `PlayerNoise`):

| Noise | Tag | When | Loudness | Max range* |
|---|---|---|---|---|
| Footstep | `Footstep` | Every **170 cm** moved on the ground above **50 cm/s** | speed ÷ max speed, clamped 0.2–1.0 | 1200 cm |
| Crouched footstep | `Footstep` | Same, while crouched | the above × **0.5** (`CrouchedLoudnessScale`) | **600 cm** (`CrouchedFootstepRange`) |
| Landing | `Landing` | On landing with a fall speed of **250 cm/s** or more | fall speed ÷ 900, clamped 0.5–1.0 | 2000 cm |

\*Effective range = min(listener hearing range, max range) × loudness. A normal jump (~0.5 loudness) carries about 10 m, a full-speed footstep about 12 m, a crouched footstep about 3 m. (Max speed drops when crouched, so speed alone wouldn't make crouched steps quieter; hence the scale.) Tested on the minotaur with his sight off: walking from 10 m behind him got heard (Investigate); crouching to 2.3 m behind him didn't.
Tunables are in the component's **Player Noise** category; turn on `bDrawDebug` to see spheres sized to each noise's reach.
The Shooter variant's weapons and projectiles also call `MakeNoise`.

---

## 3. Enemy: Cosmic Minotaur

### 3.1 Concept
A 4 m rock-plated, cosmic-glowing bull brute with a tail. It fights with heavy one-handed swings and carries a spiked heater shield on its left forearm. Slow to notice, fast and relentless once it's hunting.

### 3.2 Assets
| What | Where |
|---|---|
| Character Blueprint | `/Game/Characters/Minotaur/Blueprints/BP_CosmicMinotaur` |
| Anim Blueprint | `/Game/Characters/Minotaur/Blueprints/ABP_CosmicMinotaur` |
| Mesh / skeleton | `/Game/Characters/Minotaur/Mesh/SK_CosmicMinotaur` (Tripo model, rigged in Blender: `Documents/Blender/CosmicMinotaur_UE.blend`) |
| Animations | `/Game/Characters/Minotaur/Animations/Steel` (`MS_*`, retargeted from Paragon: Steel) |
| Retargeter | `/Game/Characters/Minotaur/Retarget/RTG_Steel_To_CosmicMinotaur` |
| Shield | `/Game/Characters/Minotaur/Shield/SM_CosmicShield_Heater` + `M_CosmicShield` / `MI_CosmicShield_Body/Rim/Boss` |
| AI | `/Game/Characters/Minotaur/AI` (`BP_MinotaurAIController`, `BT_Minotaur`, `BB_Minotaur`, `EQS_MinotaurPatrol`) |
| C++ | `Source/AMP_Example/Variant_Minotaur/AI/` |

### 3.3 Physical stats
| Stat | Value |
|---|---|
| Height | **~4.06 m** (mesh scale 1.82, mesh Z offset −200) |
| Capsule | half-height 200, radius 90 |
| Speeds by AI state | Patrol **330**, Investigate **510**, Attack **820** cm/s |
| Acceleration / braking | 1800 / 2200 |
| Jump Z / max step height | 800 / 80 |
| Nav agent | **Minotaur** (radius 90, height 400, step 80), with its own navmesh |

### 3.4 Senses (`AMinotaurAIController`)
| Sense | Settings | Reaction |
|---|---|---|
| Sight (dominant) | 2000 cm, lose at 2500 cm, 70° half-angle, memory 5 s | Sees a valid target → **Attack**. Loses sight of it → **Investigate** where it was last seen |
| Hearing | 2500 cm, memory 3 s | Noise → **Investigate** the noise location (ignored while attacking) |
| Damage | memory 5 s | Hit by a valid target → **Attack** that target, otherwise **Investigate** |

`bOnlyTargetPlayers` limits targets to player-controlled pawns.

### 3.5 Behaviour (`BT_Minotaur`, blackboard `BB_Minotaur`)
States (enum `EMinotaurAIState`, BB key `AIState`):

1. **Attack** (highest priority, aborts the others). The `Minotaur Combat Update` service drops invalid targets and sets `InAttackRange`, `CanCharge` and `UnderFire`. Children, in priority order:
   - Order below is the real tree order: Taunt, Shield Charge, Shield Bash, Swing, Shield Block, Chase.
   - **Shield Charge** (`CanCharge`, 9 s cooldown) → `Minotaur Shield Charge` (§3.6a).
   - **Taunt** (`Minotaur Taunt Ready` decorator) → `Minotaur Taunt` plays the shield bang once when he first sees a target (and again after 45 s), if the target is 6–30 m away.
   - **Shield Bash** (`InAttackRange`, 8 s cooldown) → `Minotaur Shield Bash` (`MS_Bash_Montage`, 25 damage and a knock-back) → 0.4 s recovery.
   - **Swing** (`InAttackRange`) → `Minotaur Melee Attack` (face the target, play the next combo montage, apply damage) → short wait.
   - **Shield Block** (`UnderFire`, 4 s cooldown) → `Minotaur Shield Block` (§3.6a).
   - Otherwise → Move To `TargetActor`.
   - The charge sits above the swing, so getting into swing reach doesn't cut a charge short.
2. **Investigate** → Move To `InvestigateLocation` → look around → back to **Patrol**.
3. **Patrol** → EQS `EQS_MinotaurPatrol` (reachable points 4–15 m away, favouring farther ones, with some randomness) → Move To → wait 2–4 s.
   - **Patrol area (2026-12-23):** patrol points must be within **17.5 m** (2D) of the actor tagged `MinotaurPatrolCenter`, found by the EQS context `EQC_MinotaurPatrolCenter`. In the music demo that's the `MinotaurPatrolCenter` target point at the arena's center in `LI_MusicDemoArena` (the inner wall is at about 20 m), so he patrols the arena and not the outer hallway. If no patrol point is in reach (say he chased the player into the hallway), a second option picks the nearest reachable point inside the area, so he walks back in. Chasing and investigating still go anywhere. A level without the marker (`Lvl_FirstPerson`) patrols as before: the context falls back to the minotaur himself.

### 3.6 Combat
| Parameter | Value | Where |
|---|---|---|
| Attack range (starts a swing) | **300 cm**, centre to centre | `BTService_MinotaurCombat::AttackRange` |
| Hit range (damage reach) | **360 cm** | `BTTask_MinotaurMeleeAttack::HitRange` |
| Damage per hit | 20 | `BTTask_MinotaurMeleeAttack::Damage` |
| Hit timing | `Minotaur Melee Hit` anim notify on the montage (0.21 / 0.27 / 0.31 s for A/B/C, 0.44 s for the bash), found by sampling the hand speed. `HitTimeFraction` (45%) is only the fallback | `AnimNotify_MinotaurMeleeHit` |
| Combo | `MS_Attack_A` → `B` → `C` (UpperBody slot, so he can swing while moving) | `BP_CosmicMinotaur.ComboMontages` |
| Other moves | `MS_Bash_Montage` (shield bash, notify knock-back 1100/350) and `MS_ShieldBang_Montage` (shield-bang taunt, section 1.0–3.2 s at 1.15×). Both are now used by the AI | BP |
| Shield block and charge | See §3.6a | `BT_Minotaur` |

**Attack lean:** he was built to swing at a human-sized target, so a 4 m minotaur would swing over the player's head. While an attack montage plays, the Anim Blueprint bends `spine_02`–`spine_05` forward by the angle from his chest to the target's chest:
- `AttackAimHeightOffset` = 40 cm above the target's centre.
- Clamped to `MaxAttackLean` = 40°.
- Scaled by the montage weight and smoothed (interp speed 8).

At attack range this works out to about 25–33°, and his striking hand comes down to about 75–80 cm off the floor.

### 3.6a Shield block and shield charge
Both are C++ behavior tree tasks in `Source/AMP_Example/Variant_Minotaur/AI/`. They hold up the shield with `MS_ShieldBlock_Montage`: `MS_Steel_Ability_Block_Idle` on the `UpperBody` slot, so his legs keep walking, with a 0.2 s blend in and the section looped from code. While it's up they turn on the guard in `EnemyHealthComponent` (§3c).

**Guard:** hits from within 65° of where he's facing do 20% damage and a 30% knock-back. Hits from the side or back do full damage. Counterplay is to flank him, or to shoot him while his shield is down.

**Shield Block** (`BTTask_MinotaurShieldBlock`)
- Trigger: he was hit in the last 0.8 s (`UnderFire`), the target is out of swing reach and the 4 s cooldown has passed. It interrupts the chase.
- Shield up for 2–3.5 s while he walks at the target at 380 cm/s (instead of 820).
- Ends at the time limit, within 3 m of the target, or when the target gets into swing reach.

**Shield Charge** (`BTTask_MinotaurShieldCharge`)
- Trigger: the target is 7–18 m away, in line of sight, with feet within 1.5 m of his, and the 9 s cooldown has passed. It interrupts the chase and the block.
- **Opening charge:** his first charge on each target (blackboard `ChargedTarget` isn't that target yet) uses a wider window: 3.5–25 m. The charge outranks the bash and swing, so he opens every fight with it (right after the taunt) unless the target is hugging him. `ChargedTarget` is written when the run starts, so an aborted wind-up doesn't count. A respawned player is a new target, so they get another opener.
- **Enraged charge:** at or below 50% health he charges from anywhere 4 m or more away (line of sight and level feet still required; the 40 m cap is never reached because his sight loses the player at 25 m), every time the 9 s cooldown allows (`EnragedHealthFraction`, `EnragedChargeMinRange`/`MaxRange` on the combat service).
- **Wind-up, 0.6 s:** he plants his feet, raises the shield and turns to face the target. This is the player's warning.
- **Run:** up to 1500 cm/s (acceleration 5000), still guarding, for up to 2 s. He steers toward the target at 45°/s until he's within 6 m, then commits to a straight line, so a late sidestep dodges him.
- **Contact** (capsules within 70 cm, target in front): 35 damage, and the target is launched at 2200 cm/s away plus 650 cm/s up.
- **Wall:** if his speed drops below 35% after 0.35 s, he's slammed into something. He's stunned for 1.8 s with his guard down, playing `MS_ChargeStun_Montage` (`MS_Steel_HitReact_Front` at 0.45× rate).
- **Miss or time out:** shield down, 0.7 s recovery, back to the chase.

**Locomotion:** `BS_Minotaur_Locomotion`'s speed axis now runs to 1500, with `MS_Steel_Sprint_Fwd` and the `Run_*_Combat` clips there, so his feet keep up during the charge.

**Block feedback:** `EnemyHealthComponent.OnBlocked` fires on a guarded frontal hit. `BP_CosmicMinotaur` spawns `NS_ShieldSpark` (a hot orange copy of the engine `RadialBurst`) on the shield face and plays `S_ShieldClang` (a synthesized 0.55 s anvil hit: a punchy low thud plus a short metallic ring that fades in about 0.1 s, between a bell and a dead thunk; volume 0.9, pitch 0.88–1.08). The logic is tested, but the look and sound haven't been checked by eye and ear.

**Movement lock and stagger** (`EnemyReactionComponent` on `BP_CosmicMinotaur`):
- While a montage with a track on a full-body slot (`DefaultSlot`) plays, he can't move (`MOVE_None`). It's released on blend-out. The block is on `UpperBody`, so he still walks while blocking.
- 60 damage inside 1.5 s (3 s cooldown, not while guarding or dead) plays a directional stagger, `MS_HitReact_Front/Back/Left/Right_Montage`, picked from where the hit came from.

### 3.7 Animation (`ABP_CosmicMinotaur`)
- **Locomotion:** `BS_Minotaur_Locomotion`, with Direction −180..180 and Speed 0..820. Idle at 0, combat walk at 410, jog at 820. Jump states use Steel's start, fall and end clips.
- **Montage slots:** `UpperBody` (layered from `spine_01`, mesh-space rotation blend) and `DefaultSlot` (full body).
- **Post-processing, in order:**
  1. Wrist damp: hands blended 35% toward the reference pose.
  2. Tail: `AnimDynamics` chain `tail_01`→`tail_06` (gravity 0.35, ±8/12° limits, damping 0.85).
  3. Attack lean.
  4. Elbows opened +15°.
  5. Hit react: additive world-space rotation on `spine_01` from `EnemyHealthComponent` (§3c).
- **Retarget notes:** spine 60% and neck 70% rotation, pelvis raised 5 cm, to reduce Steel's hunch.
- Retargeted but **unused**: Death B, Block deploy, Ground Smash start/loop/end, jog/run/sprint variants.

### 3.8 Equipment: heater shield
- Shape: wide arched top, straight upper sides, pointed bottom, face bowed outward.
- Details: glowing purple rim, brass boss with a big centre spike, corner/side/bottom spikes and four face studs.
- Size: about 97 × 125 cm unscaled; about 1.8 × 2.3 m on the 4 m minotaur, spikes included.
- Mounting: socket `shield_l` on `lowerarm_l`, rolled 50° so the top points up in combat stance, walk and block. It's attached in `BP_CosmicMinotaur`'s construction script.
- Source: Blender script `%TEMP%/mino_shield/make_heater.py`.

---

## 3b. Enemy: Fire Spider
A fast, low enemy that pounces. It's built from the Infinity Blade: Adversaries pack, with no C++ of its own: it reuses the minotaur's AI classes.

- **Assets** (`/Game/Characters/FireSpider`):
  - `BP_FireSpider` (Character): mesh `SK_EXO_Creature_Spider02`, with material override `CharM_Creature_Spider_Fire`.
  - The 13 pack assets the spider uses were moved here from the pack: `Mesh/` (mesh and skeleton), `Materials/` (base and fire), `Textures/` (6) and `Animations/Pack/` (`ExoGame_Spider_Idle`, `_Walk`, `_Death`). Nothing else in the project uses the pack, so `/Game/InfinityBladeAdversaries` can be deleted.
  - `ABP_FireSpider`: an Idle/Walk state machine and a `DefaultSlot` for montages.
  - `AM_FireSpider_Lunge` and `A_FireSpider_Lunge`: a root-motion copy of the pack's `ExoGame_Spider_Attack_Melee`, trimmed to end at the landing (1.07 s). The pack clip's recovery after landing made the body rear up twice.
  - `BP_FireSpiderAIController` and `BT_FireSpider`.
- **Body:** capsule radius 70, half-height 70. The mesh is at z −70, yawed −90° (the pack's mesh faces +Y). About 2.7 m across the legs.
- **Movement:** orient to movement at 540°/s, acceleration and braking 2400. Max walk speed 650; the AI sets the speed per state: patrol 220, investigate 420, attack 650.
  - The walk cycle (0.29 s, about 250 cm/s) plays at `Speed / 250`, clamped to 0.6–3.5, so the feet keep up at any speed.
  - Idle and Walk switch at 25 / 10 cm/s.
  - **Idle is a held pose** (frame 0 of `ExoGame_Spider_Idle`, through a Sequence Evaluator). The pack's idle is a 0.29 s clip that doesn't loop: its last frame is 15 cm higher and 11° off its first, so looping it made the spider pop several times a second.
- **AI:** `BP_FireSpiderAIController` is a child of `AMinotaurAIController`. It has the same senses, the same patrol, investigate and attack states, and the shared `BB_Minotaur`. Drive Music Focus is off, so the spider doesn't change the music.
  - Its nav agent is chosen automatically by its capsule: the Minotaur agent (radius 90). So like the minotaur, it's sized for the big gates.
- **Lunge attack** (`BT_FireSpider`): the combat service triggers it within 3.8 m. The melee task faces the target, then plays `AM_FireSpider_Lunge` (1.07 s, then a 0.3 s blend into idle that starts at the end).
  - The spider crouches for about 0.5 s, then leaps about 3.4 m forward and up to 1.25 m high, landing at about 1.07 s. Root motion carries the capsule.
  - At 95% of the montage (about 1.02 s, just before touchdown), it deals 15 damage if the player is within 2.2 m and in front.
  - It recovers for 0.8 ± 0.3 s before the next lunge.
- **Tested** in PIE on `Lvl_MusicDemo_GAS`, spawned with `summon`. It spotted the player, chased, lunged, and the hits landed.
- **Placed:** 4 spiders (`FireSpider_1`–`4`, outliner folder `Enemies`) in the outer ring of `LI_MusicDemoArena`, at 45°, 135°, 200° and 335°, radius 25.75 m, facing along the ring. That puts them at least about 27 m from the player spawn (270°). They appear in both music demo maps.
- **Health:** 100 HP (`EnemyHealthComponent`, see §3c). Four bullets kill it. Death plays `ExoGame_Spider_Death`, and the hit react tilts `b_SPR_Body` 18°.

---

## 3c. Enemy health, hit reacts and death (`UEnemyHealthComponent`)
A C++ component (`Source/AMP_Example/Variant_MusicDemo/EnemyHealthComponent`) that any enemy Blueprint can add. It listens to the owner's `OnTakeAnyDamage`, so the existing projectiles' `ApplyDamage` works with no changes.

| Enemy | Max HP | Hit react angle | Death animation (fallback if no ragdoll) |
|---|---|---|---|
| Cosmic Minotaur | 800 | 8° on `spine_01` | `MS_Steel_Death_A` |
| Fire Spider | 100 | 18° on `b_SPR_Body` | `ExoGame_Spider_Death` |

- **Hit react (additive knock-back):** on each hit, the component builds a rotation that tips the body away from the shot (axis = Up × direction away from the hit).
  - It eases out to full angle in 0.05 s, then eases back in 0.35 s.
  - The Anim Blueprint reads `GetHitReactRotation()` every frame and applies it with an additive, world-space `ModifyBone` after all other posing. That's procedural, so no hit-react clips are needed, and it layers on top of walking and attacking.
- **Death:** stops the AI and destroys its controller (for the minotaur, that releases the music focus), turns off movement and capsule collision, and stops montages. Then:
  - **Ragdoll** (`bRagdollOnDeath`, on by default): the mesh switches to the `Ragdoll` collision profile and simulates every body. It keeps the velocity it had (a lunging spider keeps flying) plus a shove away from the killing hit (`DeathShoveSpeed` 350 cm/s, `DeathLiftSpeed` 150 cm/s up). Props attached to the mesh (the minotaur's shield) stop colliding.
  - **Self-collision is off** (`bRagdollSelfCollision` = false): the minotaur's bulky capsules overlap, and letting them collide made his corpse squirm for 6+ s instead of settling. With it off he settles in about 1.5–3.5 s; the spider in under 1 s. Side effect: corpses don't collide with other ragdolls.
  - **Physics assets:** the minotaur uses `SK_CosmicMinotaur_PhysicsAsset` (28 bodies); the spider uses the new auto-generated `PA_FireSpider` (19 bodies) in `/Game/Characters/FireSpider/Mesh`.
  - Without a physics asset (or with ragdoll off), the `DeathAnimation` plays instead, as before.
  - The corpse is removed after 8 s (`CorpseLifeSpan`).
  - **Respawn** (`bRespawn`, on by default; `RespawnDelay` 30 s from death): a fresh copy of the enemy (same class, class defaults) spawns where it started, in the same level, with a new AI controller. Pickups already respawn on their own: health 20 s, weapons 4 s.
  - Ammo is effectively infinite: the template weapons refill the magazine as soon as it's empty (no reserve ammo, no reload).
- **Guard:** `SetGuarding(bool)` turns on frontal blocking. While it's on, hits whose source is within `GuardHalfAngle` (65°) of the facing take `GuardDamageMultiplier` (0.2) of their damage and a `GuardHitReactScale` (0.3) knock-back. `OnBlocked(DamageTaken, HitFrom)` fires for each blocked hit. `GetLastDamageTime()` feeds the minotaur's `UnderFire` key.
- **Events:** `OnDamaged(Health, MaxHealth)` and `OnDied`, for Blueprint or music hooks later.

## 3d. Weapons and projectiles in the music demo
The template weapons don't change. The music demo uses children:

- **Projectiles** (`/Game/MusicDemo/Projectiles`): `BP_MusicDemoProjectile_Bullet` (pistol and rifle, 25 damage) and `BP_MusicDemoProjectile_Grenade` (50 damage, explodes).
  - They glow with the unlit `M_ProjectileGlow` (`GlowColor` × `GlowStrength`): orange `MI_ProjectileGlow_Bullet`, green `MI_ProjectileGlow_Grenade`.
  - Deferred Destruction Time is 0, so they're destroyed on the first hit after dealing damage. The template bullets bounce and stay for 6 s.
- **Weapons** (`/Game/MusicDemo/Weapons`): `BP_MusicDemoWeapon_Pistol`, `_Rifle` and `_GrenadeLauncher` fire the demo projectiles.
- **Data table** `DT_MusicDemoWeaponData`: a copy of `DT_WeaponData` (same row names) that spawns the demo weapons. The arena's three weapon pickups use it. Weapon music tags still work, because the tag lookup walks up the class chain.

---

## 4. World & Navigation

- **Test arena:** `Lvl_FirstPerson`, the first-person template arena, with one placed `BP_CosmicMinotaur` and a NavMeshBoundsVolume covering the play area.
- **Nav agents** (`Config/DefaultEngine.ini`, `NavigationSystemV1.SupportedAgents`). Each agent has its own RecastNavMesh in the level:

| Agent | Radius | Height | Step | Used by |
|---|---|---|---|---|
| Default | 35 | 200 | 35 | Player and human-sized pawns |
| Minotaur | 90 | 400 | 80 | Cosmic Minotaur and Fire Spider (picked automatically from their capsules) |

---

## 5. Controls
First-person template defaults (WASD, mouse look, Space to jump; touch interface supported). **TBD** for anything game-specific.

**Music demo weapon cycling** (both music demo characters):
| Input | Action |
|---|---|
| Mouse wheel up / down | Next / previous weapon slot |
| Left Shift (template swap key) | **Nothing**: removed on the music demo characters |
| C or Left Ctrl (toggle) | Crouch: press to crouch, press again to stand; Space while crouched stands up and jumps (all three music demo characters; `IA_Crouch` in `IMC_MusicDemo`). Quieter footsteps, and the music's guitars go palm-muted |

- Slots are **Unarmed**, then each picked-up weapon in pickup order. They wrap around both ways. There's no inventory beyond that; picking up a new weapon still equips it right away.
- **Unarmed** hides the weapon and puts the arms and body back on the character's own anim Blueprints (`ABP_FP_Copy`, `ABP_Unarmed`). The ammo counter shows 0/0. It removes the weapon music tag, so Forward March drops its Guitar.
- Music follows the weapon **in hand**, not the weapons owned. Switching to the grenade launcher is meant to bring in the full mix (its lead stem isn't made yet; see §6).
- Code: `MusicDemoWeaponCycling.h/.cpp` (slot math and anim restore) and `CycleWeapon(Direction)` on `AMusicDemoCharacter` and `AMusicDemoCharacter_GAS`. The template `AShooterCharacter` is unchanged: the music demo characters remove its swap-key binding, because the template's own swap can't handle Unarmed and the wheel is the only way to switch.
- Assets: `/Game/MusicDemo/Input/IA_CycleWeapon` (Axis 1D) and `IMC_MusicDemo` (Mouse Wheel Axis), added to both music demo player controllers. `CycleWeaponAction` is set on `BP_MusicCharacter` and `BP_MusicCharacter_GAS`.

---

## 6. Open design questions / not yet built
- **TODO (user): grenade-launcher lead stem.** Record it, then add it to `SONG_ForwardMarch` as a new layer (off by default) with a rule on `Player.Weapon.Launcher`, so the full mix only plays while the launcher is in hand.
- Player health, damage feedback, death and respawn.
- Using the retargeted hit-react clips instead of (or on top of) the procedural knock-back (§3c).
- Feedback for a blocked hit: a spark or clang on `OnBlocked`.
- Using the shield bash (`MS_Bash_Montage`) as a guard-break, and the shield bang as a "spotted you" taunt.
- Exact hit timing via anim notifies or weapon traces instead of the 45% timer.
- Stealth tuning: crouching is quieter now (§2.1); slow walking is only quieter through the speed-based loudness.
- Win condition, objectives and level layout beyond the test arena.

---

## Change log (history, to 2026-12-21)
- **2026-12-19**
  - Cosmic Minotaur imported and rigged.
  - Animations moved from Paragon: Rampage to Paragon: Steel (Rampage's tail sim replaced by `AnimDynamics`).
  - Round shield added, then replaced with the spiked heater shield.
  - Arm deformation quick fix (wrist damp, elbows +15°).
  - Scaled to 4 m, with matching speeds, blendspace, ranges and a second nav agent.
  - Attack lean added.
  - Attack range cut from 420 to 300 and hit range from 470 to 360, so he closes in before swinging.
  - Player footstep and landing noise component (`BPC_PlayerNoise`) added.
  - AdaptiveMusic plugin (with Harmonix) installed and verified loading.
  - Music demo planned: GAS-pull and push characters, two levels, a shared tag vocabulary (`Docs/MusicDemo_Steps.md`).
  - Music demo Step 1 C++ written (not compiled yet): push character, GAS character with attribute set, damage effect and ability-system context source, native tag vocabulary, and the minotaur's music focus hookup (Hunting/Searching focus tags, EnemyDistance value).
  - Music demo Step 3 Blueprints added in `/Game/MusicDemo/Blueprints`: `BP_MusicCharacter` / `_GAS`, one player controller per character (each respawns its own pawn), two game modes, and a `MusicFocus` component (Priority 100) on the minotaur. Music tags are verified in PIE for both characters and for the minotaur focus.
  - Renamed the non-GAS demo Blueprints to drop the "Push" suffix: `BP_MusicCharacter`, `BP_MusicDemoPlayerController`, `BP_MusicDemoGameMode` (the GAS ones keep `_GAS`). The planned level is now `Lvl_MusicDemo` / `Lvl_MusicDemo_GAS`.
  - Renamed the non-GAS C++ character `AMusicDemoCharacter_Push` to `AMusicDemoCharacter` (CoreRedirect added in `DefaultEngine.ini`).
  - Music demo levels built: the "Colosseum" layout as Level Instance `LI_MusicDemoArena`, placed in `Lvl_MusicDemo` and `Lvl_MusicDemo_GAS` (arena with pillars, gates and player-only crawl holes, ring corridor with cover, stands). Navmesh built for both agents; GAS map tested in PIE.
  - Music demo stems imported from ArchonCrucible into `/Game/MusicDemo/Audio`: Forward March (`FM_Drums`, `FM_BassGuitar`, `FM_Guitar`, `FM_TempoMap`; 125 BPM, 44 bars) and Alien Crash Landing (`ACL_Drums`, `ACL_Guitars`, `ACL_TempoMap`; 145 BPM, 16 bars).
  - Music demo songs built and working in PIE. Forward March is the level song: Drums and Bass, plus Guitar once any weapon is held. Alien Crash Landing is the minotaur's focus song: Drums, plus Guitars while Hunting. The director config `MusicDirector_Demo` resumes the level song after the fight. It's handed to the music by `BP_MusicDirector`, placed in `LI_MusicDemoArena`.
  - Music demo rules (Step 7): Hurt muffles the music to 1000 Hz, Dead to 350 Hz and −12 dB (both also during the minotaur's song), and the minotaur's Guitars get +4 dB while he's hunting within 5 m. Verified in PIE.
  - Infinity Blade: Adversaries pack (UE 4.21 content from the vault cache) copied to `/Game/InfinityBladeAdversaries`: 22 creatures (31 skeletal meshes, 334 animations), plus an `Overview` map. Everything loads in 5.9. The only load error is the Gruntling skeleton's missing UE4 preview mesh. Not used in any level yet.
  - Fire Spider enemy added (§3b): Spider02 with the fire material, walk/idle locomotion, and a root-motion lunge attack, driven by a Blueprint child of the minotaur AI with its own behavior tree. Tested in PIE.
- **2026-12-20**
  - 4 Fire Spiders placed in the Colosseum's outer ring (in `LI_MusicDemoArena`, so both maps get them).
  - Health pickups: new C++ `AMusicDemoHealthPickup`, plus `Heal()` on both music demo characters (applied with Live Coding). `BP_HealthPickup` and `M_HealthPickup` are in `/Game/MusicDemo/Pickups`, with 4 pickups placed. Tested in PIE on both maps: 40% → 70%, the Hurt tag cleared, and a pickup isn't used at full health. This was also the first PIE run of the non-GAS `Lvl_MusicDemo`: the spiders and pickups load and work there.
  - Projectiles glow and are destroyed on hit: child projectiles, weapons and data table for the music demo (§3d). Template assets unchanged.
  - Enemies take damage: new C++ `UEnemyHealthComponent` (§3c) with health, death and an additive knock-back hit react, on the minotaur (800 HP) and the spider (100 HP). Tested in PIE on the GAS map: rifle bullets killed a spider and hurt the minotaur, and the bullets were destroyed on impact.
  - Weapon cycling for the music demo (Step 8): the mouse wheel steps through Unarmed plus the picked-up weapons (§5). The template's Left Shift swap is removed on the music demo characters. Unarmed drops the Guitar from Forward March. Tested in PIE on both maps.
  - Music demo guide written: `Docs/MusicDemo_TwoWays.md` (Step 9). The minotaur TODO now has health, hit reacts and death marked done.
  - Fire Spider's 13 Infinity Blade assets moved into `/Game/Characters/FireSpider` (Mesh, Materials, Textures, Animations/Pack), so the rest of the pack can be deleted.
  - Fixed: Fire Spider and health pickup rotation rates were set on pitch instead of yaw (a Python `Rotator` argument-order mistake), so the spiders never turned to face where they walked and the pickups tumbled. Both now turn around Z.
  - Fixed the Fire Spider's stutter after attacking: the idle is now a held pose (the pack's idle clip doesn't loop and popped), and the lunge montage ends at the landing (its recovery tail bobbed twice). Hit timing moved from 60% to 95% to keep the hit at touchdown.
  - Ragdoll on death for both enemies (`UEnemyHealthComponent`): keeps momentum plus a shove from the killing hit, self-collision off so the minotaur settles. New `PA_FireSpider` physics asset. Tested in PIE on the GAS map.
  - Template change (user-approved): `IShooterWeaponHolder` made Blueprint-implementable so a Blueprint-only character can use the existing weapons and pickups. Weapons and pickups now call it with `Execute_*`/`Implements<>` (and tolerate an owner that isn't a holder); the weapon's activate, deactivate, fire and ammo functions are Blueprint-callable. No behavior change for the C++ characters. Needs a full build.
  - Blueprint-only music demo character: `BP_MusicCharacter_BpOnly` (parent `Character`) with its own map `Lvl_MusicDemo_BpOnly`, game mode, player controller and HUD widget (a Blueprint copy of the template's, whose events can't be called from Blueprints). All its logic is in the graph: input, weapon holder interface, wheel cycling with Unarmed, health and death, music tag push and cleanup. New C++ interface `IMusicDemoHealable` (Live Coding) lets `AMusicDemoHealthPickup` heal it. Tested in PIE: weapon pickups and tags, firing and ammo HUD, cycling, Hurt, healing, Dead, ragdoll, respawn with tags cleared.
  - Colosseum: only 2 openings between the ring corridor and the arena now, the east and west gates. The north and south gates and the 4 player-only crawl holes are walled up in `LI_MusicDemoArena`, so all three maps change. Navmesh rebuilt and saved in all three. Checked on the navmesh: south corridor → arena is about 62 m (was 8 m) for the player and 67 m for the minotaur; the east and west gates are unchanged.
- **2026-12-21**
  - Fixed the gun not following the hand on the Blueprint-only character. The template arms anim BPs only find the camera on C++ `ShooterCharacter`, so the new `LinkArmsAnim` function gives it to them.
  - Minotaur shield block and shield charge (§3.6a): two new behavior tree tasks, frontal guard in `EnemyHealthComponent`, `CanCharge` and `UnderFire` keys from the combat service, `MS_ShieldBlock_Montage` and `MS_ChargeStun_Montage`, and sprint samples in `BS_Minotaur_Locomotion`. Applied with Live Coding; needs a full build. Tested in PIE: the wind-up, the run to 1500 cm/s, and 35 damage on contact. With the user's feedback, the knockback was raised from 1300/450 to 2200/650 cm/s, so the player now flies about 13 m (was about 4 m) and up 2 m. The block damage cut and the wall stun aren't tested yet.
  - Minotaur backlog done (all tested in PIE unless noted). C++ applied with Live Coding; **needs a full build**.
    - AI: shield bash and the shield-bang taunt are in `BT_Minotaur` (§3.5); `BB_Minotaur` gained `TauntedTarget` and `TauntTime`.
    - Hit timing now comes from a `Minotaur Melee Hit` anim notify on the attack and bash montages (§3.6). `EnemyReactionComponent` adds the movement lock and directional stagger, and `EnemyHealthComponent` gained the guard and `OnBlocked` (§3.6a).
    - Block feedback: `NS_ShieldSpark` and `S_ShieldClang` (logic tested, look and sound not yet checked).
    - `SK_CosmicMinotaur_PhysicsAsset` tidied: bodies added on `spine_04` and `hand_r`, the `neck_02` body removed. Ragdoll tested: he settles in about 2 s and the joint lengths hold.
    - New PBR material `M_CosmicMinotaur_PBR` with instance `MI_CosmicMinotaur` on the mesh (uses the roughness and metallic maps). It compiles and renders in PIE; the look needs a check by eye. The old `M_CosmicMinotaur` is unused.
    - 4 LODs generated on `SK_CosmicMinotaur` (123.9k / 35.8k / 19.6k / 10.9k verts, switching at screen size 0.5 / 0.25 / 0.125).
    - Not done: the arm skin-weight and twist-bone cleanup, which needs Blender.
  - `S_ShieldClang` remade at the user's request: the first version rang like a bell. It's now a punchy, muted anvil thunk, and the pitch range dropped to 0.85–1.0. The old sound is kept as `Saved/Audio/S_ShieldClang_bell_old.wav`.
  - `S_ShieldClang` second pass: the muted thunk was too dead, so it's now midway between that and the bell. The ring lasts about 4× longer, the highs open up to about 4.8 kHz, and the pitch range is 0.88–1.08. The earlier versions are kept as `Saved/Audio/S_ShieldClang_bell_old.wav` and `S_ShieldClang_thunk_old.wav`.
  - Opening shield charge, at the user's request: the first charge on each target can start from 3.5–25 m (normally 7–18 m), so it reliably opens the fight. New `ChargedTarget` blackboard key; new `OpeningChargeMinRange`/`MaxRange` and `ChargedTargetKey` settings on the combat service and the charge task. **Needs a full build** (new properties), then the two `ChargedTargetKey` selectors in `BT_Minotaur` must be set.
  - Enraged charge, at the user's request: below half health he charges from any distance of 4 m or more (up to 40 m, in line of sight), still on the 9 s cooldown. New `GetMaxHealth()` on `EnemyHealthComponent`. Part of the same full build.
  - Opening and enraged charge wired in `BT_Minotaur` (`ChargedTargetKey` on the combat service and the charge task) after the full build. Tested in PIE: from 5 m on first contact he charges straight away (1500 cm/s, 35 damage); afterwards 5 m gives no charge and 11 m does (normal 7–18 m); at 350/800 HP, 4.9 m and 23 m both allow a charge, and a real charge from 20 m hit for 35.
