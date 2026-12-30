/* Host replay. Independent VIS and line periods from the J140 schedule.
 * A source emits complex 12 kHz tones. The production detector, sync
 * tracking, channel accumulation, converter and image writer run unchanged. */
#include "dgx.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <assert.h>
#include <math.h>
#include <stdlib.h>
float dm_sinf(float x){return sinf(x);}
float dm_cosf(float x){return cosf(x);}
float dm_atan2f(float y,float x){return atan2f(y,x);}
static int detected;
void dgx_emit(digi_result_fn fn,void *user,int m,const char *t,float f,float s,int32_t a,int q)
{ (void)fn;(void)user;(void)m;(void)t;(void)f;(void)s;(void)q; detected=a; }
int dgx_fmt(char *o,int cap,const char*fmt,...) {
    va_list ap; va_start(ap,fmt);int rc=vsnprintf(o,cap,fmt,ap);va_end(ap);return rc;
}
static dgx_sstv_t d;
static uint16_t px[1024*800];
static dgx_img_t im={.px=px};
static int iq[512],sn;
static double phase,rem;
static void tone(int hz,int us){
    rem+=us*.012;
    while(rem>=1) {
        phase+=hz*(6.283185307179586/12000);
        if(phase>=6.283185307179586)phase-=6.283185307179586;
        iq[sn++]=(int)(cos(phase)*1048576);
        iq[sn++]=(int)(sin(phase)*1048576);
        if(sn==512){dgx_sstv_feed(&d,iq,256);sn=0;}
        rem-=1.;
    }
}
static void header(int code) {
    tone(1900,300000);tone(1200,10000);tone(1900,300000);tone(1200,30000);
    int p=0;
    for(int i=0;i<7;i++){int v=code>>i&1;tone(v?1100:1300,30000);p^=v;}
    tone(p?1100:1300,30000);tone(1200,30000);
}
static const struct {int vis,w,h,sync,period,pair,scot;} cases[]={
    {8,320,240,9000,150000}, {12,320,240,9000,300000},
    {44,320,256,4862,446446}, {40,320,256,4862,226798}, {36,320,128,4862,446446}, {32,320,128,4862,226798},
    {60,320,256,9000,428220,0,288480}, {56,320,256,9000,277692,0,188128}, {76,320,256,9000,1050300,0,703200},
    {55,320,256,5523,711023},
    {93,320,256,20000,388160,1}, {99,320,256,20000,703040,1}, {95,640,496,20000,508480,1},
    {98,512,400,20000,804416,1}, {96,640,496,20000,754240,1}, {97,640,496,20000,1000000,1},
    {94,800,616,20000,937280,1}, {2,160,120,7000,66900}, {6,160,120,7000,100000}, {10,320,240,7000,100000},
    {113,640,496,5208,409375}, {114,640,496,7813,614065}, {115,640,496,10417,818750}
};
int main(void){
    for(unsigned k=0;k<sizeof cases/sizeof cases[0];k++){
        const typeof(cases[0]) *m=cases+k;
        detected=-1;sn=0;rem=0;
        memset(px,0,sizeof px);im.w=0;im.done=0;im.rows=0;
        assert(!dgx_sstv_init(&d,0,&im,0,0));
        header(m->vis);
        if(m->scot)tone(1200,9000);
        for(int y=0;y<m->h;y+=1+m->pair){
            int off=m->scot?m->scot-9000:0;
            tone(1840,off);
            tone(m->vis==8 && y>=40 && y<=49 ? 1910:1200,m->sync);
            tone(1840,m->period-off-m->sync);
        }
        tone(1600,100000);
        printf("VIS %3d %-11s %u x %u rows=%u done=%d centre=%04x\n",m->vis,im.title,im.w,im.h,im.rows,im.done,px[im.w*(im.h/2)+im.w/2]);fflush(stdout);
        assert(detected==m->vis && im.done && im.w==m->w && im.h==m->h && im.rows==im.h);
        assert(px[im.w*(im.h/2)+im.w/2]);
        if(m->vis==8){
            FILE *fp=fopen("Robot36.rgb565","wb");assert(fp);assert(fwrite(px,2,320*240,fp)==320*240);fclose(fp);
        }
    }
}
