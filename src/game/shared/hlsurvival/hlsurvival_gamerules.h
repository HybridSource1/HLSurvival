//========= HL Survival ======================================================//
//
// Purpose: Game rules for HL Survival. Built on HL2MP's rules (players,
//          weapons, networking, respawning); adds the wave director, economy,
//          downed/revive and the co-op relationship table.
//
//          Match state lives in the survival_gamestate entity so the client
//          HUD can read it; these rules only run logic on the server.
//
//=============================================================================//

#ifndef HLSURVIVAL_GAMERULES_H
#define HLSURVIVAL_GAMERULES_H
#ifdef _WIN32
#pragma once
#endif

#include "hl2mp_gamerules.h"
#include "survival_shareddefs.h"

#ifdef CLIENT_DLL
#define CHLSurvivalRules C_HLSurvivalRules
#else
class CSurvivalDirector;
class CAI_BaseNPC;
class CHL2MP_Player;
struct SurvivalShopItem_t;
#endif

class CHLSurvivalRules : public CHL2MPRules
{
public:
	DECLARE_CLASS( CHLSurvivalRules, CHL2MPRules );

	CHLSurvivalRules();
	virtual ~CHLSurvivalRules();

	virtual const char *GetGameDescription( void ) { return "HL Survival"; }
	virtual bool	IsTeamplay( void ) { return false; }

	// Shared helpers
	int		GetPhase() const;
	int		GetWave() const;
	bool	IsWaveInProgress() const	{ return GetPhase() == SURVIVAL_PHASE_WAVE; }
	bool	IsBuyPhase() const			{ return GetPhase() == SURVIVAL_PHASE_BUY || GetPhase() == SURVIVAL_PHASE_WAITING; }
	bool	IsPlayerDowned( CBaseEntity *pPlayer ) const;

#ifndef CLIENT_DLL
	// CGameRules / CHL2MPRules
	virtual void	Precache( void );
	virtual void	CreateStandardEntities( void );
	virtual void	LevelInitPostEntity( void );
	virtual void	Think( void );
	virtual void	InitDefaultAIRelationships( void );
	virtual int		PlayerRelationship( CBaseEntity *pPlayer, CBaseEntity *pTarget );
	virtual bool	FPlayerCanTakeDamage( CBasePlayer *pPlayer, CBaseEntity *pAttacker, const CTakeDamageInfo &info );
	virtual bool	FPlayerCanRespawn( CBasePlayer *pPlayer );
	virtual void	PlayerSpawn( CBasePlayer *pPlayer );
	virtual void	PlayerKilled( CBasePlayer *pVictim, const CTakeDamageInfo &info );
	virtual bool	ClientCommand( CBaseEntity *pEdict, const CCommand &args );
	virtual void	ClientDisconnected( edict_t *pClient );
	virtual bool	CanHavePlayerItem( CBasePlayer *pPlayer, CBaseCombatWeapon *pWeapon );
#ifdef GAME_DLL
	virtual bool	CanHaveItem( CBasePlayer *pPlayer, CItem *pItem );
#endif
	virtual int		WeaponShouldRespawn( CBaseCombatWeapon *pWeapon );
	virtual bool	FAllowNPCs( void ) { return true; }
	virtual void	GoToIntermission( void );
	virtual float	GetAmmoDamage( CBaseEntity *pAttacker, CBaseEntity *pVictim, int nAmmoType );
	// No deathmatch leftovers: cl_playermodel / team switching is ignored, map items don't respawn.
	virtual void	ClientSettingsChanged( CBasePlayer *pPlayer );
	virtual int		ItemShouldRespawn( CItem *pItem );

	// --- Survival hooks called from player / NPC code ---

	// Player took lethal damage. Returns true if the player was downed instead of killed
	// (health has been restored to the downed amount).
	bool	OnPlayerLethalDamage( CHL2MP_Player *pPlayer, const CTakeDamageInfo &info );
	// Scale damage a player is about to take (wave scaling, friendly fire). Returns false to block it.
	bool	ModifyPlayerDamage( CHL2MP_Player *pPlayer, CTakeDamageInfo &info );
	// Per-frame player hook (revive input, bleed-out).
	void	PlayerPreThink( CHL2MP_Player *pPlayer );
	// Weapon switching is limited to the pistol while downed.
	bool	CanPlayerSwitchTo( CHL2MP_Player *pPlayer, CBaseCombatWeapon *pWeapon );
	// Loadout and model for a (re)spawning player (from CHL2MP_Player).
	void	GiveStartingLoadout( CHL2MP_Player *pPlayer );
	const char *GetSurvivalPlayerModel( CHL2MP_Player *pPlayer );
	// Late joiners watch until the next buy phase.
	bool	ShouldSpawnAsSpectator( CHL2MP_Player *pPlayer );

	// NPC hooks
	void	OnNPCDamaged( CAI_BaseNPC *pNPC, const CTakeDamageInfo &info );
	void	OnNPCKilled( CAI_BaseNPC *pNPC, const CTakeDamageInfo &info );

	// Purchases
	bool	TryBuy( CHL2MP_Player *pPlayer, const char *pszItemId );
	void	OnArmoryUsed( CHL2MP_Player *pPlayer, CBaseEntity *pArmory, int iArmoryMask );

	CSurvivalDirector *GetDirector() { return m_pDirector; }

	// Match flow (called by the director)
	void	RespawnDeadPlayers();
	void	ReviveAllDowned();
	int		CountActivePlayers( bool bIncludeDowned ) const;
	int		CountConnectedPlayers() const;
	void	RestartMatch();
	void	ChangeToNextMap();

private:
	bool	GiveShopItem( CHL2MP_Player *pPlayer, const SurvivalShopItem_t *pItem );
	void	EnforcePrimarySlots( CHL2MP_Player *pPlayer, const char *pszNewWeapon );
	void	DownPlayer( CHL2MP_Player *pPlayer );
	void	RevivePlayer( CHL2MP_Player *pPlayer, CHL2MP_Player *pReviver );
	void	UpdateReviving( CHL2MP_Player *pPlayer );
	CHL2MP_Player *FindRevivableTeammate( CHL2MP_Player *pReviver );

	CSurvivalDirector	*m_pDirector;

	// Which armory each player last used (for buy validation), by entindex.
	EHANDLE				m_hLastArmory[SURVIVAL_PLAYER_SLOTS];
	int					m_iLastArmoryMask[SURVIVAL_PLAYER_SLOTS];
	// Last Stand self-revive used this wave
	bool				m_bUsedSelfRevive[SURVIVAL_PLAYER_SLOTS];
	// Slots that have been part of this match (late joiners wait for the buy phase).
	bool				m_bInMatch[SURVIVAL_PLAYER_SLOTS];
	// Vote choice per slot: 0 none, 1 restart, 2 next map
	int					m_iVote[SURVIVAL_PLAYER_SLOTS];
	bool				m_bChangeLevelDone;

	friend class CSurvivalDirector;
#endif
};

inline CHLSurvivalRules *HLSurvivalRules()
{
	return static_cast<CHLSurvivalRules *>( g_pGameRules );
}

#endif // HLSURVIVAL_GAMERULES_H
