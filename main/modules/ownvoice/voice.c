/* SPDX-License-Identifier: GPL-3.0-or-later
 * In-process codec and voice call tracking. No access to PTT or hardware. */
#include "voice.h"
#include "radio/dmr-equalize.h"
#include "radio/dmr-digital.h"

#include "radio/dmr-audio.c"
#include <stdlib.h>
#ifndef HOST_VOICE
#include "o705mod.h"
#endif
static struct voice_info info;
static int active_mode;
static char bits_out[49];
static mbe_parms ec, ep, ee;
static mbe_imbe4400_encoder *c44;
static mbe_ambe2400_encoder *c24;
static mbe_ambe2450_encoder *c25;
static dmr_frontend front;
#define dmr (*dmr_frontend_status(&front))
static int16_t portion[36];
static int fill;
#ifndef HOST_VOICE
static unsigned char pool[128u*1024u] __attribute__((aligned(64)));
static unsigned next;
void *malloc(size_t bytes)
{
    if (!bytes || bytes>sizeof pool-next) return 0;
    void *p=pool+next; next=(next+bytes+63u)&~63u;
    return p;
}
void *calloc(size_t n, size_t sz)
{
    if (!sz || n>sizeof pool/sz) return 0;
    void *p=malloc(n*sz); if (p) memset(p,0,n*sz);return p;
}
void free(void *p) { (void)p; }
int *__errno(void) { static int e;return &e; }
#endif
#include "nx_rx.inc"
static void modem_reset(void);
static struct voice_config config;
/* Only the sync/framing callback runs on the IQ stack. Keep a bounded
 * queue of whole 60 ms bursts. Synthesize one 20 ms frame per pull in
 * the main loop, after returning from the demodulator. */
static struct {
    uint8_t bytes[3][27];
    unsigned head, count, index, call;
} dvq;
static int start(int mode)
{
    if(mode<VDMR || mode>VNX) return -1;
    memset(&info,0,sizeof info);
    memset(&front,0,sizeof front);
    fill=0;active_mode=mode;modem_reset();
    memset(&dvq,0,sizeof dvq);
    dmr_audio_reset();digital_reset();
    mbe_initMbeParms(&ec,&ep,&ee);
    if (mode>VDS) return 0;
    if (mode==VDS) {
        if (!c24) c24=mbe_ambe2400EncoderAlloc();
        if (!c24) return -2;
        mbe_ambe2400EncoderReset(c24);
    } else {
        if (!c25) c25=mbe_ambe2450EncoderAlloc();
        if (!c25) return -2;
        mbe_ambe2450EncoderReset(c25);
    }
    return 0;
}
static int voice9(const uint8_t *v)
{
    int rc=-1;
    if (active_mode==VDS) {
        int16_t pcm[160];
        char plane[4][24]={{0}}, bits[49];
        if (mbe_decodeDStarDVData(v,plane)>=0)
            rc=publish(pcm,mbe_processAmbe3600x2400Frame(pcm,0,plane,bits,&current,&previous,&enhanced),4);
    } else if (active_mode==VDMR) rc=dmr_audio_frame(v);
    else if (active_mode==VYSF) rc=fusion_ambe_frame(v);
    if (rc<0) ++info.failed;else ++info.frames;
    return rc;
}
static void burst(void *context,const uint8_t *v)
{
    (void)context;
    if(config.filter && (config.color!=dmr.color_code || (dmr.family>2 && dmr.family!=config.slot+2))) return;
    info.source=dmr.source;info.target=dmr.target;info.active=1;
    if (dvq.call!=front.call_id) {
        dvq.call=front.call_id;
        dvq.head=dvq.count=dvq.index=0;
        dmr_audio_reset();
    }
    if (dvq.count==3) {
        /* Discard a stale burst instead of extending latency indefinitely. */
        info.dropped+=3-dvq.index;
        dvq.head=(dvq.head+1)%3; dvq.count--; dvq.index=0;
        dmr_audio_reset();
    }
    memcpy(dvq.bytes[(dvq.head+dvq.count)%3],v,27);
    dvq.count++;
}
static void receive(const int16_t *pcm,int n)
{
    if (active_mode==VDMR) {
        while(n-->0) {
            portion[fill++]=*pcm++;
            if(fill==36) {
                dmr_frontend_block(&front,portion,burst,0);
                fill=0;
            }
        }
        info.active=dmr.active;info.source=dmr.source;info.target=dmr.target;
        info.format=dmr.family;info.code=dmr.color_code;info.kind=dmr.private_call ? CALL_PRIVATE : CALL_GROUP;
    } else if (active_mode==VNX) { nx_feed(pcm,n);
    } else if (active_mode==VYSF || active_mode==VP25) {
        while (n-->0) {
            portion[fill++]=*pcm++;
            if(fill==36) {
                unsigned before=produced;
                digital_block(active_mode==VP25?RX_P25:RX_YSF,portion);
                info.frames+=(produced-before)/160u;fill=0;
            }
        }
        info.source=digital_call.source;info.target=digital_call.target;
        info.active=digital_call.active;info.code=digital_call.code;
        info.kind=digital_call.kind;info.format=digital_call.format;
        memcpy(info.call,digital_call.callsign,11);
    }
}
static int pull(int16_t *p,int n)
{
    int i=0;
    if(active_mode==VYSF && config.filter && config.dgid && digital_call.code!=config.dgid) {
        consumed=produced;return 0;
    }
    if(active_mode==VDMR && n>0 && consumed==produced && dvq.count) {
        voice9(dvq.bytes[dvq.head]+9*dvq.index);
        if(++dvq.index==3) {
            dvq.index=0; dvq.head=(dvq.head+1)%3; dvq.count--;
        }
    }
    /* Formal v1.10.0 samples/dmr-station.c, dmr_play default branch.
     * Apply the same memoryless output curve after the mode gain in publish().
     * No gain or offset discontinuity on a 160-sample boundary. */
    while(i<n && consumed!=produced) {
        int v=queue[(consumed++)&(PCM_CAPACITY-1)];
        p[i++]=v>12288?24576+(v-12288)/4:v< -12288?-24576-(-v-12288)/4:v*2;
    }
    return i;
}
static void read_info(struct voice_info *v)
{
    *v=info;
#ifndef HOST_VOICE
    v->memory=next;
#endif
}
static int encode(const int16_t *pcm,uint8_t *bytes)
{
    if(active_mode==VP25 || !active_mode || (active_mode==VNX && !c25)) return -1;
    char pl[4][24]={{0}};
    int ds=active_mode==VDS;
    int r=ds?mbe_encodeAmbe2400ParmsShort(c24,pcm,bits_out,&ec,&ep):
             mbe_encodeAmbe2450ParmsShort(c25,pcm,bits_out,&ec,&ep);
    if (r<0) return -1;
    mbe_moveMbeParms(&ec,&ep);
    if (ds) {
        if(mbe_encodeAmbe3600x2400Frame(bits_out,pl)<0) return -2;
        return mbe_encodeDStarDVData(pl,bytes)<0?-3:0;
    }
    if(mbe_encodeAmbe3600x2450Frame(bits_out,pl)<0) return -2;
    memset(bytes,0,9);
    for (int k=0;k<36;k++) {
        unsigned v=2*pl[dmr_row_high[k]][dmr_col_high[k]]+pl[dmr_row_low[k]][dmr_col_low[k]];
        bytes[k>>2]|=(uint8_t)(v<<(6-2*(k&3)));
    }
    return 0;
}
#include "receiver.inc"
#include "transmit.inc"
static void policy(const struct voice_config *cfg){ if(cfg) config=*cfg; }
const struct voice_api voice={VOICE_ABI,start,receive,voice9,pull,read_info,encode,
    iq_feed,tx_start,tx_frame,samples,finish,policy};
#ifndef HOST_VOICE
static int init(const struct o705_modapi *api) { o705_api=api; return 0; }
O705_MODULE("OWNVOICE","1.11.39",init,0,&voice,VOICE_ABI,0,O705_MOD_F_FPU);
#endif
