//========= HL Survival ======================================================//
//
// Purpose: Replicated tuning values for the player controller revamp.
//          Exposed as cvars during development; lock them in for release.
//
//=============================================================================//

#include "cbase.h"
#include "survival_movement.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

// Weight: slower acceleration from a standstill and a short slowdown when
// changing direction, without lowering top speed.
ConVar sv_survival_move_start_accel( "sv_survival_move_start_accel", "0.55", FCVAR_REPLICATED | FCVAR_NOTIFY,
	"Acceleration scale when starting from a standstill (1 = HL2)." );
ConVar sv_survival_move_start_speed( "sv_survival_move_start_speed", "0.5", FCVAR_REPLICATED | FCVAR_NOTIFY,
	"Fraction of max speed at which acceleration is back to normal." );
ConVar sv_survival_move_turn_slowdown( "sv_survival_move_turn_slowdown", "4.0", FCVAR_REPLICATED | FCVAR_NOTIFY,
	"Extra friction applied while reversing direction (0 = off)." );

// Air control: less steering than HL2, no bunny hopping.
ConVar sv_survival_move_airaccelerate( "sv_survival_move_airaccelerate", "4", FCVAR_REPLICATED | FCVAR_NOTIFY,
	"Air acceleration (HL2MP uses sv_airaccelerate 10)." );
ConVar sv_survival_move_jump_speedcap( "sv_survival_move_jump_speedcap", "1.1", FCVAR_REPLICATED | FCVAR_NOTIFY,
	"Horizontal speed is clamped to this fraction of max speed when jumping (stops bunny hopping). 0 = off." );

// Downed players crawl.
ConVar sv_survival_downed_speed( "sv_survival_downed_speed", "55", FCVAR_REPLICATED | FCVAR_NOTIFY,
	"Movement speed while downed." );

// Sprint stamina.
ConVar sv_survival_sprint_drain( "sv_survival_sprint_drain", "1.0", FCVAR_REPLICATED | FCVAR_NOTIFY,
	"Sprint drain scale (1 = HL2MP: full bar in 4 seconds)." );
ConVar sv_survival_stamina_winded( "sv_survival_stamina_winded", "20", FCVAR_REPLICATED | FCVAR_NOTIFY,
	"Below this much suit power the player is winded and recovers slowly." );
ConVar sv_survival_stamina_winded_scale( "sv_survival_stamina_winded_scale", "0.35", FCVAR_REPLICATED | FCVAR_NOTIFY,
	"Recharge speed scale while winded." );
