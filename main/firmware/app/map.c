/* open705 product firmware - offline map tiles from the SD card (docs/APRS.md 5). GPL-3. Map data (C) OpenStreetMap contributors (ODbL):
 * the pack is made from OSM DATA by tools/maps/mkmap.py (no tile server is used), the attribution is drawn on the map.
 *
 * Pack \OPEN705\MAPS\MAP.PAK (one file, little endian):
 *   0   "O7MAP1\0\0"   8 bytes
 *   8   u32 ntiles     12 u32 index offset     16 u8 zmin, u8 zmax, u16 tile size (256)     20 u32 flags (0)     24 8 bytes reserved
 *   32  16 x u16       the palette (RGB565)
 *   index: ntiles x { u32 (z << 24) | x, u32 y, u32 offset, u32 length }, sorted by (z, x, y)
 *   tile:  raw deflate (RFC 1951) of 256 x 256 4-bit pixels, two a byte (the high nibble = the left pixel), rows top down = 32768 bytes
 * Web Mercator tiles (the slippy-map numbering, z / x / y). Decoded tiles stay in a cache in the application scratch RAM
 * (O705_APP_AREA: 20 x 32 KiB + the compressed buffer), least recently used out; a tile not in the pack is remembered as missing.
 * Without a pack (or outside it) the map is a plain background with the tile grid: the markers work the same. */
#include "app.h"
#include "ui.h"
#include "map.h"

int32_t inflate_dec(uint8_t *dst, uint32_t osz, const uint8_t *src, uint32_t csz, uint32_t *used);   /* main/installer/inflate.c */
#define PACK "/OPEN705/MAPS/MAP.PAK"
#define TB 32768u                           /* a decoded tile */
#define NC 20
#define ZBUF (O705_APP_AREA + NC * TB)      /* the compressed tile being read (64 KiB) */
#define ZMAX_BYTES 65536u
_Static_assert(NC * TB + ZMAX_BYTES <= O705_APP_AREA_BYTES, "the tile cache fits the application scratch");

struct map_pack map_pk;
static struct { uint32_t zx, y, use; int8_t st; } C[NC];   /* st: 0 free, 1 decoded, -1 missing */
static uint32_t use_n;
uint32_t map_reads, map_decodes, map_misses, map_errors;   /* (tests) */
#define PC_DEPTH 10
static struct { uint32_t zx, y, off, len; } pc[1u << PC_DEPTH];
static uint32_t pc_m[1u << PC_DEPTH];                       /* the entry number + 1 each node holds (0 = not read yet) */
static int map_sz;                                          /* the pack's size when it was opened (v89) */
uint32_t map_pc_hits;                                        /* (tests) */

static uint32_t rd32(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
/* IC-705 v1.10.0 single-file maps. Offsets on disk are absolute, little-endian.
 * Cache complete 32-row RGB565 strips over the PAK tile area. Reuse the PAK
 * input buffer. Never allocate a tile on stack or reserve a second frame. */
enum { TILE=256, TILE_BYTES=131072, LEVELS=8, VECTOR_STRIP=32, VECTOR_MAX_POINTS=64 };
struct level { uint32_t zoom,x,y,width,height,offset; };
/* IC-705 v1.10.0 G45, map-vector.inc (SHA256 42a6d40d9a7d8ddbc35fcb5ab2a5ced9558e88587919d46353f8ed2b50bb5e93).
 * The framebuffer adapter below uses the existing PAK scratch area. */
struct vector_strip {
    uint16_t *pixels;
    int x, y, first, end, rows, pitch;
};

static const uint16_t vector_colors[] = {
    0x2947, 0x21a8, 0x2a0b, 0x314a, /* land, vegetation, water, buildings */
    0x3a4a, 0x530d, 0x638f, 0x8492, /* paths through primary roads */
    0x538f, 0x7370, 0x9c51, 0xbdf7, /* waterway, rail, boundary, text */
};

static unsigned vector_directory(const struct level *l, unsigned limit, unsigned *data)
{
    if (l->offset>limit || limit-l->offset<4 || l->offset%4 ||
        l->width>(limit-l->offset-4)/32/l->height) return 0;
    *data=l->offset+32*l->width*l->height+4;
    return 1;
}

static void vector_pixel(const struct vector_strip *strip,int x,int y,uint16_t color)
{
    x+=strip->x;
    y+=strip->y;
    if (x>=strip->first && x<strip->end && y>=0 && y<strip->rows)
        strip->pixels[y*strip->pitch+x]=color;
}

/* RGB565 channels have 5 spare bits between them for coverage. */
static inline __attribute__((always_inline)) unsigned vector_lanes(unsigned c)
{
    return (c | (c << 16)) & 0x07e0f81fu;
}

static inline __attribute__((always_inline)) void vector_cover(uint16_t *dst, unsigned fg, unsigned alpha)
{
    unsigned bg = vector_lanes(*dst);
    unsigned mix = ((bg * 32u + (fg - bg) * alpha + 0x02008010u) >> 5) & 0x07e0f81fu;
    *dst = (uint16_t)(mix | (mix >> 16));
}

static void vector_line(const struct vector_strip *strip,const uint8_t *p,unsigned style)
{
    int dx=(int)p[2]-p[0], dy=(int)p[3]-p[1];
    int vertical = (dx<0?-dx:dx) < (dy<0?-dy:dy);
    int a=p[vertical], end=p[2+vertical];
    int b=p[!vertical], last=p[2+!vertical];
    if(a>end) {
        int t=a; a=end; end=t;
        t=b; b=last; last=t;
    }
    /* Clip the major axis once. Minor neighbours may straddle a cropped strip. */
    int start=vertical ? -strip->y : strip->first-strip->x;
    int stop=vertical ? strip->rows-strip->y : strip->end-strip->x;
    int lo=vertical ? strip->first-strip->x : -strip->y;
    int hi=vertical ? strip->end-strip->x : strip->rows-strip->y;
    int wide=style==7;
    if(end<start || a>=stop || (b<last?last:b)+wide+1<lo || (b<last?b:last)-1>=hi) return;
    int step=vertical?strip->pitch:1, stride=vertical?1:strip->pitch;
    int run=end-a, rise=last-b;
    int slope=rise ? (rise*65536)/run : 0;
    int origin=b*65536;
    if(a<start) { origin+=slope*(start-a); a=start; }
    if(end>=stop) end=stop-1;
    int base=strip->y*strip->pitch+strip->x+a*step;
    uint16_t *pixels=strip->pixels;
    unsigned color=vector_colors[style];
    if(!rise) {
        if(b>=lo && b<hi)
            for(int i=a,pos=base+b*stride;i<=end;++i,pos+=step) pixels[pos]=color;
        if(wide && b+1>=lo && b+1<hi)
            for(int i=a,pos=base+(b+1)*stride;i<=end;++i,pos+=step) pixels[pos]=color;
        return;
    }
    unsigned fg=vector_lanes(color);
    /* A 45-degree segment hits integer centres only. Give the two outside
       neighbours a small shoulder instead of producing a disconnected stair. */
    if(rise==run || rise==-run) {
        int sign=rise<0?-1:1;
        for(int m=origin>>16;a<=end;++a,base+=step,m+=sign) {
            int pos=base+m*stride;
            if(m>lo && m<=hi) vector_cover(&pixels[pos-stride],fg,4);
            if(m>=lo && m<hi) pixels[pos]=color;
            if(wide && m+1>=lo && m+1<hi) pixels[pos+stride]=color;
            if(m+1+wide>=lo && m+1+wide<hi) vector_cover(&pixels[pos+(1+wide)*stride],fg,4);
        }
        return;
    }
    for(;a<=end;++a,base+=step,origin+=slope) {
        unsigned sample=(unsigned)(origin+1024)>>11;
        int m=sample>>5;
        unsigned edge=sample&31;
        int pos=base+m*stride;
        if(m>=lo && m<hi) vector_cover(&pixels[pos],fg,32-edge);
        if(wide && m+1>=lo && m+1<hi) pixels[pos+stride]=color;
        if(edge && m+1+wide>=lo && m+1+wide<hi)
            vector_cover(&pixels[pos+(1+wide)*stride],fg,edge);
    }
}


static int polygon_x(const uint8_t *point) { return point[0]|(point[1]<<8); }

static void vector_fill(const struct vector_strip *strip,const uint8_t *points,unsigned n,unsigned style,int min_y,int max_y)
{
    uint16_t crossings[VECTOR_MAX_POINTS];
    int begin=strip->y+min_y, end=strip->y+max_y;
    if (begin<0) begin=0;
    if (end>strip->rows) end=strip->rows;
    for (int row=begin;row<end;++row) {
        int y=row-strip->y;
        unsigned count=0;
        for (unsigned i=0,j=n-1;i<n;j=i++) {
            int y0=points[3*j+2], y1=points[3*i+2];
            if ((y<y0)==(y<y1)) continue;
            int x0=polygon_x(points+3*j), x1=polygon_x(points+3*i);
            uint16_t at=x0+(y-y0)*(x1-x0)/(y1-y0);
            unsigned k=count++;
            while (k && crossings[k-1]>at) { crossings[k]=crossings[k-1]; --k; }
            crossings[k]=at;
        }
        uint16_t *pixels=strip->pixels+row*strip->pitch;
        for (unsigned i=1;i<count;i+=2) {
            int x0=strip->x+crossings[i-1], x1=strip->x+crossings[i];
            if (x0<strip->first) x0=strip->first;
            if (x1>strip->end) x1=strip->end;
            for (int x=x0;x<x1;++x) pixels[x]=vector_colors[style];
        }
    }
}

static const uint16_t map_ink[16]={0,0x1083,0x2105,0x3187,0x4209,0x528b,
    0x630d,0x738f,0x8490,0x9512,0xa594,0xb616,0xc698,0xd71a,0xe79c,0xffde};

static unsigned vector_commands(const struct vector_strip *strip,const uint8_t *p,unsigned size)
{
    const uint8_t *end=p+size;
    /* Conservative clip including the two outside AA samples of a primary road. */
    int x0=strip->first-strip->x-2, x1=strip->end-strip->x+1;
    while (p<end) {
        unsigned op=*p++;
        if (op<11) {
            if (op<4 || end-p<4 || p[1]>=VECTOR_STRIP || p[3]>=VECTOR_STRIP) return 0;
            if (!((p[0]<x0 && p[2]<x0) || (p[0]>x1 && p[2]>x1)))
                vector_line(strip,p,op);
            p+=4;
        } else if (op==0x42) {
            /* G33. High nibble first, 0 = transparent, 1 = outline.
             * Shade and halo were computed before slicing on the PC. */
            if(end-p<4)return 0;
            int x=p[0], y=p[1], w=p[2], h=p[3], stride=(w+1)>>1;
            p+=4;
            if(!w || !h || x+w>256 || y+h>32 || end-p<stride*h)return 0;
#ifdef APRS_POPUP_NAMES
            /* Use only the location caption when it is available at 84px. */
            if(view_width==84 && popup_named){p+=stride*h;continue;}
#endif
            int xx=strip->x+x, yy=strip->y+y;
            int left=strip->first-xx, right=strip->end-xx;
            int top=-yy, bottom=strip->rows-yy;
            if(left<0)left=0;
            if(right>w)right=w;
            if(top<0)top=0;
            if(bottom>h)bottom=h;
            if(left<right)for(int row=top;row<bottom;row++){
                const uint8_t *q=p+row*stride;
                uint16_t *d=strip->pixels+(row+yy)*strip->pitch+(xx+left);
                int col=left;
                if(col&1){
                    unsigned a=q[col>>1]&15;
                    if(a)*d=map_ink[a];
                    d++;col++;
                }
                for(;col+1<right;col+=2,d+=2){
                    unsigned pair=q[col>>1];
                    if(pair>>4)d[0]=map_ink[pair>>4];
                    if(pair&15)d[1]=map_ink[pair&15];
                }
                if(col<right && q[col>>1]>>4)*d=map_ink[q[col>>1]>>4];
            }
            p+=stride*h;
        } else if (op==0x40) {
            if (end-p<4) return 0;
            unsigned x=p[0], y=p[1], w=p[2], h=p[3];
            p+=4;
            unsigned stride=(w+7)/8;
            if (!w || !h || x+w>TILE || y+h>VECTOR_STRIP || (unsigned)(end-p)<stride*h) return 0;
            for (unsigned row=0;row<h;++row)
                for (unsigned col=0;col<w;++col)
                    if (p[row*stride+col/8]&(0x80u>>(col%8)))
                        vector_pixel(strip,x+col,y+row,vector_colors[11]);
            p+=stride*h;
        } else if (op>=0x80 && op<=0x83) {
            if (p==end) return 0;
            unsigned n=*p++;
            if (n<3 || n>VECTOR_MAX_POINTS || (unsigned)(end-p)<3*n) return 0;
            int xmin=TILE,xmax=0,ymin=VECTOR_STRIP,ymax=0;
            for (unsigned i=0;i<n;++i) {
                int x=polygon_x(p+3*i), y=p[3*i+2];
                if (x>TILE || y>VECTOR_STRIP) return 0;
                if (x<xmin) xmin=x;
                if (x>xmax) xmax=x;
                if (y<ymin) ymin=y;
                if (y>ymax) ymax=y;
            }
            if (strip->x+xmax>strip->first && strip->x+xmin<strip->end)
                vector_fill(strip,p,n,op-0x80,ymin,ymax);
            p+=3*n;
        } else return 0;
    }
    return 1;
}

static struct {
    const char *file;
    uint32_t format, bytes, count, end[LEVELS];
    struct level level[LEVELS];
} legacy;

static int read705(uint32_t off,void *data,uint32_t bytes)
{
    if (off>legacy.bytes || bytes>legacy.bytes-off) return 0;
    if (!bytes) return 1;
    map_reads++;
    return api_file_read(legacy.file,off,data,bytes)==(int)bytes;
}
/* M705 zoom-18 world coordinates use 26 bits, the Open705 map uses 32.
 * Look up only a received position, never a pan or a zoom. MPN1 stores
 * two monochrome planes; MPN2 stores antialiased nibble pairs. */
static uint32_t names_offset, caption_u, caption_v;
static uint8_t caption[720], caption_kind;
int map_caption(int x,int y,uint32_t u,uint32_t v)
{
    if (!legacy.count || !names_offset || (unsigned)x>LCD_W-80 || (unsigned)y>LCD_H-18) return 0;
    if (!caption_kind || caption_u!=u || caption_v!=v) {
        uint32_t h[7];
        uint16_t id;
        if (!read705(names_offset,h,sizeof h) ||
            (h[0]!=0x314e504du && h[0]!=0x324e504du) ||
            h[1]<9 || h[1]>12 || !h[4] || h[4]>1024 || !h[5] || h[5]>1024 ||
            !h[6] || h[6]>65535) return 0;
        unsigned cx=(u>>(6+h[1]))-h[2], cy=(v>>(6+h[1]))-h[3];
        unsigned table=names_offset+sizeof h, data=table+2*h[4]*h[5];
        unsigned kind=h[0]==0x324e504du?2:1, bytes=kind==2?720:280;
        if (cx>=h[4] || cy>=h[5] || data>legacy.bytes ||
            h[6]>(legacy.bytes-data)/bytes ||
            !read705(table+2*(cy*h[4]+cx),&id,2) || !id || id>h[6]) return 0;
        caption_kind=0;
        if (!read705(data+(id-1)*bytes,caption,bytes)) return 0;
        caption_u=u; caption_v=v; caption_kind=kind;
    }
    for (int i=0;i<(caption_kind==2 ? 1440:1120);i++) {
        unsigned color;
        if (caption_kind==2) {
            unsigned a=(caption[i/2]>>((i&1)?0:4))&15;
            if (!a) continue;
            color=map_ink[a];
        } else {
            unsigned bit=128u>>(i%8);
            if (caption[140+i/8]&bit) color=0xff7a;
            else if (caption[i/8]&bit) color=0x10a2;
            else continue;
        }
        gfx_fb[(y+(caption_kind==1?2:0)+i/80)*LCD_W+x+i%80]=(uint16_t)color;
    }
    return 1;
}
static int open705(const char *path)
{
    uint32_t header[8], prev;
    int bytes=api_file_size(path);
    if (bytes<56) return 0;
    legacy.file=path; legacy.bytes=(uint32_t)bytes;
    if (!read705(0,header,sizeof header) || header[0]!=0x3530374du ||
        header[1]!=1 || header[3]!=legacy.bytes || header[4]!=TILE ||
        header[5]<1 || header[5]>3 || (header[5]==1 && header[7]) ||
        !header[6] || header[6]>LEVELS || header[2]!=32+24*header[6] ||
        !read705(32,legacy.level,24*header[6])) return 0;
    prev=header[2];
    for (unsigned i=0;i<header[6];i++) {
        const struct level *l=legacy.level+i;
        if (!l->zoom || l->zoom>18 || (i && l->zoom<=l[-1].zoom)) return 0;
        unsigned tiles=1u<<l->zoom;
        if (!l->width || !l->height || l->x>=tiles || l->y>=tiles ||
            l->width>tiles-l->x || l->height>tiles-l->y || l->offset<prev ||
            (l->offset&511) || l->offset>legacy.bytes) return 0;
        unsigned limit=i+1<header[6]?l[1].offset:(header[7]?header[7]:legacy.bytes);
        if (limit>legacy.bytes || limit<=l->offset) return 0;
        if (header[5]>=2) {
            unsigned data, first, last;
            if (!vector_directory(l,limit,&data) ||
                !read705(l->offset,&first,4) || first!=data ||
                !read705(data-4,&last,4) || last<first || last>limit) return 0;
            prev=last;
        } else {
            if (l->width>(limit-l->offset)/TILE_BYTES/l->height) return 0;
            prev=l->offset+l->width*l->height*TILE_BYTES;
        }
        legacy.end[i]=prev;
    }
    names_offset=header[5]>1 ? header[7] : prev<legacy.bytes ? prev:0;
    legacy.format=header[5]; legacy.count=header[6];
    map_pk.ok=1; map_pk.zmin=legacy.level[0].zoom;
    map_pk.zmax=legacy.level[legacy.count-1].zoom;
    return 1;
}
int map_705_centre(uint32_t *u,uint32_t *v)
{
    if (!legacy.count) {
        /* A valid data position when there is no GPS, fixed position or
         * station. Read one real record, never interpolate sparse packs. */
        uint8_t e[16];
        if (!map_pk.ok || !map_pk.n || api_file_read(PACK,map_pk.idx+16u*(map_pk.n/2u),e,16)!=16) return 0;
        map_reads++;
        uint32_t zx=rd32(e), x=zx&0xffffffu, y=rd32(e+4), z=zx>>24;
        if (z<map_pk.zmin || z>map_pk.zmax || x>=(1u<<z) || y>=(1u<<z) ||
            rd32(e+8)>(uint32_t)map_sz || rd32(e+12)>(uint32_t)map_sz-rd32(e+8)) return 0;
        *u=(x*2+1)<<(31-z); *v=(y*2+1)<<(31-z);
        return (int)z;
    }
    const struct level *l=legacy.level;
    for (unsigned i=1;i<legacy.count && legacy.level[i].zoom<=13;i++) l=legacy.level+i;
    *u=(l->x*2u+l->width)<<(31-l->zoom);
    *v=(l->y*2u+l->height)<<(31-l->zoom);
    return (int)l->zoom;
}
int map_705_zoom(int z,int dir)
{
    if (!legacy.count) return z;
    for (unsigned j=0;j<legacy.count;j++) {
        int k=(int)legacy.level[dir<0 ? legacy.count-j-1:j].zoom;
        if (dir<0?k<=z:k>=z) return k;
    }
    return dir<0 ? map_pk.zmin:map_pk.zmax;
}

/* A 480 x 272 view touches at most 3 x 10 strips. Store both the local
 * labels and the background, never overlay markers, controls or text. */
enum { STRIP_PIXELS=TILE*VECTOR_STRIP, STRIP_CACHE=40 };
_Static_assert(STRIP_CACHE*STRIP_PIXELS*2 == NC*TB, "legacy cache overlays PAK pixels exactly");
static struct { uint32_t level,id,stamp; } strips[STRIP_CACHE];
uint32_t map_strip_hits;
static int probe705(unsigned level,uint32_t id)
{
    for (int i=0;i<STRIP_CACHE;i++) if (strips[i].level==level+1 && strips[i].id==id) {
        strips[i].stamp=++use_n;
        map_strip_hits++;
        return i;
    }
    return -1;
}
static int victim705(void)
{
    int v=0;
    for (int i=0;i<STRIP_CACHE;i++) {
        if (!strips[i].level) return i;
        if (use_n-strips[i].stamp>use_n-strips[v].stamp) v=i;
    }
    return v;
}
static uint16_t *pixels705(int i)
{
    return (uint16_t *)(O705_APP_AREA+(uint32_t)i*STRIP_PIXELS*2u);
}
/* Read the directory for the visible columns only. Adjacent commands share
 * a read when they fit the existing 64 KiB scratch. */
static int render705(int x0,int y0,int w,int h,int z,uint32_t cu,uint32_t cv)
{
    unsigned index=0;
    while (index<legacy.count && legacy.level[index].zoom!=(uint32_t)z) index++;
    if (index>=legacy.count) return 0;
    const struct level *l=legacy.level+index;
    int x=(int)(cu>>(24-z))-w/2-(int)l->x*TILE;
    int y=(int)(cv>>(24-z))-h/2-(int)l->y*TILE;
    int right=x+w, bottom=y+h, left=x<0?0:x, top=y<0?0:y;
    if (right>(int)l->width*TILE) right=(int)l->width*TILE;
    if (bottom>(int)l->height*TILE) bottom=(int)l->height*TILE;
    if (right<=left || bottom<=top) return 0;
    unsigned first=(unsigned)left/TILE, n=(unsigned)(right-1)/TILE+1-first;
    if (n>3) return -1;
    uint8_t *buf=(uint8_t *)ZBUF;
    unsigned data=0;
    if (legacy.format>1 && !vector_directory(l,legacy.end[index],&data)) return -1;
    for (int sy=top;sy<bottom;) {
        int rows=VECTOR_STRIP-sy%VECTOR_STRIP;
        if (rows>bottom-sy) rows=bottom-sy;
        uint16_t *row=gfx_fb+(y0+sy-y)*LCD_W+x0;
        uint32_t off[4]={0}; int together=0,slots[3];
        uint32_t id=(uint32_t)(sy/VECTOR_STRIP)*l->width+first;
        for (unsigned i=0;i<n;i++) slots[i]=probe705(index,id+i);
        /* Read only contiguous runs of misses. A hot pan never visits the card. */
        for (unsigned a=0;a<n;) {
            if (slots[a]>=0) { a++; continue; }
            unsigned stop=a+1;
            while (stop<n && slots[stop]<0) stop++;
            if (legacy.format>1) {
                if (!read705(l->offset+(id+a)*4,off+a,(stop-a+1)*4) ||
                    off[a]<data || off[stop]>legacy.end[index]) return -1;
                for (unsigned i=a;i<stop;i++)
                    if (off[i+1]<off[i] || off[i+1]-off[i]>ZMAX_BYTES) return -1;
                together=off[stop]-off[a]<=ZMAX_BYTES;
                if (together && !read705(off[a],buf,off[stop]-off[a])) return -1;
            }
            for (unsigned i=a;i<stop;i++) {
                int slot=victim705();
                uint16_t *pixels=pixels705(slot);
                strips[slot].level=0;
                if (legacy.format>1) {
                    uint32_t len=off[i+1]-off[i];
                    if (!together && !read705(off[i],buf,len)) return -1;
                    for (int p=0;p<STRIP_PIXELS;p++) pixels[p]=vector_colors[0];
                    const struct vector_strip s={pixels,0,0,0,TILE,VECTOR_STRIP,TILE};
                    if (!vector_commands(&s,buf+(together?off[i]-off[a]:0),len)) return -1;
                } else {
                    uint32_t tile=(uint32_t)(sy/TILE)*l->width+first+i;
                    if (!read705(l->offset+tile*TILE_BYTES+((sy%TILE)/VECTOR_STRIP)*STRIP_PIXELS*2,
                                 pixels,STRIP_PIXELS*2)) return -1;
                }
                strips[slot].level=index+1; strips[slot].id=id+i; strips[slot].stamp=++use_n;
                slots[i]=slot; map_decodes++;
                m_radio_sample();
            }
            a=stop;
        }
        for (unsigned i=0;i<n;i++) {
            int sx=(int)(first+i)*TILE, begin=(sx>left?sx:left)-x;
            int end=(sx+TILE<right?sx+TILE:right)-x;
            const uint16_t *src=pixels705(slots[i])+(sy%VECTOR_STRIP)*TILE+(begin+x-sx);
            for (int a=0;a<rows;a++) memcpy(row+a*LCD_W+begin,src+a*TILE,2*(end-begin));
        }
        sy+=rows;
    }
    return 1;
}
int map_open(void)
{
    uint8_t h[64];
    memset(&map_pk, 0, sizeof map_pk);
    memset(C, 0, sizeof C);
    memset(pc_m, 0, sizeof pc_m);                           /* (v89: the probe cache belongs to the pack read before) */
    map_pk.tried = 1;
    legacy.count=0; caption_kind=0; names_offset=0;
    memset(strips,0,sizeof strips);
    map_sz = api_file_size(PACK);                           /* (no I/O: the RT-core keeps the file open; < 0 = none or being written) */
    if (map_sz==-4) map_sz=api_file_size(PACK);
    if (map_sz<64 || api_file_read(PACK, 0, h, 64) != 64 || memcmp(h, "O7MAP1", 6) || h[18] != 0 || h[19] != 1) goto old;   /* (tile size 256) */
    map_pk.n = rd32(h + 8); map_pk.idx = rd32(h + 12); map_pk.zmin = h[16]; map_pk.zmax = h[17];
    for (int i = 0; i < 16; i++) map_pk.pal[i] = (uint16_t)(h[32 + 2 * i] | h[33 + 2 * i] << 8);
    map_pk.ok = map_pk.n > 0 && map_pk.zmax >= map_pk.zmin && map_pk.zmax <= 18;
    log_printf("map: %s: %u tiles, zoom %u..%u", map_pk.ok ? "pack" : "BAD pack", map_pk.n, map_pk.zmin, map_pk.zmax);
    if (map_pk.ok && map_pk.zmin && map_pk.idx<=(uint32_t)map_sz &&
        map_pk.n<=((uint32_t)map_sz-map_pk.idx)/16u) return 0;
old:
    map_pk.ok=0;
    if (open705("/IC-705/MAPS/BJVEC.MAP") || open705("/IC-705/MAPS/BEIJING.MAP")) return 0;
    return -1;
}
/* 20261221v89: the probe cache. Every search starts with lo = 0, hi = n - 1, so its first probes are always the same entries: the nodes of
 * the top PC_DEPTH levels of the implicit search tree (node 1 = the root, 2k / 2k + 1 = its halves). They are kept here after their first
 * read: a lookup in the 458752-entry Europe index (19 probes) reads the card only from level 10 on, where the rest of the search spans 448
 * entries (14 sectors; the last 5 probes share one sector, which the RT-core's open file keeps). 1023 x 16 bytes. */
static int find(uint32_t zx, uint32_t y, uint32_t *off, uint32_t *len)    /* binary search in the index on the card */
{
    int32_t lo = 0, hi = (int32_t)map_pk.n - 1;
    uint32_t node = 1;
    uint8_t e[16];
    while (lo <= hi) {
        int32_t m = (lo + hi) / 2;
        uint32_t a, b, o, l;
        if (node < (1u << PC_DEPTH) && pc_m[node] == (uint32_t)m + 1u) { a = pc[node].zx; b = pc[node].y; o = pc[node].off; l = pc[node].len; map_pc_hits++; }
        else {
            if (api_file_read(PACK, map_pk.idx + 16u * (uint32_t)m, e, 16) != 16) { map_errors++; return 0; }
            map_reads++;
            a = rd32(e); b = rd32(e + 4); o = rd32(e + 8); l = rd32(e + 12);
            if (node < (1u << PC_DEPTH)) { pc[node].zx = a; pc[node].y = b; pc[node].off = o; pc[node].len = l; pc_m[node] = (uint32_t)m + 1u; }
        }
        if (a == zx && b == y) { *off = o; *len = l; return 1; }
        if (a < zx || (a == zx && b < y)) { lo = m + 1; node = 2 * node + 1; } else { hi = m - 1; node = 2 * node; }
        if (node >= (1u << PC_DEPTH)) node = 1u << PC_DEPTH;  /* (below the cached levels: stays out of range) */
    }
    return 0;
}
const uint8_t *map_tile(int z, uint32_t x, uint32_t y)    /* the 4-bit pixels of a tile, 0 = none */
{
    uint32_t zx = (uint32_t)z << 24 | x, off, len;
    int v = 0;
    if (legacy.count) return 0;
    { static uint32_t chk; if (map_pk.tried && (map_pk.ok || !(++chk & 511u)) && api_file_size(PACK) != map_sz) map_open(); }   /* (v89) the pack went away / was replaced (an open pack: a size check without I/O) or appeared (no pack: looked for every 512th call) - `sd put2` while running */
    if (legacy.count || !map_pk.ok || z < map_pk.zmin || z > map_pk.zmax) return 0;
    for (int i = 0; i < NC; i++) if (C[i].st && C[i].zx == zx && C[i].y == y) { C[i].use = ++use_n; return C[i].st > 0 ? (const uint8_t *)(O705_APP_AREA + (uint32_t)i * TB) : 0; }
    for (int i = 1; i < NC; i++) if (!C[i].st || (C[v].st && C[i].use < C[v].use)) { v = i; if (!C[i].st) break; }
    C[v].zx = zx; C[v].y = y; C[v].use = ++use_n; C[v].st = -1;
    if (!find(zx, y, &off, &len)) { map_misses++; return 0; }
    if (len > ZMAX_BYTES || api_file_read(PACK, off, (void *)ZBUF, len) != (int)len) { map_errors++; return 0; }
    m_radio_sample();
    if (inflate_dec((uint8_t *)(O705_APP_AREA + (uint32_t)v * TB), TB, (const uint8_t *)ZBUF, len, 0) != (int32_t)TB) { map_errors++; return 0; }
    map_decodes++;
    C[v].st = 1;
    return (const uint8_t *)(O705_APP_AREA + (uint32_t)v * TB);
}

/* ---------------------------------------------------------------- projection (Web Mercator) in Q32 world units */
static float lnf_(float x)                                  /* x > 0 */
{
    int e = 0; float m = x, t, t2, r;
    while (m >= 2.0f) { m *= 0.5f; e++; }
    while (m < 1.0f) { m *= 2.0f; e--; }
    t = (m - 1.0f) / (m + 1.0f); t2 = t * t;
    r = 2.0f * t * (1.0f + t2 / 3.0f + t2 * t2 / 5.0f + t2 * t2 * t2 / 7.0f + t2 * t2 * t2 * t2 / 9.0f);
    return r + (float)e * 0.693147181f;
}
static float sinf_(float x) { float x2 = x * x; return x * (1.0f - x2 / 6.0f * (1.0f - x2 / 20.0f * (1.0f - x2 / 42.0f * (1.0f - x2 / 72.0f)))); }   /* |x| <= pi/2 */
void map_project(int32_t lat_u, int32_t lon_u, uint32_t *u, uint32_t *v)
{
    float lat = (float)lat_u * 1.7453293e-8f, s, y;
    if (lat > 1.4844f) lat = 1.4844f; else if (lat < -1.4844f) lat = -1.4844f;      /* +-85.05 degrees */
    s = sinf_(lat);
    y = 0.5f - lnf_((1.0f + s) / (1.0f - s)) / (4.0f * 3.14159265f);                /* ln(tan(pi/4 + phi/2)) = ln((1 + sin) / (1 - sin)) / 2 */
    *u = (uint32_t)(((int64_t)lon_u + 180000000LL) * 4294967296LL / 360000000LL);
    *v = y <= 0 ? 0u : y >= 1.0f ? 0xFFFFFFFFu : (uint32_t)(y * 4294967296.0f);
}
void map_unproject(uint32_t u, uint32_t v, int32_t *lat_u, int32_t *lon_u)   /* (the view centre for the header) */
{
    float y = (float)v / 4294967296.0f, k = (0.5f - y) * 4.0f * 3.14159265f, e = 1.0f, t = 1.0f, s;
    for (int i = 1; i < 9; i++) { t *= k / 16.0f / (float)i; e += t; }   /* exp(k) = exp(k / 16)^16 */
    for (int i = 0; i < 4; i++) e *= e;
    s = (e - 1.0f) / (e + 1.0f);                                     /* sin(lat) = tanh(k / 2) */
    {   /* asin(s) = atan(s / sqrt(1 - s^2)): Newton square root, the 4-term atan polynomial (+-1e-4 rad) */
        float c2 = 1.0f - s * s, c = c2 > 0.5f ? c2 : 0.5f, a, x, x2, r; int big;
        for (int i = 0; i < 12; i++) c = 0.5f * (c + c2 / c);
        a = s < 0 ? -s : s; big = a > c; x = big ? c / a : a / c; x2 = x * x;
        r = ((-0.0464964749f * x2 + 0.15931422f) * x2 - 0.327622764f) * x2 * x + x;
        if (big) r = 1.57079637f - r;
        if (s < 0) r = -r;
        *lat_u = (int32_t)(r * 57295779.5f); }
    *lon_u = (int32_t)((int64_t)u * 360000000LL / 4294967296LL - 180000000LL);
}

/* ---------------------------------------------------------------- drawing */
static uint16_t def_pal[16];
int map_coverage;
int map_refresh(void)
{
    static uint32_t last;
    if (!map_pk.tried || (map_pk.ok && api_file_size(legacy.count?legacy.file:PACK)!=
                                      (legacy.count?(int)legacy.bytes:map_sz)) ||
        (!map_pk.ok && ms_now()-last>=1200u)) {
        int was=map_pk.ok;
        last=ms_now(); map_open();
        return was || map_pk.ok;
    }
    return 0;
}
void map_draw(int x0, int y0, int w, int h, int z, uint32_t cu, uint32_t cv)
{
    map_coverage=0;
    if (legacy.count || !map_pk.ok) {
        gfx_rect(x0,y0,w,h,vector_colors[0]);
        if (legacy.count) {
            map_coverage=render705(x0,y0,w,h,z,cu,cv);
            if (map_coverage<0) { map_errors++; gfx_rect(x0,y0,w,h,vector_colors[0]); }
        }
        return;
    }
    int sh = 24 - z;                                            /* Q32 units a pixel = 2^(24 - z) */
    uint32_t tl_u = cu - ((uint32_t)(w / 2) << sh), tl_v = cv - ((uint32_t)(h / 2) << sh);
    uint32_t tx0 = tl_u >> (32 - z), ty0 = tl_v >> (32 - z), ntx = (uint32_t)1 << z;
    int ox = -(int)((tl_u >> sh) & 255u), oy = -(int)((tl_v >> sh) & 255u);   /* where tile tx0 / ty0 starts on the screen */
    const uint16_t *pal = map_pk.ok ? map_pk.pal : def_pal;
    if (!def_pal[0]) { def_pal[0] = RGB565(232, 228, 218); def_pal[1] = RGB565(170, 200, 230); }
    for (int ty = 0; oy + 256 * ty < h; ty++) {
        for (int tx = 0; ox + 256 * tx < w; tx++) {
            uint32_t X = (tx0 + (uint32_t)tx) & (ntx - 1u), Y = ty0 + (uint32_t)ty;
            const uint8_t *t = Y < ntx ? map_tile(z, X, Y) : 0;
            if (t) map_coverage=1;
            int sx = ox + 256 * tx, sy = oy + 256 * ty;
            int ax = sx < 0 ? 0 : sx, ay = sy < 0 ? 0 : sy, bx = sx + 256 > w ? w : sx + 256, by = sy + 256 > h ? h : sy + 256;
            for (int yy = ay; yy < by; yy++) {
                uint16_t *p = gfx_fb + (y0 + yy) * LCD_W + x0;
                if (!t) {
                    uint16_t c = (yy - sy == 0) ? RGB565(190, 186, 176) : def_pal[0];
                    for (int xx = ax; xx < bx; xx++) p[xx] = xx - sx == 0 ? RGB565(190, 186, 176) : c;
                    continue;
                }
                {
                    const uint8_t *r = t + (uint32_t)(yy - sy) * 128u;
                    for (int xx = ax; xx < bx; xx++) { int px = xx - sx; uint8_t b = r[px >> 1]; p[xx] = pal[(px & 1) ? (b & 15u) : (b >> 4)]; }
                }
                if (!(yy & 31)) m_radio_sample();
            }
        }
    }
}
int map_screen_xy(int x0, int y0, int w, int h, int z, uint32_t cu, uint32_t cv, int32_t lat, int32_t lon, int *sx, int *sy)
{
    uint32_t u, v; int sh = 24 - z; int64_t dx, dy;
    map_project(lat, lon, &u, &v);
    dx = (int64_t)(int32_t)(u - cu) >> sh; dy = (int64_t)(int32_t)(v - cv) >> sh;
    *sx = x0 + w / 2 + (int)dx; *sy = y0 + h / 2 + (int)dy;
    return dx > -4000 && dx < 4000 && dy > -4000 && dy < 4000 && *sx >= x0 && *sx < x0 + w && *sy >= y0 && *sy < y0 + h;
}
