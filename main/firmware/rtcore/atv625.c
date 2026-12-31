/* RX-only: 7.168 Msps 625/525 Y burst + continuous FM audio. */
#include "atv.h"
#ifndef ATV_HOST
#include "rt.h"
#include "tx.h"
#include "apath.h"
extern int ov_apath(void);
extern void ov_flush(void);
static int atv_pcm(const int16_t *s,int n){return atv.mix?apath_tv_play(s,n):apath_rx_play(s,n,12000);}
#endif
#include "atvfm.inc"
#include "atvmix.inc"
#define FIELD 30720

struct atv_view atv;
static struct {
    uint8_t a[FIELD];
    int pos;
    unsigned raw_len,misses,seen,due,lastgain,waiting;
    int8_t agc_run;
    uint8_t downstep;
} tv __attribute__((section(".tvbuf"),aligned(32)));
#ifdef ATV_HOST
#define ATV_PROGRESS() ((void)0)
#else
#include "api.h"
static void video_service(void){
    wdt_feed();iqw_poll();api_sample();
}
#define ATV_PROGRESS() video_service()
#endif
#ifdef ATV_HOST
#define TV_WORK
#else
#define TV_WORK __attribute__((section(".tvscratch"),aligned(32)))
#endif
static int line_phase[288] TV_WORK;
/* 19 slots (228 Y bytes) encode eight 112-sample groups. Retain
 * the vertical trigger and the active picture, skip 66 blanking groups. */
#define GROUPS 151
#define TRACK (1274*24)
#define STORED (228*GROUPS)
#define CUT (76*228)
static uint8_t front_y[STORED] TV_WORK;
static uint8_t next_lo[CUT] TV_WORK;
static uint8_t next_hi[STORED-CUT] __attribute__((section(".tvbuf"),aligned(32)));
static uint8_t chroma[1278*6] __attribute__((section(".tvbuf"),aligned(32)));
static inline uint8_t *incoming(unsigned g){
    return g<76?next_lo+228*g:next_hi+228*(g-76);
}
static inline int value8(int x){
#if defined(__ARM_FEATURE_DSP)
    int v;__asm__("usat %0,#8,%1":"=r"(v):"r"(x));return v;
#else
    return x<0?0:x>255?255:x;
#endif
}
/* Four restart segments of 236, 236, 236 and 188 samples.
   The first 2-bit slot is a pad; the literal is the first sample. */
/* Prefix deltas for four ADPCM decisions. Only sum the packed deltas
   when all intermediate values stay in range. A clipped group takes
   the exact scalar path so even a clipped sample affects its successor. */
struct quartet { uint32_t packed; uint8_t lo,hi,state,pad; };
static struct quartet codebook[4][256] TV_WORK;
static int quartet_ready;
static __attribute__((optimize("O3"))) void expand896(const uint8_t *src,uint8_t *dst)
{
    static const int8_t delta[16]={-8,-2,2,8,-12,-3,3,12,-20,-5,5,20,-28,-7,7,28};
    static const uint8_t step[16]={4,0,0,4,8,0,0,8,12,4,4,12,12,8,8,12};
    if(!quartet_ready){
        for(int i=0;i<4;i++)for(unsigned b=0;b<256;b++){
            int st=i*4,d=0,lo=0,hi=255;
            unsigned packed=0;
            for(int k=0;k<4;k++){
                unsigned code=st|((b>>(k*2))&3);
                d+=delta[code];st=step[code];
                if(-d>lo)lo=-d;
                if(255-d<hi)hi=255-d;
                packed+=(unsigned)d<<(8*k);
            }
            codebook[i][b]=(struct quartet){packed,lo,hi,st,0};
        }
        quartet_ready=1;
    }
    for(int part=0;part<4;part++){
        unsigned left=part==3?47:59,s=4;
        int y=*src++;*dst++=y;
        unsigned b=*src++>>2;
#define SAMPLE() do{ unsigned q=s|(b&3); s=step[q]; y=value8(y+delta[q]); *dst++=(uint8_t)y; b>>=2; }while(0)
        SAMPLE();SAMPLE();SAMPLE();
        while(--left){
            b=*src++;
            const struct quartet *e=&codebook[s>>2][b];
            if(y>=e->lo && y<=e->hi){
                uint32_t lanes=e->packed+(unsigned)y*0x01010101u;
                __builtin_memcpy(__builtin_assume_aligned(dst,4),&lanes,4);
                dst+=4;y=lanes>>24;s=e->state;
            }else{SAMPLE();SAMPLE();SAMPLE();SAMPLE();}
        }
#undef SAMPLE
    }
}
static int display_start,display_step,display_unit,display_black;

#include "atvpal.inc"
static void unlock(void)
{
    atv.rf_consistent=atv.rf_valid=0;
    atv.pal_reject=atv.pal_rank=atv.pal_power=0;
    atv.pal_offset=atv.pal_dot=atv.pal_cross=0;
    atv.porch=atv.coherence=atv.active_power=atv.clip=0;
    atv.porch_phase=0;atv.pooled=0;
    if(atv.mix)atvmix_reset();
    tv.agc_run=0;
    atv.rgb=0;tv.raw_len=tv.waiting=tv.misses=0;tv.pos=0;
    memset(&fm,0,sizeof fm);atv.quality=0;
    atv.status=ATV_SEARCH;
}
/* Every source line shares its time base between Y and chroma. Estimate
 * both crossings of a sync pulse; IQ holes, noise and picture transitions
 * must not steer the clock for all following rows. Units are fractional
 * samples (125 for 625, 375 for 525). */
static int sync_error(int centre,int unit,int threshold,int minstep)
{
    int begin=centre/unit;
    for(int a=begin-9;a<=begin;a++){
        int lo=tv.a[a],hi=tv.a[a+1],up=hi-lo;
        if(lo>threshold || hi<=threshold || up<minstep)continue;
        if(tv.a[a+3]<=threshold || tv.a[a+4]<=threshold)continue;
        for(int b=a+5;b<=a+10;b++){
            int top=tv.a[b],end=tv.a[b+1],down=top-end;
            if(top<=threshold || end>threshold || down<minstep)continue;
            int left=a*unit+((threshold-lo)*unit+up/2)/up;
            int right=b*unit+((top-threshold)*unit+down/2)/down;
            if(right-left<5*unit || right-left>10*unit)continue;
            return (left+right)/2-centre;
        }
    }
    return 16*unit;
}
static void timebase(int row,int line,int unit,int black,int tip)
{
    /* Robust knots at 16-line intervals. A missed pulse has zero weight.
       Interpolate rather than jumping at a knot or reusing a stale field. */
    int blocks=atv.ntsc?15:18,knots[18],last=-1;
    int step=(tip-black)/6;
    if(step<4)step=4;
    int base=row-unit*12518/1000;
    for(int n=0;n<blocks;n++){
        int a[16],used=0;
        for(int k=0;k<16;k++){
            int e=sync_error(base+(n*16+k)*line,unit,(tip+black)/2,step);
            if(e>5*unit || e< -5*unit)continue;
            int i=used++;
            while(i && a[i-1]>e){a[i]=a[i-1];i--;}
            a[i]=e;
        }
        if(used<5)continue;
        int trim=used/5,sum=0;
        for(int i=trim;i<used-trim;i++)sum+=a[i];
        knots[n]=sum/(used-2*trim);
        for(int i=last+1;i<n;i++)
            knots[i]=last<0?knots[n]:knots[last]+(knots[n]-knots[last])*(i-last)/(n-last);
        last=n;
    }
    for(int i=last+1;i<blocks;i++)knots[i]=last<0?0:knots[last];
    for(int j=0;j<blocks*16;j++){
        int n=(j+8)/16,k=(j+8)%16;
        int l=knots[n?n-1:0],r=knots[n<blocks?n:blocks-1];
        line_phase[j]=l+(r-l)*k/16;
    }
}
/* The sync tip doubles per gain step. One field (often a search
   transient) cannot justify another reset. After clipping, leave more
   headroom before stepping back up. No pending votes across a gap. */
static void video_level(unsigned tip)
{
    int n=tv.agc_run;
    if(tip<(tv.downstep?36u:44u))n=n<0?1:n<6?n+1:6;
    else if(tip>100u)n=n>0?-1:n>-6?n-1:-6;
    else n=0;
    tv.agc_run=(int8_t)n;
}
static unsigned video_gain(unsigned g)
{
    if(tv.agc_run>=3 && g<15)return g+1;
    if(tv.agc_run<=-3 && g)return g-1;
    return g;
}
static int noise_floor;
static void finish_detail(void)
{
    atv.fields++;
    int unit=atv.ntsc?375:125,line=atv.ntsc?36608:12288;
    /* 525 sources include both 59.94 Hz video and exact 60 Hz
       monochrome modulators. Select the sharper folded sync profile. */
    int length=atv.ntsc?25625:TRACK;
    if(atv.ntsc){
        int best=-1;
        for(int n=0;n<2;n++){
            int period=n?36571:36608,bin[32]={0},cnt[32]={0};
            for(int i=0,phase=0;i<length;i+=3){
                int k=(phase*(n?14680u:14665u))>>24;
                bin[k]+=tv.a[i];cnt[k]++;
                phase+=1125;if(phase>=period)phase-=period;
            }
            for(int k=0;k<32;k++){
                int v=bin[k]*16/cnt[k];
                if(v>best){best=v;line=period;}
            }
        }
    }
    int sum=0,ph=0,total=0,profile[128]={0},count[128]={0};
    unsigned reciprocal=atv.ntsc?(line==36571?58722u:58662u):174763u;
    for(int i=0;i<length;i++){
        int k=((unsigned)ph*reciprocal)>>24;
        if(i<192 || i>=1776){profile[k]+=tv.a[i];count[k]++;}
        if(i<164)sum+=tv.a[i];
        ph+=unit;if(ph>=line)ph-=line;
    }
    int peak=0,h=0,base=0;
    for(int i=0;i<128;i++){profile[i]/=count[i];total+=profile[i];}
    for(int i=0;i<128;i++){
        int v=0,b=0;
        for(int j=0;j<7;j++){v+=profile[(i+j)&127];b+=profile[(i+j+12)&127];}
        if(v>peak){peak=v;h=i;base=b;}
    }
    int tip=peak/7,black=base/7;
    atv.peak=tip;
    if(atv.auto_gain)video_level(tip);
    int valid=black>=5 && tip>=8 && tip-black>=tip/10+1 && 128*peak>7*total+800 &&
              sum>164*(black+(tip-black)/4) && sum>164*(total/128+2);
#ifdef ATV_TRACE
    fprintf(stderr,"sync %d %d %d %d %d %d\n",valid,tip,black,h,sum/164,total/128);
#endif
    if(!valid){
        if(atv.mix)atvmix_silence();
        if(!atv.vision && ++tv.misses>=2){atv.ntsc^=1;tv.misses=0;}
        atv.status=ATV_SEARCH;atv.rgb=0;return;
    }
    tv.misses=0;
    int phase=(2*h+7)*line/256%line;
    if(phase>line/2)phase-=line;
    int row=phase+(atv.ntsc?19:22)*line+unit*12518/1000;
    timebase(row,line,unit,black,tip);
    /* Estimate noise on the flat portion of the sync pulse. Do not
       mistake moving picture detail for a change in noise power. */
    int jitter=0;
    for(int j=0;j<224;j++){
        int t=(row+j*line+line_phase[j]-unit*12518/1000+unit/2)/unit;
        int diff=tv.a[t+1]-tv.a[t-1];
        jitter+=diff<0?-diff:diff;
    }
    noise_floor=jitter*670/(224*black);
#ifdef ATV_TRACE
    fprintf(stderr,"floor %d\n",noise_floor);
#endif
    display_start=row;display_step=line;display_black=black;display_unit=unit;
    memcpy(front_y,next_lo,CUT);
    memcpy(front_y+CUT,next_hi,STORED-CUT);
    atv.rgb=0;
    if(atv.color && !atv.ntsc){
        pal_decode(row,line,black);
        /* In both directions keep chroma averaging off large transitions.
           Never feed this result into the next picture or into luminance. */
        if(atv.rgb)for(int i=270;i>=0;i--)for(int x=0;x<80;x++){
            int v=atv.image[i][x],d=atv.image[i+1][x]-v;
            if((unsigned)(d+48)<=96u)v+=(d*13+8)>>4;
            atv.image[i][x]=(uint8_t)v;
        }
    }
    atv.status=ATV_LOCK;
    atv.pictures++;
}
static __attribute__((optimize("O2"))) void packet(const uint8_t *b)
{
    unsigned tag=b[12];
    unsigned extra=atv.color && ((tv.pos%19)%2 || tv.pos%19==18);
    if(tag==254){
        extra=0;
        if(tv.pos){if(atv.mix)atvmix_reset();atv.status=ATV_SEARCH;atv.rgb=0;tv.raw_len=0;}
        tv.pos=0;tv.waiting=0;
    }
    else if(!tv.pos || tag==255 || (!extra && tag!=(unsigned)(tv.pos&127))){
        if(tv.pos || (atv.status==ATV_LOCK && ++tv.waiting>1440u)){
            tv.pos=0;atv.status=ATV_SEARCH;atv.rgb=0;tv.raw_len=0;
            if(atv.mix)atvmix_reset();
        }
        return;
    }
    unsigned n=tv.pos,g=n/19,lane=n%19;
    uint8_t *p=incoming(g);
    memcpy(p+lane*12,b,12);
    unsigned line=g==0?0:g*8+66;
    if(atv.color){
        uint8_t *iq=chroma+line*6+lane*5/2;
        if(extra)*iq++=tag==0x88?254:tag==0x89?255:tag;
        iq[0]=b[13];iq[1]=b[14];
    }
    tv.pos++;
    if(lane!=18)return;
    uint8_t t[896] __attribute__((aligned(4)));
    expand896(p,t);
    for(int j=0;j<192;j++){
        int i=(j*14+1)/3;
        tv.a[line*24+j]=(t[i]+t[i+1]+t[i+2]+t[i+3]+2)/4;
    }
    tv.raw_len=(line+8)*24;
    if(g==GROUPS-1){tv.pos=0;finish_detail();}
}
/* No cross-field filtering. A small lookup table reduces the influence
   of a neighbour smoothly to zero at a discontinuity. */
static int8_t influence[511] TV_WORK;
static int8_t correction[1021] TV_WORK;
static int weights(void)
{
    int n=noise_floor;
    int cutoff=n<16?n*2+16:n*4-16;
    if(cutoff<36)cutoff=36;
    if(cutoff>108)cutoff=108;
    /* Small-signal noise suppression only. No contour boost. */
    for(int d=0;d<=510;d++){
        int k=d<18?-(d+2)/4:d<30?(d-30)/3:0;
        correction[510+d]=k;correction[510-d]=-k;
    }
    for(int d=0;d<256;d++){
        int w=d<cutoff?d:d<cutoff+24?(d*(cutoff+24-d)+12)/24:0;
        influence[255+d]=w;influence[255-d]=-w;
    }
    return cutoff;
}
#ifdef __ARM_NEON
#include "atv_pixels.inc"
#endif
/* 40 U/V pairs per row. Interpolate the three colour contributions
   with a running slope, avoiding a full matrix multiply at each pixel. */
static __attribute__((optimize("O2"))) void tint(uint16_t *out,const uint8_t *y,const uint8_t *uv)
{
    int x=0,f=0,u=uv[0]-128,v=uv[1]-128;
    for(int j=0;j<40;j++){
        if(j!=39)uv+=2;
        int a=uv[0]-128,b=uv[1]-128;
        int dr=292*(b-v),dg=-101*(a-u)-149*(b-v),db=520*(a-u);
        int r=292*256*v+f*dr+32768;
        int g=(-101*u-149*v)*256+f*dg+32768;
        int bl=520*256*u+f*db+32768;
        dr*=28;dg*=28;db*=28;
#ifdef __ARM_NEON
        /* 28/256 pitch gives at least nine pixels per full segment. */
        if(x<=355){
            int16x8_t lum=vreinterpretq_s16_u16(vmovl_u8(vld1_u8(y+x)));
            store8(out+x,component8(r,dr,lum),component8(g,dg,lum),component8(bl,db,lum));
            x+=8;f+=8*28;r+=8*dr;g+=8*dg;bl+=8*db;
        }
#endif
        for(;f<256 && x<363;f+=28,x++,r+=dr,g+=dg,bl+=db){
            int l=y[x];
            int red=value8(l+(r>>16)),green=value8(l+(g>>16)),blue=value8(l+(bl>>16));
            out[x]=(uint16_t)(((red&248)<<8)|((green&252)<<3)|(blue>>3));
        }
        u=a;v=b;f-=256;
    }
}
__attribute__((optimize("O2"))) void atv_detail_draw(uint16_t *fb)
{
    static uint8_t raw[1792] TV_WORK __attribute__((aligned(4)));int loaded=-2;
    uint8_t rows[3][363],vertical[367],luma[363];
    int scale=(335*256)/(display_black?display_black:1);
    int mix=noise_floor<=16?0:noise_floor>=28?12:noise_floor-16;
    const int8_t *w=influence+255;
    int cutoff=weights();
    (void)cutoff;
    for(int line=0;line<=272;line++){
        uint8_t *next=rows[(line+2)%3];
        if(!(line&15))ATV_PROGRESS();
        if(line<272){
            int j=line*(atv.ntsc?240:288)/272;
            int pos=display_start+j*display_step+line_phase[j];
            int start=(int)(((int64_t)pos*14*256)/(3*display_unit));
            start-=66*112*256;
            int first=(start>>8)/896;
            int x0=start-first*896*256+(atv.ntsc?360:576);
            int pitch=atv.ntsc?266:263;
            if(first!=loaded){
                if(first==loaded+1)memcpy(raw,raw+896,896);
                else if((unsigned)first<GROUPS)expand896(front_y+228*first,raw);
                else memset(raw,display_black,896);
                if((unsigned)(first+1)<GROUPS)expand896(front_y+228*(first+1),raw+896);
                else memset(raw+896,display_black,896);
                loaded=first;
            }
            int done=0;
#ifdef __ARM_NEON
            sample360(next,raw,x0,pitch,display_black,scale);
            done=360;
#endif
            for(int x=done,u=x0+pitch*done;x<363;x++,u+=pitch){
                int i=u>>8;
                int b=(display_black-raw[i])*256+(raw[i]-raw[i+1])*(u&255);
                next[x]=b<0?0:value8((b*scale+32768)>>16);
            }
        }
        if(!line)continue;
        int y=line-1;
        const uint8_t *mid=rows[(line+1)%3],*prev=y?rows[line%3]:mid;
        if(line==272)next=rows[(line+1)%3];
        uint8_t *v=vertical+2;
        int vn=1,hn=1;
#ifdef __ARM_NEON
        vertical360(v,prev,mid,next,mix,cutoff);
        vn=361;
#endif
        for(int x=0;x<363;x=x?x+1:vn){
            int l=mid[x],a=prev[x],b=next[x],diff=w[a-l]+w[b-l];
            v[x]=l+((diff*3+4)>>3);
            if(mix && (unsigned)(a-b+46)<=92u && (unsigned)(2*l-a-b+108)>216u){
                int q=x==0||x==362?l:(mid[x-1]+mid[x+1]+1)>>1;
                if((unsigned)(2*q-a-b+102)<=204u)v[x]=(a+b+q+l+2)>>2;
            }
        }
#ifdef __ARM_NEON
        hn=361;
#endif
        v[-2]=v[-1]=v[0];v[364]=v[363]=v[362];
#ifdef __ARM_NEON
        if(hn==361)horizontal360(luma,prev,v,next,mix,cutoff);
#endif
        for(int x=0;x<363;x=x?x+1:hn){
            int l=v[x],u=l;
            if(mix<12)u+=correction[510+2*l-v[x-1]-v[x+1]];
            if(mix){
                int near=w[v[x-1]-l]+w[v[x+1]-l];
                int far=w[v[x-2]-l]+w[v[x+2]-l];
                int q=l+((2*near+far+4)>>3);
                if(mix==12)u=q;
                else {int d=(q-u)*mix;u+=(d+(d<0?-6:6))/12;}
            }
            /* Limit a single bright reversal. Preserve bright lines,
               including diagonal strokes that cross the current row. */
            if(x && x<362 && u-v[x-1]>28 && u-v[x+1]>28 && u-prev[x]>28 && u-next[x]>28){
                int up=prev[x-1]>prev[x+1]?prev[x-1]:prev[x+1];
                int down=next[x-1]>next[x+1]?next[x-1]:next[x+1];
                if(u-up>22 || u-down>22){
                    int h=prev[x]>next[x]?prev[x]:next[x];
                    if(h<v[x-1])h=v[x-1];
                    if(h<v[x+1])h=v[x+1];
                    u=h+12+((u-h)>>4);
                }
            }
            luma[x]=u;
        }
        uint16_t *out=fb+480*y;
        if(atv.rgb)tint(out,luma,atv.image[y]);
        else {
            int x=0;
#ifdef __ARM_NEON
            for(;x<360;x+=8){
                uint8x8_t l=vld1_u8(luma+x);
                store8(out+x,l,l,l);
            }
#endif
            for(;x<363;x++){
            unsigned l=luma[x];
            out[x]=(uint16_t)(((l&248)<<8)|((l&252)<<3)|(l>>3));
            }
        }
    }
    ATV_PROGRESS();
}

#ifndef ATV_HOST
void atv_raster_progress(void){wdt_feed();}
extern int rx_bench_fresh(void),tx_enabled(void);
extern int iqw_tv_open(unsigned gain,unsigned mix,int trim);
extern int iqw_tv_audio(unsigned mix,int trim);
extern unsigned atv_token(void),atv_discontinuity(void);
static unsigned token, last_spec, last_error, following, follow_start, rfpos;
extern int rx_atv_stream_ok(void);
int atv_live_target(uint32_t hz)
{
    return following && atv.hz==hz && token && token==atv_token() &&
           !atv.sound && !tx_enabled() && !tx_rx_busy();
}
int atv_companion(unsigned mix,int trim)
{
    if(!token || token!=atv_token() || !atv.mix || tx_enabled() || tx_rx_busy() ||
       atv.status!=ATV_LOCK || iqw_tv_audio(mix,trim)!=O705_OK)return 0;
    atv.mix=mix;atv.mix_trim=trim;
    atvmix_reset();
    return 1;
}
int atv_follow(unsigned hz)
{
    if(!token || token!=atv_token() || atv.sound || !o705_sub_plan(hz) ||
       !o705_sub_plan(atv.hz) || tx_enabled() || tx_rx_busy() ||
       !rx_running() || rx_dial_mode()==O705_MODE_WFM ||
       (atv.status!=ATV_SEARCH && atv.status!=ATV_LOCK))return 0;
    unsigned delta=hz>atv.hz?hz-atv.hz:atv.hz-hz;
    if(!following)follow_start=ms_now();
    if(atv.mix)atvmix_reset();
    following=1;
    atv.hz=hz;
    /* Preserve the line clock for a nudge. Never mix unrelated stations. */
    atv.rf_valid=atv.rf_consistent=0;
    rfpos=0;
    if(delta>20000u){
        tv.downstep=0;
        unlock();
        last_spec=ms_now()-90;
        memset(atv.spectrum,0,sizeof atv.spectrum);
    }
    return 1;
}
unsigned atv_raw(const uint8_t **samples)
{
    /* One partial field is already useful for tuning. Sync and history
       still need a complete new field, with no preceding station mixed in. */
    if(!token || atv.sound || atv.status!=ATV_SEARCH ||
       ms_now()-tv.seen>130u)return 0;
    *samples=tv.a;
    return tv.raw_len;
}
static void drop(void)
{
    atv.rf_valid=0;
    if(atv.mix)atvmix_reset();
    if((atv.sound || atv.mix) && !atv.probe && token){ov_flush();apath_rx_mute(0);}
    if(token && token==atv_token()) (void)iqw_close();
    token=following=0;
}
void atv_request(int on,unsigned hz,unsigned gain)
{
    drop();
    memset(&fm,0,sizeof fm);memset(&tv,0,sizeof tv);
    memset(&atv,0,sizeof atv);
    if(!on)return;
    atv.hz=hz;
    atv.auto_gain=gain>15;
    atv.gain=atv.auto_gain?1:gain;
    atv.status=o705_sub_plan(hz)?ATV_WAIT:ATV_RANGE;
    tv.due=ms_now()+150;
}
/* 128-bin Hann spectrum from the same IQ samples. Plot centre 109 bins. */
static void spectrum(const int8_t *b,unsigned rate)
{
    static const int8_t sine[128]={0,6,12,19,25,31,37,43,49,54,60,65,71,76,81,85,90,94,98,102,106,109,112,115,117,120,122,123,125,126,126,127,127,127,126,126,125,123,122,120,117,115,112,109,106,102,98,94,90,85,81,76,71,65,60,54,49,43,37,31,25,19,12,6,0,-6,-12,-19,-25,-31,-37,-43,-49,-54,-60,-65,-71,-76,-81,-85,-90,-94,-98,-102,-106,-109,-112,-115,-117,-120,-122,-123,-125,-126,-126,-127,-127,-127,-126,-126,-125,-123,-122,-120,-117,-115,-112,-109,-106,-102,-98,-94,-90,-85,-81,-76,-71,-65,-60,-54,-49,-43,-37,-31,-25,-19,-12,-6};
    unsigned strongest=0,average=0;int top=0;
    for(int x=0;x<109;x++){
        int re=0,im=0;
        for(unsigned j=0;j<128;j++){
            int bin=rate==48000?(x*128+54)/108-64:x-54;
            unsigned k=(j*bin)&127;
            int c=sine[(k+32)&127],s=sine[k],i=b[2*j],q=b[2*j+1];
            int w=127-sine[(j+32)&127];
            re+=((c*i+s*q)*w)>>8;
            im+=((c*q-s*i)*w)>>8;
        }
        unsigned a=((re<0?-re:re)+(im<0?-im:im))>>7, h=0;
        average+=a;
        if(a>strongest){strongest=a;top=rate==48000?(x*128+54)/108-64:x-54;}
        while(a>=8){a>>=1;h+=5;}
        h+=a;
        atv.spectrum[x]=(uint8_t)(h>56?56:h);
    }
    int peak=top*(int)rate/128;
    unsigned seen=ms_now();
    int valid=strongest>3 && strongest*109>average*5;
    /* Aim only at a stationary picture carrier, not a spectrum spike.
       Require three fresh, distinct windows with the same dominant bin. */
    if(rate==48000 && atv.status==ATV_LOCK && valid && strongest*109>average*9){
        if(!atv.rf_valid || peak!=atv.rf_peak_hz || seen-atv.rf_seen>300u)
            atv.rf_consistent=1;
        else if(atv.rf_consistent<3)atv.rf_consistent++;
    }else atv.rf_consistent=0;
    atv.rf_seen=seen;atv.rf_peak_hz=peak;
    atv.rf_valid=valid;atv.rf_frames++;
}
void atv_poll(void)
{
    static int8_t rf[256];
    static uint32_t buf[128*4] __attribute__((section(".tvbuf"),aligned(32)));
    unsigned t=ms_now();
    if(!atv.status || atv.status>=ATV_BUSY)return;
    int safe=rx_running() && !tx_enabled() && !tx_rx_busy() && rx_dial_mode()!=O705_MODE_WFM;
    int ok=safe && rx_tuned_hz()==atv.hz && (rx_bench_fresh() ||
             (token && !atv.sound && token==atv_token() && rx_atv_stream_ok()));
    if(!ok) {
        /* Bridge command dispatch / short LO changes, never a dead link.
           Do not consume samples until the dial and live RX agree. */
        if(safe && atv_live_target(atv.hz) && t-follow_start<100u)return;
        if(token){drop();unlock();atv.status=ATV_WAIT;tv.due=t+200;}
        if((int32_t)(t-tv.due)>1200)atv.status=ATV_BUSY;
        return;
    }
    /* Each acknowledged, healthy target ends the dispatch gap. Meter
       cadence may be slower than the dial. Do not reset on input alone. */
    following=0;
    if(!token) {
        if((int32_t)(t-tv.due)<0)return;
        if(((atv.sound || atv.mix) && !atv.probe && !ov_apath()) || iqw_is_open() || (atv.sound?iqw_open(3,atv.gain,0):iqw_tv_open(atv.gain|(atv.color?16u:0u),atv.mix,atv.mix_trim))!=O705_OK) {
            if((int32_t)(t-tv.due)>600)atv.status=ATV_BUSY;
            return;
        }
        rfpos=0;atv.rf_valid=0;
        token=atv_token();
        if((atv.sound || atv.mix) && !atv.probe){ov_flush();apath_rx_mute(1);}
        last_error=atv_discontinuity();tv.seen=tv.lastgain=t;
        atv.status=ATV_SEARCH;
    }
    if(!token || token!=atv_token() || t-tv.seen>(atv.sound?300u:850u)) {
        drop(); atv.status=ATV_NO_DATA; return;
    }
    for(int loops=0;loops<5;loops++) {
        unsigned n=iqw_read(buf,128);
        unsigned epoch=atv_discontinuity();
        if(epoch!=last_error){if(atv.sound && !atv.probe)ov_flush();rfpos=atv.rf_valid=0;unlock();last_error=epoch;}
        if(!n)break;
        tv.seen=t;
        const int8_t *p=(const int8_t *)buf;
        if(atv.sound && n>=16 && t-last_spec>=90){
            if(atv.sound)spectrum(p,384000);

            last_spec=t;
        }
        unsigned before=atv.fields;
        if(atv.mix)atvmix_feed((const uint8_t*)buf,n);
        if(atv.sound){
            unsigned locked=atv.status==ATV_LOCK;
            fm_feed(p,n*8);
            if(locked && atv.status!=ATV_LOCK && !atv.probe)ov_flush();
        }else {
            for(unsigned k=0;k<n;k++){
                uint32_t *w=buf+4*k;
                packet((const uint8_t*)w);
                if(atv.color)continue;
                rf[rfpos++]=(int8_t)(w[3]>>16);
                rf[rfpos++]=(int8_t)(w[3]>>24);
                if(rfpos==256){
                    if(t-last_spec>=90){spectrum(rf,48000);last_spec=t;ATV_PROGRESS();}
                    rfpos=0;
                }
            }
        }
        if(atv.fields!=before && atv.auto_gain && t-tv.lastgain>=240) {
            unsigned g=atv.gain;
            if(atv.sound){
                if(atv.peak<28u && g<15)g++;
                if(atv.peak>108u && g)g--;
            }else g=video_gain(g);
            if(g!=atv.gain && iqw_gain(g)==O705_OK){/* Reset sync history without blanking noise between gain steps.
                 * Never retain a raster across a gap, mode change or retune. */
                unsigned rn=tv.raw_len;
                tv.downstep=g<atv.gain;
                atv.gain=g;unlock();tv.raw_len=rn;}
            tv.lastgain=t;
        }
        if(!atv.sound && atv.fields!=before)break; /* yield after each full sync search */
        if(ms_now()-t>=3)break;
    }
}
#endif
