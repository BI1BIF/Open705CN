/* Inverse of the RX-only colour-rail quantizer in atv_luma.v.
   Preserve 12 dB more resolution around the burst than linear I4 Q4. */
static inline int nib(int a){
    static const int8_t lut[16]={0,1,2,3,5,8,13,21,0,-21,-13,-8,-5,-3,-2,-1};
    return lut[a&15];
}
static inline int sat8(int a){return a<0?0:a>255?255:a;}
static unsigned root32(unsigned x){
    unsigned r=0;
    for(unsigned b=1u<<28;b;b>>=2){
        if(x>=r+b){x-=r+b;r=(r>>1)+b;}else r>>=1;
    }return r;
}
static inline uint16_t pal_pixel(int l,int du,int dv){
    int r=sat8(l+((292*dv)>>8)),g=sat8(l-((101*du+149*dv)>>8)),b=sat8(l+((520*du)>>8));
    return (uint16_t)(((r&248)<<8)|((g&252)<<3)|(b>>3));
}
static void pal_decode(int row,int line,int black)
{
    /* 384 kcomplex/s, independent of sound, no IQ holes.
       Measured burst centre ~3.9 complex samples from sync centre. */
    static int16_t bi[288] TV_WORK,bq[288] TV_WORK;
    /* The main CIC and scope FIR do not restart together. Search the
       back porch in 1/4-complex-sample increments. Rank by normalized
       PAL swing, never by amplitude (the first active pixel can be much
       stronger than the burst). Restrict the late edge to avoid video. */
    atv.pal_reject=1;atv.pal_rank=atv.pal_power=0;
    atv.pal_offset=atv.pal_dot=atv.pal_cross=0;
    /* Independent measurements before any PAL decision. rank=0 on
       rejected observations does not establish absence of RF energy. */
    atv.porch=atv.coherence=atv.active_power=atv.clip=0;
    atv.porch_phase=0;atv.pooled=0;
    int score=0,mag=0,best=0,phase=0,drift=0;
    /* In the pilot-referenced FPGA path the colour reference is nearly
       stationary. Accumulate alternate PAL bursts independently, in
       three groups. Require the same real quadrature swing throughout.
       A single CW tone, an unmodulated porch or random Q noise is not a
       pilot. Keep the independent line-phase detector for larger drift. */
    int qual=0,strong=0,slot=0,ref_i=0,ref_q=0;
    for(int m=-3;m<=6;m++){
        int ei=0,eq=0,oi=0,oq=0,si=0,sq=0,ti=0,tq=0,polarity=0,passes=0;
        int cor=0,dot=0,power=0,pi=0,pq=0;
        for(int j=0;j<288;j++){
            int s=(row+j*line+line_phase[j]+250+m*125)/500;
            if(s<2 || s+25>=(int)sizeof chroma){atv.rgb=0;return;}
            int i=nib(chroma[s]),q=nib(chroma[s]>>4);
            if(j&1){oi+=i;oq+=q;}else{ei+=i;eq+=q;}
            if(j==95 || j==191 || j==287){
                int cr=ei*oq-eq*oi,dp=ei*oi+eq*oq;
                int pol=cr>0?1:-1;
                if(j==95)polarity=pol;
                if(pol==polarity && pol*cr*2>3*(dp<0?-dp:dp) && pol*cr>144)passes++;
                si+=ei;sq+=eq;ti+=oi;tq+=oq;
                ei=eq=oi=oq=0;
            }
            if(!m){
                int c=chroma[s+11];
                int ci=nib(c),cq=nib(c>>4);
                atv.active_power+=ci*ci+cq*cq;
                if(ci==21 || ci==-21 || cq==21 || cq==-21)atv.clip++;
            }
            power+=i*i+q*q;
            cor+=(j&1?1:-1)*(pi*q-pq*i);
            dot+=(j&1?1:-1)*(pi*i+pq*q);
            pi=i;pq=q;
        }
        if((unsigned)power>atv.porch)atv.porch=power;
        if(power<180)continue;
        /* Residual carrier rotates the burst on successive lines.
           Detect the alternating complex vector, keeping the sign
           guard against noise, static picture carriers and V reversal. */
        if(passes==3){
            int cr=si*tq-sq*ti,dp=si*ti+sq*tq;
            int ap=cr*polarity;
            /* 2 * ap / 144 estimates coherent power. Scale after
               division to avoid overflow even for saturated I/Q. */
            int z=ap>0?(ap/9)*128/power:0;
            if(z>qual && ap*2>5*(dp<0?-dp:dp)){
                qual=z;slot=m;strong=cr;
                ref_i=si+ti-polarity*(sq-tq);
                ref_q=sq+tq+polarity*(si-ti);
            }
        }
        if(m>5)continue;
        int x=cor/8,y=dot/8;
        int rank=root32(x*x+y*y)*8192/power;
        if((unsigned)rank>atv.coherence){atv.coherence=rank;atv.porch_phase=m;}
        if((cor<0?-cor:cor)*4<power)continue;
        if(rank>best){score=cor;mag=power;best=rank;phase=m;drift=dot;}
    }
#ifdef ATV_TRACE

    fprintf(stderr,"score %d mag %d row %d black %d phase %d rank %d\n",score,mag,row,black,phase,best);
#endif
    atv.pal_rank=best;atv.pal_power=mag;
    atv.rgb=mag>=180 && best>=(mag<460?680:560);
    int pooled=!atv.rgb && qual>=144;
    atv.pooled=qual;
    if(pooled){
        score=strong>0?288:-288;phase=slot;drift=0;
        mag=(strong>0?strong:-strong)/72;
        if(mag<128)return;
        atv.rgb=1;
    }
    if(!atv.rgb)return;
    int sense=score>0?1:-1;
    /* Complex phase step across one line. Roll neighbours back to
       this line before averaging. Q8 products fit signed 32 bits. */
    int step=root32((score/8)*(score/8)+(drift/8)*(drift/8));
    int cs=sense*score*32/step,sn=-sense*drift*32/step;
    /* The line-rate detector aliases a residual offset of n*7812.5 Hz
       to a plausible burst angle with the wrong V polarity. A coherent
       image phase ramp can veto such a lock, never establish one. */
    int dot=0,cross=0;
    for(int j=0;j<288;j++){
        int s=(row+j*line+line_phase[j]+250+phase*125)/500;
        bi[j]=nib(chroma[s]);bq[j]=nib(chroma[s]>>4);
        int pi=0,pq=0;
        for(int x=4;x<20;x++){
            int i=nib(chroma[s+x]),q=nib(chroma[s+x]>>4);
            cross+=pi*q-pq*i;dot+=pi*i+pq*q;pi=i;pq=q;
        }
    }
    int delta=768*sn/(512+cs);
    atv.pal_dot=dot;atv.pal_cross=cross;
    atv.pal_offset=delta*9714/1000;  /* Q8 rad/line to Hz, folded */
    atv.pal_reject=2;
    /* Low dot can be a fast rotation even with high coherent energy.
       Suppress a false PAL lock far off frequency. A blank, uncoloured
       picture has neither dot nor cross and must not disturb valid sync. */
    if(dot < -512 || ((cross>512 || cross< -512) &&
        (cross>dot/4 || -cross>dot/4))){atv.rgb=0;return;}
    if(dot>1024){
        int miss=cross*128/dot-delta/80;
        if(miss>4 || miss< -4){atv.rgb=0;return;}
    }
    atv.pal_reject=0;
    if(pooled){
        atv.pal_power=mag;
        atv.pal_rank=qual;
    }
    /* AGC on burst RMS. The upper sideband and the picture
       carrier see different analogue gain at the IF. */
    int gain=black>8?32768/root32(mag*256/288):0;
    int pu[40],pv[40],py[40],y=0;
    for(int j=0;y<272;j++){
        if(!(y&31))ATV_PROGRESS();
        /* PAL changes V sign on each source line. Decode skipped
           source lines too, using only their chroma for the delay line. */
        int show=j==y*288/272,pol=(j&1)?-sense:sense;
        int a=0,b=0;
        if(!pooled)for(int d=0,co=256,si=0;d<=3;d++){
            for(int k=-1;k<=1;k+=2){
                int n=j+k*d;
                if(n<0 || n>=288 || (!d && k>0))continue;
                int t=(n&1)?-sense:sense;
                int v=bi[n]-t*bq[n],w=bq[n]+t*bi[n];
                a+=v*co+w*si*k;b+=w*co-v*si*k;
            }
            int nc=(co*cs-si*sn)>>8;
            si=(si*cs+co*sn)>>8;co=nc;
        }
        a/=256;b/=256;
        if(pooled){a=ref_i;b=ref_q;}
        int norm=root32(a*a+b*b);
        a=norm>6?a*gain/norm:0;b=norm>6?b*gain/norm:0;
        uint8_t *out=atv.image[y];
        int u=(row+j*line+line_phase[j])*256/500+380+phase*64;
        /* Correct within-line phase from the centre of the burst,
           with 24.576 IQ samples per horizontal scan. */
        int da=a*delta/12583,db=b*delta/12583;
        a-=4*db;b+=4*da;
        for(int x=0;x<40;x++,u+=128){
            unsigned p=chroma[u>>8],q=chroma[(u>>8)+1];
            int f=u&255;
            int i=nib(p)*(256-f)+nib(q)*f;
            int k=nib(p>>4)*(256-f)+nib(q>>4)*f;
            int du=-(i*a+k*b)>>14,dv=-pol*(k*a-i*b)>>14;
            int an=a-b*delta/12583;
            b+=a*delta/12583;a=an;
            int l=sat8((black-tv.a[(row+j*line+line_phase[j])/125+2*x])*335/black);
            /* PAL one-line chroma averaging suppresses residual phase
               error. Bypass the delay line at a luminance edge. */
            int cu=du,cv=dv;
            if(show && y && l-py[x]<38 && l-py[x]>-38){
                du=(du+pu[x])/2;dv=(dv+pv[x])/2;
            }
            /* In low-C/N fields the 4-bit samples can jump by a code
               even on a solid bar. Extend only a matching colour run.
               Keep a hard hue/luma boundary to a single PAL pair. */
            if(show && y && l-py[x]<28 && l-py[x]>-28 &&
               cu-pu[x]<86 && pu[x]-cu<86 && cv-pv[x]<86 && pv[x]-cv<86){
                du=(cu+3*pu[x])/4;
                dv=(cv+3*pv[x])/4;
                cu=du;cv=dv;
            }
            pu[x]=cu;pv[x]=cv;if(!show)continue;py[x]=l;
            out[x*2]=sat8(128+du);
            out[x*2+1]=sat8(128+dv);
        }
        if(show)y++;
    }
    memcpy(atv.image[0],atv.image[1],sizeof atv.image[0]);
}
