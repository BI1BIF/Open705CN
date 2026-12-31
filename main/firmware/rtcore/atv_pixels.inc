/* Foreground only. Bit-exact with the portable raster including saturation,
 * edge protection, and half-up rounding. All loads stay within the current
 * line or the two expanded restart groups. No changes to the RX wire format. */
#include <arm_neon.h>
static inline void sample360(uint8_t *out,const uint8_t *src,int u,int pitch,int black,int scale)
{
    const uint16x8_t lanes={0,1,2,3,4,5,6,7};
    uint16x8_t off=vmulq_n_u16(lanes,pitch);
    for(int x=0;x<360;x+=8,u+=8*pitch){
        uint16x8_t p=vaddq_u16(vdupq_n_u16(u&255),off);
        uint8x8_t index=vshrn_n_u16(p,8),f=vmovn_u16(p);
        uint8x8x2_t in={{vld1_u8(src+(u>>8)),vld1_u8(src+(u>>8)+8)}};
        uint8x8_t a=vtbl2_u8(in,index),b=vtbl2_u8(in,vadd_u8(index,vdup_n_u8(1)));
        uint16x8_t v=vmlsl_u8(vmlal_u8(vshll_n_u8(a,8),b,f),a,f);
        uint16x8_t d=vqsubq_u16(vdupq_n_u16(black*256),v);
        uint32x4_t lo=vmull_n_u16(vget_low_u16(d),scale),hi=vmull_n_u16(vget_high_u16(d),scale);
        vst1_u8(out+x,vqmovn_u16(vcombine_u16(vrshrn_n_u32(lo,16),vrshrn_n_u32(hi,16))));
    }
}
static inline int16x8_t influence8(uint8x8_t a,uint8x8_t l,uint8x8_t end)
{
    uint8x8_t d=vabd_u8(a,l);
    uint8x8_t f=vmin_u8(vqsub_u8(end,d),vdup_n_u8(24));
    /* (d*f+12)/24 exactly over 0..2604. */
    uint16x8_t m=vmlal_u8(vdupq_n_u16(12),d,f);
    int16x8_t w=vshrq_n_s16(vqdmulhq_s16(vreinterpretq_s16_u16(m),vdupq_n_s16(2731)),1);
    return vbslq_s16(vcltq_u16(vmovl_u8(a),vmovl_u8(l)),vnegq_s16(w),w);
}
static inline void vertical360(uint8_t *dst,const uint8_t *prev,const uint8_t *mid,const uint8_t *next,int mix,int cutoff)
{
    uint8x8_t end=vdup_n_u8(cutoff+24);
    for(int x=1;x<=353;x+=8){
        uint8x8_t l=vld1_u8(mid+x),a=vld1_u8(prev+x),b=vld1_u8(next+x);
        int16x8_t d=vaddq_s16(influence8(a,l,end),influence8(b,l,end));
        uint8x8_t v=vadd_u8(l,vreinterpret_u8_s8(vrshrn_n_s16(vmulq_n_s16(d,3),3)));
        if(mix){
            uint16x8_t ab=vaddl_u8(a,b),ll=vaddl_u8(l,l);
            uint8x8_t q=vrhadd_u8(vld1_u8(mid+x-1),vld1_u8(mid+x+1));
            uint16x8_t ok=vcgtq_u16(vabdq_u16(ll,ab),vdupq_n_u16(108));
            ok=vandq_u16(ok,vcleq_u16(vabdq_u16(vaddl_u8(q,q),ab),vdupq_n_u16(102)));
            uint8x8_t use=vand_u8(vmovn_u16(ok),vcle_u8(vabd_u8(a,b),vdup_n_u8(46)));
            v=vbsl_u8(use,vrshrn_n_u16(vaddq_u16(ab,vaddl_u8(q,l)),2),v);
        }
        vst1_u8(dst+x,v);
    }
}
static inline void horizontal360(uint8_t *dst,const uint8_t *prev,const uint8_t *v,const uint8_t *next,int mix,int cutoff)
{
    uint8x8_t end=vdup_n_u8(cutoff+24);
    for(int x=1;x<=353;x+=8){
        uint8x8_t l=vld1_u8(v+x),a=vld1_u8(v+x-1),b=vld1_u8(v+x+1),u;
        if(mix!=12){
            uint16x8_t ll=vaddl_u8(l,l),ab=vaddl_u8(a,b);
            uint8x8_t d=vqmovn_u16(vabdq_u16(ll,ab));
            uint8x8_t tail=vqsub_u8(vdup_n_u8(30),d);
            uint8x8_t k=vbsl_u8(vclt_u8(d,vdup_n_u8(18)),vrshr_n_u8(d,2),
                vshrn_n_u16(vmull_u8(tail,vdup_n_u8(86)),8));
            u=vbsl_u8(vmovn_u16(vcgtq_u16(ll,ab)),vsub_u8(l,k),vadd_u8(l,k));
        }else u=l;
        if(mix){
            int16x8_t near=vaddq_s16(influence8(a,l,end),influence8(b,l,end));
            int16x8_t far=vaddq_s16(influence8(vld1_u8(v+x-2),l,end),influence8(vld1_u8(v+x+2),l,end));
            uint8x8_t q=vadd_u8(l,vreinterpret_u8_s8(vrshrn_n_s16(vmlaq_n_s16(far,near,2),3)));
            if(mix==12)u=q;
            else{
                /* |q-u|*mix+6 <= 2811, reciprocal exact over that range. */
                uint16x8_t d=vmlal_u8(vdupq_n_u16(6),vabd_u8(q,u),vdup_n_u8(mix));
                uint8x8_t k=vmovn_u16(vreinterpretq_u16_s16(vqdmulhq_s16(vreinterpretq_s16_u16(d),vdupq_n_s16(2731))));
                u=vbsl_u8(vcgt_u8(q,u),vadd_u8(u,k),vsub_u8(u,k));
            }
        }
        uint8x8_t h=vmax_u8(vmax_u8(a,b),vmax_u8(vld1_u8(prev+x),vld1_u8(next+x)));
        uint8x8_t up=vmax_u8(vld1_u8(prev+x-1),vld1_u8(prev+x+1));
        uint8x8_t dn=vmax_u8(vld1_u8(next+x-1),vld1_u8(next+x+1));
        uint8x8_t d=vqsub_u8(u,h);
        uint8x8_t isolated=vand_u8(vcgt_u8(d,vdup_n_u8(28)),
            vcgt_u8(vqsub_u8(u,vmin_u8(up,dn)),vdup_n_u8(22)));
        vst1_u8(dst+x,vbsl_u8(isolated,vadd_u8(vadd_u8(h,vdup_n_u8(12)),vshr_n_u8(d,4)),u));
    }
}
static inline uint8x8_t component8(int bias,int delta,int16x8_t y)
{
    const int32x4_t indices={0,1,2,3};
    int32x4_t a=vmlaq_n_s32(vdupq_n_s32(bias),indices,delta);
    int32x4_t b=vaddq_s32(a,vdupq_n_s32(4*delta));
    return vqmovun_s16(vaddq_s16(y,vcombine_s16(vshrn_n_s32(a,16),vshrn_n_s32(b,16))));
}
static inline void store8(uint16_t *dst,uint8x8_t r,uint8x8_t g,uint8x8_t b)
{
    uint16x8_t rg=vsriq_n_u16(vshll_n_u8(r,8),vshll_n_u8(g,8),5);
    vst1q_u16(dst,vsriq_n_u16(rg,vshll_n_u8(b,8),11));
}
