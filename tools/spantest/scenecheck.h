// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Put in r_main.c by spantest.sh. Each scene's walls and solid models are
// drawn four times from the same start: once not compared (the first drawing
// of a frame makes wall pictures and light that the next ones find), on one
// thread, on two, and on one again. Picture and depth buffer of the second
// and third are compared. A scene whose two drawings on one thread differ
// says nothing and is counted apart.

// The edge cache holds for one drawing of the world per frame number.
static void R_NextDrawing( void )
{
	tr.framecount++;
	tr.dlightframecount = R_PushDlights( WORLDMODEL, tr.framecount );
	R_SetupFrustum();
	R_SetupFrame();
}

static void R_DrawSceneCheck( void )
{
	enum { START, WARM, ONE, TWO, AGAIN, PICTURES };
	static pixel_t *picture[PICTURES];
	static short *depth[PICTURES];
	static unsigned long scenes, models, unsteady, bad, bad_depth;
	const size_t size = vid.width * vid.height * sizeof( pixel_t );
	const size_t zsize = vid.width * vid.height * sizeof( short );

	for( int i = 0; i < PICTURES && !depth[i]; i++ )
	{
		picture[i] = malloc( size );
		depth[i] = malloc( zsize );
	}
	memcpy( picture[START], d_viewbuffer, size );
	memcpy( depth[START], d_pzbuffer, zsize );
	hl_scene_stop = 1;
	for( int i = WARM; i < PICTURES; i++ )
	{
		const qboolean split = R_SceneSplitHook();
		hl_models = 0;
		if( i == TWO && split )
			R_DrawSceneSplit();
		else
		{
			R_EdgeDrawing();
			R_DrawEntitiesOnList();
		}
		memcpy( picture[i], d_viewbuffer, size );
		memcpy( depth[i], d_pzbuffer, zsize );
		memcpy( d_viewbuffer, picture[START], size );
		memcpy( d_pzbuffer, depth[START], zsize );
		R_NextDrawing();
	}
	hl_scene_stop = 0;
	models += hl_models;

	if( memcmp( picture[ONE], picture[AGAIN], size ) || memcmp( depth[ONE], depth[AGAIN], zsize ))
		unsteady++;
	else
	{
		bad += memcmp( picture[ONE], picture[TWO], size ) != 0;
		bad_depth += memcmp( depth[ONE], depth[TWO], zsize ) != 0;
	}
	if( ++scenes % 100 == 0 )
		fprintf( stderr, "SCENECHECK %lu scenes, %lu models, %lu unsteady: %lu pictures and %lu depth buffers differ\n",
			scenes, models, unsteady, bad, bad_depth );
}
