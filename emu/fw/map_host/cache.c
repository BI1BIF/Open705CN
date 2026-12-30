/* Host-only adapter; compile the actual map renderer and raw deflate decoder. */
#include <stdint.h>
#include <stdio.h>
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#define APP_H
#define APP_UI_H
#define O705_APP_AREA_BYTES 0x000B4000u
static uint32_t scratch[O705_APP_AREA_BYTES/4];
#define O705_APP_AREA ((uintptr_t)scratch)
#define LCD_W 480
#define LCD_H 272
#define RGB565(r,g,b) ((uint16_t)((((r)&0xf8)<<8)|(((g)&0xfc)<<3)|((b)>>3)))
static uint16_t gfx_fb[LCD_W*LCD_H],reference[LCD_W*LCD_H];
static int changed,removed,short_read,damaged,show_pak;
static uint32_t ticks;
static FILE *map,*pak;
static unsigned reads,bytes;
static FILE *file(const char *p)
{
    if (removed) return 0;
    if (!strcmp(p,"/IC-705/MAPS/BJVEC.MAP")) return map;
    if (show_pak && !strcmp(p,"/OPEN705/MAPS/MAP.PAK")) return pak;
    return 0;
}
static int api_file_size(const char *p)
{
    FILE *f=file(p);if(changed){changed=0;return -4;}
    if (!f) return -1;
    assert(!fseek(f,0,SEEK_END));return ftell(f);
}
static int api_file_read(const char *p,uint32_t off,void *dst,uint32_t size)
{
    FILE *f=file(p);
    if (!f) return -1;
    assert(!fseek(f,off,SEEK_SET));reads++;bytes+=size;
    int n=fread(dst,1,size,f);
    if (damaged && size==32 && !off) ((uint32_t*)dst)[6]=9;
    return n-(short_read?1:0);
}
static uint32_t ms_now(void) { return ticks; }
static void m_radio_sample(void){}
static void gfx_rect(int x,int y,int w,int h,uint16_t c)
{
    for(int j=0;j<h;j++)for(int i=0;i<w;i++)gfx_fb[(y+j)*480+x+i]=c;
}
#define log_printf(...) ((void)0)
#include "../../../main/firmware/app/map.c"
static void draw(int z,uint32_t x,uint32_t y,int dx,int dy,const char*state)
{
    unsigned r=reads,b=bytes,d=map_decodes,h=map_strip_hits;
    map_draw(0,0,480,272,z,x+(uint32_t)dx*(1u<<(24-z)),y+(uint32_t)dy*(1u<<(24-z)));
    if(state) printf("%s z%d  reads=%u bytes=%u decodes=%u hits=%u coverage=%d\n",
                state,z,reads-r,bytes-b,map_decodes-d,map_strip_hits-h,map_coverage);
}
int main(int argc,char **argv)
{
    uint32_t x,y;
    assert(argc>=2 && (map=fopen(argv[1],"rb")));
    assert(!map_open() && legacy.count);
    int z=map_705_centre(&x,&y);
    assert(z>0);
    draw(z,x,y,0,0,"cold");
    assert(map_coverage==1 && map_decodes>0 && !map_errors);
    memcpy(reference,gfx_fb,sizeof gfx_fb);
    unsigned a=reads;
    draw(z,x,y,0,0,"repeat");
    assert(a==reads && !memcmp(reference,gfx_fb,sizeof gfx_fb));
    draw(z,x,y,12,0,"pan+12");
    a=reads;
    draw(z,x,y,0,0,"return");
    assert(reads==a && !memcmp(reference,gfx_fb,sizeof gfx_fb));
    for (int i=0;i<120;i++) {
        int sx=i?((i*97)%937)-469:0, sy=i?((i*83)%821)-411:0;
        draw(z,x,y,sx,sy,0);
        memcpy(reference,gfx_fb,sizeof gfx_fb);
        assert(!map_open());
        draw(z,x,y,sx,sy,0);
        assert(!memcmp(reference,gfx_fb,sizeof gfx_fb) && !map_errors);
    }
    puts("120 hot vs cold viewport comparisons: identical");
    changed=1;assert(map_refresh());
    draw(z,x,y,0,0,"same-size replacement");
    assert(map_coverage==1);
    removed=1;assert(map_refresh() && !map_pk.ok);
    removed=0;ticks+=1500;assert(map_refresh() && map_pk.ok);
    short_read=1;draw(z,x,y,0,0,"short-read");
    assert(map_coverage<0);
    short_read=0;damaged=1;assert(map_open()<0 && !map_pk.ok);
    damaged=0;assert(!map_open());
    if (argc>2) {
        assert((pak=fopen(argv[2],"rb")));
        show_pak=1;changed=1;assert(map_refresh() && !legacy.count && map_pk.ok);
        z=map_705_centre(&x,&y);assert(z>0);
        draw(z,x,y,0,0,"PAK takes priority");assert(map_coverage==1);
        a=reads;draw(z,x,y,0,0,"PAK repeat");assert(a==reads);
        show_pak=0;changed=1;assert(map_refresh() && legacy.count && map_pk.ok);
        fclose(pak);
    }
    fclose(map);
    puts("PASS");
}
