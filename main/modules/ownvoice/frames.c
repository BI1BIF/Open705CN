/* SPDX-License-Identifier: GPL-3.0-or-later
 * IC-705 simplex group calls. Bit order and error protection use the same
 * parity columns and interleavers as the field-tested 1.10.0 receive path.
 * These two source files are included here, not also compiled separately. */
#include "frames.h"
#include "radio/dmr-radio.c"
#include "radio/dmr-digital.c"

static void putn(uint8_t *bits,unsigned n,uint32_t w)
{
    while(n) {bits[--n]=(uint8_t)(w&1);w>>=1;}
}
static void unpack(uint8_t *bits,const uint8_t *bytes,unsigned n)
{
    for(unsigned i=0;i<n;i++)putn(bits+8*i,8,bytes[i]);
}
static void pair_bits(uint8_t *dst,const uint8_t *bits,unsigned pairs)
{
    for(unsigned i=0;i<pairs;i++)dst[i]=(uint8_t)(2*bits[i*2]+bits[2*i+1]);
}
static unsigned alpha(unsigned w)
{
    return (w<<1)^((w&128)?0x11d:0);
}
static void lc_parity(uint8_t *word,unsigned kind)
{
    /* RS(12,9), roots 2, 4, 8. Generator x^3 + 14 x^2 + 56 x + 64. */
    unsigned a=0,b=0,c=0;
    for(unsigned k=0;k<9;k++) {
        unsigned x=word[k]^a,p2=alpha(x),p4=alpha(p2),p8=alpha(p4);
        unsigned p16=alpha(p8),p32=alpha(p16),p64=alpha(p32);
        a=b^p2^p4^p8;b=c^p8^p16^p32;c=p64;
    }
    unsigned mask=kind==1?0x96:0x99;
    word[9]=(uint8_t)(a^mask);word[10]=(uint8_t)(b^mask);word[11]=(uint8_t)(c^mask);
}
static void make_lc(uint8_t *raw,uint8_t word[12],unsigned cc,unsigned kind)
{
    uint8_t m[196]={0};
    lc_parity(word,kind);
    for(unsigned i=0;i<96;i++){
        unsigned j=i+3;
        m[1+15*(j/11)+j%11]=(word[i>>3]>>(7-(i&7)))&1;
    }
    for(unsigned r=0;r<9;r++){
        uint8_t *p=m+1+15*r;
        putn(p+11,4,hamming(p,1,11,row_cols,0));
    }
    for(unsigned c=0;c<15;c++){
        uint8_t *p=m+1+c;
        unsigned parity=hamming(p,15,9,col_cols,0);
        for(unsigned k=0;k<4;k++)p[(9+k)*15]=(parity>>(3-k))&1;
    }
    for(unsigned i=0;i<196;i++) raw[i<98?i:i+68]=m[(13*i)%196];
    unsigned sc=block_code(cc*16+kind,golay_cols,8,12);
    putn(raw+98,10,sc>>10);putn(raw+156,10,sc);
}
static void short_lc(uint8_t *raw,const uint8_t word[12],unsigned cc,unsigned index)
{
    const uint8_t cols[11]={19,26,31,28,14,21,11,22,25,13,7};
    const uint8_t lcss[6]={0,1,3,3,2,0};
    unsigned emb=block_code(cc*8+lcss[index],qr_cols,7,9);
    putn(raw+108,8,emb>>8);putn(raw+148,8,emb);
    if(index==5) return;
    uint8_t bits[72],m[128]={0};
    unpack(bits,word,9);
    unsigned sum=0,j=0;
    for(unsigned i=0;i<9;i++) sum+=word[i];
    sum%=31;
    for(unsigned r=0;r<7;r++) {
        unsigned n=r<2?11:10;
        for(unsigned c=0;c<n;c++)m[8*c+r]=bits[j++];
        if(r>=2)m[80+r]=(sum>>(6-r))&1;
        unsigned pc=hamming(m+r,8,11,cols,0);
        for(unsigned c=0;c<5;c++) m[8*(11+c)+r]=(pc>>(4-c))&1;
    }
    for(unsigned c=0;c<16;c++)
        for(unsigned r=0;r<7;r++)m[8*c+7]^=m[8*c+r];
    memcpy(raw+116,m+32*(index-1),32);
}
void voice_dmr(uint8_t out[132],const struct voice_config *cfg,unsigned kind,unsigned part,const uint8_t audio[27])
{
    /* ETSI TS 102 361-1, direct-mode time slots (DMO). No repeater grant,
       privacy indication, channel access request or short data. */
    static const uint8_t sync[2][2][6]={
        {{0x5d,0x57,0x7f,0x77,0x57,0xff},{0xf7,0xfd,0xd5,0xdd,0xfd,0x55}},
        {{0x7d,0xff,0xd5,0xf5,0x5d,0x5f},{0xd7,0x55,0x7f,0x5f,0xf7,0xf5}}
    };
    uint8_t bits[264]={0},word[12]={0};
    for(unsigned i=0;i<3;i++){
        word[5-i]=(uint8_t)(cfg->group>>(8*i));
        word[8-i]=(uint8_t)(cfg->id>>(8*i));
    }
    if(kind)make_lc(bits,word,cfg->color,kind);
    else {
        uint8_t vb[216];unpack(vb,audio,27);
        memcpy(bits,vb,108);memcpy(bits+156,vb+108,108);
        if(part)short_lc(bits,word,cfg->color,part);
    }
    if(kind || !part) unpack(bits+108,sync[cfg->slot==2][kind!=0],6);
    pair_bits(out,bits,132);
}

static void channel(uint8_t *out,const uint8_t *bits,unsigned steps)
{
    unsigned g=0,depth=steps/20;
    for(unsigned i=0;i<steps;i++){
        g=((g<<1)+bits[i])&31;
        out[(i%depth)*20+i/depth]=(uint8_t)(2*__builtin_parity(g&25)+__builtin_parity(g&23));
    }
}
static void drive_dch(uint8_t *dst,const uint8_t *text,unsigned n)
{
    uint8_t bits[180]={0};
    unpack(bits,text,n);
    unwhiten(bits,8*n);
    putn(bits+8*n,16,crc16(bits,8*n));
    channel(dst,bits,8*n+20);
}
static void text10(uint8_t *p,const char *s)
{
    if(s)for(int i=0;i<10 && s[i];i++)p[i]=(uint8_t)s[i];
}
void voice_ysf(uint8_t out[480],const struct voice_config *cfg,unsigned fi,unsigned fn,const uint8_t audio[245])
{
    static const uint8_t sync[5]={0xd4,0x71,0xc9,0x63,0x4d};
    uint8_t data[48]={0},coded[100]={0},a[180],b[180],text[40];
    unpack(data,sync,5);
    pair_bits(out,data,20);
    memset(data,0,sizeof data);
    putn(data,2,fi);putn(data+10,3,fn);putn(data+13,3,7);
    putn(data+18,3,2);putn(data+22,2,2);putn(data+25,7,cfg->dgid);
    putn(data+32,16,crc16(data,32));
    for(unsigned i=0;i<4;i++)putn(coded+i*24,24,golay(value(data+12*i,12)));
    channel(out+20,coded,100);
    memset(text,' ',sizeof text);
    if(fi!=1) {
        text10(text,"**********");text10(text+10,cfg->call);
        drive_dch(a,text,20);drive_dch(b,text+20,20);
        for(unsigned i=0;i<5;i++) {
            memcpy(out+120+72*i,a+36*i,36);
            memcpy(out+156+72*i,b+36*i,36);
        }
        return;
    }
    if(fn==0)text10(text,"**********");
    if(fn==1)text10(text,cfg->call);
    drive_dch(a,text,10);
    for(unsigned i=0;i<5;i++) {
        uint8_t v[104]={0},interleaved[104];
        memcpy(out+120+72*i,a+20*i,20);
        const uint8_t *src=audio+49*i;
        for(unsigned k=0;k<27;k++)v[3*k]=v[3*k+1]=v[3*k+2]=src[k];
        memcpy(v+81,src+27,22);
        unwhiten(v,104);
        for(unsigned k=0;k<104;k++)interleaved[k]=v[(k%4)*26+k/4];
        pair_bits(out+140+72*i,interleaved,52);
    }
}
