/* Open705CN display settings. Timers in seconds; off_s is additional
 * time after dimming. No 0 level is ever stored as the awake brightness. */
#ifndef OWNER_LIGHT_H
#define OWNER_LIGHT_H
extern int idle_bl_auto, idle_bl_dim, idle_bl_off_s;
extern int idle_bl_preview;  /* 0 inactive; 1..100 manual live preview */
extern int idle_bl_raw;      /* PHOTOL 0..1023, -1 disabled, asleep or invalid */
extern int idle_bl_level;    /* last successful sub-controller command, 0..100 */
#endif
