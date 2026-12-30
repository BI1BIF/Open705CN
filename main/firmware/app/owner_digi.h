#ifndef OWNER_DIGI_H
#define OWNER_DIGI_H
void owner_digi_open(int mode);
void owner_ft_open(int ft4);
/* FT8 and FT4 share these SC_GROUP rows. Call/grid use the existing
 * station keyboard instead of writing the legacy files. */
enum { OWNER_FT_CALL=5, OWNER_FT_GRID=6, OWNER_FT_ROWS=18 };
void owner_ft_load(void);
const char *owner_ft_name(int i);
void owner_ft_value(int i,char *out,int cap);
void owner_ft_set(int i);
int owner_ft_status(void);
int owner_ft_release(int y);
int owner_ft_cancel_drag(int x0,int y0,int x,int y);
void owner_sstv_open(void);
void owner_fax_open(void);
int owner_digi_draw(int full);
int owner_digi_touch(int x, int y, int is_long);
int owner_digi_back(void);
#endif
