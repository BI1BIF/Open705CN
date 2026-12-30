/* SPDX-License-Identifier: GPL-3.0-or-later
 * The tap is complex 12 kHz, with the same sign convention as APRS.
 * D-STAR uses its native timing loop. C4FM first recovers instantaneous
 * frequency and then interpolates at four phases for the 1.10.0 slicers. */
#define OWNER_VOICE_DV 5
#include "../../firmware/dg/dstar.c"
#include <math.h>
uint16_t ax25_crc(const uint8_t *data, int n)
{
    unsigned c=65535;
    while(n-->0) {
        c^=*data++;
        for(int i=0;i<8;i++)c=(c&1)?(c>>1)^0x8408u:c>>1;
    }
    return (uint16_t)~c;
}
static struct dstar_rx ds;
static float hist[32],pi0,pq0,dc0;
static unsigned hp;
static unsigned age;
static int header_ok;
static void dstar_event(void *v,int k,const uint8_t *p,int n)
{
    (void)v;
    if(k==DSTAR_EV_HEADER && n==41) {
        struct dstar_hdr h;
        dstar_hdr_parse(p,&h);
        header_ok=h.crc_ok && !(h.flag[0]&0x80);
        info.active=header_ok;age=0;
        memset(info.call,0,sizeof info.call);
        if(header_ok) {memcpy(info.call,h.my,8);dmr_audio_reset();}
    } else if (k==DSTAR_EV_END) {
        info.active=0;header_ok=0;
    } else if (k==OWNER_VOICE_DV && n==9 && header_ok) {
        age=0;voice9(p);
    }
}
static void modem_reset(void)
{
    memset(&nx,0,sizeof nx);
    memset(hist,0,sizeof hist);
    pi0=1.f;pq0=dc0=0;hp=age=header_ok=0;
    dstar_rx_init(&ds,dstar_event,0);
}
/* Sinc at four fractional positions. Cutoff 5 kHz, passband covers voice 4FSK. */
static const float fir[16][4] __attribute__((aligned(16)))={
    {-0.000865402f,0.000123398f,0.000288378f,0.000098054f},
    {0.000000000f,-0.003519247f,-0.003986700f,-0.002572528f},
    {0.009825447f,0.014806850f,0.012424792f,0.006161270f},
    {-0.034459979f,-0.033493052f,-0.020133743f,-0.003104310f},
    {0.073357728f,0.050135534f,0.014068047f,-0.017835871f},
    {-0.117653728f,-0.044247681f,0.025636028f,0.067567921f},
    {0.153106013f,-0.031279940f,-0.137435316f,-0.159889013f},
    {0.833379842f,0.773333882f,0.609138515f,0.383714733f},
    {0.153106013f,0.383714733f,0.609138515f,0.773333882f},
    {-0.117653728f,-0.159889013f,-0.137435316f,-0.031279940f},
    {0.073357728f,0.067567921f,0.025636028f,-0.044247681f},
    {-0.034459979f,-0.017835871f,0.014068047f,0.050135534f},
    {0.009825447f,-0.003104310f,-0.020133743f,-0.033493052f},
    {0.000000000f,0.006161270f,0.012424792f,0.014806850f},
    {-0.000865402f,-0.002572528f,-0.003986700f,-0.003519247f},
    {0.000000000f,0.000098054f,0.000288378f,0.000123398f},
};
/* C4FM matched pulse, 4800 baud, alpha 0.2. */
static const float matched[32][4] __attribute__((aligned(16)))={
    {0.003165085f,0.002048728f,0.000697138f,-0.000676141f},
    {0.002209223f,0.003389787f,0.003940769f,0.003842429f},
    {-0.005264069f,-0.003511538f,-0.001483926f,0.000513521f},
    {-0.004461076f,-0.006122153f,-0.006766320f,-0.006428461f},
    {0.008215169f,0.004865648f,0.001348525f,-0.001883386f},
    {0.010915997f,0.012520800f,0.012442311f,0.010887932f},
    {-0.009244119f,-0.003004834f,0.002815310f,0.007599556f},
    {-0.023052484f,-0.022701477f,-0.019857666f,-0.015123726f},
    {0.003039312f,-0.006976350f,-0.015038513f,-0.020497345f},
    {0.040065145f,0.033841133f,0.024721174f,0.014012493f},
    {0.018588170f,0.031495800f,0.039421484f,0.042164864f},
    {-0.058349928f,-0.039051221f,-0.018355542f,0.001485395f},
    {-0.073645700f,-0.083195179f,-0.082641727f,-0.073649678f},
    {0.072569072f,0.021412272f,-0.020943291f,-0.052878319f},
    {0.305780544f,0.250016396f,0.190144280f,0.129829511f},
    {0.420808786f,0.412632959f,0.389555994f,0.353140584f},
    {0.305780544f,0.353140584f,0.389555994f,0.412632959f},
    {0.072569072f,0.129829511f,0.190144280f,0.250016396f},
    {-0.073645700f,-0.052878319f,-0.020943291f,0.021412272f},
    {-0.058349928f,-0.073649678f,-0.082641727f,-0.083195179f},
    {0.018588170f,0.001485395f,-0.018355542f,-0.039051221f},
    {0.040065145f,0.042164864f,0.039421484f,0.031495800f},
    {0.003039312f,0.014012493f,0.024721174f,0.033841133f},
    {-0.023052484f,-0.020497345f,-0.015038513f,-0.006976350f},
    {-0.009244119f,-0.015123726f,-0.019857666f,-0.022701477f},
    {0.010915997f,0.007599556f,0.002815310f,-0.003004834f},
    {0.008215169f,0.010887932f,0.012442311f,0.012520800f},
    {-0.004461076f,-0.001883386f,0.001348525f,0.004865648f},
    {-0.005264069f,-0.006428461f,-0.006766320f,-0.006122153f},
    {0.002209223f,0.000513521f,-0.001483926f,-0.003511538f},
    {0.003165085f,0.003842429f,0.003940769f,0.003389787f},
    {-0.001869472f,-0.000676141f,0.000697138f,0.002048728f},
};
/* Four output phases in parallel on A9. Walk taps in their original
 * order in every lane. Do not use a horizontal sum or a fused MAC. */
#if defined(__ARM_NEON)
#include <arm_neon.h>
#endif
static inline void interp4(int16_t *b,const float (*t)[4],unsigned len)
{
    unsigned base=hp+32u-len;
#if defined(__ARM_NEON)
    float32x4_t sum=vdupq_n_f32(0);
    for (unsigned k=0;k<len;k++)
        sum=vmlaq_n_f32(sum,vld1q_f32(t[k]),hist[(base+k)&31u]);
    vst1_s16(b,vmovn_s32(vcvtq_s32_f32(sum)));
#else
    for (unsigned phase=0;phase<4;phase++) {
        float sum=0;
        for (unsigned k=0;k<len;k++) sum+=hist[(base+k)&31u]*t[k][phase];
        b[phase]=(int16_t)sum;
    }
#endif
}
static void iq_feed(const int32_t *iq,int count)
{
    if(count<=0) return;
    if(active_mode==VDS) {
        unsigned before=ds.hdr_bad;
        age+=(unsigned)count;
        dstar_rx_iq(&ds,iq,count);
        info.failed+=ds.hdr_bad-before;
        if(!ds.st || age>4800) info.active=header_ok=0;
        return;
    }
    while(count>0) {
        int n=count>72 ? 72 : count;
        int16_t b[4*72];
        unsigned frames=info.frames;
        for(int j=0;j<n;j++,iq+=2) {
            float i=iq[0]*(1.f/2147483648.f),q=iq[1]*(1.f/2147483648.f);
            float x=atan2f(q*pi0-i*pq0,i*pi0+q*pq0)*(12000.f/6.283185307f);
            pi0=i;pq0=q;
            dc0+=.001f*(x-dc0);
            hist[hp++&31u]=x-dc0;
            if(active_mode==VDMR) interp4(b+4*j,matched,32);
            else interp4(b+4*j,fir,16);
        }
        receive(b,4*n);
        if(info.frames!=frames)age=0;
        else if(age<12000)age+=n;
        if(age>=9600 && (active_mode==VYSF || active_mode==VP25)) {
            info.active=0;digital_call.active=0;
        }
        count-=n;
    }
}
