#ifndef OWNER_CW_H
#define OWNER_CW_H
void cwv_open(int panel); /* 0 decode, 1 skimmer, 2 keyer/decode picker */
void cwv_screen(int from, int to);
int cwv_sub(void);
int cwv_frame(int full);
int cwv_touch(int x, int y, int is_long);
int cwv_exit(void);
int cwv_cancel_drag(int x0,int y0,int x,int y);
int cwv_active(void);
int cwv_picker(void);
int cwv_pick(void);
int cwv_knob(int delta);
#endif
