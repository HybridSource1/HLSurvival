# HL Survival — game code

Co-op wave survival (1–4 players) built on the Source SDK 2013 Multiplayer branch (the TF2-era SDK), using the HL2MP project as the base and bringing over HL2's NPCs. See the outline doc for the design; this file covers the code.

Base commit: `ValveSoftware/source-sdk-2013@8838b7c` (master, 2026-12-06).

## Build

The mod is a new VPC game, `HLSURVIVAL`, alongside `hl2mp` and `tf`. All survival code is behind `#ifdef HLSURVIVAL`, so stock HL2MP still builds unchanged.

**Windows (VS2022):** `src\createallprojects.bat` (now includes `/hlsurvival`), open `everything.sln`, build, and run `Client (HL Survival)`.

**Linux (Steam Runtime):** `src/buildallprojects` (now includes `/hlsurvival`). Run with `game/mod_hlsurvival`.

To generate only the survival projects:

```
devtools/bin/vpc /hlsurvival /linux64 /ninja /define:SOURCESDK +everything /mksln _vpc_/ninja/sdk_hlsurvival_release
```

Needs Source SDK Base 2013 Multiplayer (app 243750). Episode content is mounted from `hl2_complete`, with HL2 (app 220) as a fallback; CS:S content (app 240) is mounted for the CS:S weapons port.

## Layout

| Path | What |
|---|---|
| `game/mod_hlsurvival/` | Mod folder: `gameinfo.txt`, configs, HUD layout, key binds, `hlsurvival.fgd` |
| `src/game/server/server_hlsurvival.vpc`, `src/game/client/client_hlsurvival.vpc` | Projects (HL2MP's file lists + Hunter, Zombine, fast zombie + survival code) |
| `src/game/shared/hlsurvival/` | Game rules, networked game state, shop catalogue, movement tuning |
| `src/game/server/hlsurvival/` | Wave director, economy, downed/revive, support drops, map entities, AI helpers |
| `src/game/client/hlsurvival/` | HUD, revive HUD, buy menu, view bob / camera feel |

## Not HL2DM any more

HL Survival still builds on HL2MP's code (networking, weapons, prediction) but none of the deathmatch layer is used:

- **Player:** `CHLSurvival_Player` / `C_HLSurvival_Player` (`hlsurvival/survival_player.*`, `hlsurvival/c_survival_player.*`) is the `player` entity. Loadout, fixed per-slot rebel models, no teams (everyone `TEAM_UNASSIGNED`, spectators allowed), downed/revive, late-join spectate, view bob. `CHL2MP_Player` is stock again.
- **Player animation:** players use HL2's rebel models. `CHLSurvival_Player::SetAnimation` tries the HL2MP player activity first, then the HL2 NPC activity through the weapon's NPC activity table (`ACT_RUN_AIM` -> `ACT_RUN_AIM_RIFLE`...). The sequence is picked on the server and networked, so other players animate.
- **Rules:** no frag/time limit, ready-restart or cl_playermodel/team switching; map items don't respawn.
- **Content:** `gameinfo.txt` keeps HL2MP first (its UI files are what the HL2MP interface code expects). HL2MP's player models share file names with HL2's NPC models, so `tools/extract_npc_models.py` copies HL2's NPC versions (Combine, Metrocops, citizens) into the mod folder, which wins over every VPK.
- **UI:** own `GameMenu.res`, `motd.txt`, scoreboard says "Survivors".
- **Weapons** keep their HL2 entity names (`weapon_smg1`...) so HL2 maps and NPC keyvalues work; NPC support is built into `CWeaponHL2MPBase`.

## Changes to shared SDK code

These are small, guarded where they change behaviour, and keep stock HL2MP and HL2 working:

- **Player lookups for 4 players.** New `UTIL_GetNearestPlayer`, `UTIL_GetNearestVisiblePlayer`, `UTIL_IsPositionVisibleToAnyPlayer`, `UTIL_IsInAnyPlayerViewcone` (`util.h`) and `AI_GetNearestPlayer` / `AI_GetNearestVisiblePlayer` (`ai_utils.h`). In singleplayer they return the local player, so HL2 behaviour is unchanged.
- Call sites switched to them: `CAI_BaseNPC` (think efficiency per NPC, think rebalancing, player avoidance, `!player`, out-of-view spawn spots), `ai_basenpc_schedule` (two NULL-player crashes), `basecombatcharacter`, Metrocop (player-1 crashes), Strider, Zombine (grenade pull now works in MP), enemy finder, Hunter.
- `HL2_InitDefaultAIRelationships()`: HL2's relationship table pulled out of `CHalfLife2` so other rules can reuse it. HL2MP never set relationships, so NPCs ignored players.
- **NPCs can use HL2MP weapons** (`weapon_hl2mpbase`, SMG1, AR2, pistol, shotgun): fire anim events, `CapabilitiesGet`, the AR2 energy ball, and HL2's NPC activity tables. The MP weapons were player-only, so armed Combine never fired.
- NPC bullet damage (`CHLSurvivalRules::GetAmmoDamage`). HL2MP's ammo table has 0 NPC damage; NPC-only ammo types were added (gunship cannon, strider minigun…).
- Hunter: Episode Two strider-buster hooks stubbed; RPG custom-detonator calls skipped (HL2MP's `CMissile` doesn't have them).
- **NPC-held HL2MP weapons keep their world model** (`CBaseCombatWeapon::SetActivity`). HL2MP swaps the server weapon to its viewmodel, which threw away the world-model fire events (`EVENT_WEAPON_SMG1` etc.) that make NPCs shoot. A fallback in `CWeaponHL2MPBase::SurvivalNPCFallbackFire` still fires if a weapon never gets those events.
- Hooks (all `#ifdef HLSURVIVAL`): `CAI_BaseNPC` (kill/damage for rewards), HL2 game movement, suit power (stamina), `DefaultReload` (reload perk), HL2MP viewmodel bob, footsteps.

## Match flow

`WAITING → BUY → WAVE → BUY → … → GAMEOVER`. The director (`survival_director.cpp`) gives each wave a budget (`base + per_wave × wave`, × `1 + 0.5 × (players − 1)`) and spends it on roster entries unlocked by that wave. It spawns them out of every player's sight with pacing and a live cap (24). Every 5th wave is themed: 5 suicide, 10 air (gunship), 15 boss (strider), 20 chemical, then the cycle repeats. Enemy health, damage and accuracy scale with the wave. Idle enemies are pointed at the nearest player, and stuck stragglers are removed after 90 s so a wave can't soft-lock.

Downed players keep 100 "downed health", can only use the pistol, crawl, and bleed out after 30 s. Teammates revive them by holding USE (Medic perk: 2× faster), and Last Stand allows one self-revive per wave. The match ends when nobody is left standing; players then vote to restart or change map. Dead players and late joiners come back at the next buy phase with their money. A leaving player's money is dropped.

## Map entities (`hlsurvival.fgd`)

- `info_survival_spawn`: enemy spawn zone. `spawntypes` bits: 1 ground, 2 air, 4 large (hunter/strider), 8 headcrab canister (needs open sky). Also `minwave`, `radius`, `track` (gunship `path_track`), Enable/Disable.
- `survival_armory`: buy station (USE opens the menu). `armorytype`: 1 weapons, 2 equipment + perks, 4 air support, 7 all.
- `logic_survival`: outputs `OnWaveStart/OnWaveEnd/OnSpecialWave/OnBuyPhaseStart/OnGameOver/OnMatchStart`; inputs `StartMatch/SkipBuyPhase/AddMoneyAll`.

Without spawn points the director falls back to the node graph, so any map with nodes is playable for testing.

## Tuning and debug

All values are starting points for playtests and exposed as cvars: `sv_survival_*` (match, economy, director, revive, support, movement) and `cl_survival_*` (view bob, roll, landing; `cl_survival_bob 0` and `cl_survival_roll 0` are the comfort settings). Server defaults are in `cfg/survival_server.cfg`; NPC skill values (HL2 normal) are in `cfg/skill_survival.cfg`.

Commands: `survival_ready` (F3), `survival_vote restart|nextmap`, `survival_status`; cheats `survival_wave <n>`, `survival_skip_buy`, `survival_killall`, `survival_gameover`, `sv_survival_debug 1`.

## Not done yet / needs checking in game

- **Not run in-engine yet.** Built natively on Linux (gcc 13) for both client and server; release builds should still go through `buildallprojects` / VS2022.
- **Content:** EP2 NPCs need their particle systems (Hunter flechettes) and sound scripts (Hunter, Zombine) in the mod's `particles_manifest.txt` / `game_sounds_manifest.txt` if HL2MP's manifests don't include them.
- **CS:S weapons:** shop entries are reserved; the Mapbase addon's weapon code still has to be ported (it registers with the armory through `survival_shop.cpp`).
- **Mapbase:** not used. This stays on stock SDK code and the branch's own VScript, as the outline's fallback allows.
- Player models use HL2MP's rebel models; the 4 named characters are content work.
- Map-placed hostile NPCs count as wave enemies.
- Rebels bought from the air-support armory fight where they spawn and don't follow anyone.

## CS:S weapons

`src/game/shared/hlsurvival/css/` is Blixibon's "CS:S weapons in HL2" weapon code (github.com/Blixibon/source-sdk-2013, branch `misc/css-weapons-in-hl2`), moved onto HL2MP's predicted weapon bases (`CBaseHL2MPCombatWeapon` / `CHL2MPMachineGun`). All 24 `weapon_css_*` entities work, plus `item_css_ammo_*` pickups (`server/hlsurvival/survival_css_items.cpp`, using HL2 ammo box models). Ten are in the shop.

- Content: CS:S's own `v_`/`w_` models, materials and sounds, from the user's CS:S install (gameinfo mounts app 240). Viewmodels are flipped to right-handed (`cl_righthand`, enabled for HL Survival in `c_baseviewmodel.cpp`).
- Scripts: `scripts/weapon_css_*.txt` (HUD icons switched to HL2's icon font), `scripts/game_sounds_weapons_css.txt` (loaded with `AddSoundOverrides` by the game rules), strings in `resource/mod_hlsurvival_english.txt`, Hammer entities in `css_weapons_in_hl2.fgd`.
- New ammo types 357SIG, 45ACP, 556mm, 762mm (HL2MP ammo table, `#ifdef HLSURVIVAL`). Player damage for the shared HL2 types comes from `CHLSurvivalRules::GetAmmoDamage`.
- Not done: NPCs holding CS:S guns don't fire (CS:S world models have no NPC fire events), and the original's custom ammo box / weapon models aren't compiled.
