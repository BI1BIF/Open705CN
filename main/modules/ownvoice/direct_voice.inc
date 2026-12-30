/* SPDX-License-Identifier: GPL-3.0-or-later
 * Only conventional clear talkaround group calls. Generate frequency samples
 * in the existing output queue. No gate, PA, USB, or auto-reply capabilities.
 */
#include "rf/p25/p25.h"
#include "direct_shape.inc"
static union { nxdn_call_tx_t n; p25_call_tx_t p; } direct;
static int8_t levels[17];
static void direct_symbol(int level)
{
    int narrow=active_mode==VNX;
    const int16_t (*taps)[17]=narrow?shape_nx:shape_p25;
    memmove(levels+1,levels,16);
    levels[0]=(int8_t)level;
    for (int i=0;i<(narrow?20:10);i++) {
        int acc=0;
        for (int j=0;j<17;j++) acc+=levels[j]*taps[i][j];
        emit((int16_t)((acc*(narrow?350:600)+8192)>>14));
    }
}
static int direct_drain(void)
{
    int narrow=active_mode==VNX;
    for (;;) {
        uint16_t first=0;
        uint16_t n=narrow?nxdn_call_tx_ready(&direct.n,&first):p25_call_tx_ready(&direct.p,&first);
        if (!n) return 0;
        if (wait_samples()+n*(narrow?20u:10u)>VO_Q) return -1;
        const uint8_t *q=narrow?direct.n.frame:direct.p.unit;
        for (int j=0;j<n;j++) direct_symbol(air_sym_level(air_sym_get(q,first+j)));
        if (narrow) nxdn_call_tx_sent(&direct.n,n);
        else p25_call_tx_sent(&direct.p,n);
    }
}
static int direct_start(const struct voice_config *cfg)
{
    memset(levels,0,sizeof levels);
    /* 320 ms total, including all preambles and headers. No microphone
     * or RF output until the host has accepted the entire lead. */
    if (active_mode==VNX) {
        nxdn_vcall_t c={.msg=NXDN_MSG_VCALL,.call_type=NXDN_CALL_GROUP,
            .src=cfg->id,.dst=cfg->group,.voice_opt=NXDN_VOICE_4800_EHR};
        nxdn_call_tx_begin(&direct.n,&c,cfg->access,NXDN_DIR_INBOUND,false);
        for (int i=0;i<552;i++) direct_symbol(i&2?-3:3);
    } else if (active_mode==VP25) {
        p25_lc_t c={.lcf=P25_LCF_GROUP,.tgid=cfg->group,.src=cfg->id};
        p25_call_tx_begin(&direct.p,cfg->access,&c,P25_SS_TALKAROUND);
        for (int i=0;i<1140;i++) direct_symbol(i&2?-3:3);
    } else return -1;
    return direct_drain();
}
static int direct_voice(const int16_t *pcm)
{
    if (active_mode==VNX) {
        uint8_t data[9];
        if (encode(pcm,data)<0 || !nxdn_call_tx_voice(&direct.n,data)) return -2;
    } else if (active_mode==VP25) {
        char bits[88];
        uint8_t data[11]={0};
        if (!p25_call_tx_wants_voice(&direct.p) ||
            mbe_encodeImbe4400ParmsShort(c44,pcm,bits,&ec,&ep)<0) return -2;
        mbe_moveMbeParms(&ec,&ep);
        for (int i=0;i<88;i++) air_bit_put(data,i,bits[i]);
        p25_call_tx_voice(&direct.p,data);
    } else return -1;
    return direct_drain();
}
static int direct_finish(void)
{
    /* For offline vectors only. Live microphone release closes the gate
     * immediately and never transmits a tail after the operator lets go. */
    if (wait_samples()>VO_Q-10240u) return -1;
    if (active_mode==VNX) {
        static const uint8_t quiet[9]={0xb9,0xe8,0x81,0x52,0x61,0x73,0,0x2a,0x6b};
        nxdn_call_tx_end(&direct.n,quiet);
    } else if (active_mode==VP25) {
        static const uint8_t quiet[11]={0x04,0x0c,0xfd,0x7b,0xfb,0x7d,0xf2,0x7b,0x3d,0x9e,0x45};
        p25_call_tx_end(&direct.p,quiet);
    } else return -1;
    if (direct_drain()) return -1;
    for (int i=0;i<17;i++) direct_symbol(0);
    mod.running=0;
    return 0;
}
