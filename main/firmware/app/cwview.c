/* open705 product firmware - the CW decoder's view on the DIGI screen (owner 2026-12-19: CW Skimmer style).
 *
 * In CW the DIGI screen's decode list (W_DECO of ui/DIGI.LAY, dgview.c hands it over) shows one ROW PER SIGNAL (dg.h
 * dg_cw_rows, by audio frequency): frequency (RF kHz when the dial is known, else the audio Hz), WPM, SNR, then the station's
 * text, its newest characters at the right edge (older ones scroll out to the left). A row silent for dg_cw_dim_ms is dimmed,
 * after dg_cw_drop_ms it goes. A tap on a row = listen to that station: the dial moves so that its tone lands on the
 * receiver's CW pitch (MENU > CW > pitch; the rows follow), and the list shows that station's whole text kept (up to
 * DG_CWTEXT - 1 characters), wrapped; a tap there = the rows again. The classic engine (one signal) shows the same way.
 * Self-contained: dgview.c calls cwv_draw / cwv_tap / cwv_clear only. */
#include "app.h"
#include "ui.h"
#include "dg.h"

uint32_t cwv_taps, cwv_tuned;               /* (tests) taps on rows, tunes made */
int32_t  cwv_last_dhz;                      /* (tests) the last tune's dial step */
uint32_t cwv_open_id;                       /* the station whose whole text is shown, 0 = the rows */
uint32_t cwv_rows_drawn, cwv_dimmed;        /* (tests) rows on the screen at the last draw, of them dimmed */

static uint32_t h32(uint32_t h, uint32_t v) { return (h ^ v) * 16777619u; }

/* the longest tail of s that fits w pixels */
static const char *tail_fit(const char *s, int len, int w)
{
    int lo = 0, hi = len;                   /* (binary search on the start: widths grow as the start moves left) */
    while (lo < hi) { int m = (lo + hi) / 2; if (uf_width(F_SMALL, s + m) <= w) hi = m; else lo = m + 1; }
    return s + lo;
}

static void row_head(const struct dg_cwrow *r, char *o, int cap)
{
    if (r->rf_hz) snprintf_(o, cap, "%u.%02u %2u wpm %3d", r->rf_hz / 1000u, r->rf_hz % 1000u / 10u, r->wpm, r->snr);
    else snprintf_(o, cap, "%4u Hz %2u wpm %3d", r->hz, r->wpm, r->snr);
}

static void draw_open(struct uiw *w, const struct dg_cwrow *r, int rows, int rh)
{
    char t[48];
    const char *p = r->text;
    int y = w->y, k, cap = uf_cap(F_SMALL);
    row_head(r, t, sizeof t);
    gfx_rect(w->x, y, w->w, rh - 1, ui_pal[K_SHADE]);
    uf_text(F_SMALL, w->x + 4, y + (rh - cap) / 2 + cap, ui_pal[K_ACCENT], UF_BLEND, t);
    bi_string(w->x+w->w-132,124,y+(rh+13)/2-1,13,ui_pal[K_DIM],2,bi_zh?"返回列表":"All stations");
    /* the whole text wrapped, its end on the last line */
    {
        int len = r->len, lines = 0, start[DG_CWTEXT];
        while (len > 0 && lines < DG_CWTEXT) {      /* lines from the end backwards */
            char cut[DG_CWTEXT];                          /* (tail_fit measures to the NUL: the text cut at len) */
            const char *s;
            memcpy(cut, r->text, (unsigned)len); cut[len] = 0;
            s = r->text + (tail_fit(cut, len, w->w - 8) - cut);
            int st = (int)(s - r->text);
            if (st > 0 && r->text[st - 1] != ' ') { int q = st; while (q < len && r->text[q] != ' ') q++; if (q < len - 1) st = q + 1; }   /* (at a word) */
            if (st >= len) st = len - 1;
            start[lines++] = st; len = st;
        }
        for (k = 0; k < rows - 1 && k < lines; k++) {
            int i = (lines - 1) - ((lines > rows - 1 ? lines - (rows - 1) : 0) + k), e = i == 0 ? r->len : start[i - 1];
            char ln[DG_CWTEXT];
            int n = e - start[i];
            memcpy(ln, p + start[i], (unsigned)n); ln[n] = 0;
            uf_text(F_SMALL, w->x + 4, w->y + (k + 1) * rh + (rh - cap) / 2 + cap, ui_pal[K_TEXT], UF_BLEND, ln);
        }
    }
}

void cwv_draw(struct uiw *w, int full)
{
    const struct dg_cwrow *r[DG_CWROWS];
    int n = dg_cw_rows(r, DG_CWROWS), rows = w->rows > 0 ? w->rows : 1, rh = w->h / rows, k, cap = uf_cap(F_SMALL), dim = 0;
    uint32_t now = ms_now(), h = h32(h32(2166136261u, (uint32_t)rad_theme), cwv_open_id);
    const struct dg_cwrow *open = 0;
    char t[48];
    for (k = 0; k < n; k++) {
        int d = now - r[k]->last_ms > dg_cw_dim_ms;
        h = h32(h32(h32(h32(h, r[k]->id), r[k]->chars), (uint32_t)d), r[k]->hz);
        dim += d;
        if (r[k]->id == cwv_open_id) open = r[k];
    }
    if (cwv_open_id && !open) cwv_open_id = 0;
    if (!full && h == w->sig) return;
    w->sig = h;
    cwv_rows_drawn = (uint32_t)n; cwv_dimmed = (uint32_t)dim;
    if (!rad_view_can) return;
    gfx_rect(w->x, w->y, w->w, w->h, ui_pal[K_BG]);
    uf_clip(w->x, w->y, w->x + w->w, w->y + w->h);
    if (open) draw_open(w, open, rows, rh);
    else if (!n) {
        bi_string(w->x+8,w->w-16,w->y+19,13,ui_pal[K_DIM],0,bi_zh?"等待信号":"Waiting for CW");
        bi_string(w->x+8,w->w-16,w->y+42,13,ui_pal[K_DIM],0,bi_zh?"每路信号显示一行  轻触收听":"Tap a station to tune and read its text");
    }
    else for (k = 0; k < n && k < rows; k++) {
        const struct dg_cwrow *q = r[k];
        int y = w->y + k * rh, ty = y + (rh - cap) / 2 + cap, x0 = w->x + 150, d = now - q->last_ms > dg_cw_dim_ms;
        uint16_t c = d ? ui_pal[K_DIM] : ui_pal[K_TEXT];
        row_head(q, t, sizeof t);
        if (!(k & 1)) gfx_rect(w->x, y, w->w, rh - 1, ui_pal[K_SHADE]);
        uf_text(F_SMALL, w->x + 4, ty, d ? ui_pal[K_DIM] : ui_pal[K_ACCENT], UF_BLEND, t);
        uf_text(F_SMALL, x0, ty, c, UF_BLEND, tail_fit(q->text, q->len, w->x + w->w - 4 - x0));
        m_radio_sample();
    }
    uf_clip(0, 0, LCD_W, LCD_H);
}

/* a tap on the list: a row = tune it onto the CW pitch and show its whole text; on the whole text = the rows again */
void cwv_tap(struct uiw *w, int x, int y)
{
    const struct dg_cwrow *r[DG_CWROWS];
    int n = dg_cw_rows(r, DG_CWROWS), rows = w->rows > 0 ? w->rows : 1, rh = w->h / rows, k = (y - w->y) / (rh > 0 ? rh : 1);
    (void)x;
    cwv_taps++;
    if (cwv_open_id) { cwv_open_id = 0; w->sig = 0; rad_ui_mark(); return; }
    if (k < 0 || k >= n) return;
    {
        int32_t pitch = app_cwset.pitch ? (int32_t)app_cwset.pitch : 600, hz0 = r[k]->hz, dhz = hz0 - pitch;
        if (rad_mode==MIF_CWR) dhz=-dhz;
        cwv_open_id = r[k]->id;
        if (dhz) {                                  /* (the dial follows: dgview take() hands it to dg_set_dial) */
            rad_set_freq((uint32_t)((int32_t)rad_hz + dhz));
            dg_cw_rows_shift(hz0-pitch);
            cwv_tuned++; cwv_last_dhz = dhz;
        }
        rad_say("CW %d Hz  %s%d Hz", (int)hz0, dhz<0?"-":"+", (int)(dhz<0?-dhz:dhz));
    }
    w->sig = 0;
    rad_ui_mark();
}

void cwv_clear(void) { dg_cw_rows_clear(); cwv_open_id = 0; }

/* Open705CN. The default panel follows the original CW DECODE display,
 * sharing the top bar, tuning display, RF data and S meter with Home.
 * The four-track experimental reader has a separate, full screen view.
 * Extra Open705 engines still use the common settings store. */
#include "owner_cw.h"
#include "owner_digi.h"
extern int dgv_cweng, dgv_running;
extern uint64_t dgv_dial;
extern uint8_t rad_scope_bins[MIF_SCOPE_BINS];

#define CW_ZH(z,e) (bi_zh?(z):(e))
#define CW_BG (rad_theme==TH_DAY ? RGB(3,13,24) : ui_pal[K_BG])
#define CW_FG ui_pal[K_TEXT]
#define CW_ACC (rad_theme==TH_DAY ? RGB(59,240,235) : ui_pal[K_ACCENT])
#define CW_DIM ui_pal[K_DIM]
#define CW_EDGE ui_pal[K_KEYB]
#define CW_MARK ui_pal[K_CUR]
enum { CW_SINGLE, CW_MULTI, CW_ALT };
enum { POP_CLOSED, POP_SPEED, POP_FILTER, POP_LEVEL, POP_COLOR, POP_ENGINE };
static struct {
    uint8_t panel, picker, choice, page, hold, pop, channel, color;
    char frozen[384];
    uint32_t revision;
} cw_ui;
static struct dg_cw_cfg cset = {600,0,0,0,20};
static const uint8_t defaults[3][3]={{90,231,255},{0,255,0},{0,220,0}};
static uint8_t ink[3][3]={{90,231,255},{0,255,0},{0,220,0}};
/* Long-term operator adjustments, not the selected station or scrolling text. */
void owner_cw_pack(char *s,int cap)
{
    int n=snprintf_(s,cap,"rcw=v1;%u,%u,%u,%u,%u",(unsigned)cset.hz,(unsigned)cset.threshold,
            (unsigned)cset.filter,(unsigned)cset.speed,(unsigned)cset.wpm);
    for (int i=0;i<9 && n<cap;i++) n+=snprintf_(s+n,cap-n,",%u",(unsigned)ink[i/3][i%3]);
}
void owner_cw_apply(const uint32_t *v)
{
    cset.hz=v[0]; cset.threshold=v[1]; cset.filter=v[2]; cset.speed=v[3]; cset.wpm=v[4];
    for (int i=0;i<9;i++) ink[i/3][i%3]=v[i+5];
}
static uint16_t tone(int i) { return RGB(ink[i][0],ink[i][1],ink[i][2]); }
static int cw_mode(void) { return dgv_mode_index() == DG_CW-DG_FT8; }
int cwv_sub(void)
{
    if (cw_ui.panel == CW_ALT) return dgv_cweng ? DG_CW_CLASSIC : DG_CW_NEURAL;
    return cw_ui.panel == CW_MULTI ? DG_CW_SKIM : DG_CW_OWNER;
}
int cwv_active(void) { return ui_cur == SC_DIGI && cw_mode(); }
int cwv_picker(void) { return ui_cur == SC_GROUP && set_grp == 9 && cw_ui.picker; }
static void cw_change(void) { cw_ui.revision++; rad_ui_mark(); }
static void cw_reset_ui(void)
{
    cw_ui.page = cw_ui.hold = cw_ui.pop = 0;
    cw_ui.frozen[0] = 0;
    cw_change();
}
void cwv_screen(int from,int to)
{
    (void)from;
    if (to != SC_GROUP || set_grp != 9) cw_ui.picker = 0;
    /* Switching directly from receive to MAP, APRS, etc. also releases
     * the shared IQ ring. Keep the actual tuned dial and demodulator. */
    if (cw_mode() && (to==SC_APRS || to==SC_MAP || to==SC_PMR ||
                      to==SC_DATV || to==SC_FDV)) {
        if (dgv_running) { dg_stop(); dgv_running=0; }
        cw_reset_ui();
    }
    if (!cw_mode() || ui_is_home(to) || to == SC_SCOPE) {
        cw_ui.panel = CW_SINGLE;
        cw_reset_ui();
    }
}
void cwv_open(int panel)
{
    if (panel == 2) {
        if (rad_mode != MIF_CW && rad_mode != MIF_CWR) { owner_keyer_group(); return; }
        cw_ui.choice = 0;
        cw_ui.picker = 1;
        owner_keyer_group();
        cw_change();
        return;
    }
    cw_ui.picker = 0;
    cw_ui.panel = panel == 1 ? CW_MULTI : panel == 3 ? CW_ALT : CW_SINGLE;
    cw_reset_ui();
    cwv_clear();
    dg_owner_cfg(cset);
    owner_digi_open(DG_CW);
    rad_ui_fresh();
}

static void face(int x,int y,int width,int height,const char *label,int active)
{
    bi_k1(x,y,width,height,label,13,active);
}
static void key(int col,const char *label,int active)
{
    face(2+96*col,238,92,32,label,active);
}
static void picker_frame(void)
{
    int x=79,y=76;
    gfx_fill(CW_BG);
    gfx_rect(x,y,322,120,CW_EDGE);
    gfx_rect(x+1,y+1,320,118,CW_BG);
    gfx_rect(x+1,y+1,320,32,ui_pal[K_KEY]);
    bi_string(x,322,y+23,15,CW_ACC,1,CW_ZH("CW 功能","CW"));
    face(92,123,144,58,CW_ZH("电键","KEYER"),!cw_ui.choice);
    face(244,123,144,58,CW_ZH("解码","DECODE"),cw_ui.choice);
}

/* Single-signal AF small windows. History is chronological even when
 * collecting several input packets between successive LCD refreshes. */
static void scopes(const struct dg_cw_view *v)
{
    bi_string(288,96,153,11,CW_DIM,1,"AF 640 ms");
    bi_string(384,96,153,11,CW_DIM,1,"300-1250 Hz");
    for (int x=310;x<384;x+=22) gfx_rect(x,161,1,72,ui_pal[K_LINE]);
    for (int y=173;y<225;y+=24) gfx_rect(292,y,88,1,ui_pal[K_LINE]);
    if (!v) return;
    int peak = 1000;
    for (int i=0; i<80; i++) {
        if (v->wave[i][1] > peak) peak = v->wave[i][1];
        if (-v->wave[i][0] > peak) peak = -v->wave[i][0];
    }
    for (int x=0; x<88; x++) {
        const int16_t *w = v->wave[(v->head+x*80/88)%80];
        int high = w[1]*34/peak, low = w[0]*34/peak;
        gfx_rect(292+x,197-high,1,1+high-low,tone(1));
    }
    static const uint16_t palette[16]={
        0,0x0001,0x0004,0x0008,0x000f,0x0019,0x003f,0x023f,
        0x043f,0x053f,0x067f,0x07ff,0x07f4,0x8fe7,0xffe0,0xffb0};
    int prev=0;
    for (int x=0; x<88; x++) {
        int q=x*19*256/87, a=q>>8, b=a<19 ? a+1 : a, f=q&255;
        for (int y=0; y<33; y++) {
            const uint8_t *r=v->level[(v->next+32-y)%33];
            int k=(r[a]*(256-f)+r[b]*f+128)>>8;
            gfx_fb[(200+y)*480+388+x]=palette[k>>4];
            if (!y) {
                int t=k*36/255, hi=t>prev?t:prev,lo=t<prev?t:prev;
                gfx_rect(388+x,197-hi,1,hi-lo+1,tone(0));
                prev=t;
            }
        }
    }
    unsigned hz=cset.filter==2 ? cset.hz : v->hz;
    if (hz>=300 && hz<=1250) gfx_rect(388+(hz-300)*87/950,161,1,37,CW_MARK);
}

static void transcript(const char *t,int visible)
{
    /* Advance by complete lines using real glyph widths. Keep the newest
     * four even for long unbroken callsigns or a page held over a wrap. */
    int start[4]={0}, lines=1, width=0, i=0;
    for (; t[i]; i++) {
        char glyph[2]={t[i],0};
        int w=uf_width(F_BIG,glyph);
        if (width+w>274) { start[(lines++)%4]=i; width=0; }
        width+=w;
    }
    uf_clip(8,158,284,158+19*visible);
    int first=lines>visible ? lines-visible : 0;
    for (int j=first; j<lines && j<first+visible; j++) {
        int a=start[j%4], b=j+1<lines?start[(j+1)%4]:i;
        char line[128]; int n=b-a;
        if (n>(int)sizeof line-1) n=sizeof line-1;
        memcpy(line,t+a,n); line[n]=0;
        uf_text(F_BIG,8,174+(j-first)*19,tone(2),UF_BLEND,line);
    }
    uf_clip(0,0,480,272);
}
static void cw_colors(void)
{
    const char *names[3]={CW_ZH("频谱颜色","FFT Scope"),CW_ZH("波形颜色","Signal Wave"),CW_ZH("译文颜色","RX Text")};
    for (int j=0;j<3;j++) {
        char t[36];
        int y=158+j*20;
        if (j==cw_ui.color) gfx_rect(2,y,284,20,ui_pal[K_SEL]);
        bi_string(8,128,y+16,13,CW_FG,0,names[j]);
        gfx_rect(137,y+5,12,10,tone(j));
        snprintf_(t,sizeof t,"R%03u G%03u B%03u",(unsigned)ink[j][0],(unsigned)ink[j][1],(unsigned)ink[j][2]);
        bi_string(154,128,y+15,11,CW_FG,0,t);
    }
    gfx_rect(16,226,256,2,CW_DIM);
    gfx_rect(15+ink[cw_ui.color][cw_ui.channel],220,3,14,CW_MARK);
    for (int j=0;j<3;j++) key(j,j==0?"R":j==1?"G":"B",j==cw_ui.channel);
    key(3,CW_ZH("默认","DEF"),0); key(4,CW_ZH("完成","SET"),1);
}
static void popup(const struct dg_cw_view *v)
{
    const char *modes[3]={CW_ZH("自动","AUTO"),CW_ZH("锁定","LOCK"),CW_ZH("手动","MANUAL")};
    const char *filters[3]={CW_ZH("自动","AUTO"),CW_ZH("固定","FIX"),CW_ZH("宽带","WIDE")};
    const char *engines[3]={CW_ZH("原改版","DECODE"),"SKIMMER",dgv_cweng?"CLASSIC":"NEURAL"};
    int p=cw_ui.pop;
    char text[44];
    int hz=cset.filter==2?cset.hz:v?v->hz:0;
    if (p==POP_SPEED) snprintf_(text,sizeof text,"%s",CW_ZH("速度","SPEED"));
    else if (p==POP_FILTER) snprintf_(text,sizeof text,hz?"%s  %d Hz":"%s",CW_ZH("滤波器","FILTER"),hz);
    else if (p==POP_ENGINE) snprintf_(text,sizeof text,"%s",CW_ZH("解码器","DECODER"));
    else if (!cset.filter) snprintf_(text,sizeof text,"%s",CW_ZH("请先选择自动或固定","Select AUTO or FIX"));
    else snprintf_(text,sizeof text,"%s  %u",CW_ZH("门限","THRESH"),cset.threshold?(unsigned)cset.threshold:350u);
    gfx_rect(0,180,287,21,ui_pal[K_KEY]);
    bi_string(8,272,197,13,CW_ACC,0,text);
    for (int i=0;i<3;i++) {
        const char *name=p==POP_SPEED?modes[i]:p==POP_FILTER?filters[i]:p==POP_ENGINE?engines[i]:i==0?modes[cset.threshold?2:0]:i==1?"-":"+";
        int state=p==POP_SPEED ? i==1 && (!v||!v->wpm)?-1:cset.speed==i :
            p==POP_FILTER ? i==(cset.filter+2)%3 : p==POP_ENGINE ? i==cw_ui.panel : !cset.filter ? -1 : 0;
        face(2+96*i,203,92,32,name,state);
    }
}

static void decode_panel(const struct dg_cw_view *v)
{
    char num[32];
    int p=cw_ui.pop, page=cw_ui.page;
    const char *speed[] = {CW_ZH("自动","AUTO"),CW_ZH("锁定","LOCK"),CW_ZH("手动","MANUAL")};
    gfx_rect(0,137,480,135,CW_BG);
    gfx_rect(0,137,480,21,ui_pal[K_KEY]);
    gfx_rect(287,137,1,98,CW_EDGE); gfx_rect(383,137,1,98,CW_EDGE);
    bi_string(8,p==POP_COLOR?201:124,154,13,CW_ACC,0,
              p==POP_COLOR ? CW_ZH("CW 解码设置","CW DECODE SET") : CW_ZH("CW 解码","CW DECODE"));
    if (cw_ui.hold) bi_string(p==POP_COLOR?214:128,62,153,11,CW_MARK,p==POP_COLOR?2:1,CW_ZH("冻结","HOLD"));
    scopes(v);
    if (p==POP_COLOR) { cw_colors(); return; }
    int wpm=cset.speed?cset.wpm:v?v->wpm:0;
    if (wpm) snprintf_(num,sizeof num,"%d WPM",wpm); else snprintf_(num,sizeof num,"-- WPM");
    if (!cw_ui.hold) bi_string(128,79,153,11,CW_DIM,2,speed[cset.speed]);
    bi_string(209,72,153,11,CW_FG,2,num);
    if (cw_ui.hold) transcript(cw_ui.frozen,p?1:4);
    else if (v && v->length) transcript(v->text,p?1:4);
    else bi_string(8,270,174,13,CW_DIM,0,v?CW_ZH("等待信号","Waiting for CW"):CW_ZH("解码未就绪","Decoder unavailable"));
    if (page==2) {
        key(0,CW_ZH("门限","THRESH"),p==POP_LEVEL);
        key(1,CW_ZH("滤波","FILTER"),p==POP_FILTER);
        key(2,CW_ZH("速度","SPEED"),p==POP_SPEED);
        key(3,CW_ZH("调整","ADJ"),1);
        key(4,CW_ZH("完成","DONE"),0);
    } else {
        key(0,page?"< 2 >":"< 1 >",0);
        if (page) {
            key(1,"SKIMMER",0); key(2,CW_ZH("解码器","ENGINE"),p==POP_ENGINE); key(3,CW_ZH("调整","ADJ"),0);
        } else {
            key(1,CW_ZH("冻结/清除","HOLD/CLR"),cw_ui.hold);
            key(2,CW_ZH("调整","ADJ"),0);
            key(3,"TX MEM",-1);
        }
        key(4,CW_ZH("设置","SET"),0);
    }
    if (p) popup(v);
}

static const uint16_t sea[16]={
    0x0843,0x1047,0x184d,0x2154,0x21bb,0x0ada,0x0419,0x055e,
    0x165d,0x27b9,0x67b3,0xa7cd,0xefaa,0xff4c,0xff92,0xfffa};
static void mini_scope(void)
{
    gfx_rect(0,84,480,53,CW_BG);
    for (int x=0;x<480;x+=48) gfx_rect(x,84,1,36,ui_pal[K_LINE]);
    for (int y=84;y<120;y+=9) gfx_rect(0,y,480,1,ui_pal[K_LINE]);
    if (rad_scope && rad_scope_frames && rad_on) {
        int range=rad_range_db()*2;
        if (range<1) range=1;
        int last=0;
        for (int x=0;x<480;x++) {
            int i=x/2;
            int bin=rad_scope_bins[i];
            if ((x&1) && i<239) bin=(bin+rad_scope_bins[i+1]+1)/2;
            int v=(bin-rad_scope_floor)*35/range;
            if (v<0) v=0;
            if (v>35) v=35;
            for (int y=0;y<v;y++)
                gfx_fb[(119-y)*480+x]=aa_mix(CW_ACC,ui_pal[K_FILL],(y*10)/v);
            if (!x) last=v;
            int top=v>last?v:last;
            gfx_rect(x,119-top,1,1+top-(v<last?v:last),CW_ACC);
            last=v;
        }
    }
    gfx_rect(239,84,2,36,CW_MARK);
    char t[32];
    ui_bind_text(B_SCOPE_LO,0,t,sizeof t);
    bi_string(8,144,133,11,CW_DIM,0,t);
    ui_bind_text(B_SCOPE_HI,0,t,sizeof t);
    bi_string(328,144,133,11,CW_DIM,2,t);
    bi_string(150,180,133,11,CW_MARK,1,rad_scope?rad_span_text(rad_span):"--");
}
static void cw_header(void)
{
    char t[24]; ui_bind_text(B_FILW,0,t,sizeof t);
    bi_rx_head(rad_mode==MIF_CWR?"CW-R":"CW",t);
}
static void skim_frame(const struct dg_cw_view *v)
{
    const uint16_t base=CW_BG, dark=ui_pal[K_KEY];
    static const uint16_t lane[4]={0x5e3f,0x3fcf,0xfda9,0xe31f};
    char t[40];
    gfx_fill(base);
    gfx_rect(0,0,480,24,dark);
    bi_string(8,210,19,15,CW_ACC,0,"CW SKIMMER");
    uint64_t hz=rad_disp_hz();
    snprintf_(t,sizeof t,"%u.%03u.%03u MHz",(unsigned)(hz/1000000u),
              (unsigned)(hz/1000u%1000u),(unsigned)(hz%1000u));
    bi_string(221,206,18,13,CW_FG,2,t);
    bi_string(428,44,18,13,CW_ACC,2,!v || !v->blocks || mif_held() || !rad_on?"--":"RX");
    bi_string(8,177,42,13,CW_DIM,0,CW_ZH("音频瀑布","AUDIO WATERFALL"));
    bi_string(194,240,42,13,CW_DIM,0,CW_ZH("信号跟踪","CW TRACKS"));
    bi_string(420,52,42,11,CW_DIM,2,"WPM");
    gfx_rect(34,51,114,146,CW_EDGE);
    gfx_rect(35,52,112,144,0);
    gfx_rect(150,51,25,146,CW_EDGE);
    gfx_rect(151,52,23,144,0x0843);
    for (int i=0;i<5;i++) {
        snprintf_(t,sizeof t,"%d",500*(i+1));
        bi_string(0,31,183-30*i,11,CW_DIM,2,t);
    }
    if (v) for (unsigned y=0; y<144; y++) {
        unsigned q=((143-y)*5514190u+32768u)>>16;
        unsigned a=q>>8, b=a==47?a:a+1, f=q&255, level=0;
        uint16_t *dst=&gfx_fb[(52+y)*480+35];
        for (unsigned x=0;x<112;x++) {
            const uint8_t *p=v->columns[(v->head+x)%112];
            level=(p[a]*(256-f)+p[b]*f+128)>>8;
            dst[x]=sea[level>>4];
        }
        int n=level*21/255;
        gfx_rect(151,52+y,n,1,0x19d0);
        gfx_rect(151+n,52+y,1,1,0x6fdd);
        if (!(y&31u)) m_radio_sample();
    }
    for (int j=0; j<4; j++) {
        int y=48+47*j;
        gfx_rect(194,y,278,45,dark); gfx_rect(194,y,278,1,CW_EDGE);
        snprintf_(t,sizeof t,"%d",j+1);
        bi_string(202,20,y+17,13,CW_DIM,1,t);
        if (!v || !v->line[j].hz) {
            bi_string(238,106,y+17,13,CW_DIM,0,"-- Hz");
            bi_string(415,49,y+17,13,CW_DIM,2,"--");
            continue;
        }
        const struct dg_cw_line *l=&v->line[j];
        gfx_rect(194,y,3,45,lane[j]);
        int marker=195-((int)l->hz-200)*143/2400;
        if (marker>=52 && marker<=195) gfx_rect(175,marker,10,2,lane[j]);
        snprintf_(t,sizeof t,"%u Hz",(unsigned)l->hz);
        bi_string(238,126,y+17,13,CW_FG,0,t);
        snprintf_(t,sizeof t,"%u",(unsigned)l->wpm);
        bi_string(415,49,y+17,13,CW_FG,2,t);
        const char *tail=l->text;
        while (*tail && uf_width(F_LABEL,tail)>258) tail++;
        uf_text(F_LABEL,203,y+38,lane[j],UF_BLEND,tail);
    }
    bi_string(3,29,218,11,CW_DIM,1,"Hz");
    bi_string(35,112,218,11,CW_DIM,0,CW_ZH("较早","OLDER"));
    bi_string(35,112,218,11,CW_ACC,2,CW_ZH("当前","NOW"));

    face(2,238,236,32,CW_ZH("EXIT  返回","EXIT  Back"),0);
    face(242,238,236,32,CW_ZH("CW 解码","CW DECODE"),0);
}

static struct uiw alt_rows={.x=0,.y=84,.w=480,.h=153,.rows=9};
static void alt_frame(void)
{
    gfx_rect(0,84,480,188,CW_BG);
    cwv_draw(&alt_rows,1);
    key(0,CW_ZH("解码","DECODE"),0);
    key(1,"SKIMMER",0);
    key(2,dgv_cweng?"CLASSIC":"NEURAL",1);
    key(3,CW_ZH("清除","CLR"),0);
    key(4,CW_ZH("模式","MODE"),0);
}
int cwv_frame(int full)
{
    static uint32_t previous,previous_head,previous_body;
    int pick=cwv_picker();
    if (!pick && !cwv_active()) return 0;
    if (!rad_view_can) return 1;
    const struct dg_cw_view *v=dg_owner_view();
    if (!pick && dgv_running && rad_disp_hz()!=dgv_dial) {
        dgv_dial=rad_disp_hz();
        dg_set_dial(dgv_dial);
    }
    /* Split the continuous RF plot from the decoder and static keys.
       A changing sweep must not force a complete control panel redraw. */
    uint32_t now=ms_now(),head=h32(h32(rad_theme,bi_zh),rad_hz);
    head=h32(h32(h32(head,rad_mode),rad_fil),rad_step);
    head=h32(h32(head,rad_s_scale()),now/1000u);
    head=h32(head,rad_vfo+2*rad_af+512*rad_on+1024*mif_held());
    uint32_t body=h32(h32(cw_ui.revision,cw_ui.panel),v?v->blocks:0);
    body=h32(h32(body,rad_theme),bi_zh);
    if (cw_ui.panel==CW_ALT) body=h32(body,now/125u);
    uint32_t sig=h32(head,body);
    if (!pick && cw_ui.panel==CW_SINGLE) sig=h32(sig,rad_scope_frames);
    if (!full && sig==previous) return 1;
    previous=sig;
    int y0=0,y1=272;
    if (pick) picker_frame();
    else if (cw_ui.panel==CW_MULTI) skim_frame(v);
    else {
        if (full || head!=previous_head) { cw_header(); m_radio_sample(); }
        else y0=84;
        if (cw_ui.panel==CW_ALT) alt_frame();
        else {
            mini_scope();
            if (full || body!=previous_body) decode_panel(v);
            else y1=137;
        }
    }
    previous_head=pick || cw_ui.panel==CW_MULTI?~head:head;
    previous_body=body;
    if (!full) gfx_present(0,y0,480,y1-y0);
    return 1;
}

static int clamp(int n,int lo,int hi) { return n<lo?lo:n>hi?hi:n; }
static void cw_update(void) { dg_owner_cfg(cset); cw_change(); }
static void cw_choice(int i)
{
    const struct dg_cw_view *v=dg_owner_view();
    int p=cw_ui.pop;
    if (p==POP_SPEED) {
        int wpm=i==1 ? v ? v->wpm : 0 : app_cwset.wpm;
        if (i==1 && !wpm) return;
        cset.speed=i;
        cset.wpm=clamp(wpm?wpm:20,6,48);
        cw_ui.pop=POP_CLOSED;
    } else if (p==POP_FILTER) cset.filter=(i+1)%3;
    else if (p==POP_LEVEL && cset.filter) {
        if (!i) cset.threshold=cset.threshold ? 0 : 350;
        else cset.threshold=clamp((cset.threshold?cset.threshold:350)+(i==1?-250:250),350,9850);
    } else if (p==POP_ENGINE) { cwv_open(i==2?3:i); return; }
    cw_update();
}
int cwv_exit(void)
{
    if (cwv_picker()) { cw_ui.picker=0; return 0; }
    if (!cwv_active()) return 0;
    if (cw_ui.pop) cw_ui.pop=0;
    else if (cw_ui.page==2) cw_ui.page=1;
    else if (cw_ui.panel==CW_ALT && cwv_open_id) cwv_open_id=0;
    else return 0; /* caller pops the panel and restores its original menu selection */
    cw_change(); return 1;
}
int cwv_pick(void)
{
    if (cwv_picker()) {
        cw_ui.picker=0;
        if (cw_ui.choice) cwv_open(0);
        else rad_ui_fresh();
        return 1;
    }
    if (!cwv_active()) return 0;
    if (cw_ui.pop) cw_ui.pop=0;
    else rad_mpop_push();
    cw_change();return 1;
}
int cwv_knob(int a)
{
    if (cwv_picker()) { cw_ui.choice=(cw_ui.choice+a)&1; cw_change();return 1; }
    if (!cwv_active()) return 0;
    if (cw_ui.pop==POP_COLOR) {
        uint8_t *v=&ink[cw_ui.color][cw_ui.channel];
        *v=clamp(*v+a,0,255);
    } else if (cw_ui.pop==POP_FILTER) {
        cset.filter=2; cset.hz=clamp(cset.hz+10*a,300,1250);
    } else if (cw_ui.pop==POP_LEVEL && cset.filter) {
        cset.threshold=clamp((cset.threshold?cset.threshold:350)+250*a,350,9850);
    } else if (cw_ui.pop==POP_SPEED) {
        cset.speed=2; cset.wpm=clamp(cset.wpm+a,6,48);
    } else if (!cw_ui.pop) {
        if (rad_mpop) rad_mpop_turn(a);
        else if (rad_on) rad_multi_tune(a);
    }
    cw_update(); return 1;
}

static void cw_color_touch(int x,int y,int col)
{
    if (col>=0 && col<=2) cw_ui.channel=col;
    else if (col==3) memcpy(ink,defaults,sizeof ink);
    else if (col==4) cw_ui.pop=0;
    else if (x<287 && y>=158 && y<218) cw_ui.color=(y-158)/20;
    else if (x>=16 && x<272 && y>=218 && y<236) ink[cw_ui.color][cw_ui.channel]=x-16;
}
int cwv_cancel_drag(int x0,int y0,int x,int y)
{
    if (!cwv_picker() && !cwv_active()) return 0;
    if (cw_ui.panel==CW_MULTI && y0>=238 && !cwv_picker())
        return y<238 || y>=270 || x<2 || x>=478 || (x>=238 && x<242) || (x0<240)!=(x<240);
    if (x0>=98 && x0<190 && y0>=238 && y0<270 &&
        (x<98 || x>=190 || y<238 || y>=270)) return 1;
    return x-x0>12 || x0-x>12 || y-y0>12 || y0-y>12;
}
int cwv_touch(int x,int y,int is_long)
{
    if (cwv_picker()) {
        if (y>=123 && y<181 && ((x>=92 && x<236)||(x>=244 && x<388))) {
            cw_ui.choice=x>=244;
            cwv_pick();
        } else if (x<79 || x>=401 || y<76 || y>=196) ui_action(A_BACK,0,0);
        return 1;
    }
    if (!cwv_active()) return 0;
    if (x<0 || x>=480 || y<0 || y>=272) return 1;
    const struct dg_cw_view *v=dg_owner_view();
    if (cw_ui.panel==CW_MULTI) {
        if (y>=238 && y<270) { if (x>=242 && x<478) cwv_open(0); else if (x>=2 && x<238) ui_action(A_BACK,0,0); }
        else if (v && y>=48 && y<236 && x>=194 && x<472 && (y-48)%47<45) {
            const struct dg_cw_line *l=&v->line[(y-48)/47];
            if (l->hz && rad_on) {
                int dhz=(int)l->hz-(app_cwset.pitch ? app_cwset.pitch : 600);
                if (rad_mode==MIF_CWR) dhz=-dhz;
                if ((int)rad_hz+dhz>0) rad_set_freq((uint32_t)((int)rad_hz+dhz));
            }
        }
        return 1;
    }
    int col=y>=238 && y<270 && x%96>=2 && x%96<94 ? x/96 : -1;
    int p=cw_ui.pop, page=cw_ui.page;
    if (y<84) {
        if (y>=58 && y<82 && x>=8 && x<76) ui_action(A_SHEET,SC_DGMODE,0);
        else if (y>=58 && y<82 && x>=82 && x<150) rad_fil_next();
        else if (x>=164 && y>=24 && y<82) {
            int step=bi_freq(x);
            if (step) rad_step=step;
        }
    } else if (cw_ui.panel==CW_ALT) {
        if (col==0 || col==1) cwv_open(col);
        else if (col==2) {
            cwv_clear(); dgv_action(A_DG_MODE,2);
            rad_say("CW %s",dgv_cweng?"CLASSIC":"NEURAL");
        }
        else if (col==3) cwv_clear();
        else if (col==4) ui_action(A_SHEET,SC_DGMODE,0);
        else if (y>=84 && y<237) cwv_tap(&alt_rows,x,y);
    } else if (p==POP_COLOR) cw_color_touch(x,y,col);
    else if (y>=137 && y<158 && x>=128 && x<287) cw_ui.pop=p==POP_SPEED?0:POP_SPEED;
    else if (p && y>=203 && y<235 && x<288 && x%96>=2 && x%96<94) cw_choice(x/96);
    else if (y>=137 && y<236 && x>=288 && x<383) cw_ui.pop=p==POP_LEVEL?0:POP_LEVEL;
    else if (y>=137 && y<236 && x>=384) {
        if (p==POP_FILTER && cset.filter==2 && y>=158 && x>=388 && x<476) {
            cset.hz=300+((x-388)*95+43)/87*10;
            cw_update();
        } else cw_ui.pop=p==POP_FILTER?0:POP_FILTER;
    } else if (col>=0) {
        cw_ui.pop=0;
        if (page==2) {
            int panel=col==0?POP_LEVEL:col==1?POP_FILTER:col==2?POP_SPEED:0;
            if (col==4) cw_ui.page=0;
            else if (col==3) cw_ui.page=1;
            else if (panel!=p) cw_ui.pop=panel;
        } else if (!col) cw_ui.page^=1;
        else if (col==4) cw_ui.pop=POP_COLOR;
        else if (page) {
            if (col==1) cwv_open(1);
            if (col==2 && p!=POP_ENGINE) cw_ui.pop=POP_ENGINE;
            if (col==3) cw_ui.page=2;
        } else if (col==2) cw_ui.page=2;
        else if (col==1) {
            if (is_long) { dg_owner_clear(); cw_ui.hold=0; cw_ui.frozen[0]=0; }
            else if (v && (cw_ui.hold^=1)) memcpy(cw_ui.frozen,v->text,sizeof cw_ui.frozen);
        }
    } else cw_ui.pop=0;
    cw_change();return 1;
}
