//========= HL Survival ======================================================//
//
// Purpose: Goo cannon blobs. One entity type covers the flying glob, the
//          blob stuck to a surface, and the coating on a frozen enemy. The
//          shape is a set of spheres; the client draws their smooth merged
//          surface procedurally (c_survival_goo.cpp).
//
//=============================================================================//
#ifndef SURVIVAL_GOO_SHARED_H
#define SURVIVAL_GOO_SHARED_H
#pragma once

#define SURVIVAL_GOO_MAX_SPHERES	10

enum SurvivalGooMode_t
{
	SURVIVAL_GOO_PROJECTILE = 0,	// in flight
	SURVIVAL_GOO_STUCK,				// solid blob on a surface (climbable)
	SURVIVAL_GOO_SHELL,				// coating on a frozen NPC (not solid)
};

#define SURVIVAL_GOO_GROW_TIME		0.35f	// seconds for a new sphere to swell to full size
#define SURVIVAL_GOO_DISSOLVE_TIME	1.5f	// seconds to melt away

#endif // SURVIVAL_GOO_SHARED_H
