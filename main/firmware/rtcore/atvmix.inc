/* Simultaneous analogue TV sound. One signed FM byte per 48 kHz picture
 * frame, with a serial MSB-first AA55+level in its least significant bit.
 * Main loop only. The caller owns the RX mute and IQW token, and resets
 * this decoder on entry, discontinuity, retune and exit. No TX access. */
static struct {
    uint32_t bits;
    unsigned count, lock, warm, fade, pos;
    int lp, dc, last, slope, sum, lo, hi, clipped, inhibit, bias;
    int16_t h[130], pcm[24];
} avm;

static void atvmix_silence(void)
{
    if(avm.fade) {
#ifndef ATV_HOST
        ov_flush();
#endif
        avm.fade=0;
    }
}
static void atvmix_reset(void)
{
    atvmix_silence();
    memset(&avm,0,sizeof avm);
    atv.mix_ready=atv.mix_score=atv.mix_level=0;
}

/* 65-tap Kaiser beta=5.5, 5400 Hz at 48 kHz. Symmetric Q14 unity
 * response, sum of absolutes 27124. Q7 samples fit a signed 32-bit MAC. */
static int atvmix_decimate(void)
{
    static const int16_t tap[32]={
        -2,0,6,12,13,5,-12,-31,-40,-27,10,57,89,80,19,-76,
        -160,-181,-103,61,245,349,288,37,-327,-642,-709,-375,387,1449,2549,3377
    };
    const int16_t *p=avm.h+avm.pos;
    int y=3688*p[32];
    for(int i=0;i<32;i++) y+=tap[i]*(p[i]+p[64-i]);
    y=(y+8192)>>14;
    avm.dc+=(y-avm.dc+16)>>5; /* ~60 Hz DC blocker at 12 kHz */
    y=((y-avm.dc)*(atv.mix==1?480:232))>>7; /* 25 vs 50 kHz deviation */
    return y>30000?30000:y< -30000?-30000:y;
}

/* A complete two-ms block is checked BEFORE it can reach the speaker.
 * Strong FM by itself is not evidence of TV sound. Carrier ripple, mean
 * discriminator bias and broadband jitter also have to be plausible. */
static void atvmix_block(void)
{
    /* Average over ~8 ms, not one 2 ms window: keep bass from
     * masquerading as a carrier offset. */
    avm.bias+=(avm.sum-avm.bias+2)>>2;
    int d=avm.bias<0?-avm.bias:avm.bias;
    int span=avm.hi-avm.lo;
    int slope=avm.slope/96;
    int bias=d/96;
    /* A full-deviation sine touches the top code on ~10% of the
     * samples. Fast modulation is allowed only under a steady carrier. */
    int hiss=slope>=32 && (avm.lo<48 || span>5 || slope>=64);
    if(avm.lo<12 || span>24 || hiss || bias>=40 || avm.clipped>16){
        avm.warm=atv.mix_ready=atv.mix_score=0;
        atvmix_silence();
    }else{
        int score=64+avm.lo-span-slope-bias;
        if(score<1)score=1;
        if(score>255)score=255;
        if(!avm.warm)atv.mix_score=(unsigned)score;
        else atv.mix_score=(atv.mix_score*7u+(unsigned)score+4u)>>3;
        if(avm.warm<8)avm.warm++;
        atv.mix_ready=avm.warm==8;
        if(atv.mix_ready && !avm.inhibit){
            for(unsigned i=0;i<24 && avm.fade<48;i++){
                avm.fade++;
                avm.pcm[i]=(int16_t)(avm.pcm[i]*(int)avm.fade/48);
            }
            int n=atv_pcm(avm.pcm,24);
            atv.played+=n;
            atv.lost+=24-n;
        }
    }
    avm.count=avm.inhibit=avm.hi=avm.slope=avm.sum=avm.clipped=0;
    avm.lo=255;
}
static void atvmix_feed(const uint8_t *b,unsigned n)
{
    if(!atv.mix || atv.mix>4 || atv.sound){atvmix_reset();return;}
    int allow=atv.status==ATV_LOCK && !atv.mix_mute && !atv.probe;
    if(!allow)atvmix_silence();
    int alpha=atv.mix==1?7947:11166; /* 1-exp(-1/(48000*tau)), 75/50 us, Q15 */
    for(unsigned i=0;i<n;i++,b+=16){
        unsigned a=b[atv.color?15:13];
        avm.bits=(avm.bits<<1)|(a&1u);
        if(!avm.lock) {
            if((avm.bits&0xffff00u)==0xaa5500u){
                avm.lock=1;
                avm.count=0;
                avm.lo=255;
            }
            continue;
        }
        /* Restore the midpoint of each signed two-code quantizer bin.
         * Never play the level bits as a 2 kHz tone. */
        int x=(int8_t)(a|1u);
        if(!avm.count && avm.lock==1)avm.last=x;
        int e=x-avm.last;
        avm.slope+=e<0?-e:e;
        avm.last=x;
        avm.sum+=x;
        avm.clipped+=x==127 || x== -127;
        avm.lp+=((x*128-avm.lp)*alpha+16384)>>15;
        avm.h[avm.pos]=avm.h[avm.pos+65]=(int16_t)avm.lp;
        if(++avm.pos==65)avm.pos=0;
        avm.inhibit|=!allow;
        avm.count++;
        if((avm.count&3u)==0)avm.pcm[avm.count/4-1]=(int16_t)atvmix_decimate();
        if(avm.count%24u)continue;
        if((avm.bits&0xffff00u)!=0xaa5500u){atvmix_reset();continue;}
        avm.lock=2;
        int v=(int)(avm.bits&255u);
        atv.mix_level=(unsigned)v;
        if(v<avm.lo)avm.lo=v;
        if(v>avm.hi)avm.hi=v;
        if(avm.count==96)atvmix_block();
    }
}
