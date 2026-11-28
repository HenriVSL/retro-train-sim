/* options.h - main-menu Settings page (T10 Options, "simple; the full config menu comes later"): resolution (the 16-bit modes
   the card lists among 800x600, 1024x768, 1280x960, 1280x1024, 1400x1050, 1600x1200), fullscreen / windowed, graphics
   quality low / high (hook for the 3D models), JKV helpful / realistic, sound volume. Saved to rata.ini at once
   ([video] width height fullscreen quality, [game] jkv_mode, [sound] volume). Volume and JKV mode apply at once (JKV
   from the next service start); resolution, display and quality need a restart ("Apply and restart" item). */
#ifndef RATA_OPTIONS_H
#define RATA_OPTIONS_H

void options_open(void);
int  options_input(void);              /* 0 = stay, 1 = back to the menu, 2 = restart Rata now */
void options_draw(void);
int  options_display_changed(void);    /* fullscreen/windowed changed in this run */
/* T17: the Settings menu also has the driving aids split (next-restriction line [game] aids, brake cue [game] aid_cue),
   camera options ([camera] panel, outDist, [scene] camSmooth: from the next drive) and the Keys page: every action
   with two keys, Enter = press a new key (Esc cancels), Del clears, conflicts marked red, reset to the defaults;
   saved to rata.ini [controls] at once (in_bind_save). F11 / F12 stay fixed. */
void options_open_keys(void);          /* open the Keys page directly (also the -options -keys switch) */

#endif
