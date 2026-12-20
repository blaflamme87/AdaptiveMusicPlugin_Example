# AMP_Example — Game Design Document

*Living document. Last updated: 2026-12-19.*
Task tracking lives in [`CosmicMinotaur_TODO.md`](CosmicMinotaur_TODO.md); this doc describes **what the game is and how it currently works**. Sections marked **TBD** are open design questions.

---

## 1. Overview

| | |
|---|---|
| **Project** | `AMP_Example` (Unreal Engine 5.9), the example project for the Adaptive Music Plugin |
| **Perspective** | First person |
| **Test level** | `/Game/FirstPerson/Lvl_FirstPerson` |
| **Core loop (current prototype)** | The player moves around an arena while a 4 m **Cosmic Minotaur** patrols, notices the player by sight, sound or damage, hunts them down and attacks |
| **Genre / pitch** | **TBD** |
| **Win / lose conditions** | **TBD**. The player has no health yet (see §6) |
| **Adaptive music design** | **TBD**. Natural hooks are the minotaur's AI states (Patrol → Investigate → Attack), see §7 |

---

## 2. Player

**Blueprint:** `BP_FirstPersonCharacter` (parent C++ `AMP_ExampleCharacter`)

| Stat | Value |
|---|---|
| Max walk speed | 600 cm/s |
| Jump Z velocity | 420 cm/s |
| Height (nav agent) | ~192 cm, uses the **Default** nav agent |
| Health | **None yet**. Minotaur hits call `ApplyDamage`, but nothing listens |

### 2.1 Noise (stealth hook)
Component `BPC_PlayerNoise` (`/Game/FirstPerson/Blueprints`) reports AI hearing events for the player:

| Noise | Tag | When | Loudness | Max range* |
|---|---|---|---|---|
| Footstep | `Footstep` | Every **170 cm** moved on the ground above **50 cm/s** | speed ÷ max speed, clamped 0.2–1.0 | 1200 cm |
| Landing | `Landing` | On landing with a fall speed of **250 cm/s** or more | fall speed ÷ 900, clamped 0.5–1.0 | 2000 cm |

\*Effective range = min(listener hearing range, max range) × loudness. A normal jump (~0.5 loudness) carries about 10 m, a full-speed footstep about 12 m.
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

1. **Attack** (highest priority, aborts the others). The `Minotaur Combat Update` service drops invalid targets and sets `InAttackRange`.
   - In range → `Minotaur Melee Attack` (face the target, play the next combo montage, apply damage) → short wait.
   - Out of range → Move To `TargetActor`.
2. **Investigate** → Move To `InvestigateLocation` → look around → back to **Patrol**.
3. **Patrol** → EQS `EQS_MinotaurPatrol` (reachable points 3–15 m away, favouring farther ones, with some randomness) → Move To → wait 2–4 s.

### 3.6 Combat
| Parameter | Value | Where |
|---|---|---|
| Attack range (starts a swing) | **300 cm**, centre to centre | `BTService_MinotaurCombat::AttackRange` |
| Hit range (damage reach) | **360 cm** | `BTTask_MinotaurMeleeAttack::HitRange` |
| Damage per hit | 20 | `BTTask_MinotaurMeleeAttack::Damage` |
| Hit timing | 45% into the montage (timed, not anim-notify yet) | `HitTimeFraction` |
| Combo | `MS_Attack_A` → `B` → `C` (UpperBody slot, so he can swing while moving) | `BP_CosmicMinotaur.ComboMontages` |
| Other moves | `MS_Bash_Montage` (shield bash), `MS_ShieldBang_Montage` (8 s shield-bang taunt). Both have player test inputs, neither is used by the AI yet | BP |

**Attack lean:** he was built to swing at a human-sized target, so a 4 m minotaur would swing over the player's head. While an attack montage plays, the Anim Blueprint bends `spine_02`–`spine_05` forward by the angle from his chest to the target's chest:
- `AttackAimHeightOffset` = 40 cm above the target's centre.
- Clamped to `MaxAttackLean` = 40°.
- Scaled by the montage weight and smoothed (interp speed 8).

At attack range this works out to about 25–33°, and his striking hand comes down to about 75–80 cm off the floor.

### 3.7 Animation (`ABP_CosmicMinotaur`)
- **Locomotion:** `BS_Minotaur_Locomotion`, with Direction −180..180 and Speed 0..820. Idle at 0, combat walk at 410, jog at 820. Jump states use Steel's start, fall and end clips.
- **Montage slots:** `UpperBody` (layered from `spine_01`, mesh-space rotation blend) and `DefaultSlot` (full body).
- **Post-processing, in order:**
  1. Wrist damp: hands blended 35% toward the reference pose.
  2. Tail: `AnimDynamics` chain `tail_01`→`tail_06` (gravity 0.35, ±8/12° limits, damping 0.85).
  3. Attack lean.
  4. Elbows opened +15°.
- **Retarget notes:** spine 60% and neck 70% rotation, pelvis raised 5 cm, to reduce Steel's hunch.
- Retargeted but **unused**: hit reacts F/B/L/R, Death A/B, Block deploy/idle, Ground Smash start/loop/end, jog/run/sprint variants.

### 3.8 Equipment: heater shield
- Shape: wide arched top, straight upper sides, pointed bottom, face bowed outward.
- Details: glowing purple rim, brass boss with a big centre spike, corner/side/bottom spikes and four face studs.
- Size: about 97 × 125 cm unscaled; about 1.8 × 2.3 m on the 4 m minotaur, spikes included.
- Mounting: socket `shield_l` on `lowerarm_l`, rolled 50° so the top points up in combat stance, walk and block. It's attached in `BP_CosmicMinotaur`'s construction script.
- Source: Blender script `%TEMP%/mino_shield/make_heater.py`.

---

## 4. World & Navigation

- **Test arena:** `Lvl_FirstPerson`, the first-person template arena, with one placed `BP_CosmicMinotaur` and a NavMeshBoundsVolume covering the play area.
- **Nav agents** (`Config/DefaultEngine.ini`, `NavigationSystemV1.SupportedAgents`). Each agent has its own RecastNavMesh in the level:

| Agent | Radius | Height | Step | Used by |
|---|---|---|---|---|
| Default | 35 | 200 | 35 | Player and human-sized pawns |
| Minotaur | 90 | 400 | 80 | Cosmic Minotaur (picked automatically from its capsule) |

---

## 5. Controls
First-person template defaults (WASD, mouse look, Space to jump; touch interface supported). **TBD** for anything game-specific.

---

## 6. Open design questions / not yet built
- Player health, damage feedback, death and respawn.
- Minotaur health, hit reacts, death and ragdoll (the clips are ready).
- Whether the minotaur should block with the shield, and how the player beats a block.
- Using the shield bash as a gap-closer and the shield bang as a "spotted you" taunt.
- Exact hit timing via anim notifies or weapon traces instead of the 45% timer.
- Stealth tuning: should crouching or slow walking be quieter? There's no crouch yet.
- Win condition, objectives and level layout beyond the test arena.

## 7a. Adaptive Music demo: two ways to wire it (planned)
The step plan is in [`Docs/MusicDemo_Steps.md`](Docs/MusicDemo_Steps.md). The AdaptiveMusic plugin (`Plugins/AdaptiveMusic`, with Harmonix) is installed and enabled.

- **Two playable characters** built from `BP_ShooterCharacter` (guns, health). They drive the **same** music in two ways:
  - `BP_MusicCharacter_Push` → C++ `AMusicDemoCharacter_Push` (no GAS). Pushes tags and values into the `AdaptiveMusicPlayerComponent` on the PlayerController.
  - `BP_MusicCharacter_GAS` → C++ `AMusicDemoCharacter_GAS`. Has an ability system on the pawn, keeps its state as gameplay tags and attributes, and a project-side `MusicContextSource_AbilitySystem` pulls them into the music.
- **Two levels** with an identical new layout: `Lvl_MusicDemo_Push` and `Lvl_MusicDemo_GAS`. Each contains everything `Lvl_Shooter` has, plus the minotaur. The layout is still to be designed.
- **Music:** different stems per weapon (firing itself doesn't drive music). The minotaur owns the music through an `AdaptiveMusicFocusComponent` while he hunts or searches for the player. Songs and stems are project content under `/Game/MusicDemo/Audio` (stems still to come).
- **Starting tag vocabulary** (to be finalized): `Player.Weapon.*`, `Player.State.Airborne`, `Player.State.Hurt` and `Player.State.Dead`, value `Music.Value.HealthPct`, and on the enemy side `Enemy.Minotaur.Hunting`, `Enemy.Minotaur.Searching` and `Music.Value.EnemyDistance`.

## 7. Audio & adaptive music (TBD)
Music state hooks already available from the AI:

| AI state | Suggested music intensity |
|---|---|
| Patrol | Ambient / exploration |
| Investigate (heard a noise, lost sight of the player) | Tension |
| Attack (hunting the player) | Combat |

Also available: the `Footstep` and `Landing` noise tags, and attack montage events.

---

## 8. Change log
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
