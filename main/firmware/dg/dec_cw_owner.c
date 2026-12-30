/* IC-705 v1.10.0 CW receive adapter. Only the main-loop decoder pump
 * can enter here. No legacy absolute addresses or TX callbacks. */
#include "dg.h"
#include <string.h>
#define CW_SESSION
#include "digi_cw_arm.h"
#include "digi_cw_audio.h"
#include "digi_cw_multi.h"

typedef struct {
    CwAudioSpectrum work;
    int16_t delay[4][80];
    unsigned head, pitch, strength, candidate, quiet;
} Spectrum;
#include "digi_cw_track.h"

struct single {
    Decoder decoder;
    FixedFilter filter;
    Spectrum spectrum;
    unsigned pos, separating;
    int16_t low, high;
};

struct owner {
    struct dg_cw_view out;
    unsigned mode, pending;
    int16_t pcm[80];
    union { struct single rx; cwd_t multi; } core;
};
static struct owner *s;
static struct dg_cw_cfg cfg = {600,0,0,0,20};

void dg_owner_stop(void) { s = 0; }
const struct dg_cw_view *dg_owner_view(void) { return s ? &s->out : 0; }

void dg_owner_gap(void)
{
    if (!s) return;
    s->pending = 0;
    if (s->mode == DG_CW_SKIM) {
        cwd_cfg_t c;
        cwd_default_cfg(&c);
        c.mode = CWD_MODE_MULTI;
        c.max_channels = CWD_MAXCH;
        c.detector = CWD_DET_THRESHOLD;
        cwd_init(&s->core.multi,&c);
        memset(s->out.line,0,sizeof s->out.line);
    } else {
        memset(&s->core.rx,0,sizeof s->core.rx);
        s->core.rx.separating = s->out.length > 0;
        memset(s->out.wave,0,sizeof s->out.wave);
        memset(s->out.level,0,sizeof s->out.level);
        s->out.wpm = s->out.hz = s->out.head = s->out.next = 0;
    }
}

int dg_owner_init(void *arena, uint32_t bytes, int mode)
{
    s = 0;
    if (!arena || ((uintptr_t)arena & 7u) || bytes < sizeof *s ||
        (mode != DG_CW_OWNER && mode != DG_CW_SKIM)) return -1;
    s = arena;
    memset(s,0,sizeof *s);
    s->mode = mode;
    dg_owner_gap();
    return 0;
}

void dg_owner_cfg(struct dg_cw_cfg c)
{
    if (c.hz < 300 || c.hz > 1250 || c.filter > 2 || c.threshold > 9850 ||
        c.speed > 2 || c.wpm < 6 || c.wpm > 48) return;
    int gap = c.hz != cfg.hz || c.filter != cfg.filter || c.threshold != cfg.threshold;
    cfg = c;
    if (gap && s && s->mode == DG_CW_OWNER) dg_owner_gap();
}

void dg_owner_clear(void)
{
    if (!s) return;
    memset(&s->out,0,sizeof s->out);
    dg_owner_gap();
}

static unsigned append(char *dst, unsigned n, unsigned size, const char *text, unsigned count)
{
    for (unsigned i=0; i<count; i++) {
        if (n == size-1u) {
            for (unsigned j=1; j<n; j++) dst[j-1] = dst[j];
            n--;
        }
        dst[n++] = text[i];
    }
    dst[n] = 0;
    s->out.letters += count;
    return n;
}

static void single_block(struct single *rx, struct dg_cw_view *v)
{
    Spectrum *a = &rx->spectrum;
    const int16_t *pcm = s->pcm;
    for (unsigned i=0; i<80; i++) {
        if (!rx->pos || pcm[i] < rx->low) rx->low = pcm[i];
        if (!rx->pos || pcm[i] > rx->high) rx->high = pcm[i];
        if (++rx->pos == 64) {
            v->wave[v->head][0] = rx->low;
            v->wave[v->head][1] = rx->high;
            v->head = (v->head+1u)%80u;
            rx->pos = 0;
        }
    }
    uint8_t *row = v->level[v->next];
    int ready = cw_spectrum_feed(&a->work,pcm,row);
    if (ready) v->next = (v->next+1u)%33u;
    unsigned dot = cfg.speed ? (120u+cfg.wpm/2u)/cfg.wpm : 0;
    unsigned level = cfg.threshold ? (uint32_t)cfg.threshold<<16 : (350u<<16)|FIXED_AUTO_LEVEL;
    unsigned n;
    if (cfg.filter == 1) {
        unsigned previous = a->pitch;
        if (ready) track_pitch(a,row);
        if (previous && distance(pitch_bin(a->pitch),pitch_bin(previous)) > 1u) {
            memset(&rx->decoder,0,sizeof rx->decoder);
            memset(&rx->filter,0,sizeof rx->filter);
            rx->separating = v->length > 0;
        }
        int16_t *delayed = a->delay[a->head];
        unsigned verify = !dot && (level & FIXED_AUTO_LEVEL) ? FIXED_AUTO_TRACK : 0;
        n = a->pitch ? cw_feed_fixed(&rx->decoder,delayed,&rx->filter,level|a->pitch|verify,dot) : 0;
        memcpy(delayed,pcm,sizeof a->delay[0]);
        a->head = (a->head+1u)%4u;
        v->hz = a->pitch;
    } else if (cfg.filter == 2) {
        n = cw_feed_fixed(&rx->decoder,pcm,&rx->filter,level|cfg.hz,dot);
        v->hz = cfg.hz;
    } else n = cw_feed(&rx->decoder,pcm,dot);
    dot = rx->decoder.dot;
    v->wpm = cfg.speed ? cfg.wpm : dot ? (120u+dot/2u)/dot : 0;
    if (!n) return;
    if (rx->separating) {
        v->length = append(v->text,v->length,sizeof v->text," ",1);
        rx->separating = 0;
    }
    v->length = append(v->text,v->length,sizeof v->text,rx->decoder.output,n);
}

/* Same per-tone hysteresis, 64 ms pre-roll and noise-referenced levels
 * as the beta v1.9.9 SKIM9.BIN experiment, now bound to the arena. */
static void multi_block(cwd_t *d, struct dg_cw_view *v)
{
    unsigned changed = cwd_process(d,s->pcm,80);
    for (int i=0; i<CWD_MAXCH; i++) {
        struct dg_cw_line *l = &v->line[i];
        cwd_status_t st;
        cwd_status(d,i,&st);
        if (st.active) {
            unsigned hz = (unsigned)(st.tone_hz+0.5f);
            if (distance(l->hz,hz) > 65u) { l->length = 0; l->text[0] = 0; }
            l->hz = hz;
            l->wpm = (uint8_t)(st.wpm+0.5f);
        }
        if (changed & (1u<<i)) {
            char text[CWD_OUT];
            int n = cwd_take(d,i,text,sizeof text);
            if (n>0) l->length = append(l->text,l->length,sizeof l->text,text,(unsigned)n);
        }
    }
    if (v->blocks % 8u != 0) return;
    float scale = 0.5f / (d->floor>0.000001f ? d->floor : 0.000001f);
    for (unsigned i=0; i<48; i++) {
        unsigned a = i*d->nbins/48u, end = (i+1u)*d->nbins/48u;
        float power = 0;
        for (; a<end; a++) if (d->spec[a]>power) power = d->spec[a];
        union { float number; uint32_t bits; } ratio = {power*scale};
        unsigned log = ratio.bits>0x3f800000u ? (ratio.bits-0x3f800000u)>>19 : 0;
        v->columns[v->head][i] = log>255 ? 255 : log;
    }
    v->head = (v->head+1u)%112u;
}

void dg_owner_feed(const int16_t *pcm, uint32_t count)
{
    if (!s || !pcm) return;
    while (count) {
        unsigned n = 80u-s->pending;
        if (n>count) n=count;
        memcpy(s->pcm+s->pending,pcm,2u*n);
        pcm += n; count -= n; s->pending += n;
        if (s->pending == 80) {
            s->pending = 0;
            s->out.blocks++;
            if (s->mode == DG_CW_SKIM) multi_block(&s->core.multi,&s->out);
            else single_block(&s->core.rx,&s->out);
        }
    }
}
