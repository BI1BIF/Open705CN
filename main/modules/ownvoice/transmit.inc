/* SPDX-License-Identifier: GPL-3.0-or-later
 * Digital direct voice. All output is data in RAM. Only the local PTT path
 * can key the RF stage; it separately validates mode, caller, stream and rate.
 * int16 values mean Hz at 48 kHz. For gated DMO the first 31 negative codes
 * are reserved for the zero-deviation raised cosine RF envelope (0..30).
 */
#include "frames.h"
#define VO_Q 24576
static struct {
    int16_t q[VO_Q];
    unsigned in,out,seq,have,running;
    uint8_t ambe[245];
    int phase;
    float symbols[17];
    uint8_t last[4],slow_header[60];
} mod;
static const float root[10][17]={
    {-0.005032662f,0.007264538f,-0.006795677f,0.001286081f,0.012185703f,-0.037876401f,0.084752949f,-0.184450896f,0.626150033f,0.626150033f,-0.184450896f,0.084752949f,-0.037876401f,0.012185703f,0.001286081f,-0.006795677f,0.007264538f},
    {-0.006247283f,0.007269049f,-0.004685761f,-0.003723463f,0.020591016f,-0.049826809f,0.100421793f,-0.207364425f,0.766427536f,0.477109579f,-0.146251920f,0.062030311f,-0.023170039f,0.003383717f,0.005537334f,-0.007794562f,0.006293927f},
    {-0.006679774f,0.006252352f,-0.001698826f,-0.008822844f,0.027356253f,-0.057038135f,0.105940474f,-0.209030361f,0.887276212f,0.326200506f,-0.098117354f,0.035206804f,-0.007549736f,-0.004732063f,0.008516940f,-0.007573451f,0.004493003f},
    {-0.006235021f,0.004323258f,0.001754458f,-0.013233418f,0.031313031f,-0.057951964f,0.099210361f,-0.185138965f,0.980378882f,0.182432414f,-0.046194607f,0.007640571f,0.007085171f,-0.011214761f,0.009917564f,-0.006215062f,0.002128089f},
    {-0.004936258f,0.001729124f,0.005159171f,-0.016188350f,0.031530271f,-0.051617054f,0.079313707f,-0.133159833f,1.039105194f,0.053921051f,0.003740568f,-0.017568062f,0.019137440f,-0.015416996f,0.009676124f,-0.003961253f,-0.000464844f},
    {-0.002928728f,-0.001172444f,0.007966508f,-0.017049385f,0.027475524f,-0.037893183f,0.046786353f,-0.052771703f,1.059174118f,-0.052771703f,0.046786353f,-0.037893183f,0.027475524f,-0.017049385f,0.007966508f,-0.001172444f,-0.002928728f},
    {-0.000464844f,-0.003961253f,0.009676124f,-0.015416996f,0.019137440f,-0.017568062f,0.003740568f,0.053921051f,1.039105194f,-0.133159833f,0.079313707f,-0.051617054f,0.031530271f,-0.016188350f,0.005159171f,0.001729124f,-0.004936258f},
    {0.002128089f,-0.006215062f,0.009917564f,-0.011214761f,0.007085171f,0.007640571f,-0.046194607f,0.182432414f,0.980378882f,-0.185138965f,0.099210361f,-0.057951964f,0.031313031f,-0.013233418f,0.001754458f,0.004323258f,-0.006235021f},
    {0.004493003f,-0.007573451f,0.008516940f,-0.004732063f,-0.007549736f,0.035206804f,-0.098117354f,0.326200506f,0.887276212f,-0.209030361f,0.105940474f,-0.057038135f,0.027356253f,-0.008822844f,-0.001698826f,0.006252352f,-0.006679774f},
    {0.006293927f,-0.007794562f,0.005537334f,0.003383717f,-0.023170039f,0.062030311f,-0.146251920f,0.477109579f,0.766427536f,-0.207364425f,0.100421793f,-0.049826809f,0.020591016f,-0.003723463f,-0.004685761f,0.007269049f,-0.006247283f},
};
static unsigned wait_samples(void) {return mod.in-mod.out;}
static void emit(int16_t f) {mod.q[mod.in++%VO_Q]=f;}
static int samples(int16_t *p,int n)
{
    int i=0;
    while(i<n && mod.out!=mod.in)p[i++]=mod.q[mod.out++%VO_Q];
    return i;
}
static void symbol(int v,int hz)
{
    memmove(mod.symbols+1,mod.symbols,sizeof(float)*16);
    mod.symbols[0]=(float)v;
    for(unsigned i=0;i<10;i++){
        float a=0;
        for(unsigned j=0;j<17;j++)a+=mod.symbols[j]*root[i][j];
        emit((int16_t)(a*hz));
    }
}
static void ysf_packet(unsigned fi)
{
    const int levels[4]={1,3,-1,-3};
    uint8_t d[480];
    voice_ysf(d,&config,fi,mod.seq,mod.ambe);
    for(int k=0;k<480;k++) symbol(levels[d[k]],900);
    if(fi==1)mod.seq=(mod.seq+1)&7u;
}
static void dmr_packet(unsigned kind)
{
    const int levels[4]={1,3,-1,-3};
    uint8_t d[132];int s[132];
    voice_dmr(d,&config,kind,mod.seq,mod.ambe);
    for(int i=0;i<132;i++)s[i]=levels[d[i]];
    /* One 27.5 ms burst each 60 ms. 60 guard samples either side, with
       the 30-sample rising/falling edges outside the information symbols.
       The other slot is zero IQ (never an FM carrier). */
    for(int k=0;k<5;k++)emit(-32768);
    for(int k=0;k<30;k++)emit((int16_t)(-32768+k));
    for(int k=0;k<25;k++)emit(-32738);
    for(int b=0;b<132;b++) {
        for(int k=0;k<10;k++) {
            float a=0;
            for(int j=0;j<17;j++){
                int idx=b+8-j;
                a+=(float)s[idx<0?0:idx>131?131:idx]*root[k][j];
            }
            emit((int16_t)(648*a));
        }
    }
    for(int k=0;k<25;k++)emit(-32738);
    for(int k=30;k>0;k--)emit((int16_t)(-32768+k));
    for(int k=0;k<1445;k++)emit(-32768);
    if(!kind)mod.seq=(mod.seq+1)%6;
}
static void dstar_send(const uint8_t *b,int n)
{
    /* Causal version of dg/dstar.c's Gaussian pulse. Two-symbol delay,
       phase/filter state stays continuous between microphone packets. */
    for(int i=0;i<n;i++){
        for(int k=0;k<10;k++) {
            float y=0;
            for(int j=0;j<4;j++) {
                int off=k+10*j;
                if(off<=30)y+=(mod.last[j]?-1.f:1.f)*gp[off];
            }
            emit((int16_t)(y*1200.f));
        }
        mod.last[3]=mod.last[2];mod.last[2]=mod.last[1];
        mod.last[1]=mod.last[0];mod.last[0]=b[i];
    }
}
/* Repeat the 41-byte header and its FCS in the ten pairs between
 * data-sync vectors. Eight 5-byte blocks, one 1-byte block, then filler.
 * No GPS, message or user payload is read from the settings or sent here. */
static void dstar_slow_header(const uint8_t *h)
{
    memset(mod.slow_header,0x66,sizeof mod.slow_header);
    for(unsigned n=0;n<DSTAR_HDR_BYTES;n+=5) {
        unsigned take=DSTAR_HDR_BYTES-n;
        if(take>5)take=5;
        uint8_t *p=mod.slow_header+(n/5)*6;
        p[0]=(uint8_t)(0x50u|take);
        memcpy(p+1,h+n,take);
    }
    for(unsigned i=0;i<sizeof mod.slow_header;i++)mod.slow_header[i]^=scr3[i%3];
}
static void dstar_packet(const uint8_t *v)
{
    uint8_t b[96];
    const uint8_t *slow=mod.seq?mod.slow_header+3*(mod.seq-1):dsync;
    put_bytes(b,0,96,v,9);put_bytes(b,72,96,slow,3);
    dstar_send(b,96);
    mod.seq=(mod.seq+1)%21;
}
#include "direct_voice.inc"
static int tx_frame(const int16_t *pcm)
{
    uint8_t data[9];
    if(!pcm || !mod.running || wait_samples()>VO_Q-4800) return -1;
    if(active_mode==VNX || active_mode==VP25)return direct_voice(pcm);
    if(encode(pcm,data)<0)return -2;
    if(active_mode==VDS) dstar_packet(data);
    else if(active_mode==VDMR) {
        memcpy(mod.ambe+9*mod.have,data,9);
        if(++mod.have==3){dmr_packet(0);mod.have=0;}
    } else {
        memcpy(mod.ambe+49*mod.have,bits_out,49);
        if(++mod.have==5){ysf_packet(1);mod.have=0;}
    }
    return 0;
}
static int opt_call(const char *s,unsigned max)
{
    unsigned letters=0,digits=0;
    for(unsigned k=0;k<=max;k++){
        if(!s[k])return k>=3 && letters && digits;
        if(s[k]>='0' && s[k]<='9')digits++;
        else if(s[k]>='A' && s[k]<='Z')letters++;
        else if(s[k]!='/')return 0;
    }
    return 0;
}
static int tx_start(const struct voice_config *cfg)
{
    mod.running=0;
    if(!cfg || active_mode<VDMR || active_mode>VNX)return -1;
    if(active_mode==VNX || active_mode==VP25) {
        if(!direct_valid(active_mode,cfg))return -2;
    } else if(active_mode==VDMR){
        if(!cfg->id || cfg->id>=0xfffffcu || !cfg->group || cfg->group>=0xfffffcu ||
              cfg->color>15 || cfg->slot<1 || cfg->slot>2)return -2;
    } else if(!opt_call(cfg->call,active_mode==VDS?8:10) || cfg->dgid>99 ||
              cfg->dest[10])return -3;
    if(start(active_mode))return -4;
    if(active_mode==VP25) {
        if(!c44)c44=mbe_imbe4400EncoderAlloc();
        if(!c44)return -2;
        mbe_imbe4400EncoderReset(c44);
    } else if(active_mode==VNX) {
        if(!c25)c25=mbe_ambe2450EncoderAlloc();
        if(!c25)return -2;
        mbe_ambe2450EncoderReset(c25);
    }
    config=*cfg;
    mod.seq=mod.in=mod.out=mod.have=0;
    mod.running=1;
    memset(mod.symbols,0,sizeof mod.symbols);
    /* Two 100 ms DMA buffers, plus enough lead for the first real frame.
       Nothing keys the transmitter in this module. */
    if(active_mode==VNX || active_mode==VP25) {
        if(direct_start(cfg)){mod.running=0;return -2;}
    } else if(active_mode==VDMR) {
        for(int i=0;i<2880;i++)emit(-32768);
        for(int i=0;i<3;i++)dmr_packet(1);
        static const uint8_t quiet[]={0xb9,0xe8,0x81,0x52,0x61,0x73,0,0x2a,0x6b};
        for(int i=0;i<3;i++)memcpy(mod.ambe+9*i,quiet,9);
        /* Keep all 3 LC headers and one silence burst for the voice
         * sync. First mic burst starts at 300 ms (two 100 ms DMA buffers
         * plus a full capture set); preserve the interlock lower bound. */
        dmr_packet(0);
    } else if(active_mode==VYSF) {
        for(int k=0;k<1200;k++)symbol((k&1)?-3:3,900);
        ysf_packet(0);
    } else {
        uint8_t h[41],sync[1008+15+660];
        dstar_hdr_make(h,"DIRECT","DIRECT",cfg->dest,cfg->call,"O705");
        int k=0;
        for(int i=0;i<1008;i++)sync[k++]=!(i&1);
        for(int i=14;i>=0;i--)sync[k++]=(FSYNC>>i)&1;
        dstar_hdr_encode(h,sync+k);
        dstar_slow_header(h);
        memset(mod.last,0,sizeof mod.last);
        gp_init();dstar_send(sync,sizeof sync);
    }
    return mod.in;
}
static int finish(void)
{
    /* Available for recorded-media and loopback validation. Live PTT release
       always drops the gate first; no post-release VOX or automatic tail. */
    if(!mod.running || wait_samples()>VO_Q-5200)return -1;
    if(active_mode==VP25 || active_mode==VNX)return direct_finish();
    if(active_mode==VDMR)dmr_packet(2);
    else if(active_mode==VYSF) {
        ysf_packet(2);
        for(int i=0;i<12;i++)symbol(0,900);
    } else {
        uint8_t end[56]={0};
        put_bytes(end,0,56,endp,6);dstar_send(end,56);
    }
    mod.running=0;
    return 0;
}
