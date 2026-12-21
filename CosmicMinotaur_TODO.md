# Cosmic Minotaur — To-Do

Character assets live in `Content/Characters/Minotaur` (`/Game/Characters/Minotaur`).
Blender source: `Documents/Blender/CosmicMinotaur_UE.blend` (low-poly `Minotaur_Low` is exported; the hidden `Minotaur_HighPoly` is kept for re-baking).

---

## NOW — Enemy AI (perception + behavior tree)

Goal: the minotaur patrols using EQS, notices the player by **sight**, **hearing** and **damage**, investigates noises/last-seen spots, and switches to **attack mode**.

### Step 1 — C++ (written, needs a full build)
New code in `Source/AMP_Example/Variant_Minotaur/AI/`:

- [x] `AMinotaurAIController` — AIController with an AIPerception component
  - Sight: 2000 cm radius, 2500 cm lose radius, 70° half-angle
  - Hearing: 2500 cm (the shooter weapons/projectiles already call `MakeNoise`)
  - Damage: any `ApplyDamage` on the minotaur is reported as a damage stimulus
  - Writes blackboard keys `AIState` (enum `EMinotaurAIState`: Patrol / Investigate / Attack), `TargetActor`, `InvestigateLocation`, `HomeLocation`
  - Sets walk speed per state (patrol 180, investigate 280, attack 450)
- [x] `UBTTask_MinotaurMeleeAttack` — faces the target, plays an attack montage (combo order or random), applies damage part-way through if the target is in reach and in front
- [x] `UBTService_MinotaurCombat` — drops a dead/invalid target, writes `InAttackRange`
- [x] `UBTTask_MinotaurSetAIState` — switches state through the controller (used to end an investigation)
- [x] `AMP_Example.Build.cs` — added `GameplayTasks`, `NavigationSystem` and the `Variant_Minotaur` include paths
- [ ] **Close the editor, build the project (Development Editor), reopen** — fix any compile errors

### Step 2 — Assets (after the build)
All in `/Game/Characters/Minotaur/AI`:

- [x] `BB_Minotaur` blackboard: `AIState` (Enum → `EMinotaurAIState`), `TargetActor` (Object/Actor), `InvestigateLocation` (Vector), `HomeLocation` (Vector), `PatrolLocation` (Vector), `InAttackRange` (Bool)
- [x] `EQS_MinotaurPatrol` query: donut of points around the querier (≈300–1500 cm), pathfinding test (reachable only), distance test (prefer farther), a bit of randomness
- [x] `BT_Minotaur` behavior tree:
  - **Attack** (AIState == Attack, aborts lower priority) + `Minotaur Combat Update` service
    - InAttackRange → `Minotaur Melee Attack` (MM_Attack_Biped_Melee_A/B/C montages) → short wait
    - else → Move To `TargetActor`
  - **Investigate** (AIState == Investigate) → Move To `InvestigateLocation` → wait/look around → `Minotaur Set AI State` (Patrol)
  - **Patrol** → Run EQS `EQS_MinotaurPatrol` → `PatrolLocation` → Move To → wait 2–4 s
- [x] `BP_MinotaurAIController` (child of `AMinotaurAIController`) with `BT_Minotaur` set
- [x] `BP_CosmicMinotaur`: AI Controller Class = `BP_MinotaurAIController`, Auto Possess AI = Placed in World or Spawned
- [x] **NavMesh**: make sure the test level has a NavMeshBoundsVolume covering the play area
- [x] Test in PIE: patrol → spot player → chase/attack → lose sight → investigate → back to patrol; shoot near him (hearing); shoot him from behind (damage)

---

## Later — Character polish

- [x] **Health, hit reactions and death** — done 2026-12-20 with `UEnemyHealthComponent` (800 HP, procedural additive knock-back on `spine_01`, `MS_Steel_Death_A`). See Docs/Gameplay_Reference.md §3c.
- [x] **Ragdoll on death** via `SK_CosmicMinotaur_PhysicsAsset` (2026-12-20; ragdoll self-collision off so he settles)
- [x] Hit-react clips: `MS_HitReact_*_Montage` play as a directional stagger (`EnemyReactionComponent`, 2026-12-21)
- [x] Tidied `SK_CosmicMinotaur_PhysicsAsset` (2026-12-21; was:  (no body on `spine_04` or `hand_r`; both `neck_01` and `neck_02` have tiny bodies))
- [x] **Lock movement during full-body montages** (`EnemyReactionComponent`, 2026-12-21; was:  — Bash (`MS_Bash_Montage`) and Shield Bang (`MS_ShieldBang_Montage`) currently let him slide if he moves
- [x] **Tail physics fixed** — the RigidBody/physics-asset setup collapsed the tail into the pelvis (bad constraint frames) and ignored joint drives, so the tail is now an `AnimDynamics` chain (tail_01→tail_06) in `ABP_CosmicMinotaur`. Tune there if needed: `GravityScale` (0.35, lower = less droop), angular limits (±8/12°), damping (0.85). `PA_CosmicMinotaur_TailSim` is now unused and can be deleted
- [x] **Proper PBR material** — `M_CosmicMinotaur_PBR` / `MI_CosmicMinotaur` (2026-12-21; check the look by eye; was:  — `M_CosmicMinotaur` is the generic FBX-import material (uses roughness as "shininess", ignores the metallic map)
- [x] **Player noise for hearing** — `FirstPerson/Blueprints/BPC_PlayerNoise` component on `BP_FirstPersonCharacter`: `Footstep` noise every 170 cm moved on the ground (loudness scales with speed, range 12 m) and a `Landing` noise (loudness from fall speed 0.5–1, range 20 m). Tunables + `bDrawDebug` under "Player Noise"
- [x] **Swapped Rampage for Paragon: Steel** — 37 Steel clips retargeted into `Animations/Steel` (`MS_` prefix) via `Retarget/RTG_Steel_To_CosmicMinotaur` (spine 60% / neck 70% rotation + pelvis +5 cm to cut Steel's hunch). New `BS_Minotaur_Locomotion` (idle / combat walk 225 / jog 450), Steel jumps in the state machine, and `MS_Attack_A/B/C`, `MS_Bash` (RMB) and `MS_ShieldBang` (R) montages replace the Rampage ones in the BP and BT
- [x] **Shield** — `Shield/SM_CosmicShield` (modelled in Blender, `M_CosmicShield` + 3 instances, glowing rim) on socket `shield_l` (lowerarm_l), attached in `BP_CosmicMinotaur`'s construction script
- [x] **Arm cleanup (quick fix)** — `ABP_CosmicMinotaur` AnimGraph: `WristDamp` blends hand_l/r 35% toward the ref pose (less wrist twist), `ElbowL`/`ElbowR` Modify Bone nodes open each elbow +15° about its hinge axis. Tune `BlendWeights` / the rotations there
- [x] **Scaled to 4 m** — `BP_CosmicMinotaur`: mesh scale 1.82 (Z −200), capsule 200/90, walk 820, accel 1800, braking 2200, jump 800, step 80. `BS_Minotaur_Locomotion` speed axis 0–820 (walk 410 / jog 820). C++: AttackRange 420, HitRange 470, Patrol/Investigate/Attack speed 330/510/820. Nav agents in `DefaultEngine.ini`: Default (r35/h200) + Minotaur (r90/h400/step 80), each with its own RecastNavMesh in Lvl_FirstPerson
- [ ] **Arm cleanup (proper fix)** — smooth elbow/wrist skin weights in Blender, add `lowerarm_twist_01_l/r` bones + Twist Corrective, then remove the quick-fix nodes above (they shift hand/shield position slightly)
- [x] **Heater shield** — `Shield/SM_CosmicShield_Heater` (Blender script `%TEMP%/mino_shield/make_heater.py`: wide arched top, pointed bottom, bowed face, glowing rim, boss + spikes), same 3 material slots/MIs. Socket `shield_l` rolled 50° so the top points up in combat stance/walk/block. Old round `SM_CosmicShield` is now unused (cleanup)
- [x] **Attack lean** — `ABP_CosmicMinotaur` bends spine_02..05 forward (Modify Bone nodes `Lean2..Lean5`, component space) by the pitch from his chest to the blackboard `TargetActor` (+`AttackAimHeightOffset` 40 cm), clamped to `MaxAttackLean` 40°, scaled by the UpperBody/DefaultSlot montage weight and smoothed (FInterpTo 8). Variables under the "Attack Lean" category
- [x] **Block ability** — AI-driven (2026-12-21): `BTTask_MinotaurShieldBlock` raises the shield when he's shot and walks in behind it, and `EnemyHealthComponent` guard cuts frontal damage to 20%. See Docs/Gameplay_Reference.md §3.6a. **Verify after the full build:** frontal versus rear damage while blocking.
- [x] **Shield charge** — `BTTask_MinotaurShieldCharge` (2026-12-21): wind-up, guarded sprint, 35 damage plus a big knockback, stunned if he hits a wall. Tested in PIE. **Verify after the full build:** dodge, miss and wall stun.
- [x] Block feedback (`NS_ShieldSpark`, `S_ShieldClang`; check by eye and ear). Still optional: a proper deploy clip (`MS_Steel_Ability_ShieldBlock_Deploy`) before the block loop
- [x] **Shield moves in the AI** — bash and taunt are in `BT_Minotaur` (2026-12-21); ground smash still unused. Was:  — shield bash (`MS_Bash_Montage`) as a gap-closer / guard-break, `MS_ShieldBang_Montage` as the 'spotted you' taunt (it's 8 s long — trim with a montage section or play rate); ground smash clips (`MS_Steel_Ability_GroundSmah_Start/Loop/End`) are retargeted but unused
- [x] **Hit reacts / death** — death uses `MS_Steel_Death_A`; the `MS_Steel_HitReact_*` clips are still unused (see ragdoll item above)
- [ ] **Player has no health** — the minotaur's swings call ApplyDamage on the player, but the plain first-person character in Lvl_FirstPerson has no health (only the Shooter variant's `ShooterCharacter` does), so hits do nothing visible there
- [x] **Hit detection by anim notify** — `Minotaur Melee Hit` notify (2026-12-21; was:  — replace the timed hit in `Minotaur Melee Attack` with anim notifies / a weapon trace on the fists for exact timing)
- [x] **LODs** — 4 LODs generated 2026-12-21 (was:  — mesh is ~100k verts with a single LOD; generate 2–3 LODs

## Music demo (plan: `Docs/MusicDemo_Steps.md`)

- [x] **Third demo character, Blueprint-only (`BP_MusicCharacter_BpOnly`)**: the music wiring done entirely in a Blueprint graph (push). Map `Lvl_MusicDemo_BpOnly`, game mode `BP_MusicDemoGameMode_BP`, controller `BP_MusicDemoPlayerController_BP`, HUD `UI_MusicDemoHUD_BP`. Done 2026-12-20, tested in PIE.
  - Parent `Character`; implements `ShooterWeaponHolder` and the new `MusicDemoHealable` in Blueprint.
  - Needs a full build at some point: `MusicDemoHealable` and the pickup change went in with Live Coding.
  - Possible later: a light GAS-pull Blueprint variant (an ASC component plus loose tags, a Blueprint context source that's polled or calls `Mark Context Dirty`). Attribute sets and effects would still need C++.

## Cleanup

- [ ] **Delete `Content/ParagonRampage`** with the editor closed (≈1300 files left; nothing outside it references it)
- [ ] **Delete `Content/ParagonSteel`** too once you're happy with the Steel clips (all minotaur assets are copies; re-retargeting more Steel clips needs it, so keep it until then)
- [ ] Delete the now-unused Rampage-based clips in `Animations/` (`MM_*`, `MM_Locomotion_Biped`), `Retarget/IK_CosmicMinotaur` and `Mesh/PA_CosmicMinotaur_TailSim` — nothing references them
- [ ] Optionally delete the stray `Saved/tmp_montage.t3d` and `Saved/ShieldShots/`
