#ifndef OWNER_ATV_H
#define OWNER_ATV_H
#include <stdint.h>
/* Owner .44 RTL offline. Cooperative main loop: the viewer consumes complete fields only. */
#define ATV_COLS 80 /* 40 signed chroma pairs (offset binary) */
struct atv_view {
    uint8_t image[272][ATV_COLS], spectrum[109];
    unsigned fields, pictures, peak, gain, status, hz, auto_gain;
    unsigned vision,ntsc,sound,probe,quality,played,lost;
    unsigned rf_frames,rf_valid; int rf_peak_hz; unsigned color,rgb;
    unsigned rf_consistent,rf_seen;
    int pal_offset,pal_dot,pal_cross;
    unsigned pal_rank,pal_power,pal_reject;
    unsigned repairs,porch,coherence,active_power,clip,pooled;
    int porch_phase;
    unsigned mix,mix_ready,mix_score,mix_level,mix_mute;
    int mix_trim;
};
enum { ATV_OFF, ATV_WAIT, ATV_SEARCH, ATV_LOCK, ATV_BUSY, ATV_NO_DATA, ATV_RANGE };
extern struct atv_view atv;
void atv_detail_draw(uint16_t *fb);
unsigned mod_tv_progress(void);
enum { AV_TIMEOUT=-21, AV_STALLED=-22, AV_RESTORE=-23, AV_IQ=-24, AV_STOP=-25,
       AV_RAM=-26, AV_LOAD=-40, AV_START=-60 };
int atv_profile(int enter); /* pending=0, done=1, refused<0 */
void atv_request(int on, unsigned hz, unsigned gain);
void atv_poll(void);
void atv_raster_progress(void);
int atv_companion(unsigned mix,int trim);
int atv_follow(unsigned hz);
unsigned atv_raw(const uint8_t **samples);
#endif
