/* Native 480x272 home and bilingual navigation. All values come from the
 * application model. No LCD assets, test fields or independent input loop. */
#include "ui.h"
#include "aprs.h"
#include "map.h"

/* Private generated indexes only. Advance stays inline for measurement. */
struct glyph { uint32_t key; uint16_t lo; uint16_t adv:6,shape:10; };
struct glyph_shape { int8_t x,y; uint8_t w,h,hi,raw; };
_Static_assert(sizeof(struct glyph)==8, "HarmonyOS glyph stride");
#include "owner_digi.h"
#include "owner_light.h"
#include "bi_ink.h"
#if BI_USB_ONESHOT
#include "owner_voice.h"
#endif
#define C(r,g,b) RGB565(r,g,b)
/* Legacy DAY preserves the owner colours. Other themes resolve the loaded
 * TF palette and its roles for both the base layer and the live pop-ups. */
#define DAY_INK(slot,day) (rad_theme==TH_DAY ? (day) : ui_pal[(slot)])
#define BG DAY_INK(K_BG,C(3,13,24))
#define FG DAY_INK(K_TEXT,C(252,253,254))
#define DIM DAY_INK(K_DIM,C(195,214,231))
#define GREEN C(58,222,116)
#define ACC DAY_INK(K_ACCENT,C(59,240,235))
/* Titles and static labels share the neutral ink. Only action markers,
 * live readings and selected values use Graphite's accent. */
#define BI_HEADING FG
#define BUTTON DAY_INK(K_KEY,C(19,47,75))
#define EDGE DAY_INK(K_KEYB,C(37,70,102))
#define RULE DAY_INK(K_LINE,C(56,86,113))
#define AMBER (rad_theme==TH_NIGHT ? FG : C(255,219,50))
#define RED C(255,94,86)
#define BI_FREQ DAY_INK(K_HZ,FG)
#define BI_TAIL DIM
#define BI_EMPTY DAY_INK(K_BARBG,C(41,67,94))
#define BI_MARK DAY_INK(K_CUR,AMBER)
#define BI_SCALE DAY_INK(K_KEYON,C(7,28,49))
#define BI_SEL DAY_INK(K_SEL,C(18,69,89))
#define BI_ROW DAY_INK(K_KEY,C(10,33,54))
#define BI(c,e) (bi_zh ? (c) : (e))
#define COUNT(a) ((int)(sizeof(a)/sizeof((a)[0])))
extern int ui_freq_n, ui_freq_x[16];
extern char rad_wl_stat[64], rad_bt_stat[64];
extern char bi_ota_status[32], bi_target[24], bi_percent[8], bi_current[16], bi_pair[4], bi_lab[2];
uint32_t bi_missing, bi_last_missing;
static const struct glyph *glyph(int size, uint32_t cp)
{
    uint32_t key = ((uint32_t)size<<20) | cp;
    int l=0,r=COUNT(glyphs);
    while (l<r) {
        int mid=(l+r)/2;
        if (glyphs[mid].key==key) return &glyphs[mid];
        if (glyphs[mid].key<key) l=mid+1; else r=mid;
    }
    /* Smaller Latin labels and Chinese can share a line. Measurement and
       painting use the same fallback, including in overlay buffers. */
    if (size!=13 && size!=16 && cp>=0x3400 && cp<=0x9fff) return glyph(13,cp);
    return 0;
}
static uint32_t decode(const char **s)
{
    const uint8_t *p=(const uint8_t *)*s;
    uint32_t c=*p++;
    int n=c<128?0:c>=0xc2 && c<=0xdf?1:c>=0xe0 && c<=0xef?2:-1;
    if (n>0) c &= 0x7f>>(n+1);
    for (;n>0;n--) {
        if ((*p&0xc0)!=0x80) { n=-1; break; }
        c=(c<<6)|(*p++&63);
    }
    *s=(const char *)p;
    return n<0?'?':c==127?'<':c;
}
/* One glyph lives through one stamp on the LCD rendering thread.
 * pack_ink.py checks all runs and pads the last 17-bit lookahead. */
static const uint8_t *coverage_bytes(const struct glyph *entry,const struct glyph_shape *g)
{
    static uint8_t pixels[GLYPH_SCRATCH];
    const uint8_t *p=ink+(((unsigned)g->hi<<16)|entry->lo);
    if (g->raw) return p;
    unsigned acc=0,bits=0,i=0,n=(g->w*g->h+1)/2;
    while (i<n) {
        while (bits<17) { acc|=(uint32_t)*p++<<bits; bits+=8; }
        unsigned sym=coverage[acc&511u],len=sym&15;
        acc>>=len; bits-=len; sym>>=4;
        if (sym<256) pixels[i++]=(uint8_t)sym;
        else if (sym==256) { pixels[i++]=(uint8_t)acc; acc>>=8; bits-=8; }
        else {
            unsigned rep=3+(sym-257)/2;
            memset(pixels+i,(sym-257)&1?255:0,rep); i+=rep;
        }
    }
    return pixels;
}
static void stamp(const struct glyph *entry,int x,int y,uint16_t col,int left,int right)
{
    const struct glyph_shape *g=&glyph_shapes[entry->shape];
    const uint8_t *a=coverage_bytes(entry,g);
    x+=g->x; y+=g->y;
    for (int j=0;j<g->h;j++) {
        if ((unsigned)(y+j)>=272u) continue;
        for (int i=0;i<g->w;i++) {
            if (x+i<left || x+i>=right || (unsigned)(x+i)>=480u) continue;
            int n=j*g->w+i;
            int k=(n&1)?a[n/2]&15:a[n/2]>>4;
            if (!k) continue;
            uint16_t *dst=&gfx_fb[(y+j)*480+x+i];
            *dst=k==15 ? col : aa_mix(col,*dst,k+(k>>3));
        }
    }
}
static int text_width(const char *s,int size)
{
    int width=0;
    while (*s) {
        const struct glyph *g=glyph(size,decode(&s));
        if (g) width+=g->adv;
    }
    return width;
}
/* Fit the next radio text line to the actual glyph advances. */
const char *bi_line(char *dst,int cap,const char *s,int width,int size)
{
    const char *p=s,*word=0;
    while (*p && *p!='\n') {
        const char *q=p;
        uint32_t c=decode(&q);
        const struct glyph *g=glyph(size,c);
        if (!g) g=glyph(13,'?');
        int dx=g?g->adv:0;
        if (c==' ' && p>s) word=p;
        if (width<dx || q-s>=cap) {
            if (word && p-word<=16) p=word;
            break;
        }
        width-=dx;p=q;
    }
    while (s<p) *dst++=*s++;
    *dst=0;
    if (*p=='\n') p++;
    while (*p==' ') p++;
    return p;
}
void bi_string(int x,int width,int base,int size,uint16_t col,int align,const char *s)
{
    int right=x+width,pen=x;
    if (align) {
        int gap=width-text_width(s,size);
        if (gap>0) pen+=align==1 ? gap/2 : gap;
    }
    while (*s) {
        uint32_t cp=decode(&s);
        const struct glyph *g=glyph(size,cp);
        if (!g) { bi_last_missing=(size<<20)|cp; bi_missing++; g=glyph(13,'?'); }
        if (!g || pen+g->adv>right+1) break;
        stamp(g,pen,base,col,x,right);
        pen+=g->adv;
    }
}
static void icon(uint32_t ch,int x,uint16_t color)
{
    const struct glyph *g=glyph(16,ch);
    if (g) {
        const struct glyph_shape *shape=&glyph_shapes[g->shape];
        stamp(g,x-g->adv/2,12-shape->y-shape->h/2,color,0,480);
    }
}
static uint32_t hash(uint32_t h,const char *t)
{
    while (*t) h=(h^(uint8_t)*t++)*16777619u;
    return h;
}
static int dirty(struct uiw *w,int full,uint32_t key)
{
    key = key * 2 + bi_zh + 1;
    if (!rad_view_can || (!full && w->sig==key)) return 0;
    w->sig=key;
    return 1;
}
/* K1, a single continuous graphite surface. Round the outline once and
 * shade only the interior runs. No split gloss or raster assets. */
void bi_k1(int x,int y,int b,int h,const char *text,int size,int state)
{
    int focus=state==2,off=state<0;
    int r=h<25?3:h<42?4:5;
    if(b<2*r)r=b/2;
    tap45_register(x,y,b,h,!off);
    uint16_t face=off?aa_mix(BG,BUTTON,6):focus?aa_mix(ACC,BUTTON,2):BUTTON;
    uint16_t top=aa_mix(DIM,face,off?0:1),low=aa_mix(BG,face,4);
    uint16_t rim=focus?aa_mix(ACC,face,13):aa_mix(EDGE,face,9);
    aa_rrect(x,y,b,h,r,face,rim,BG);
    /* 565 has only 32 red/blue steps. Interpolate in 8.8 and distribute
       adjacent codes within 4 pixels rather than drawing visible bands. */
    static const uint8_t threshold[4][4]={{8,136,40,168},{200,72,232,104},
                                         {56,184,24,152},{248,120,216,88}};
    if(b>8 && h>6 && x>=0 && y>=0 && x+b<=LCD_W && y+h<=LCD_H){
        int dr=(top>>11)-(low>>11),dg=((top>>5)&63)-((low>>5)&63),db=(top&31)-(low&31);
        for(int j=2;j<h-2;j++){
            int d=(j==2 || j==h-3) && r>=4?2:1;
            int f=(h-2-j)*256/(h-3);
            int red=(low>>11)*256+dr*f,green=((low>>5)&63)*256+dg*f,blue=(low&31)*256+db*f;
            uint16_t strip[4];
            for(int k=0;k<4;k++){
                int t=threshold[j&3][k];
                strip[k]=((red+t)>>8)<<11|((green+t)>>8)<<5|((blue+t)>>8);
            }
            uint16_t *line=gfx_fb+(y+j)*LCD_W+x;
            for(int k=d;k<b-d;k++)line[k]=strip[k&3];
        }
        gfx_rect(x+r-1,y+1,b-2*r+2,1,aa_mix(DIM,face,off?1:3));
        gfx_rect(x+r-1,y+h-2,b-2*r+2,1,aa_mix(BG,face,9));
    }
    if(state==1){
        int mark=b/3;if(mark>32)mark=32;
        gfx_rect(x+(b-mark)/2,y+h-4,mark,2,ACC);
    }
    if (!text || !*text) return;
    if (text_width(text,size)>b-8) size=13;
    if (text_width(text,size)>b-6) size=11;
    bi_string(x,b,y+(h+size)/2-1,size,state<0?aa_mix(DIM,EDGE,7):FG,1,text);
}
static void bi_keycap(const struct uiw *w,const char *text,int size,int mark)
{
    bi_k1(w->x,w->y,w->w,w->h,text,size,mark?1:0);
}
static void surface(struct uiw *w,const char *s,int size,int selected)
{
    bi_keycap(w,s,size,selected);
}
static int prefix(const char *s,const char *p)
{
    while (*p) if (*p++!=*s++) return 0;
    return 1;
}
static int contains(const char *s,const char *p)
{
    for (;*s;s++) if (prefix(s,p)) return 1;
    return 0;
}
static int aprs_on(void)
{
    struct aprs_rx_status s;
    aprs_rx_status(&s);
#if BI_OWNER_BENCH
    if (owner_dv_selected()) return 0;
#endif
    return s.on && !s.dstar && rad_on && rad_mode==MIF_FM;
}
extern void motion_label(int arg,char *o,int cap);
extern void gnssv_label(int arg,char *o,int cap);
static void top(struct uiw *w,int full,int precise)
{
    char clock[16],supply[24],band[16]; uint32_t utc;
    struct o705_utc u;
    int sync=api_utc_get(&u);
    extern uint32_t bi_wall(uint32_t);
    utc=sync?bi_wall(u.unix_s):0;
    if (sync) snprintf_(clock,sizeof clock,"%02u:%02u",utc/3600u%24u,utc/60u%60u);
    else snprintf_(clock,sizeof clock,"--:--");
    int pct=ui_bind_text(B_BATT,0,supply,sizeof supply);
    if (pct<0 && app_m.have_power) {
        char v[16]; ui_bind_text(B_VD,0,v,sizeof v);
        if (v[0]) snprintf_(supply,sizeof supply,"%s",v);
    }
    ui_bind_text(B_BAND,0,band,sizeof band);
    int preset=streq(band,"--")?owner_rx_index(rad_hz):-1;
    if (preset>=0) {
        const struct owner_rx_band *p=owner_rx_bands+preset;
        snprintf_(band,sizeof band,"%s",bi_zh?p->zh:preset==4?"SEA":p->en);
    } else if (rad_mode==MIF_WFM && rad_hz>=64000000 && rad_hz<=108000000 && streq(band,"--"))
        snprintf_(band,sizeof band,"%s",BI("调频广播","BC"));
    int cls=rad_freq_tx_class(),tx=rad_tx_st==2;
    int rx=rad_on && !mif_held() && app_m.st.rx==O705_RX_RUNNING;
    int aprs=aprs_on();
    int wifi=!rad_wl_on?0:prefix(rad_wl_stat,"joined ") || prefix(rad_wl_stat,"AP ")?2:1;
    int bt=!rad_bt_on?0:contains(rad_bt_stat,", link from ")?2:1;
    struct o705_gnss gps; api_gnss_get(&gps);
    int fix=gps.state==O705_GNSS_FIX && gps.fix>=2;
    int sensor=ui_cur==SC_GPS || ui_cur==SC_MOTION;
    char aux[64]={0};
    if (ui_cur==SC_MOTION) motion_label(0,aux,sizeof aux);
    if (ui_cur==SC_GPS) gnssv_label(0,aux,sizeof aux);
    int sat=fix?3:gps.state==O705_GNSS_NODATA?2:gps.state!=O705_GNSS_OFF || rad_tm_gps || ui_cur==SC_GPS?1:0;
    int lock=!rad_tx_en || cls==O705_TXC_NONE || !app_m.have_caps || !(app_m.caps.flags & O705_CAP_TX);
#if BI_OWNER_BENCH
    #if BI_USB_ONESHOT
    if (!tx && owner_mic_ready() && cls==O705_TXC_HAM && app_m.have_caps && (app_m.caps.flags&O705_CAP_TX)) lock=0;
#endif
    if (!tx && (!rad_on || rad_tx_pct<=0)) lock=1;
#endif
    int stopped=!tx && rad_rx_stopped();
    const char *state=tx?BI("发射","TX"):rx?BI("接收","RX"):stopped?BI("停收","OFF"):BI("等待","WAIT");
    const char *warn=lock?BI("禁发","TX OFF"):cls==O705_TXC_OUTSIDE?BI("带外","OUT"):"";
#if BI_USB_ONESHOT
    if (owner_debug_active()) warn=BI("调试","DBG");
    if (owner_usb_phase()>=UB_READY) warn=BI("测试","TEST");
#endif
    const char *step=rad_step_text(rad_step);
    uint32_t key=hash(hash(hash(hash(hash(hash(1,clock),band),step),supply),state),warn);
    int busy=rx && (app_m.st.flags&O705_ST_SQL_OPEN) &&
             (!(app_m.st.flags&O705_ST_TSQL) || (app_m.st.flags&O705_ST_TONE));
    if (precise && sync) key^=utc*2654435761u;
    key=hash(key,aux)^(sat+4*wifi+16*bt+64*bi_card+128*aprs+256*rec_ui_on+2048*rad_muted+4096*busy);
    if (!dirty(w,full,key)) return;
    gfx_rect(0,0,480,24,BG);
    if (sensor) {
        int x=ui_cur==SC_GPS?50:71;
        bi_string(8,x-13,19,13,BI_HEADING,0,ui_cur==SC_GPS?"GPS":BI("水平仪","Level"));
        gfx_rect(x-3,6,1,13,RULE);
        bi_string(x+4,162-x,18,11,DIM,0,aux);
    } else {
        uint16_t color=tx?RED:stopped?DIM:!rx?AMBER:busy?GREEN:RULE;
        aa_rrect(8,9,8,8,4,color,-1,BG);
        /* Reserve x=59 for the separator, including the transient English WAIT. */
        bi_string(21,36,19,!bi_zh && !rx && !tx ? 11 : 13,rx?FG:color,0,state);
        gfx_rect(59,6,1,13,RULE);
        /* The band and TX warning share a row, never a pixel. The English
         * broadcast label takes 52 px at 13 but only 43 at 11; its TX OFF
         * needs 46. The Chinese label can use the wider 64 + 32 layout. */
        int bw=text_width(band,13);
        int long_zh=bi_zh && bw>44;
        int band_size=!bi_zh && bw>44?11:13;
        bi_string(66,long_zh?66:45,19,band_size,FG,0,band);
        if (aprs && bw<=34) {
            bi_string(bw>30?102:99,39,19,11,BI_HEADING,0,"APRS");
            if (lock) icon(0xf033e,152,AMBER);
            else if (warn[0]) bi_string(142,27,19,11,AMBER,0,"OUT");
        } else bi_string(long_zh?134:112,bi_zh?32:52,19,bi_zh?13:11,AMBER,0,warn);
    }
    if (rec_ui_on==1) icon(0xf0ec2,176,RED);
    else if (rad_muted) bi_string(166,19,18,11,AMBER,1,"M");
    if (bi_card) icon(0xf07dc,197,DIM);
    /* Keep the clock on the centre axis at either time precision. */
    int seconds=sync && precise;
    if (seconds) {
        snprintf_(clock,sizeof clock,"%02u:%02u:%02u",utc/3600u%24u,utc/60u%60u,utc%60u);
        bi_string(205,70,18,11,FG,1,clock);
    } else for (int j=0;j<5;j++) {
        int x=240+(j-2)*11;
        char v[2]={clock[j],0};
        if (j==2) {
            gfx_rect(239,8,2,3,FG); gfx_rect(239,15,2,3,FG);
        } else bi_string(x-6,13,20,15,FG,1,v);
    }
    /* Visible even when off. A slash, warning dot or colour distinguishes
     * off, missing data, acquiring and a current fix. */
    icon(0xf01a4,292,sat==3?GREEN:sat?AMBER:DIM);
    if (!sat) {
        for (int i=0;i<15;i++) {
            gfx_rect(284+i,17-i,3,3,BG);
            gfx_rect(285+i,18-i,2,2,DIM);
        }
    } else if (sat==2) aa_rrect(298,16,4,4,2,RED,-1,BG);
    if (bt) icon(0xf00af,312,bt==2?BI_HEADING:DIM);
    if (wifi) icon(0xf05a9,332,wifi==2?FG:DIM);
    if (pct>=0) {
        uint16_t edge=pct<=10?RED:DIM;
        bi_string(340,44,19,11,pct<=10?RED:FG,2,supply);
        aa_rrect(387,6,23,13,2,BG,edge,BG);
        gfx_rect(410,10,2,5,edge);
        gfx_rect(389,8,(pct*19+99)/100,9,pct<=10?RED:GREEN);
    } else bi_string(343,65,19,13,FG,2,supply);
    gfx_rect(416,5,1,14,RULE);
    bi_string(418,54,19,text_width(step,13)>54?11:13,BI_HEADING,2,step);
}
void bi_owner_top(void)
{
    struct uiw w={0};
    top(&w,1,0);
}
/* F1. One cell map for the digits, underline, band sheet and tap-to-step.
 * The last six digits stay fixed when the MHz group gains a place. */
static int freq_pitch(int i,int n,int compact)
{
    if (i==n-8) return compact?10:12;
    if (i==n-4) return 10;
    return compact || i>=n-3 ? 21 : 32;
}
int bi_freq(int x)
{
    uint64_t f=rad_disp_hz();
    uint32_t k=f/1000u;
    char s[24]; snprintf_(s,sizeof s,"%u.%03u.%03u",k/1000,k%1000,(unsigned)(f%1000));
    int analog=ui_cur==SC_ANALOG;
    int dense=analog || ui_cur==SC_DIGI || ui_cur==SC_DGIMG;
    int compact=k>=1000000 || (dense && k>=100000);
    int left=analog?211:164, top=analog?51:24, baseline=top+46;
    int n=0,pen=470,edge=0;
    while (s[n]) n++;
    for (int i=0;i<n;i++) pen-=freq_pitch(i,n,compact);
    if (x==-2) {
        int caption=ui_cur==SC_MAIN || ui_cur==SC_SCOPE || ui_cur==SC_DUAL;
        gfx_rect(left,top,480-left,caption?52:53,BG);
        ui_freq_n=0;
    }
    for (int i=0;i<n;i++) {
        int dot=s[i]=='.', tail=i>=n-4, pitch=freq_pitch(i,n,compact);
        if (i==n-8) edge=pen+pitch;
        int step=i==n-7?100000:i==n-6?10000:i==n-5?1000:i==n-3?100:i>=n-2?10:0;
        if (x>=pen && x<pen+pitch) return step;
        if (x==-2) {
            uint16_t col=!rad_on || mif_held()?DIM:tail?BI_TAIL:BI_FREQ;
            if (dot) {
                int side=compact || tail?4:6;
                gfx_rect(pen+(pitch-side)/2,baseline-side,side,side,col);
            } else {
                const struct glyph *g=glyph(compact || tail?28:41,s[i]);
                if (g) stamp(g,pen+(pitch-g->adv)/2,baseline,col,left,480);
                if (ui_freq_n<16) ui_freq_x[ui_freq_n++]=pen;
                if ((step==rad_step && i!=n-1) || (rad_step==1000000 && i==n-9))
                    gfx_rect(pen+3,baseline+3,pitch-6,2,ACC);
            }
        }
        pen+=pitch;
    }
    return x==-1 ? edge : 0;
}
#include "bi_smeter.inc"
/* Shared compact receiver. Exact clock, battery, meter and digit grid of
 * SCOPE. Keep space for the decoder's own data from y=84 onwards. */
void bi_rx_head(const char *mode,const char *filter)
{
    struct uiw w={0};
    top(&w,1,streq(mode,"FT8") || streq(mode,"FT4"));
    bi_meter(1);
    gfx_rect(0,58,159,25,BG);
    gfx_rect(158,58,1,21,RULE);
    gfx_rect(159,24,5,59,BG);
    gfx_rect(164,77,316,6,BG);
    bi_k1(8,58,68,24,mode,13,1);
    bi_k1(82,58,68,24,filter,13,0);
    bi_freq(-2);
    /* At 10-99 MHz the first full-size digit starts at x=225. */
    char aux[16];
    if (rad_mode==MIF_CW || rad_mode==MIF_CWR) snprintf_(aux,sizeof aux,"AF %d%%",rad_percent(rad_af));
    else snprintf_(aux,sizeof aux,"%s",rad_mname[rad_mode]);
    bi_string(167,54,46,11,DIM,0,rad_vfo?"VFO B":"VFO A");
    bi_string(167,54,69,11,FG,0,aux);
    gfx_rect(0,83,480,1,RULE);
}
#include "bi_plan.inc"
void bi_scale(int force)
{
    static uint64_t last_hz;
    static int last_span, last_screen;
    uint64_t centre=rad_disp_hz();
    if (!force && centre==last_hz && rad_span==last_span && ui_cur==last_screen) return;
    last_hz=centre; last_span=rad_span; last_screen=ui_cur;
    struct uiscr *screen=&ui_scr[ui_cur];
    for (int i=0;i<screen->n;i++) {
        const struct uiw *w=&screen->w[i];
        if (w->type!=W_SCOPE) continue;
        if(bi_plan_height(w)){bp_draw(w->y);if(!force)gfx_present(0,w->y,480,16);}
        int h=ui_cur==SC_MAIN?22:20, y=w->y+w->rows-h;
        gfx_rect(0,y,480,h,BI_SCALE);
        for (int j=0;j<5;j++) {
            char tick[24];
            if ((int64_t)centre+(j-2)*(int64_t)rad_span_hz(rad_span)/4<0) continue;
            ui_bind_text(B_SCOPE_TICK,j,tick,sizeof tick);
            int x=j==0?6:j==4?398:120*j-40;
            int width=j==0 || j==4?76:80;
            /* One pitch for 0..9, including edge labels and fractional kHz.
               Keep the transverter's signed kHz suffix on its own path. */
            int color=j==2?BI_MARK:DIM;
            if(centre>=1000000000ull){
                bi_string(x,width,y+(h+11)/2,11,color,j==0?0:j==4?2:1,tick);
                continue;
            }
            int len=0,px=centre>=999000000u?11:13,pitch=px==13?10:8;
            for(char *q=tick;*q;q++)len+=*q=='.'?4:pitch;
            x=j==0?6:j==4?474-len:120*j-len/2;
            for(char *q=tick;*q;q++){
                int cell=*q=='.'?4:pitch;
                char one[2]={*q,0};
                bi_string(x,cell,y+(h+px)/2,px,color,1,one);
                x+=cell;
            }
        }
        break;
    }
}
/* Values are reported by the RT-core after read-back, never inferred from
 * a queued command. A missing TF or a failed profile must remain visible. */
const char *bi_store_note(int status)
{
    switch (status) {
    case 1:return BI("已保存","Saved");
    case 2:return BI("正在保存","Saving");
    case 3:return bi_card ? BI("已换卡  请重启","Restart for new card") :
                            BI("无 TF 卡  仅本次有效","No card, not saved");
    case 4:return BI("存档失败","Save failed");
    case 5:return BI("未绑定  仅本次有效","Unbound, RAM only");
    case 6:return BI("存档不匹配","Profile mismatch");
    case 7:return BI("已恢复上次存档","Previous copy");
    default:return BI("默认设置","Defaults");
    }
}
static int store_error(int s) { return s>=3 && s!=7; }
static const char *store_summary(void)
{
    if (store_error(bi_store_rx)) return bi_store_note(bi_store_rx);
    if (store_error(bi_store_net) || store_error(bi_store_mem))
        return BI("部分未保存","Partially saved");
    if (bi_store_net==2 || bi_store_mem==2) return bi_store_note(2);
    return bi_store_note(bi_store_rx);
}
void app_power_page(int run,int network,int memories)
{
    gfx_overlay_off();
    gfx_fill(BG);
    /* POWER symbol, optically aligned with the single quiet status line. */
    for (int y=-21;y<=21;y++) for (int x=-21;x<=21;x++) {
        int r=x*x+y*y;
        if (y<0 && x>=-7 && x<=7) continue;
        int d=r<344?344-r:r-344;
        if (d<85) gfx_fb[(88+y)*LCD_W+240+x]=aa_mix(ACC,BG,d<45?15:(85-d)*15/40);
    }
    aa_rrect(238,64,5,24,2,ACC,ACC,BG);
    bi_string(0,LCD_W,154,23,FG,1,BI("正在关机","Powering off"));
    const char *note=run<0 ? BI("正在保存设置","Saving settings"):
        run==1 && store_error(memories) && store_error(network)?BI("部分设置未保存","Some settings not saved"):
        run==1 && memories>1 && memories!=7?BI("信道存档未保存","Channels not saved"):
        run==1 && (network==0 || network==1 || network==7) ?
          BI("设置已保存到 TF 卡","Settings saved to TF"):
        run==1 && network>1 ? BI("网络设置未保存","Network settings not saved"):
          bi_store_note(run);
    bi_string(8,464,188,13,(run>2 && run!=7) || (network>=2 && network!=7) || (memories>=2 && memories!=7)?AMBER:DIM,1,note);
    gfx_present(0,0,LCD_W,LCD_H);
}
/* Only localize firmware status. Never rewrite RDS, callsigns or data. */
static void bi_live_message(char *s,int cap)
{
    if (streq(s,"settings saved")) {
        snprintf_(s,cap,"%s",store_summary());
        return;
    }
    if (!bi_zh || !*s) return;
    const char *z=0;
    if (streq(s,"RX FAILED: sub-CPU")) z="原厂子控未就绪";
    else if (streq(s,"MUTE off")) z="取消静音";
    else if (streq(s,"MUTE")) z="已静音";
    else if (streq(s,"scope 3D waterfall")) z="3D 瀑布图";
    else if (streq(s,"scope 2D spectrum + waterfall")) z="2D 频谱和瀑布图";
    else if (prefix(s,"scope REF ")) { snprintf_(s,cap,"参考电平 %d dB",rad_scope_ref); return; }
    else if (prefix(s,"3D speed ") || prefix(s,"waterfall speed ")) {
        snprintf_(s,cap,"%s速度 %s 行",rad_scope3d?"3D":"瀑布图",rad_speed_text(rad_scope3d?rad_3d_speed:rad_wf_speed)); return;
    }
    else if (streq(s,"peak needle on")) z="峰值指针已开";
    else if (streq(s,"peak needle off")) z="峰值指针已关";
    else if (streq(s,"receiver starting ...")) z="接收启动中";
    else if (streq(s,"PBT clear")) z="已重置 PBT";
    else if (streq(s,"PBT knob: WIDTH")) z="PBT 带宽";
    else if (streq(s,"PBT knob: SHIFT")) z="PBT 偏移";
    else if (streq(s,"SPLIT off")) z="异频已关";
    else if (streq(s,"RIT off")) z="RIT 已关";
    else if (streq(s,"dTX off")) z="dTX 已关";
    else if (streq(s,"RIT / dTX shift set")) z="微调偏移已设";
    else if (streq(s,"CLR: RIT / dTX are off")) z="RIT 与 dTX 已关";
    else if (streq(s,"RIT: the receiver is off")) z="接收已关闭";
    else if (streq(s,"MULTI: nothing to set on this screen")) z="当前页面不可调整";
    else if (prefix(s,"Tuning step ")) { snprintf_(s,cap,"调谐步进 %s",rad_step_text(rad_step)); return; }
    else if (contains(s,"not a frequency of this receiver")) z="超出接收频率范围";
    if (z) snprintf_(s,cap,"%s",z);
}
/* RUNNING is independent of SQL, manual mute and the OTA proof bit. */
static const char *bi_audio_note(void)
{
    if (rad_tx_st==2) return 0;
    if (rad_rx_stopped())
        return BI("接收已关闭","Receiver is off");
#if O705_RX_BENCH
    if (!o705_sub_plan(rad_hz)) return BI("无法调谐","No LO plan");
#endif
    if (rad_on && (mif_held() || app_m.st.rx==O705_RX_HELD))
        return BI("等待接收","RX hold");
    if (!rad_on || app_m.st.rx!=O705_RX_RUNNING) return BI("接收未就绪","RX not ready");
    if (rad_muted) return BI("已静音","Muted");
    if (!rad_af) return BI("音量为零","AF zero");
    return 0;
}
/* The visible caption owns its hit target. When a notice replaces a control,
 * do not leave an invisible action beneath that notice. */
static int home_info_action;
int bi_status_action(int x,int held)
{
    if (!home_info_action) return A_NONE;
    if (x<269) return held?A_AGC_OFF:A_AGC_NEXT;
    if (home_info_action==A_PRE && held) return A_ATT;
    return home_info_action;
}
#include "bi_status.inc"
static void info(struct uiw *w,int full)
{
    char a[96],b[96],head[32];
    ui_bind_text(B_RDS,1,a,sizeof a);
    ui_bind_text(B_RDS,0,b,sizeof b);
    if (rad_mode==MIF_WFM && (streq(b,"RDS: no RDS") || streq(b,"RDS: receiving"))) b[0]=0;
    /* A new shift is sent to both B_MSG and B_VFOIND. Retain the
       persistent indicator, including SPLIT / REC / XFC on the same row.
       A received RDS string must never be interpreted as a control notice. */
    int notice=a[0] && rad_msg[0] && streq(a,rad_msg) && ms_now()-rad_msg_t<5000u;
    if (notice && (streq(a,ui_scr_name[ui_cur]) || streq(a,"MUTE") || streq(a,"MUTE off"))) a[0]=0;
    if (notice && (rad_rit || rad_dtx) && contains(b,a) && streq(a,rad_rit_text())) a[0]=0;
    if (notice) bi_live_message(a,sizeof a);
    if (notice && prefix(a,"tuned from the scope to ")) {
        uint64_t hz=rad_disp_hz(); uint32_t k=hz/1000u;
        snprintf_(a,sizeof a,"%s  %u.%03u.%03u",BI("频谱","Scope"),k/1000,k%1000,(unsigned)(hz%1000));
    }
    const char *audio=bi_audio_note();
    uint16_t c=FG;
    home_info_action=A_NONE;
#if BI_OWNER_BENCH
    /* An active local PTT refusal has the same priority in both languages.
       Do not obscure it with mute or a second line repeating the lock. */
    if (notice && a[0] && rad_tx_st!=2) {
        const char *block=rad_ptt_setup_block();
        if (block && streq(a,block)) { b[0]=0; audio=0; c=AMBER; }
        else if (rad_on && app_m.st.rx==O705_RX_RUNNING && (streq(a,"接收未就绪") || streq(a,"RX not ready"))) a[0]=0;
    }
#endif
    if (audio) {
        snprintf_(a,sizeof a,"%s",audio); b[0]=0; c=AMBER;
    } else if (!a[0] && !b[0]) {
#if BI_OWNER_BENCH
        if (owner_dv_selected()) {
            const struct voice_info *rx=&ov_status.rx;
            int recent=ov_status.mode==dv_mode && ov_status.hz==rad_hz &&
                       rx->frames && (uint32_t)(ms_now()-ov_status.last_ms)<2500u;
            if (rad_tx_st==2) {
                if (dv_mode==VDMR) snprintf_(a,sizeof a,"ID %u   TG %u",dv_cfg.id,dv_cfg.group);
                else if (dv_mode==VP25 || dv_mode==VNX) {
                    const struct voice_config *q=&ov_direct[dv_mode-VP25];
                    snprintf_(a,sizeof a,"ID %u   TG %u",q->id,q->group);
                } else snprintf_(a,sizeof a,"%s   %s",owner_dv_name(),dv_cfg.call);
                snprintf_(b,sizeof b,"TX   %d%%",rad_tx_pct);
            } else if (recent && dv_mode==VDMR) {
                snprintf_(a,sizeof a,"ID %u   %s %u",rx->source,rx->kind==2?"ID":"TG",rx->target);
                if (rx->format==3 || rx->format==4) snprintf_(b,sizeof b,"CC %u   TS %u",rx->code,rx->format-2);
                else snprintf_(b,sizeof b,"CC %u   DMR",rx->code);
            } else if (dv_mode>=VP25) {
                if (recent) {
                    if(rx->source==0xffffffffu || rx->target==0xffffffffu)
                        snprintf_(a,sizeof a,"%s   RX",owner_dv_name());
                    else snprintf_(a,sizeof a,"ID %u   %s %u",rx->source,rx->kind==2?"ID":"TG",rx->target);
                    snprintf_(b,sizeof b,dv_mode==VP25?"NAC %03X":"RAN %02u",rx->code);
                } else snprintf_(a,sizeof a,"%s  %s",dv_mode==VP25?"P25 P1":"NXDN 48",owner_dv_status());
            } else if (recent) {
                snprintf_(a,sizeof a,"%s   %s",owner_dv_name(),rx->call[0]?rx->call:"--");
                if (dv_mode==VYSF) snprintf_(b,sizeof b,"DG-ID %02u",rx->code);
            } else {
                /* The 26 px info strip fits two rows of numeric caps. CJK
                   occupies the full 16 px. Use one centered baseline while
                   waiting so no glyph writes into the frequency underline. */
                if (ov_status.mode!=dv_mode || ov_status.hz!=rad_hz ||
                    (ov_status.state!=OV_READY && ov_status.state!=OV_INVALID))
                    snprintf_(a,sizeof a,"%s",owner_dv_status());
                else if (dv_mode==VDMR)
                    snprintf_(a,sizeof a,"TG %u   CC %u   TS %u",dv_cfg.group,(unsigned)dv_cfg.color,(unsigned)dv_cfg.slot);
                else if (dv_mode==VYSF)
                    snprintf_(a,sizeof a,"DG-ID %02u",(unsigned)dv_cfg.dgid);
                else snprintf_(a,sizeof a,"UR   %s",dv_cfg.dest);
            }
        } else
#endif
        if (aprs_on()) snprintf_(a,sizeof a,"%s   %u",BI("1200 Bd   收包","1200 Bd   RX"),(unsigned)aprs_hist_n);
        else if (rad_tx_st==2) snprintf_(a,sizeof a,"%s   %d%%",BI("发射功率","RF power"),rad_tx_pct);
        else {
            ui_bind_text(B_AGCV,0,head,sizeof head);
            if (!rad_agc && bi_zh) snprintf_(head,sizeof head,"AGC关");
            if (rad_mode==MIF_WFM) {
                snprintf_(a,sizeof a,"AF %d%%",rad_percent(rad_af));
                home_info_action=A_KNOB_NEXT;
            } else if (rad_nr || ui_cur==SC_SCOPE) {
                snprintf_(a,sizeof a,"%s",rad_nr?"NR":BI("降噪关","NR OFF"));
                home_info_action=A_NR;
            } else {
                const char *pre=rfp_att()?BI("衰减","ATT"):rfp_preamp()==2?BI("前放 2","P.AMP 2"):
                    rfp_preamp()?BI("前放 1","P.AMP 1"):BI("前放关","P.AMP OFF");
                snprintf_(a,sizeof a,"%s",pre);
                home_info_action=A_PRE;
            }
        }
    }
    if (a[0] && b[0]) {
        for (const char *p=a;*p;p++) if ((unsigned char)*p>=128) {
            /* A translated status temporarily owns the entire line. */
            b[0]=0;break;
        }
    }
    uint32_t key=hash(hash(c,a)^0xa071u,b);
    if (home_info_action) key=hash(key,head);
    int analog_normal=ui_cur==SC_ANALOG && home_info_action;
    if (analog_normal) {
        key^=rad_af|(rad_sql<<8)|(rad_tx_pct<<16);
        home_info_action=A_NONE;
        key^=0x40000000u;
    }
    static uint32_t previous,changed;
    static unsigned pages;
    uint32_t now=ms_now();
    if (key!=previous || !pages) {
        previous=key; changed=now; pages=1;
    }
    unsigned page=pages>1 ? ((now-changed)/2400u)%pages : 0;
    if (!dirty(w,full,key^(page*2654435761u))) return;
    gfx_rect(w->x,w->y,w->w,w->h,BG);
    if (ui_cur==SC_ANALOG) {
        /* One quiet row. The gain and preamp controls already live below
           the scope. Never route this caption through MAIN hit targets. */
        if (analog_normal) {
            char status[42];
            snprintf_(status,sizeof status,"AF %d%%     SQL %d%%     RF %d%%",
                      rad_percent(rad_af),rad_percent(rad_sql),rad_tx_pct);
            bi_string(8,464,126,11,DIM,1,status);
        } else if (*a && *b && text_width(a,11)<293 && text_width(b,11)<155) {
            bi_string(10,293,126,11,c,0,a);
            bi_string(314,156,126,11,DIM,2,b);
        } else {
            char line[96];unsigned n=0;
            for(int i=0;i<2;i++) {
                const char *start=i?b:a;
                while(*start) {
                    const char *next=bi_line(line,sizeof line,start,458,11);
                    if(next==start) break;
                    if(n++==page) bi_string(10,460,126,11,c,1,line);
                    start=next;
                }
            }
            pages=n?n:1;
        }
    } else if (home_info_action) {
        bi_string(164,105,96,13,FG,1,head);
        gfx_rect(269,83,1,13,RULE);
        bi_string(270,104,96,13,home_info_action==A_NR && rad_nr?ACC:FG,1,a);
    } else pages=caption_draw(w,a,b,c,page);
}
static const char *ota_state(void)
{
    static const char *const codes[][3]={
#if defined(BI_FLOW_LAB) || defined(BI_LAN_REPLAY) || defined(BI_FIELD31)
        {"reboot","正在重启","Restarting"},{"rescue","检查 BIRESC.BIN","Check BIRESC.BIN"},
#endif
        {"idle","等待检查","Idle"},{"check","检查中","Checking"},{"auth","验证签名","Checking signature"},{"ready","可下载","Ready"},
        {"download","下载中","Downloading"},{"verify","校验中","Verifying"},{"backup","备份旧版","Backing up"},
        {"compare","核对备份","Checking backup"},{"backed","备份完成","Backup verified"},
        {"partial","临时包冲突","Partial conflict"},{"missing","未找到更新包","No TF package"},{"exists","请核验卡内包","Check TF package"},
        {"space","卡空间不足","TF space low"},{"timeout","超时","Timed out"},
        {"cancelled","已取消","Cancelled"},{"noTF","未插卡","No TF card"},{"noWiFi","无线未连接","No Wi-Fi"},
        {"noUTC","未校时","No UTC"},{"power","供电不足","Check power"},{"busy","忙","Busy"},
        {"boot","引导不兼容","Check Boot"},{"source","未配置来源","No trusted feed"},
        {"signature","签名无效","Bad signature"},{"incompatible","不兼容","Incompatible"},
        {"noLAN","未找到 LAN","LAN not found"},{"noFeed","未找到更新包","No channel file"},{"network","网络错误","Network error"},{"file","卡读写失败","TF error"},
        {"corrupt","包损坏","Corrupt file"},{"current","已是最新版","Up to date"}};
    for (int i=0;i<COUNT(codes);i++)
        if (streq(codes[i][0],bi_ota_status)) return codes[i][bi_zh?1:2];
    return bi_ota_status;
}
int bi_ota_busy(void)
{
    return streq(bi_ota_status,"auth") || streq(bi_ota_status,"check") || streq(bi_ota_status,"download") ||
        streq(bi_ota_status,"verify") || streq(bi_ota_status,"backup") || streq(bi_ota_status,"compare");
}
static void update_list(struct uiw *w,int full)
{
    static const char *const labels[][2]={
        {"检查更新","Check for updates"},{"下载并备份","Download & back up"},{"卡内更新包","TF package"},
        {"进度","Status"},{"引导更新","Boot update"}};
    uint32_t h=hash(hash(hash(hash(1,bi_ota_status),bi_target),bi_percent),bi_beta)^rad_sel;
    if (!dirty(w,full,h)) return;
    int ready=streq(bi_ota_status,"ready"), busy=bi_ota_busy(), run=busy && !streq(bi_ota_status,"check") && !streq(bi_ota_status,"auth");
    int pct=0;
    for (const char *p=bi_percent;*p>='0' && *p<='9';p++) pct=pct*10+*p-'0';
    if (pct>100) pct=100;
    char stat[60];
    if (run) snprintf_(stat,sizeof stat,"%s   %d%%",ota_state(),pct);
    else snprintf_(stat,sizeof stat,"%s",ota_state());
    int beta=bi_beta[0]=='1';
    char offer[32];
    snprintf_(offer,sizeof offer,"%s%s",beta?"Beta  ":"",bi_target);
    #if BI_LAN_OWNER
    const char *link=beta?"Wi-Fi   LAN   Beta":"Wi-Fi   LAN";
#else
    const char *link=beta?"Wi-Fi   Beta":"Wi-Fi";
#endif
    const char *v[]={link,bi_target[0]?offer:BI("请先检查","Check first"),
                    BI("校验并备份","Verify & back up"),stat,BI("单独维护","Separate update")};
    gfx_rect(w->x,w->y,w->w,w->h,BG);
    for (int i=0;i<5;i++) {
        int y=w->y+39*i, disabled=i==4 || (i==1 && !ready) || (busy && i<3);
        gfx_rect(8,y,464,38,i==rad_sel?BI_SEL:BUTTON);
        if (i==rad_sel) gfx_rect(8,y,3,38,ACC);
        bi_string(21,219,y+25,13,disabled?DIM:FG,0,labels[i][bi_zh?0:1]);
        bi_string(239,218,y+25,13,i==3?(ready || streq(bi_ota_status,"backed")?GREEN:
                  busy || streq(bi_ota_status,"idle")?ACC:AMBER):beta && !i?AMBER:i==1 && ready?ACC:DIM,2,v[i]);
        if (i==3 && run) {
            gfx_rect(21,y+32,436,3,EDGE);
            gfx_rect(21,y+32,436*pct/100,3,ACC);
        }
    }
}
int bi_list_layout(void)
{
    return (ui_cur==SC_MENU || (ui_cur==SC_GROUP && !bi_update_page())) &&
           !ui_scr[SC_MENU].sd && !ui_scr[ui_cur].sd;
}
#include "bi_sub.inc"
static void setting_list(struct uiw *w,int full)
{
    static const char *const display[]={"界面语言 / Language","背光亮度","主题色","主屏样式","S 表样式","自动亮度","空闲后调暗","调暗亮度","调暗后熄屏","抗锯齿","水平仪","GPS 信息"};
    static const char *const system[]={"系统更新","固件","接口","接收处理器","保存整机设置","引导菜单 (重启)","恢复原厂","重载布局","布局错误","充电状态","自动关机","CI-V 地址","CI-V 联动","USB 回显","解码推送","整机存档","网络设置","射频校准","触屏校准","存储信道"};
    static const char *const screens[]={"主屏","模拟表","双频"};
    int base=rad_menu_page*w->rows, n=rad_menu_count();
    char val[BI_MENU_ROWS][80]; const char *names[BI_MENU_ROWS];
    uint32_t h=rad_sel+128*base+4096*n;
    for (int i=0;i<w->rows && base+i<n;i++) {
        int j=base+i;
        char *v=val[i];
        names[i]=bi_sub_label(rad_menu_item(j));
        rad_menu_val(j,v,sizeof val[i]);
        if (set_grp!=PORT_FT && set_grp!=PORT_VOICE) bi_sub_value(j,v,sizeof val[i]);
        const char *value=0;
        if (bi_display_page()) {
            if (bi_zh && j<COUNT(display)) names[i]=display[j];
            if (j==0) {
                names[i]=BI("界面语言 / Language","Language / 语言");
                value=BI("简体中文","English");
            }
            else if (bi_zh && j==3) value=screens[ui_home==SC_ANALOG?1:ui_home==SC_DUAL?2:0];
            else if (bi_zh && j==9) value=rad_aa?"开":"关";
            else if (j==10 || j==11) value=BI("打开","Open");
        } else if (bi_system_page()) {
#if BI_USB_ONESHOT
            /* The USB row has its own translated label and dynamic value. */
            if (j==1) j=-1;
            else if (j>1) --j;
#endif
            if (bi_zh && j>=0 && j<COUNT(system)) names[i]=system[j];
            if (j==0) value=BI("检查更新","Check");
            if (j==3) {
                value=rad_own_dsp()?app_dsp_name():"ICOM";
                if (bi_zh && contains(value," (built in)")) {
                    int k=0;
                    while (value[k] && value[k]!=' ' && k<32) { v[k]=value[k]; k++; }
                    snprintf_(v+k,sizeof val[i]-k," (内置)");
                    value=0;
                }
            }
            if (j==4) {
                if (!bi_zh) names[i]="Save radio settings";
                value=store_summary();
            }
        }
        if (value) snprintf_(v,sizeof val[i],"%s",value);
        h=hash(hash(h,names[i]),v);
    }
    if (!dirty(w,full,h)) return;
    for (int i=0;i<w->rows;i++) {
        int j=base+i,y=w->y+i*48,sel=j==rad_sel;
        gfx_rect(w->x,y,w->w,48,j<n?EDGE:BG);
        if (j>=n) continue;
        gfx_rect(w->x,y,w->w,47,sel?BI_SEL:BI_ROW);
        if (sel) gfx_rect(w->x,y,3,47,ACC);
        int split=text_width(names[i],13)+text_width(val[i],13)>355;
        bi_string(22,372,y+(split?19:30),13,FG,0,names[i]);
        bi_string(22,372,y+(split?40:30),text_width(val[i],13)>370?11:13,sel?ACC:DIM,2,val[i]);
        m_radio_sample();
    }
}
/* Only the visual order changes. All existing group IDs remain stable.
 * Reserve unused rows explicitly, never bind or select a blank row. */
static const uint8_t groups[][BI_MENU_ROWS]={
    {G_DISPLAY,G_AUDIO,G_RX,G_SCOPE,G_BANDS},
#if BI_OWNER_BENCH
    {PORT_VOICE,PORT_FT,G_APRS,PORT_MAP,G_SPOT},
#else
    {PORT_FT,G_APRS,PORT_MAP,G_SPOT,G_HIDE},
#endif
    {G_DIAG,PORT_CW,PORT_SKIMMER,PORT_DIGI,PORT_PICTURE},
    {G_WLAN,G_BT,G_TIME,G_SYSTEM,G_HIDE},
    {G_METERS,G_CAL,G_EQ,G_HIDE,G_HIDE}
};
enum { BI_PAGES=COUNT(groups), BI_CELLS=BI_PAGES*BI_MENU_ROWS };
static const char *const section[BI_PAGES][2]={
    {"常用设置","General"},{"数字通信","Digital modes"},{"电键与解码","CW and decoders"},
    {"连接与系统","Links and system"},{"仪表与音效","Meters and EQ"}
};
void bi_menu_flip(int delta) { bi_menu_pick(((rad_menu_page+delta+BI_PAGES)%BI_PAGES)*BI_MENU_ROWS); }
int bi_group_at(int index)
{
    if ((unsigned)index>=BI_CELLS) return -1;
    int g=groups[index/BI_MENU_ROWS][index%BI_MENU_ROWS];
    return g==G_HIDE ? -1:g;
}
int bi_menu_index(int group)
{
    if(group>=0) for (int i=0;i<BI_CELLS;i++) if (bi_group_at(i)==group) return i;
    return -1;
}
void bi_menu_pick(int index)
{
    int dir=index<bi_menu_index(rad_sel)?-1:1;
    index%=BI_CELLS; if (index<0) index+=BI_CELLS;
    while(bi_group_at(index)<0) index=(index+dir+BI_CELLS)%BI_CELLS;
    rad_sel=bi_group_at(index); rad_menu_page=index/BI_MENU_ROWS;
    rad_ui_mark();
}
/* Count detents in visible items, even when several arrive at once. */
void bi_menu_turn(int delta)
{
    int at=bi_menu_index(rad_sel),dir=delta<0?-1:1;
    int count=0;
    for(int i=0;i<BI_CELLS;i++)count+=bi_group_at(i)>=0;
    for(delta%=count;delta;delta-=dir)
        do at=(at+dir+BI_CELLS)%BI_CELLS; while(bi_group_at(at)<0);
    bi_menu_pick(at);
}
static void menu_arrow(int x,int y,int dy,uint16_t col)
{
    for (int i=0;i<11;i++) {
        gfx_rect(x-i,y+dy*i,4,3,col);
        gfx_rect(x+i,y+dy*i,4,3,col);
    }
}
/* Use the MENU rail. Four rows keep APRS shortcuts on the first page.
 * Draw in the main backbuffer, never depend on the previous sheet. */
#define PICK_X 8
#define PICK_Y 27
#define PICK_W 401
#define PICK_H 60
int owner_list_hit(int x,int y)
{
    if (x>=PICK_X && x<PICK_X+PICK_W && y>=PICK_Y && y<PICK_Y+4*PICK_H)
        return (y-PICK_Y)/PICK_H;
    if (x>=416 && x<472) {
        if (y>=27 && y<114 && rad_menu_count()>4) return 4;
        if (y>=121 && y<208 && rad_menu_count()>4) return 5;
        if (y>=223 && y<267) return 6;
    }
    return -1;
}
int owner_list_touch(int x,int y,int held)
{
    if (!owner_list_kind()) return 0;
    if (held) return 1;
    int k=owner_list_hit(x,y);
    if (k>=0 && k<4) {
        int i=4*rad_menu_page+k;
        if (i<rad_menu_count()) {rad_sel=i;rad_menu_do(i,1);}
    } else if (k>=4) ui_action(k==6 ? A_BACK : k==4 ? A_MENU_PREV : A_MENU_NEXT,0,0);
    return 1;
}
static void panel_key(int y,int h,int arrow)
{
    bi_k1(416,y,56,h,arrow?"":BI("返回","BACK"),13,0);
    if (arrow) menu_arrow(443,y+h/2-1-5*arrow,arrow,FG);
}
static const char *av_hint(void);
int owner_list_draw(int full)
{
    int kind=owner_list_kind();
    if (!kind) return 0;
    if (!rad_view_can) return 1;
    static uint32_t last;
    static const char *const quick[]={"APRS 收包记录","APRS 地图","APRS 消息","APRS 台站"};
    int n=rad_menu_count();
    if (n<=0) return 0;
    if ((unsigned)rad_menu_page>=(unsigned)((n+3)/4)) rad_menu_page=rad_sel=0;
    int first=4*rad_menu_page;
    char values[4][80],counter[16];
    const char *names[4];
    const char *reason=kind==2 ? av_hint() : 0;
    uint32_t sig=rad_sel+128*first+4096*kind;
    if(reason)sig=hash(sig,reason);
    for (int i=0;i<4 && first+i<n;i++) {
        int j=first+i;
        names[i]=kind==2 ? (j==2?"ATV":j?"SSTV":BI("气象传真","WEFAX")) :
            j<4 && bi_zh ? quick[j] : bi_sub_label(rad_menu_item(j));
        values[i][0]=0;
        if (kind==1 && j>=4) {
            rad_menu_val(j,values[i],sizeof values[i]);
            sub_value(bi_menu_value_kind(j),values[i],sizeof values[i]);
        }
        sig=hash(hash(sig,names[i]),values[i]);
    }
    if (!full && sig==last) return 1;
    last=sig;
    gfx_fill(BG);
    gfx_rect(0,23,480,1,RULE);
    m_radio_sample();
    bi_string(8,178,19,13,BI_HEADING,0,kind==2?BI("图像","PICTURE"):BI("快捷菜单","QUICK MENU"));
    snprintf_(counter,sizeof counter,"%d / %d",rad_menu_page+1,(n+3)/4);
    if (n>4) bi_string(190,100,19,13,BI_HEADING,1,counter);
    for (int i=0;i<4;i++) {
        int j=first+i,y=PICK_Y+i*PICK_H,active=j==rad_sel;
        if (j>=n) continue;
        gfx_rect(PICK_X,y,PICK_W,PICK_H,EDGE);
        uint16_t c=FG;
        gfx_rect(PICK_X,y,PICK_W,PICK_H-1,active?BI_SEL:BI_ROW);
        if (active) gfx_rect(PICK_X,y,3,PICK_H-1,ACC);
        for (int k=-6;k<=6;k++) gfx_rect(392-(k<0?-k:k),y+30+k,3,1,active?ACC:DIM);
        char id[5];snprintf_(id,sizeof id,"%02d",j+1);
        bi_string(20,26,y+36,13,active?ACC:DIM,1,id);
        const char *v=kind==2?(j==2?BI("模拟电视","Analog TV"):j?BI("慢扫描电视","Slow scan TV"):BI("气象传真","Weather fax")):values[i];
        if(kind==2 && !j)names[i]="WEFAX";
        int blocked=j==2 && reason;
        if(blocked)v=reason;
        int multi=*v && (text_width(names[i],15)+text_width(v,13)>287);
        bi_string(61,308,y+(multi?24:36),text_width(names[i],15)>304?13:15,c,0,names[i]);
        if (*v) bi_string(multi?61:369-text_width(v,13),multi?308:text_width(v,13),y+(multi?48:36),13,blocked?AMBER:active?ACC:DIM,multi?0:2,v);
    }
    if(n>4){panel_key(27,87,1);panel_key(121,87,-1);}
    panel_key(223,44,0);
    if (!full) gfx_present(0,0,480,272);
    return 1;
}
static int nav(struct uiw *w,int full)
{
    static const char *const tile[][2]={
      {"显示","Display"},{"音频","Audio"},{"收发","RX / TX"},{"频谱","Scope"},
      {"仪表","Meters"},{"波段","Bands"},{"",""},{"校准","Calibration"},
      {"系统","System"},{"电键","CW keyer"},{"均衡器","Equalizer"},{"无线网络","WLAN"},
      {"蓝牙","Bluetooth"},{"时间","Time"},{"上报","Spots"},{"APRS","APRS"},
      [PORT_PICTURE]={"图像","PICTURE"},{"数字解码","DIGI"},{"CW 解码","CW DECODE"},
      {"CW Skimmer","CW SKIMMER"},{"APRS 地图","APRS MAP"},{"FT8 / FT4 设置","FT8 / FT4"},{"数字语音","Digital voice"}};
    int page=bi_update_page();
    if (!page && ui_cur==SC_GROUP && w->type==W_LIST) { setting_list(w,full); return 1; }
    if (page && w->type==W_LIST) { update_list(w,full); return 1; }
    if (ui_cur==SC_MENU && w->type==W_LIST) {
        static const char *const hint[][2]={
          {"语言 / 主题色","Language / Color"},{"音量 / 录音","Level / Recorder"},{"步进 / 功率","Step / Power"},{"跨度 / 帧率","Span / FPS"},
          {"S / Po","S / Po"},{"选频 / 输入","Select / Enter"},{"",""},{"S 表校准表","S-meter table"},
          {"版本 / 更新","Version / Update"},{"练习 / 速度","Practice / Speed"},{"TX / RX","TX / RX"},{"Wi-Fi / TCP","Wi-Fi / TCP"},
          {"CI-V / PIN","CI-V / PIN"},{"GPS / NTP","GPS / NTP"},{"PSK / WSPR","PSK / WSPR"},{"信标 / 地图","Beacon / Map"},
          [PORT_PICTURE]={"SSTV / ATV / 气象传真","SSTV / ATV / WEFAX"},{"解码器列表","Decoders"},
          {"单路","Single signal"},{"四路试验","4 signals / Lab"},{"离线地图","Offline map"},{"呼号 / 网格","Call / Grid"},{"DMR / YSF / D-STAR","DMR / YSF / D-STAR"}};
        if (!dirty(w,full,rad_sel+32*rad_menu_page)) return 1;
        for (int i=0;i<BI_MENU_ROWS;i++) {
            int n=rad_menu_page*BI_MENU_ROWS+i,g=bi_group_at(n),y=w->y+i*48,sel=g==rad_sel;
            if (g<0) {gfx_rect(8,y,401,48,BG);continue;}
            int ordinal=1; for(int k=0;k<n;k++)ordinal+=bi_group_at(k)>=0;
            char id[5]; snprintf_(id,sizeof id,"%02d",ordinal);
            gfx_rect(8,y,401,48,EDGE);
            gfx_rect(8,y,401,47,sel?BI_SEL:BI_ROW);
            if (sel) gfx_rect(8,y,3,47,ACC);
            bi_string(20,26,y+30,13,sel?ACC:DIM,1,id);
            const char *name=tile[g][bi_zh?0:1],*summary=hint[g][bi_zh?0:1];
            if (g==9 && (rad_mode==MIF_CW || rad_mode==MIF_CWR)) {
                name=BI("电键 / 解码","CW");summary="KEYER / DECODE";
            }
            bi_string(61,155,y+31,15,FG,0,name);
            bi_string(200,169,y+30,13,sel?ACC:DIM,2,summary);
            for (int j=-6;j<=6;j++) gfx_rect(392-(j<0?-j:j),y+24+j,3,1,sel?ACC:DIM);
        }
        return 1;
    }
    if (w->type==W_KEY) {
        if (!page && (w->tap==A_MENU_PREV || w->tap==A_MENU_NEXT)) {
            if (dirty(w,full,1)) {
                int d=w->tap==A_MENU_NEXT?-1:1;
                surface(w,"",13,0);
                menu_arrow(w->x+w->w/2-1,w->y+w->h/2-1-5*d,d,FG);
            }
            return 1;
        }
        if (page && w->tap!=A_BACK) {
            /* One footer owner. In the inactive state the status is centred
             * over the last two cells, including the gap between them. */
            if (w->tap!=A_CFG_SAVE) return 1;
            int busy=bi_ota_busy();
#if defined(BI_FLOW_LAB) || defined(BI_LAN_REPLAY) || defined(BI_FIELD31)
            int ready=bi_install_ready(), restart=streq(bi_ota_status,"reboot");
            if (ready || restart) {
                if (!dirty(w,full,200+bi_hold_pct+200*restart)) return 1;
                gfx_rect(125,w->y,345,w->h,BG);
                bi_string(125,228,254,13,AMBER,1,restart?BI("请勿断电","Keep power on"):BI("重启安装 Open705","Install Open705"));
                surface(w,restart?BI("重启中","Rebooting"):bi_hold_pct==100?
                        BI("松开确认","Release"):BI("按住 2 秒","Hold 2 s"),13,1);
                gfx_rect(w->x+4,w->y+w->h-6,(w->w-8)*bi_hold_pct/100,3,ACC);
                return 1;
            }
#endif
            if (dirty(w,full,busy)) {
                struct uiw cancel=*w;
                cancel.x=125;
                gfx_rect(125,w->y,345,w->h,BG);
                if (busy) surface(&cancel,BI("取消任务","Cancel"),13,1);
                else bi_string(125,111,254,13,C(126,150,173),1,BI("取消任务","Cancel"));
                if (!busy && bi_lab[0]=='0') bi_string(242,228,254,13,AMBER,1,BI("安装未开放","Install locked"));
            }
            return 1;
        }
        if (dirty(w,full,1)) surface(w,BI("返回","BACK"),13,0);
        return 1;
    }
    if (w->type==W_LABEL) {
        const char *s=BI("菜单","MENU");
        if(ui_cur==SC_MENU && (unsigned)rad_menu_page<BI_PAGES) s=section[rad_menu_page][bi_zh?0:1];
        char counter[64];
        if (!page && ui_cur==SC_GROUP) {
            if ((unsigned)set_grp<COUNT(tile)) s=tile[set_grp][bi_zh?0:1];
            else {
                set_group_text(set_grp,counter,sizeof counter);
                for (char *p=counter;*p;p++) if (*p=='|') { *p=0; break; }
                s=counter;
            }
        }
        if (!page && w->bind==B_PAGE) {
            int pages=ui_cur==SC_MENU?BI_PAGES:(rad_menu_count()+4)/5;
            snprintf_(counter,sizeof counter,"%d / %d",rad_menu_page+1,pages); s=counter;
        }
        if (page && w->bind!=B_PAGE) {
            snprintf_(counter,sizeof counter,"%s   %s   %s  %s",BI("系统更新","Update"),bi_current,bi_pair,
                      bi_lab[0]=='1'?BI("测试","TEST"):"");
            s=counter;
        }
        if (w->bind==B_SAVED) {
            int af=ui_cur==SC_GROUP && set_grp==15 && rad_menu_page==2;
            int ft=ui_cur==SC_GROUP && set_grp==PORT_FT;
            int gain=ui_cur==SC_GROUP && set_grp==PORT_VOICE && !rad_menu_page && rad_sel==4;
            int direct=0;
#if BI_OWNER_BENCH
            direct=bi_direct_status();
#endif
            int status=direct?direct:gain?bi_gain_status:ft?owner_ft_status():af?bi_aprs_status:bi_display_page()?*bi_display_status:0;
            int network=ui_cur==SC_GROUP && (set_grp==11 || set_grp==12 || set_grp==17);
            int record=network?bi_store_net:bi_store_rx;
            if (bi_system_page() && (store_error(bi_store_net) || store_error(bi_store_mem)))
                record=store_error(record)?record:9;
            s=set_dirty?BI("正在保存","Saving"):
              record==9?store_summary():record>=3?bi_store_note(record):
              record==2?bi_store_note(2):
              network && record==1?BI("设置已保存","Settings saved"):
              status==1?BI("正在保存","Saving"):
              status==2 && direct?BI("设置已保存","Saved to TF"):
              status==2 && gain?BI("增益已保存","Saved to TF"):
              status==2 && ft?BI("FT 设置已保存","Saved to TF"):
              status==2 && af?BI("频率已保存","Saved to TF"):
              status==2?BI(bi_display_status==&bi_light_status?"背光已保存":
                           bi_display_status==&bi_theme_status?"主题色已保存":
                           bi_display_status==&bi_s_status?"S 表已保存":"语言已保存","Saved to TF"):
              status==3?BI("仅本次有效","Session only"):"";
        } else if (page && w->bind==B_PAGE) s=app_m.have_boot && app_m.boot.bl_version==0x100u?"Boot 0.1.0":"Wi-Fi";
        if (dirty(w,full,hash(1,s))) {
            gfx_rect(w->x,w->y,w->w,w->h,BG);
            int right=w->bind==B_SAVED || (w->bind==B_PAGE && page);
            /* Centre the page number independently. A status string must
               never run into it or lose its final letter on small labels. */
            int size=text_width(s,13)>w->w?11:13;
            bi_string(w->x,w->w,17,size,right?DIM:BI_HEADING,right?2:w->bind==B_PAGE?1:0,s);
        }
        return 1;
    }
    return 0;
}
#include "bi_scope.inc"
#include "bi_sheets.inc"
int bi_widget(struct uiw *w,int full)
{
    /* Overlay widgets retain the page below them as ui_cur. Dispatch them
       first or the VFO row painter will misinterpret their text and bounds. */
    if (bi_sub_widget(w,full)) return 1;
    if (gfx_fb==gfx_ovl) return 0;
    if (bi_scope_widget(w,full) || bi_sheet_widget(w,full)) return 1;
    if (bi_list_layout() || bi_update_page()) return nav(w,full);
    if (ui_cur==SC_APRS && w->bind==B_APRS && w->barg==0) {
        char header[90]; ui_bind_text(B_APRS,0,header,sizeof header);
        if (dirty(w,full,hash(1,header))) {
            gfx_rect(w->x,w->y,w->w,w->h,BG);
            if (prefix(header,"APRS   RX history")) {
                bi_string(8,146,18,13,ACC,0,BI("APRS  收包历史","APRS  RX history"));
                bi_string(151,321,18,11,FG,2,header+17);
            } else {
                struct aprs_rx_status r; aprs_rx_status(&r);
                char f[24]; rad_freq_text(rad_hz,f,sizeof f);
                snprintf_(header,sizeof header,"%s %s   %s   %u %s  %u %s%s",f,rad_mname[rad_mode%MIF_NMODES],
                    r.on?(r.dcd?"RX DCD":"RX"):BI("接收关","RX off"),(unsigned)aprs_db.nst,
                    BI("台","st"),r.frames,BI("包","pk"),aprs_on_freq()?"":"  QSY");
                bi_string(8,56,18,13,ACC,0,"APRS");
                bi_string(64,408,17,text_width(header,13)>405?11:13,FG,0,header);
            }
        }
        return 1;
    }
    if (w->type==W_NEEDLE || w->type==W_SEP) return 0;
    if (!ui_is_home(ui_cur) && ui_cur!=SC_SCOPE &&
        (!(ui_cur==SC_BAND || ui_cur==SC_MODE || ui_cur==SC_FIL) || w->y>=76)) return 0;
    if (w->type==W_SCOPE) return 0;
    if (w->tap==A_METER_SEL || (w->tap==A_SCREEN && w->targ==SC_GPS)) return 1; /* voltage shortcut, painted in the live status row */
    if (w->type==W_METER) { if (full) bi_meter(1); return 1; }
    if (w->type==W_FREQ) {
        uint64_t f=rad_disp_hz();
        uint32_t k=(uint32_t)f^(uint32_t)(f>>32)^((uint32_t)rad_step*1000003u)^(rad_on+2*mif_held());
        if (dirty(w,full,k)) bi_freq(-2);
    } else if (w->bind==B_UTC) top(w,full,0);
    else if (w->bind==B_RDS) info(w,full);
    else if (w->bind==B_VFO) {
        if (dirty(w,full,rad_vfo)) {
            gfx_rect(w->x,w->y,w->w,w->h,BG);
            int base=w->y+(w->y==76 && w->h==26?20:19);
            gfx_rect(w->x,base-13,1,13,RULE);
            bi_string(w->x,w->w,base,13,FG,1,rad_vfo?"VFO B":"VFO A");
        }
    } else {
        char t[24];
        ui_bind_text(w->bind,w->barg,t,sizeof t);
        if (dirty(w,full,hash(1,t))) surface(w,t,19,
            (ui_cur==SC_MODE && w->bind==B_MODE) || (ui_cur==SC_FIL && w->bind==B_FILW));
    }
    return 1;
}
#include "bi_atv.inc"
