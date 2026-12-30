/* TV mono sound on a separately tuned IQW3 stream. At 384 ksps both
 * 25 and 50 kHz deviation are well below the discriminator wrap. */
static struct {
    int i,q,dc,lp,box,prev,prev2,dc_out;
    int sum,sum2,offset,jitter,level,peak,qual,good;
    unsigned n;
} fm;
/* Phase increment in Q14 radians. Work on the smaller octant. */
static int phase14(int x,int y)
{
    int a=x<0?-x:x,b=y<0?-y:y;
    if(!(a|b))return 0;
    /* Normalize before Q14 conversion, even with both lanes clipped. */
    if((a|b)>=131072){a>>=3;b>>=3;}
    int r=((a<b?a:b)*16384)/(a>b?a:b);
    int angle=(r*(12868+((4473*(16384-r))>>14)))>>14;
    if(b>a)angle=25736-angle;
    if(x<0)angle=51472-angle;
    return y<0?-angle:angle;
}
static void fm_feed(const int8_t *b,unsigned n)
{
    int16_t pcm[32];int used=0;
    while(n--){
        int i=*b++,q=*b++;
        /* 3 tap channel smoothing ahead of quadrature detection. */
        int x=i+2*fm.i+fm.prev,y=q+2*fm.q+fm.prev2;
        fm.prev=fm.i;fm.prev2=fm.q;fm.i=i;fm.q=q;
        int d=phase14(x*fm.level+y*fm.qual,y*fm.level-x*fm.qual);
        fm.level=x;fm.qual=y;
        int a=i<0?-i:i,c=q<0?-q:q;
        int v=a>c?a+(3*c>>3):c+(3*a>>3);
        fm.sum+=v;fm.sum2+=v*v;
        fm.offset+=d;
        int err=d-fm.dc;fm.jitter+=err<0?-err:err;fm.dc=d;
        /* De-emphasis at IF rate: 75 us (M), 50 us (others).
           Two moving averages, 32:1 decimation, DC rejection at ~60 Hz. */
        fm.lp+=((d-fm.lp)*(atv.sound==1?559:832))>>14;
        fm.box+=fm.lp;
        if((++fm.n&31)==0){
            int val=(fm.box+fm.dc_out)/64;
            fm.dc_out=fm.box;fm.box=0;
            fm.peak+=(val-fm.peak)>>5;
            int s=(val-fm.peak)*(atv.sound==1?3:2);
            if(atv.status==ATV_LOCK && !atv.probe && used<32)
                pcm[used++]=(int16_t)(s>30000?30000:s< -30000?-30000:s);
        }
        if(fm.n==8192){
            int mean=fm.sum/8192,delta=fm.offset/8192,noise=fm.jitter/8192;
            int var=fm.sum2/8192-mean*mean;
            atv.fields++;
            atv.peak=mean;
            if(delta<0)delta=-delta;
            /* Reject off-centre carriers, deep AM and broadband noise.
               A plain continuous carrier can qualify; this is not a TV ID. */
            if(mean>=7 && mean<126 && var*6<mean*mean && delta<5400 && noise<5000){
                if(fm.good<3)fm.good++;
                atv.quality=1+mean*4+(5000-noise)/16+(5400-delta)/32;
            }else{fm.good=0;atv.quality=0;}
            atv.status=fm.good>=3?ATV_LOCK:ATV_SEARCH;
            fm.n=0;fm.sum=fm.sum2=fm.offset=fm.jitter=0;
        }
    }
    if(used && atv.status==ATV_LOCK){
        int taken=atv_pcm(pcm,used);
        atv.played+=taken;
        atv.lost+=used-taken;
    }
}
