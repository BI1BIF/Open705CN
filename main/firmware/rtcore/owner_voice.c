/* SPDX-License-Identifier: GPL-3.0-or-later
 * D-STAR DV, YSF VD2, DMR DMO, NXDN48 and P25 P1. Only a stream producer.
 * Keying and the 1 kHz hardware interlocks remain entirely in tx.c.
 */
#include "rt.h"
#include "api.h"
#include "mod.h"
#include "tx.h"
#include "apath.h"
#include "owner_voice.h"
int txa_open(const struct o705_stream_open *);
int txa_close(void);
int txa_is_open(void);
int txa_streaming(void);
#define MOD_NAME "OWNVOICE"
struct ov_display ov_status;
struct ov_timing ov_time;
void ov_time_add(int stage,uint32_t us)
{
    ov_time.stage[stage].calls++;
    if (us>ov_time.stage[stage].peak) ov_time.stage[stage].peak=us;
    if (us>=(stage==OVT_LOOP?22000u:2000u)) ov_time.stage[stage].slow++;
}
volatile int ov_claim, ov_bad;
static const struct voice_api *V;
static struct voice_config requested, active;
struct voice_config ov_direct[2]={
    {.access=0x293,.profile=VP25},
    {.access=1,.profile=VNX}
};
static const struct voice_config *current_profile(int mode,const struct voice_config *base)
{
    return base && (mode==VP25 || mode==VNX)?&ov_direct[mode-VP25]:base;
}
static uint32_t req_hz, opened, last_sample;
static int share_aprs, req, reset, lead, seen, used, blocked, muted;
static int16_t mic[160], pcm[480];
static int ppos, pend;
unsigned ov_gain_step=OV_GAIN_DEFAULT;
static int prev_q12;
/* A confirmation during speech glides to the new gain over 8 ms with no
 * added buffering. Never apply twice on a partial apath_rx_play write. */
static void receive_gain(int16_t *s,int n)
{
    static const uint16_t q12[OV_GAIN_STEPS]={4096,5786,8173,11544,16306,23034,32536};
    int target=q12[ov_gain_step<OV_GAIN_STEPS?ov_gain_step:OV_GAIN_DEFAULT];
    int start=prev_q12?prev_q12:target;
    prev_q12=target;
    if (start==4096 && target==4096) return;
    for (int i=0;i<n;i++) {
        int gain=(start!=target && i<63)?start+(target-start)*(i+1)/64:target;
        if (gain==4096) continue;
        int v=s[i];
        unsigned a=((unsigned)(v<0?-v:v)*(unsigned)gain+2048u)>>12;
        /* Unity slope below 75% full scale. Smoothly limit peaks before
         * conversion back to signed PCM16, including input -32768. */
        if (a>24576u) {
            unsigned over=a-24576u;
            a=24576u+8191u*over/(8191u+over);
        }
        s[i]=(int16_t)(v<0?-(int)a:(int)a);
    }
}
static struct o705_txaring *vring(void) { return (struct o705_txaring *)O705_TXA_AREA; }
void ov_request(int mode,uint32_t hz,const struct voice_config *cfg,int share)
{
    share_aprs=share;
    cfg=current_profile(mode,cfg);
    if (mode<VDMR || mode>VNX || !cfg) mode=VOFF;
    if (mode==req && (!mode || (hz==req_hz && !memcmp(&requested,cfg,sizeof requested)))) return;
    if (ov_claim) ov_bad=1;
    req=mode; req_hz=hz;
    if (mode) requested=*cfg;
    blocked=0; reset=1;
}
static void quiet(int on)
{
    if (muted==on) return;
    ov_flush();
    apath_rx_mute(on);
    muted=on;
}
static void release(void)
{
    if (V) mod_put(MOD_NAME);
    V=0; lead=0; ppos=pend=0;
    quiet(0);
}
void ov_fault(void)
{
    if (!V && !req && !ov_claim) return;
    /* Unload from the ordinary loop, never from the exception handler. */
    if (ov_claim) ov_bad=1;
    ov_status.state=OV_FAULT;
    blocked=1; reset=1;
}
static void load_voice(void)
{
    int st;
    if (!req || blocked) {
        release();
        if (!req) memset(&ov_status,0,sizeof ov_status);
        reset=0;
        return;
    }
    quiet(1);
    if (!V) {
        ov_status.state=OV_LOAD;
        V=mod_get(MOD_NAME,&st);
        if (!V && st==MOD_PENDING) return;
        if (!V || V->abi!=VOICE_ABI) { ov_fault(); return; }
    }
    memset(&ov_status,0,sizeof ov_status);
    prev_q12=0;
    memset(&ov_time,0,sizeof ov_time);
    active=requested;
    ov_status.hz=req_hz;
    ov_status.mode=req;
    if (V->start(req)) { ov_fault(); return; }
    V->policy(&active);
    lead=V->tx_start(&active);
    if (lead==-4) { ov_fault(); return; }
    ov_status.state=lead>0?OV_READY:OV_INVALID;
    reset=0; ppos=pend=0; ov_flush();
    log_printf("voice: mode %d at %u Hz, lead %d",req,req_hz,lead);
}
int ov_iq(const int32_t *iq,int n)
{
    if (V && req && !ov_claim && !blocked && !reset && !tx_rx_busy() && iq && n>0) {
        /* One 72-pair block is the modem's existing inner iteration.
         * Do not yield with a module stack or an incomplete pair. */
        do {
            int k=n>72?72:n;
            rx_voice_scope();
            uint32_t t=rt_us_now();
            V->iq(iq,k);
            ov_time_add(OVT_IQ,rt_us_now()-t);
            iq+=2*k;
            n-=k;
        } while (n);
    }
    return req && !share_aprs;
}
/* Drop pending speech on loss of the IF stream. Never replay a previous
 * call across a restart, and never touch the live microphone stream. */
void ov_rx_lost(void)
{
    if(!req || ov_claim) return;
    ppos=pend=0;
    ov_flush();
    reset=1;
}
volatile unsigned ov_note47;
static void receive(void)
{
    uint32_t now=rt_us_now();
    if (ov_time.last) ov_time_add(OVT_LOOP,now-ov_time.last);
    ov_time.last=now;
    uint32_t before=ov_status.rx.frames;
    V->read(&ov_status.rx);
    if (before!=ov_status.rx.frames) ov_status.last_ms=ms_now();
    if (!ov_apath()) { ov_status.state=OV_PATH; return; }
    ov_status.state=lead>0?OV_READY:OV_INVALID;
    /* One DMR burst supplies three 20 ms frames. After a long redraw,
     * start a second frame only if the first finished within 2 ms.
     * Never run a second pass on a partial write or under backpressure. */
    if (ov_status.rx.active || before!=ov_status.rx.frames) rx_voice_scope();
    uint32_t begin=rt_us_now();
    for (int pass=0;pass<2;pass++) {
        if (ppos==pend) {
            ppos=0;
            uint32_t t=pass?rt_us_now():begin;
            pend=V->pull(pcm,480);
            if (pend>0 && pend<=480) {
                ov_time_add(OVT_PULL,rt_us_now()-t);
                receive_gain(pcm,pend);
            }
        }
        if (pend>ppos && pend<=480) {
            int n=apath_rx_play(pcm+ppos,pend-ppos,8000);
            if(n>0){
                static uint32_t prev,station;
                static int mode;
                uint32_t t=ms_now();
                if(!prev || mode!=req || station!=req_hz || t-prev>=1200u)ov_note47=t;
                prev=t;mode=req;station=req_hz;
                ppos+=n;
            }
        }
        if (pend>0) rx_voice_scope();
        if (req!=VDMR || pend!=160 || ppos!=pend || pass ||
            rt_us_now()-begin>=2000u) break;
    }
}
static int fill_stream(void)
{
    struct o705_txaring *r=vring();
    int total=0;
    for (int i=0;i<2;i++) {
        uint32_t head=r->head;
        uint32_t count=head-r->tail;
        uint32_t pos=head%O705_TXA_SAMPLES;
        uint32_t avail=O705_TXA_SAMPLES-pos;
        if (count>=O705_TXA_SAMPLES) return -1;
        if (avail>O705_TXA_SAMPLES-count) avail=O705_TXA_SAMPLES-count;
        int n=V->samples(O705_TXA_DATA(r)+pos,(int)avail);
        if (n<0 || (uint32_t)n>avail) return -1;
        __sync_synchronize();
        r->head=head+(uint32_t)n;
        total+=n;
        if ((uint32_t)n!=avail) break;
    }
    return total;
}
int ov_open(int mode,uint32_t hz,const struct voice_config *cfg)
{
    const struct o705_stream_open o={O705_STREAM_TX_AUDIO,O705_RING_TXA,O705_TXA_FMT_FMFREQ,0,48000u};
    if (ov_claim || txa_is_open() || tx_rx_busy()) return 0;
    if (!mode) return !req && !V;
    cfg=current_profile(mode,cfg);
    if (mode>VDS && !direct_valid(mode,cfg)) return 0;
    if (mode>VNX || !V || mode!=req || mode!=ov_status.mode || !cfg || hz!=ov_status.hz ||
        reset || blocked || memcmp(cfg,&active,sizeof active) || !ov_apath() ||
        lead<14400 || lead>20000 || !((hz>=144000000u && hz<146000000u) ||
        (hz>=430000000u && hz<440000000u))) return 0;
    if (txa_open(&o)!=O705_OK) return 0;
    if (fill_stream()!=lead) { txa_close(); reset=1; return 0; }
    used=0; seen=0; ov_status.encoded=0;
    opened=last_sample=ms_now(); ov_bad=0; ov_claim=mode;
    return 1;
}
int ov_match(int fm,uint32_t hz)
{
    struct o705_txaring *r=vring();
    if (!req) return !ov_claim && !txa_is_open();
    return fm && req==ov_claim && !ov_bad && !reset && !blocked && V &&
        txa_is_open() && hz==ov_status.hz && r->magic==O705_TXA_MAGIC &&
        r->fmt==O705_TXA_FMT_FMFREQ && r->rate==48000 && !r->keyed &&
        r->tail==0 && r->head==(uint32_t)lead && ms_now()-opened<=800u;
}
static void transmit(void)
{
    uint32_t now=ms_now();
    if (ov_bad || !V) { ov_bad=1; return; }
    if (!seen) { seen=1; last_sample=now; }
    ov_status.state=OV_TX;
    /* 50 ms microphone DMA blocks alternate between two and three
     * complete 20 ms frames. Refill between codec runs. Do not commit
     * the loop to another encoding job if already behind this pass. */
    uint32_t begin=rt_us_now();
    for (int i=0;i<3;i++) {
        int n=apath_mic_read(mic+used,160-used,8000);
        if (n>0) { last_sample=now; used+=n; }
        if (used<160) break;
        if (used!=160 || V->tx_frame(mic) || fill_stream()<0) { ov_bad=1; break; }
        used=0;
        ov_status.encoded++;
        tx_ka_hook();
        if (ov_bad || !txa_streaming() || rt_us_now()-begin>=6000u) break;
    }
    if ((!apath_mic_ok() && now-opened>150u) || now-last_sample>240u) ov_bad=1;
}
void ov_poll(void)
{
    if (ov_claim) {
        if (txa_streaming()) { transmit(); return; }
        if (tx_rx_busy() || (!seen && !ov_bad && ms_now()-opened<800u)) return;
        if (txa_close()!=O705_OK) { ov_bad=1; return; }
        log_printf("voice: released %d, encoded %u, fault %d",ov_claim,ov_status.encoded,ov_bad);
        ov_claim=0; ov_bad=0; reset=1;
    }
    if (req && !rx_running()) return;
    if (reset) load_voice();
    if (req && !reset && !blocked && V && !tx_rx_busy()) receive();
}
