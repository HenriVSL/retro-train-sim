/* scene.h - the 3D track view from the driver's eye (T6), upper 800 x VIEW_H of the screen.
   Built every frame camera-relative from the baked path (rt_path.h geometry, objects) and the sim (signal aspects,
   ghosts): ground, ballast + sleepers, rails, catenary, signals with live lamps, signs with real numbers/names,
   platforms + name boards, level crossings, tunnels, bridges, ghost trains, tree/building billboards, sky + fog.
   Coordinates: engine left-handed X = east, Y = up, Z = north (EPSG:3067 - path origin). Precision: everything is
   relative to the geo point just behind the eye (float differences of nearby points are exact), so nothing jitters
   70 km from the origin. */
#ifndef RATA_SCENE_H
#define RATA_SCENE_H

#include "game.h"

typedef struct SceneCfg {
    float drawDist, fogStart, fogEnd, treeDist, railDist, signDist, textDist;
    float eyeHeight, eyeRight, eyeBack, fovDeg, tiltDeg;
    int   trees, farGround;
    float groundW, shoulder;
    int   camSmooth; float camChord;     /* T10 camera smoothing */
    /* T11 models + neighbouring tracks (docs/FRONTEND.md T11): [video] lodScale, [scene] keys of the same names */
    float lodScale;                      /* mesh LOD distances x this (0.7 low, 1.0 high) */
    int   models;                        /* 0 = T10 sprites only */
    float sig3dDist, bldgDist;           /* 3D signals / buildings within (sprites beyond) */
    int   tree3d;                        /* 3D trees (high) */
    float canopyFrac;                    /* platform share under canopies */
    float ghostBoxDist;                  /* ghost vehicles beyond: textured boxes */
    float vtrkDist, vtrkTexDist, vtrkRailDist, vtrkWireDist;   /* neighbouring tracks */
    float vtrkShoulderDist, vtrkSeg;
    float portalDist;                    /* catenary portals within (masts beyond) */
    float outDist;                       /* T14: [camera] outDist, view range of the outside cameras (m) */
    int   traffic;                       /* T14: [scene] traffic (oncoming + parked drawn), -notraffic */
    float trafficLod, trafficBoxDist;    /* T14: their LOD scale (x lodScale) and box distance */
    int   camTilt;                       /* T23: [camera] tilt: 2 = cab view rolls with track cant + Sm3 body tilt, 1 = Sm3 tilt only, 0 = level */
    float cantRoll;                      /* T23: [camera] cantRoll: share of the real cant angle used for the roll (0.5: subtle) */
    int   tunnelPortal;                  /* 1 = every tunnel as the narrow tube with portals (else wide when a platform / tracks are inside) */     /* ballast shoulders within; segment length factor (coarser on low) */
} SceneCfg;

int   scene_init(const RtPath *p);           /* after game_load; builds the track samples + scatter cells */
void  scene_free(void);
void  scene_draw(const Game *g);             /* inside r_begin_frame: sets the 3D viewport, draws, restores */
const SceneCfg *scene_cfg(void);
int   scene_tris(void);                      /* triangles submitted last frame */
void  scene_stats(int *modelTris, int *vtrkTris);
void  scene_log_models(void);                /* T11: last frame's model triangles per model -> log */  /* T11: of those, appended from models / neighbouring tracks */
void  scene_set_sprite_sheet(const void *sheet);   /* A1 world.bmp (Sheet*) - placeholder sheet otherwise */

/* T14: traffic (oncoming + parked trains from the .svc, docs/TASKS.md M3 traffic contract), after scene_init */
void  scene_traffic_load(const Game *g);
int   scene_traffic_counts(int *oncoming, int *parked);   /* returns oncoming + parked */
int   scene_pass_event(void);                /* 1 once when an oncoming train's front comes level with our cab */

/* T14 cameras: F2 cycles cab -> chase -> side -> trackside (docs/FRONTEND.md T14) */
enum { CAM_CAB = 0, CAM_CHASE, CAM_SIDE, CAM_TRACK, CAM_COUNT };
void  scene_set_camera(int mode);
int   scene_camera(void);
const char *scene_camera_name(int mode);
void  scene_camera_input(float dt);          /* arrows orbit / zoom the chase and side cameras (drive screen) */
int   scene_panel_hidden(void);              /* outside camera with the desk hidden ([camera] panel=0) */
float scene_view_h(void);                    /* 3D view height in UI units this frame (VIEW_H, or SCR_H outside) */

/* T14 rolling-stock gallery (main menu "Trains / Junat"): own batches, no session needed */
int   gallery_open(int quality);             /* loads art + the lo (0) or hi (1) models; 0 = no models */
void  gallery_close(void);
void  gallery_set_stage(int backdrop);       /* 1 = drawn over A4's menu_gallery.bmp turntable (no own disc) */
int   gallery_count(void);
void  gallery_draw(int item, float angle, float zoom, float x, float y, float w, float h);   /* 3D in a screen-px rect */
void  gallery_info(int item, const char **name, const char **fi, const char **en, float *len_m, int *tris);
void  gallery_stats(int *tris, int *earlyFlushes);   /* T20: last gallery_draw: triangles, batch-full flushes */

#endif
