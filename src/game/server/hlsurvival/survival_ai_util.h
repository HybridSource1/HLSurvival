//========= HL Survival ======================================================//
//
// Purpose: AI helpers for running HL2's single-player NPCs against 4 players.
//
//=============================================================================//

#ifndef SURVIVAL_AI_UTIL_H
#define SURVIVAL_AI_UTIL_H
#ifdef _WIN32
#pragma once
#endif

class CAI_BaseNPC;
class CBasePlayer;

// Sets up the class relationship table: HL2's table, then the survival
// changes (all enemy factions are on one side; players and allies on the other).
void Survival_InitDefaultAIRelationships();

// True if this NPC fights against the players (counts as a wave enemy).
bool Survival_IsHostileNPC( CAI_BaseNPC *pNPC );

// Applies wave scaling (health, weapon proficiency) to a freshly spawned enemy.
void Survival_ApplyWaveScaling( CAI_BaseNPC *pNPC, int iWave );

// Damage multiplier applied to damage NPCs deal to players on this wave.
float Survival_GetEnemyDamageScale( int iWave );

// Makes a hostile NPC aware of the nearest player so it comes looking for a fight
// instead of idling at its spawn point.
void Survival_AlertToPlayers( CAI_BaseNPC *pNPC );

#endif // SURVIVAL_AI_UTIL_H
