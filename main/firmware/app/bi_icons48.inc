/* One native 28px symbol per tile. Preserve the existing selection, hold
 * tracking and physical hit rectangles. No separate selected assets. */
#include "bi_masks48.inc"
/* Low nibble first. 0..12 index the run table, 13/14 extend that
 * index by four bits, 15 escapes a raw byte (length-1:6, coverage:2).
 * No expanded mask or decoder state persists between icons. */
static inline unsigned key_code48(unsigned i)
{
    return (key_mask48[i>>1]>>((i&1)*4))&15;
}
static void key_symbol48(int x,int y,int id,uint16_t fg48)
{
    if ((unsigned)id>=COUNT(key_ids48) || x<0 || y<0 || x>LCD_W-28 || y>272-28) return;
    unsigned code=2*key_off48[key_ids48[id]],n=0,a=0;
    for(int i=0;i<28;i++){
        uint16_t *p=gfx_fb+(y+i)*LCD_W+x;
        for(int j=0;j<28;j++,p++){
            if(!n){
                unsigned c=key_code48(code++);
                if(c==15){
                    c=key_code48(code)|(key_code48(code+1)<<4);
                    code+=2;
                }else{
                    if(c>=13)c=13+(c-13)*16+key_code48(code++);
                    c=key_runs48[c];
                }
                n=(c>>2)+1;
                a=c&3;
            }
            if(a) *p=a==3?fg48:aa_mix(fg48,*p,a==1?5:11);
            n--;
        }
    }
}
static void icon_tile48(struct uiw *w,int id,int cursor,int current,
                        const char *name,const char *v,const char *v2)
{
    int x=w->x,y=w->y,b=w->w,h=w->h;
    int off=id==14;
    bi_k1(x,y,b,h,0,13,cursor?2:off?-1:current);
    if(current && cursor) gfx_rect(x+(b-28)/2,y+h-4,28,2,ACC);
    uint16_t muted=off?aa_mix(DIM,EDGE,7):DIM;
    uint16_t fg48=off?muted:current||cursor?ACC:aa_mix(FG,DIM,5);
    uint16_t title=off?muted:FG,value=current?ACC:muted;
    int sz=text_width(name,15)>b-12?13:15;
    if (text_width(name,sz)>b-10) sz=11;
    if ((unsigned char)name[0]>=0xe0) sz=13; /* uniform 16 px Han labels */
    if(id==38 && !bi_zh) v="Weather";
    int vs=text_width(v,13)>b-8?11:13;
    int extra=*v2!=0;
    key_symbol48(x+(b-28)/2,y+(h-70)/2,id,fg48);
    bi_string(x+2,b-4,y+(h-70)/2+50,sz,title,1,name);
    if(extra){
        bi_string(x+2,b/2-2,y+(h-70)/2+68,11,value,1,v);
        bi_string(x+b/2,b/2-2,y+(h-70)/2+68,11,muted,1,v2);
    } else if(*v) bi_string(x+2,b-4,y+(h-70)/2+68,vs,value,1,v);
}
