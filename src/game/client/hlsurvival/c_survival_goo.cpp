//========= HL Survival ======================================================//
//
// Purpose: Goo cannon blobs (client). Draws the smooth merged surface of a
//          blob's spheres procedurally: a metaball field sampled on a grid
//          and polygonised with marching tetrahedra, lit on the CPU and drawn
//          with a stock UnlitGeneric material.
//
//          The mesh is cached and only rebuilt while the blob is changing
//          (growing, melting, or when spheres are added).
//
//=============================================================================//

#include "cbase.h"
#include "survival_goo_shared.h"
#include "materialsystem/imesh.h"
#include "materialsystem/imaterial.h"
#include "view.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

ConVar cl_survival_goo_detail( "cl_survival_goo_detail", "1.0", FCVAR_ARCHIVE, "Goo surface detail (lower is faster).", true, 0.4f, true, 2.0f );

struct GooVertex_t
{
	Vector	pos;
	Vector	normal;
	float	u, v;
	unsigned char r, g, b;
};

class C_SurvivalGoo : public C_BaseEntity
{
public:
	DECLARE_CLASS( C_SurvivalGoo, C_BaseEntity );
	DECLARE_CLIENTCLASS();

	C_SurvivalGoo();

	virtual void	OnDataChanged( DataUpdateType_t updateType );
	virtual bool	ShouldDraw( void ) { return m_nSpheres > 0; }
	virtual int		DrawModel( int flags );
	virtual void	GetRenderBounds( Vector &mins, Vector &maxs );
	virtual RenderGroup_t GetRenderGroup( void ) { return RENDER_GROUP_OPAQUE_ENTITY; }
	virtual bool	IsTransparent( void ) { return false; }

private:
	bool			IsAnimating( void );
	float			SphereScale( int i );
	void			BuildMesh( void );
	float			Field( const Vector &p, const float *pRadii2 ) const;
	Vector			FieldNormal( const Vector &p, const float *pRadii2 ) const;
	void			EmitTetra( const Vector *pP, const float *pF, const float *pRadii2 );
	void			EmitTriangle( const Vector &a, const Vector &b, const Vector &c, const float *pRadii2 );
	void			ShadeVertex( GooVertex_t &v );

	int		m_iMode;
	int		m_nSpheres;
	Vector	m_vecSphere[SURVIVAL_GOO_MAX_SPHERES];
	float	m_flRadius[SURVIVAL_GOO_MAX_SPHERES];
	float	m_flSphereTime[SURVIVAL_GOO_MAX_SPHERES];
	float	m_flDissolveStart;

	CUtlVector<GooVertex_t>	m_Verts;	// triangle list, entity space
	bool	m_bDirty;
	bool	m_bWasAnimating;
	Vector	m_vecLight;					// light at the blob when the mesh was built
	CMaterialReference m_Material;
};

IMPLEMENT_CLIENTCLASS_DT( C_SurvivalGoo, DT_SurvivalGoo, CSurvivalGoo )
	RecvPropInt( RECVINFO( m_iMode ) ),
	RecvPropInt( RECVINFO( m_nSpheres ) ),
	RecvPropArray3( RECVINFO_ARRAY( m_vecSphere ), RecvPropVector( RECVINFO( m_vecSphere[0] ) ) ),
	RecvPropArray3( RECVINFO_ARRAY( m_flRadius ), RecvPropFloat( RECVINFO( m_flRadius[0] ) ) ),
	RecvPropArray3( RECVINFO_ARRAY( m_flSphereTime ), RecvPropFloat( RECVINFO( m_flSphereTime[0] ) ) ),
	RecvPropFloat( RECVINFO( m_flDissolveStart ) ),
END_RECV_TABLE()

C_SurvivalGoo::C_SurvivalGoo()
{
	m_iMode = SURVIVAL_GOO_PROJECTILE;
	m_nSpheres = 0;
	m_flDissolveStart = 0.0f;
	m_bDirty = true;
	m_bWasAnimating = false;
	m_vecLight.Init( 1, 1, 1 );
	for ( int i = 0; i < SURVIVAL_GOO_MAX_SPHERES; i++ )
	{
		m_vecSphere[i].Init();
		m_flRadius[i] = 0.0f;
		m_flSphereTime[i] = 0.0f;
	}
}

void C_SurvivalGoo::OnDataChanged( DataUpdateType_t updateType )
{
	BaseClass::OnDataChanged( updateType );
	m_bDirty = true;
	if ( updateType == DATA_UPDATE_CREATED )
	{
		m_Material.Init( "survival/goo", TEXTURE_GROUP_CLIENT_EFFECTS );
		UpdateVisibility();
	}
}

void C_SurvivalGoo::GetRenderBounds( Vector &mins, Vector &maxs )
{
	mins.Init( FLT_MAX, FLT_MAX, FLT_MAX );
	maxs.Init( -FLT_MAX, -FLT_MAX, -FLT_MAX );
	for ( int i = 0; i < m_nSpheres; i++ )
	{
		float r = m_flRadius[i] * 1.6f;	// growth overshoot plus merge bulge
		mins = mins.Min( m_vecSphere[i] - Vector( r, r, r ) );
		maxs = maxs.Max( m_vecSphere[i] + Vector( r, r, r ) );
	}
	if ( m_nSpheres == 0 )
	{
		mins.Init( -1, -1, -1 );
		maxs.Init( 1, 1, 1 );
	}
}

// 0 -> 1 with a little springy overshoot while a sphere swells in; shrinks to 0 while melting.
float C_SurvivalGoo::SphereScale( int i )
{
	float flScale = 1.0f;
	float t = ( gpGlobals->curtime - m_flSphereTime[i] ) / SURVIVAL_GOO_GROW_TIME;
	if ( t < 1.0f )
	{
		t = MAX( t, 0.0f );
		flScale = 1.0f - expf( -6.0f * t ) * cosf( t * 9.0f );
		flScale = MAX( flScale, 0.05f );
	}
	if ( m_flDissolveStart > 0.0f )
	{
		float d = clamp( ( gpGlobals->curtime - m_flDissolveStart ) / SURVIVAL_GOO_DISSOLVE_TIME, 0.0f, 1.0f );
		flScale *= 1.0f - d * d;
	}
	return flScale;
}

bool C_SurvivalGoo::IsAnimating( void )
{
	if ( m_flDissolveStart > 0.0f )
		return true;
	for ( int i = 0; i < m_nSpheres; i++ )
	{
		if ( gpGlobals->curtime - m_flSphereTime[i] < SURVIVAL_GOO_GROW_TIME * 1.5f )
			return true;
	}
	return false;
}

//-----------------------------------------------------------------------------
// Metaball field: sum of r^2 / d^2, surface where it equals 1.
//-----------------------------------------------------------------------------
float C_SurvivalGoo::Field( const Vector &p, const float *pRadii2 ) const
{
	float f = 0.0f;
	for ( int i = 0; i < m_nSpheres; i++ )
	{
		float d2 = ( p - m_vecSphere[i] ).LengthSqr();
		f += pRadii2[i] / ( d2 + 0.001f );
	}
	return f;
}

Vector C_SurvivalGoo::FieldNormal( const Vector &p, const float *pRadii2 ) const
{
	// Gradient of the field points inward; the normal is its negative.
	Vector g( 0, 0, 0 );
	for ( int i = 0; i < m_nSpheres; i++ )
	{
		Vector d = p - m_vecSphere[i];
		float d2 = d.LengthSqr() + 0.001f;
		g += d * ( pRadii2[i] / ( d2 * d2 ) );
	}
	VectorNormalize( g );
	return g;
}

void C_SurvivalGoo::ShadeVertex( GooVertex_t &v )
{
	// Soft key light from above plus a rim term, tinted by the world light here.
	static const Vector s_vecKey( 0.35f, 0.25f, 0.9f );
	Vector vecKey = s_vecKey;
	VectorNormalize( vecKey );
	float flDiffuse = MAX( 0.0f, DotProduct( v.normal, vecKey ) );
	float flWrap = 0.5f + 0.5f * DotProduct( v.normal, vecKey );	// keeps the dark side from going black
	float flShade = 0.38f + 0.42f * flWrap + 0.25f * flDiffuse * flDiffuse;

	// Foam base colour: pale warm grey
	Vector vecBase( 0.86f, 0.84f, 0.78f );
	Vector c = vecBase * flShade;
	c.x *= m_vecLight.x; c.y *= m_vecLight.y; c.z *= m_vecLight.z;

	v.r = (unsigned char)clamp( c.x * 255.0f, 0.0f, 255.0f );
	v.g = (unsigned char)clamp( c.y * 255.0f, 0.0f, 255.0f );
	v.b = (unsigned char)clamp( c.z * 255.0f, 0.0f, 255.0f );

	// Planar UVs on the dominant axis (keeps the foam texture from stretching).
	Vector an( fabsf( v.normal.x ), fabsf( v.normal.y ), fabsf( v.normal.z ) );
	const float flTile = 1.0f / 28.0f;
	if ( an.z >= an.x && an.z >= an.y )		{ v.u = v.pos.x * flTile; v.v = v.pos.y * flTile; }
	else if ( an.x >= an.y )				{ v.u = v.pos.y * flTile; v.v = v.pos.z * flTile; }
	else									{ v.u = v.pos.x * flTile; v.v = v.pos.z * flTile; }
}

void C_SurvivalGoo::EmitTriangle( const Vector &a, const Vector &b, const Vector &c, const float *pRadii2 )
{
	// Orient outward: compare the face normal with the field normal at the centre.
	Vector vecFace = CrossProduct( b - a, c - a );
	Vector vecOut = FieldNormal( ( a + b + c ) / 3.0f, pRadii2 );
	bool bFlip = DotProduct( vecFace, vecOut ) > 0.0f;	// Source wants clockwise front faces

	const Vector *pts[3] = { &a, bFlip ? &c : &b, bFlip ? &b : &c };
	for ( int i = 0; i < 3; i++ )
	{
		GooVertex_t v;
		v.pos = *pts[i];
		v.normal = FieldNormal( v.pos, pRadii2 );
		ShadeVertex( v );
		m_Verts.AddToTail( v );
	}
}

static inline Vector GooLerp( const Vector &a, const Vector &b, float fa, float fb )
{
	float t = ( 1.0f - fa ) / ( fb - fa );
	return a + ( b - a ) * clamp( t, 0.0f, 1.0f );
}

void C_SurvivalGoo::EmitTetra( const Vector *pP, const float *pF, const float *pRadii2 )
{
	int nInside = 0;
	int in[4], out[4];
	int nIn = 0, nOut = 0;
	for ( int i = 0; i < 4; i++ )
	{
		if ( pF[i] > 1.0f ) { in[nIn++] = i; nInside++; }
		else out[nOut++] = i;
	}
	if ( nInside == 0 || nInside == 4 )
		return;

	if ( nInside == 1 || nInside == 3 )
	{
		// One corner on its own side: a single triangle cutting it off.
		int iLone = ( nInside == 1 ) ? in[0] : out[0];
		const int *pOthers = ( nInside == 1 ) ? out : in;
		Vector a = GooLerp( pP[iLone], pP[pOthers[0]], pF[iLone], pF[pOthers[0]] );
		Vector b = GooLerp( pP[iLone], pP[pOthers[1]], pF[iLone], pF[pOthers[1]] );
		Vector c = GooLerp( pP[iLone], pP[pOthers[2]], pF[iLone], pF[pOthers[2]] );
		EmitTriangle( a, b, c, pRadii2 );
		return;
	}

	// Two in, two out: a quad.
	Vector a = GooLerp( pP[in[0]], pP[out[0]], pF[in[0]], pF[out[0]] );
	Vector b = GooLerp( pP[in[0]], pP[out[1]], pF[in[0]], pF[out[1]] );
	Vector c = GooLerp( pP[in[1]], pP[out[1]], pF[in[1]], pF[out[1]] );
	Vector d = GooLerp( pP[in[1]], pP[out[0]], pF[in[1]], pF[out[0]] );
	EmitTriangle( a, b, c, pRadii2 );
	EmitTriangle( a, c, d, pRadii2 );
}

void C_SurvivalGoo::BuildMesh( void )
{
	m_Verts.RemoveAll();
	if ( m_nSpheres <= 0 )
		return;

	float flRadii2[SURVIVAL_GOO_MAX_SPHERES];
	float flMaxR = 0.0f;
	Vector vecMins( FLT_MAX, FLT_MAX, FLT_MAX ), vecMaxs( -FLT_MAX, -FLT_MAX, -FLT_MAX );
	for ( int i = 0; i < m_nSpheres; i++ )
	{
		float r = m_flRadius[i] * SphereScale( i );
		flRadii2[i] = r * r;
		flMaxR = MAX( flMaxR, r );
		float flPad = r * 1.5f + 1.0f;
		vecMins = vecMins.Min( m_vecSphere[i] - Vector( flPad, flPad, flPad ) );
		vecMaxs = vecMaxs.Max( m_vecSphere[i] + Vector( flPad, flPad, flPad ) );
	}
	if ( flMaxR < 0.25f )
		return;

	// Grid: about 7 cells across the largest sphere, capped for big blobs.
	float flCell = MAX( 0.6f, flMaxR / ( 3.5f * cl_survival_goo_detail.GetFloat() ) );
	Vector vecSize = vecMaxs - vecMins;
	const int nMaxCells = 36;
	float flLongest = MAX( vecSize.x, MAX( vecSize.y, vecSize.z ) );
	flCell = MAX( flCell, flLongest / nMaxCells );
	int nx = clamp( (int)ceilf( vecSize.x / flCell ), 1, nMaxCells );
	int ny = clamp( (int)ceilf( vecSize.y / flCell ), 1, nMaxCells );
	int nz = clamp( (int)ceilf( vecSize.z / flCell ), 1, nMaxCells );

	// Sample the field at the grid corners once.
	int sx = nx + 1, sy = ny + 1, sz = nz + 1;
	CUtlVector<float> field;
	field.SetCount( sx * sy * sz );
	for ( int z = 0; z < sz; z++ )
		for ( int y = 0; y < sy; y++ )
			for ( int x = 0; x < sx; x++ )
				field[ ( z * sy + y ) * sx + x ] = Field( vecMins + Vector( x, y, z ) * flCell, flRadii2 );

	// Cube corners and the six tetrahedra that share the 0-6 diagonal.
	static const int s_Corner[8][3] = { {0,0,0},{1,0,0},{1,1,0},{0,1,0},{0,0,1},{1,0,1},{1,1,1},{0,1,1} };
	static const int s_Tetra[6][4] = { {0,5,1,6},{0,1,2,6},{0,2,3,6},{0,3,7,6},{0,7,4,6},{0,4,5,6} };

	for ( int z = 0; z < nz; z++ )
	{
		for ( int y = 0; y < ny; y++ )
		{
			for ( int x = 0; x < nx; x++ )
			{
				Vector p[8];
				float f[8];
				bool bAnyIn = false, bAnyOut = false;
				for ( int c = 0; c < 8; c++ )
				{
					int cx = x + s_Corner[c][0], cy = y + s_Corner[c][1], cz = z + s_Corner[c][2];
					f[c] = field[ ( cz * sy + cy ) * sx + cx ];
					p[c] = vecMins + Vector( cx, cy, cz ) * flCell;
					if ( f[c] > 1.0f ) bAnyIn = true; else bAnyOut = true;
				}
				if ( !bAnyIn || !bAnyOut )
					continue;

				for ( int t = 0; t < 6; t++ )
				{
					Vector tp[4];
					float tf[4];
					for ( int k = 0; k < 4; k++ )
					{
						tp[k] = p[ s_Tetra[t][k] ];
						tf[k] = f[ s_Tetra[t][k] ];
					}
					EmitTetra( tp, tf, flRadii2 );
				}
			}
		}
	}
}

int C_SurvivalGoo::DrawModel( int flags )
{
	if ( m_nSpheres <= 0 || !m_Material.IsValid() )
		return 0;

	bool bAnimating = IsAnimating();
	if ( m_bDirty || bAnimating || m_bWasAnimating )
	{
		// Tint by the world light at the blob, softened so dark rooms don't make it black.
		Vector vecLight = engine->GetLightForPoint( GetAbsOrigin(), true );
		float flLum = MAX( 0.001f, ( vecLight.x + vecLight.y + vecLight.z ) / 3.0f );
		float flScale = clamp( flLum, 0.25f, 1.15f ) / flLum;
		m_vecLight = vecLight * flScale;
		m_vecLight.x = clamp( m_vecLight.x, 0.2f, 1.3f );
		m_vecLight.y = clamp( m_vecLight.y, 0.2f, 1.3f );
		m_vecLight.z = clamp( m_vecLight.z, 0.2f, 1.3f );

		BuildMesh();
		m_bDirty = false;
	}
	m_bWasAnimating = bAnimating;

	int nVerts = m_Verts.Count();
	if ( nVerts < 3 )
		return 0;

	CMatRenderContextPtr pRenderContext( materials );
	pRenderContext->MatrixMode( MATERIAL_MODEL );
	pRenderContext->PushMatrix();
	pRenderContext->LoadMatrix( EntityToWorldTransform() );

	pRenderContext->Bind( m_Material );

	// Draw in batches so very lumpy blobs stay under the dynamic mesh limit.
	const int nBatch = 3 * 5000;
	for ( int iStart = 0; iStart < nVerts; iStart += nBatch )
	{
		int nCount = MIN( nBatch, nVerts - iStart );
		nCount -= nCount % 3;
		if ( nCount <= 0 )
			break;

		IMesh *pMesh = pRenderContext->GetDynamicMesh();
		CMeshBuilder mb;
		mb.Begin( pMesh, MATERIAL_TRIANGLES, nCount / 3 );
		for ( int i = iStart; i < iStart + nCount; i++ )
		{
			const GooVertex_t &v = m_Verts[i];
			mb.Position3fv( v.pos.Base() );
			mb.Normal3fv( v.normal.Base() );
			mb.Color4ub( v.r, v.g, v.b, 255 );
			mb.TexCoord2f( 0, v.u, v.v );
			mb.AdvanceVertex();
		}
		mb.End();
		pMesh->Draw();
	}

	pRenderContext->MatrixMode( MATERIAL_MODEL );
	pRenderContext->PopMatrix();
	return 1;
}
