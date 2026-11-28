/* snd.h - sound hook for T7 (T6 leaves only this thin interface; no sound yet).
   game.cpp calls snd_event for every core event (RtEvent codes: rt_event.h, rt_signal.h, rt_jkv.h, rt_vigil.h,
   rt_service.h, rt_score.h) and snd_frame once per rendered frame with the cab state (speed, force, BP/BC, compressor,
   horn, jkv_beep, vigil_level...). T7 implements these with the engine's e_audio (DirectSound, worker-free, au_update
   once per frame) and generated WAVs; nothing else in the front end needs to change. */
#ifndef RATA_SND_H
#define RATA_SND_H

#include "rt_sim.h"

int  snd_init(void *hwnd);                                  /* 0 = silent */
void snd_event(const RtEvent *e, const RtSimState *st);
void snd_frame(const RtSimState *st, float dtSec);          /* continuous sounds: motor, rolling, beeps */
void snd_pause(int paused);
void snd_shutdown(void);
void snd_set_volume(float master);                         /* T10: Options page, 0..1, live */
float snd_volume(void);
/* T14: an oncoming train beside the cab: level 0..1 (1 = alongside), relative speed km/h -> wind + rolling roar
   boost on the existing loops (no extra voices); set every frame by the scene, 0 when nothing passes */
void snd_passing(float level, float rel_kmh);

#endif
