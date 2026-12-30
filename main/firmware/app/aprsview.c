/* open705 product firmware - the APRS screens (docs/APRS.md 4): APRS (ui/APRS.LAY: the station list / the messages, a station's details)
 * and MAP (ui/MAP.LAY: the offline map of app/map.c with my position and the stations heard). GPL-3.
 * Entry: MPAD key (APRS; held: MAP), MENU > APRS > APRS screen / Map, tap=screen:APRS / MAP in any layout.
 * MAP: MULTI turns and the - / + keys zoom (the pack's zoom range; 2..16 without a pack), a drag pans, the arrow keys pan by a third,
 * ME centres on my position, a tap on a marker = its details on the map (tap elsewhere: closed). Map data (C) OpenStreetMap
 * contributors (ODbL), shown on the map. */
#include "app.h"
#include "ui.h"
#include "aprs.h"
#include "map.h"

enum { V_LIST, V_MSGS, V_HISTORY, V_MODE, V_CLEAR, V_QUICK, V_REVIEW };
enum { HIST_PAGE = 8, HIST_HEIGHT = 22 };
static struct aprs_hist_entry selected;
static void hist_row(const struct aprs_hist_entry *p,int y)
{
    char t[44],age[12],src[11],summary[96];
    if (p->utc) snprintf_(age,sizeof age,"%02u:%02u:%02u",p->utc/3600u%24u,p->utc/60u%60u,p->utc%60u);
    else snprintf_(age,sizeof age,"--:--");
    if (p->brg==0xffff) snprintf_(t,sizeof t,"%s",age);
    else snprintf_(t,sizeof t,"%s  %ukm %03u",age,p->dist_m/1000,p->brg);
    int n=0;
    const char *data=p->text;
    while (*data && *data!='>' && n<10) src[n++]=*data++;
    src[n]=0;
    while (*data && *data!=':') data++;
    if (*data) data++;
    snprintf_(summary,sizeof summary,"%s  %s",src,data);
    bi_string(8,164,y,11,ui_pal[K_ACCENT],0,t);
    bi_string(177,300,y,11,ui_pal[K_TEXT],0,summary);
}
static struct {
    int view, sel, page;                    /* APRS: list / messages; the station whose details are shown (-1 none); first row */
    int z; uint32_t cu, cv; uint8_t placed;  /* MAP: zoom, centre (Q32 Web Mercator) */
    int msel;                               /* MAP: the station picked on the map (-1) */
    uint8_t drag; int dx0, dy0, mx, my; uint32_t cu0, cv0, t_down; uint8_t moved;
    uint32_t drawn_seq;
} V = { V_LIST, -1, 0, 12, 0, 0, 0, -1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
uint32_t aprsv_draws, aprsv_map_draws;      /* (tests) */
int aprsv_map_z(void) { return V.z; }
uint32_t aprsv_map_cu(void) { return V.cu; }
uint32_t aprsv_map_cv(void) { return V.cv; }
#define MAPW_X 0
#define MAPW_Y 0
static struct uiw *map_w, *list_w;          /* the map widget of the MAP screen, the list of APRS (their rectangles) */
extern int ui_last_touch[6];                /* input.c: the last touch-down (x, y, ...) */

static uint32_t h32(uint32_t h, uint32_t v) { return (h ^ v) * 16777619u; }
static void age_text(uint32_t ms, char *o, int cap)
{
    uint32_t s = (ms_now() - ms) / 1000u;
    if (s < 60u) snprintf_(o, cap, "%us", s); else if (s < 3600u) snprintf_(o, cap, "%um", s / 60u); else snprintf_(o, cap, "%uh", s / 3600u);
}
static void dist_text(const struct aprs_station *s, char *o, int cap)
{
    if (s->dist_m == 0xFFFFFFFFu) snprintf_(o, cap, "   -");
    else if (s->dist_m < 10000u) snprintf_(o, cap, "%u.%ukm", s->dist_m / 1000u, s->dist_m / 100u % 10u);
    else snprintf_(o, cap, "%ukm", s->dist_m / 1000u);
}
static const char *src_tag(int s) { return s == SRC_DPRS ? "D-PRS" : s == SRC_DSTAR ? "D-STAR" : "APRS"; }
/* the stations newest first */
static int order(int *ix)
{
    int n = aprs_db.nst;
    for (int i = 0; i < n; i++) ix[i] = i;
    for (int i = 1; i < n; i++) { int t = ix[i], j = i; while (j > 0 && (int32_t)(aprs_db.st[ix[j - 1]].heard_ms - aprs_db.st[t].heard_ms) < 0) { ix[j] = ix[j - 1]; j--; } ix[j] = t; }
    return n;
}
static void pos_text(int32_t lat, int32_t lon, char *o, int cap)
{
    uint32_t a = (uint32_t)(lat < 0 ? -lat : lat), b = (uint32_t)(lon < 0 ? -lon : lon);
    snprintf_(o, cap, "%u.%05u%c %u.%05u%c", a / 1000000u, a % 1000000u / 10u, lat < 0 ? 'S' : 'N', b / 1000000u, b % 1000000u / 10u, lon < 0 ? 'W' : 'E');
}
static int details(const struct aprs_station *s, char lines[][80], int max)
{
    int n = 0; char t[40], d[16];
    snprintf_(lines[n++], 80, "%s  (%s%s%s)  heard %u x, last ", s->call, src_tag(s->src), s->via[0] ? " via " : "", s->via, (unsigned)s->count);
    age_text(s->heard_ms, t, sizeof t); snprintf_(lines[0] + ustrlen(lines[0]), 80 - ustrlen(lines[0]), "%s ago", t);
    if (s->has_pos && n < max) {
        pos_text(s->lat, s->lon, t, sizeof t); dist_text(s, d, sizeof d);
        snprintf_(lines[n++], 80, "%s  %s %s%u deg  sym %c%c", t, d, s->brg_deg == 0xFFFFu ? "" : "brg ", s->brg_deg == 0xFFFFu ? 0u : s->brg_deg, s->sym_tab ? s->sym_tab : ' ', s->sym ? s->sym : ' ');
    }
    if ((s->speed_kmh >= 0 || s->alt_m) && n < max) snprintf_(lines[n++], 80, "speed %d km/h  course %d  alt %d m", s->speed_kmh < 0 ? 0 : s->speed_kmh, s->course < 0 ? 0 : s->course, (int)s->alt_m);
    if (s->path[0] && n < max) snprintf_(lines[n++], 80, "path %s", s->path);
    if (s->comment[0] && n < max) snprintf_(lines[n++], 80, "%s", s->comment);
    if (s->status[0] && n < max) snprintf_(lines[n++], 80, "status: %s", s->status);
    if (s->wx[0] && n < max) snprintf_(lines[n++], 80, "WX %s", s->wx);
    return n;
}
/* G45 controls share these rectangles for drawing and hit testing. */
#define AINK(k,r,g,b) (rad_theme==TH_DAY?RGB565(r,g,b):ui_pal[k])
#define ACYAN AINK(K_ACCENT,59,240,235)
#define ATITLE AWHITE
#define AWHITE AINK(K_TEXT,252,253,254)
#define AMUTED AINK(K_DIM,195,214,231)
#define ABLACK AINK(K_BG,3,13,24)
#define AROW AINK(K_KEY,10,33,54)
#define ASEL AINK(K_SEL,18,69,89)
#define ARULE AINK(K_KEYB,37,70,102)
#define AZ(zh,en) (bi_zh?(zh):(en))

/* Match the J140 v1.10.0 APRS renderer. The API supplies a validated
 * palette in the other slot. Its artwork is never part of this image. */
#include "owner_aprs_art.inc"
static uint32_t text_color(int kind,int x,int y,uint32_t bg)
{
    int dx=x-24,dy=y-24;
    if (kind==AP_MSG || kind==AP_ACK || kind==AP_REJ) {
        int side=x<24?x:47-x,depth=y<24?y:47-y;
        if (side<4 || depth<10 || side+depth<17) return bg;
        return y>=side+1 && y<=side+3?0xeaf5ff:0x298cda;
    }
    if (kind!=AP_STATUS) {
        int d=dx*dx+dy*dy;
        return d>144?bg:d>81?0x90acbe:d>25?0x152634:0xf0faff;
    }
    if (x<12 || x>35 || y<4 || y>43 || (y<13 && x-y>22)) return bg;
    if (x<16 || x>31 || y<8 || y>39 || (y<15 && x-y>17)) return 0x52bddd;
    return (y>=20 && y<=22) || (y>=29 && y<=31)?0x52bddd:bg;
}
static uint16_t avg565(unsigned rb,unsigned g)
{
    return ((rb>>10)&0xf800)|((g>>7)&0x07e0)|((rb>>5)&0x001f);
}
static unsigned matte(unsigned lo,unsigned hi,unsigned bg,unsigned max)
{
    return lo+(hi>lo?(bg*(hi-lo)+max/2)/max:0);
}
static void aprs_icon(int x,int y,int tab,int code,int map)
{
    if (tab>='a' && tab<='j') tab+='0'-'a';
    int ov=tab>='A' && tab<='Z' ? tab-'A'+10 : tab>='0' && tab<='9' ? tab-'0':-1;
    unsigned id=0;
    if (!tab && code==AP_WX) { tab='/';code='_'; }
    if (code>='!' && code<='~' && (tab=='/' || tab=='\\' || ov>=0))
        id=symbol_id[code-'!'+(tab=='/'?0:94)];
    /* The published G45 renderer uses the D-PRS generic station for
       reserved codes. A missing original slot still draws the local dot. */
    if (!id && tab) id=0x8003;
    const uint32_t *palette=id&0x8000?api_dprs_image(id&0x7fff):0;
    const uint8_t *art=id && !(id&0x8000)?extra_pixels+id:0;
    const uint8_t *src=palette?(const uint8_t *)(palette+256)+6*55+6:0;
    int run=0,b=0;
    for (int row=0;row<24;row++) for (int col=0;col<24;col++) {
        int px=x-12+col,py=y-12+row;
        if (art && !run) { b=*art++;run=(b>>4)+1; }
        if (art) run--;
        if ((unsigned)px>=LCD_W || (unsigned)py>=LCD_H) continue;
        uint16_t *dst=gfx_fb+py*LCD_W+px;
        if (ov>=0 && row>=16 && row<=22 && col>=16 && col<=22) {
            *dst=row>16 && row<22 && col>16 && col<22 &&
                  (symbol_overlay[ov][row-17]&(16>>(col-17)))?0xffff:0x1083;
        } else if (art) {
            if (b&15) *dst=extra_palette[b&15];
        } else {
            /* Central 42x42, four samples per pixel. On the map derive
             * the dark/light mattes together, exactly as G45 draws them. */
            unsigned rb=0,g=0,empty=0;
            for (int i=0;i<4;i++) {
                unsigned c;
                if (src) {
                    unsigned index=src[(row*7/4+(i>>1))*55+col*7/4+(i&1)];
                    if (!index) { empty++;continue; }
                    c=palette[index];
                } else {
                    c=text_color(tab?AP_NONE:code,2*col+(i&1),2*row+(i>>1),0xffffffff);
                    if (c==0xffffffff) { empty++;continue; }
                }
                rb+=c&0xff00ff;g+=c&0xff00;
            }
            if (empty==4) continue;
            unsigned bg=*dst;
            if (empty && map) {
                unsigned a=avg565(rb,g),z=avg565(rb+empty*0xf800f8,g+empty*0xfc00);
                *dst=(matte(a>>11,z>>11,bg>>11,31)<<11) |
                     (matte((a>>5)&63,(z>>5)&63,(bg>>5)&63,63)<<5) |
                      matte(a&31,z&31,bg&31,31);
            } else *dst=avg565(rb+empty*(((bg&0xf800)<<8)|((bg&31)<<3)),g+empty*((bg&0x7e0)<<5));
        }
    }
}
static void station_icon(const struct aprs_station *s,int x,int y,int map)
{
    aprs_icon(x,y,s->has_pos?s->sym_tab:0,s->has_pos?s->sym:s->type,map);
}
static int arrows,follow=1,slot;
/* Remember the operator's zoom and navigation controls. Don't write a
 * live GPS track to TF, or keep changing the file while travelling. */
static int map_saved_zoom;
int owner_map_profile(void) { return (map_saved_zoom?map_saved_zoom:V.z)*4+(follow!=0)*2+(arrows!=0); }
void owner_map_select(int v) { V.z=map_saved_zoom=v/4; follow=v/2%2; arrows=v%2; }
static const struct control { short x,y,w,h; int action; } hud[]={
    {424,62,48,46,6},{424,112,48,46,7},{424,162,48,46,8},
    {424,230,48,34,17},{98,230,150,34,5},
    {328,112,44,46,9},{376,112,44,46,10},{352,64,44,44,11},{352,162,44,44,12}
};

static void shade(int x,int y,int w,int h)
{
    for (int j=0;j<h;j++) {
        int r=j<h-1-j?j:h-1-j, cut=r==0?4:r==1?2:r<4?1:0;
        uint16_t *p=gfx_fb+(y+j)*LCD_W+x;
        for (int i=cut;i<w-cut;i++) p[i]=((p[i]>>3)&0x18e3u)+((ABLACK>>1)&0x7befu);
    }
}
static void arrow(int x,int y,int direction,uint16_t color)
{
    /* chevrons pointing left / right / up / down */
    for (int i=-7;i<=7;i++) {
        int d=(i<0?-i:i)-4;
        if (direction&1) d=-d;
        gfx_rect(x+(direction<2?d:i)-1,y+(direction<2?i:d)-1,3,3,color);
    }
}
static int hud_hit(int x,int y)
{
    for (int i=0;i<(arrows?9:5);i++) {
        const struct control *p=hud+i;
        if (x>=p->x && x<p->x+p->w && y>=p->y && y<p->y+p->h) return p->action;
    }
    return 0;
}
static void hud_draw(int have,int degree)
{
    char t[64];
    shade(8,8,34,45);
    bi_string(8,34,23,11,AWHITE,1,"N");
    for (int j=0;j<18;j++) {
        int width=j/2;
        for (int k=-width;k<=width;k++)
            if (j<14 || (k<0?-k:k)>(j-14)*2)
                gfx_fb[(28+j)*480+25+k]=k<0?0xfa08:0xfb0b;
    }
    if (degree>=0 && have && map_coverage>0) {
        shade(48,8,69,28); snprintf_(t,sizeof t,"%03d deg",degree);
        bi_string(48,69,27,13,AWHITE,1,t);
    }
    if (!map_pk.ok || map_coverage<1) {
        shade(48,8,424,45);
        const char *label=!map_pk.ok?AZ("地图未加载","Map not loaded"):
                           map_coverage<0?AZ("地图读取失败","Map read failed"):AZ("超出地图范围","Outside map coverage");
        bi_string(60,402,27,13,ACYAN,0,label);
        if (!map_pk.ok) snprintf_(t,sizeof t,"/OPEN705/MAPS/MAP.PAK   /IC-705/MAPS/BJVEC.MAP");
        else { int32_t la,lo;map_unproject(V.cu,V.cv,&la,&lo); pos_text(la,lo,t,sizeof t); }
        bi_string(60,402,45,11,AWHITE,0,t);
    }
    for (int i=0;i<(arrows?9:5);i++) {
        const struct control *p=hud+i;
        int x=p->x+p->w/2,y=p->y+p->h/2;
        bi_k1(p->x,p->y,p->w,p->h,0,13,i==2 && follow && have);
        if (i<2) {
            gfx_rect(x-8,y-1,17,3,AWHITE);
            if (!i) gfx_rect(x-1,y-8,3,17,AWHITE);
        } else if (i==2) {
            uint16_t c=follow && have?ACYAN:AWHITE;
            gfx_rect(x-10,y-1,21,3,c); gfx_rect(x-1,y-10,3,21,c);
            for (int u=-7;u<=7;u++) for(int v=-7;v<=7;v++) {
                int r=u*u+v*v;
                if (r<57) gfx_fb[(y+v)*480+x+u]=r>27||r<5?c:ABLACK;
            }
        } else if (i==3) {
            arrow(x-4,y-4,0,AWHITE); gfx_rect(x-5,y-5,12,3,AWHITE);
            gfx_rect(x+5,y-4,3,10,AWHITE); gfx_rect(x-3,y+5,10,3,AWHITE);
        } else if (i>4) arrow(x,y,i-5,AWHITE);
    }
    if (have==0 && map_coverage>0) { shade(329,8,143,28); bi_string(329,143,27,13,AWHITE,1,AZ("定位无信号","No GPS fix")); }
    shade(8,230,86,34);
    int32_t la,lo,la2,lo2;
    map_unproject(V.cu,V.cv,&la,&lo);
    map_unproject(V.cu+(66u<<(24-V.z)),V.cv,&la2,&lo2);
    unsigned metres=aprs_dist_m(la,lo,la2,lo2,0);
    if (metres>=1000) snprintf_(t,sizeof t,"%u.%u km",metres/1000,(metres/100)%10);
    else snprintf_(t,sizeof t,"%u m",metres);
    bi_string(8,86,248,13,AWHITE,1,t);
    gfx_rect(17,256,67,1,AWHITE);gfx_rect(17,253,1,4,AWHITE);gfx_rect(83,253,1,4,AWHITE);
    snprintf_(t,sizeof t,"%u.%03u.%02u",rad_hz/1000000,(rad_hz/1000)%1000,(rad_hz/10)%100);
    /* 150 px key: keep the full frequency and the longest data mode (RTTY-R). */
    bi_string(100,91,252,13,AWHITE,1,t);
    bi_string(194,52,252,11,ACYAN,1,rad_mname[rad_mode%MIF_NMODES]);
    if (map_coverage>0) {
        /* Mandatory map attribution, separate from the controls. The
         * firmware's narrow font need not contain U+00A9. */
        static const uint16_t mark[]={0x0f8,0x104,0x202,0x471,0x489,0x481,
                                      0x489,0x471,0x202,0x104,0x0f8};
        shade(8,208,180,18);
        for(int row=0;row<11;row++) for(int col=0;col<11;col++)
            if (mark[row]&(1u<<col)) gfx_fb[(211+row)*LCD_W+14+col]=AWHITE;
        bi_string(29,155,222,11,AWHITE,0,"OpenStreetMap / ODbL");
    }
}
/* v1.10 QUICK station, message and packet lists. The firmware database owns
 * all data. Hold a copy of the detail so a new packet cannot move it. */
static int prev_view,pkey,mode_inline;
static uint32_t ptime,pressed_seq;
static struct aprs_station chosen;
static struct aprs_msg message;
/* The G45 standby panel gives the foreground to menus and other alerts.
 * A notice is a frozen packet, not a live pointer into the ring database.
 * 0 = idle, 1 = awaiting its first paint, 2 = owns the overlay. */
int aprsv_notice;
uint32_t aprsv_notice_draws;
static struct aprs_station notice;
static uint32_t notice_hz,notice_time;
static int notice_touch;
static int standby(void)
{
    return (ui_is_home(ui_cur) || ui_cur==SC_SCOPE) && !rad_tx_st && !rad_mpop &&
           !rad_pop_kind && aprs_m_get(0) && aprs_on_freq() && rad_hz==aprs_freq();
}
static char station_focus[10];
#include "owner_aprs.inc"
static int nrows(void)
{
    return V.view==V_HISTORY ? aprs_hist_n : V.view==V_MSGS?aprs_db.nmsg:aprs_db.nst;
}
static void set_view(int view)
{
    V.page=0; V.sel=-1; V.view=view;
    rad_ui_mark();
}
void aprsv_open(int panel)
{
    if (panel==4) {
        if (!aprs_auto_toggle()) rad_say("APRS: TX off");
        else rad_say("AUTO BCN %s",aprs_m_get(6)?"ON":"OFF");
        return;
    }
    V.drag=0; pkey=0; slot=0;
    if (panel==5) {
        arrows=0; V.msel=-1; station_focus[0]=0;
        ui_go(SC_MAP); return;
    }
    if (panel<0 || panel>3 || (panel==3 && ui_scr[SC_APRS].sd)) panel=0;
    mode_inline=0; set_view(panel);
    ui_go(SC_APRS);
}
int aprsv_back(void)
{
    if (aprsv_notice) { notice_close(); return 1; }
    if (ui_cur==SC_MAP) {
        V.drag=0; slot=0;
        if (V.msel<0 && !arrows) return 0;
        V.msel=-1; arrows=0;
    } else if (ui_cur==SC_APRS) {
        pkey=0;
        if (V.view==V_QUICK) { set_view(V_LIST); return 0; }
        if (V.view==V_REVIEW) set_view(V_QUICK);
        else if (V.view==V_CLEAR || (V.view==V_MODE && mode_inline)) { mode_inline=0;set_view(prev_view); }
        else if (V.sel>=0) V.sel=-1;
        else { V.view=V_LIST; V.page=0; return 0; }
    } else return 0;
    rad_ui_mark(); return 1;
}
static void panel_turn(int delta)
{
    if (V.view==V_QUICK) {
        int pages=(quick_count+4)/5;
        quick_page=(quick_page+pages+delta%pages)%pages;
        rad_ui_mark();return;
    }
    if (V.sel>=0 || V.view>=V_MODE) return;
    int pages=(nrows()+3)/4;
    if (pages) V.page=((V.page/4+pages+delta%pages)%pages)*4;
    rad_ui_mark();
}
static void panel_date(unsigned utc,char *time,char *date)
{
    if (!utc) { snprintf_(time,12,"--:--:--"); snprintf_(date,16,"---- -- --");return; }
    snprintf_(time,12,"%02u:%02u:%02u",utc/3600u%24u,utc/60u%60u,utc%60u);
    unsigned days=utc/86400u,year=1970,month=0;
    static const unsigned char lengths[]={31,28,31,30,31,30,31,31,30,31,30,31};
    while (1) {
        unsigned n=365u+(!(year%4) && (year%100 || !(year%400)));
        if (days<n) break;
        days-=n;year++;
    }
    while (month<11) {
        unsigned n=lengths[month]+(month==1 && !(year%4) && (year%100 || !(year%400)));
        if (days<n) break;
        days-=n;month++;
    }
    snprintf_(date,16,"%04u-%02u-%02u",year,month+1,days+1);
}
static void panel_row(int row,int n,int station,int focus)
{
    int y=28+row*51;
    uint16_t fg=AWHITE,bg=focus?ASEL:AROW;
    uint16_t dim=focus?ACYAN:AMUTED;
    char date[16],utc[12],call[12],line[64];
    unsigned stamp,metres,heading,heard;
    gfx_rect(8,y,401,50,bg);
    if (focus) gfx_rect(8,y,3,50,ACYAN);
    gfx_rect(8,y+50,401,1,ARULE);
    for (int j=-6;j<=6;j++) gfx_rect(392-(j<0?-j:j),y+25+j,3,1,dim);
    if (V.view==V_MSGS) {
        const struct aprs_msg *m=aprs_db.msg+aprs_db.nmsg-1-n;
        age_text(m->t_ms,utc,sizeof utc);
        snprintf_(line,sizeof line,"%s  %s",m->out?"TX":"RX",m->out?m->to:m->from);
        aprs_icon(30,y+25,0,AP_MSG,0);
        bi_string(48,193,y+21,15,fg,0,line); bi_string(247,124,y+21,13,dim,2,utc);
        bi_string(48,323,y+42,13,fg,0,m->text);
        return;
    }
    if (V.view==V_HISTORY) {
        const struct aprs_hist_entry *p=aprs_history(n);
        if (!p) return;
        aprs_icon(30,y+25,p->tab,p->code,0);
        int j=0; while (j<10 && p->text[j] && p->text[j]!='>') { call[j]=p->text[j];j++; }
        call[j]=0; stamp=p->utc;heard=p->ms;metres=p->dist_m;heading=p->brg;
    } else {
        const struct aprs_station *s=aprs_db.st+station;
        station_icon(s,30,y+25,0);
        snprintf_(call,sizeof call,"%s",s->call); stamp=s->heard_utc;heard=s->heard_ms; metres=s->dist_m;heading=s->brg_deg;
    }
    if (stamp) panel_date(stamp,utc,date);
    else {
        age_text(heard,utc,sizeof utc);
        snprintf_(date,sizeof date,"%s",V.view==V_HISTORY?"RF":src_tag(aprs_db.st[station].src));
    }
    bi_string(48,171,y+21,15,fg,0,call); bi_string(235,136,y+21,15,fg,2,utc);
    if (heading<360) snprintf_(line,sizeof line,"%u.%02u km   %03u deg",metres/1000u,metres/10u%100u,heading);
    else snprintf_(line,sizeof line,"-- km");
    bi_string(48,193,y+42,13,dim,0,line); bi_string(251,120,y+42,13,dim,2,date);
}
static void station_card(void)
{
    const struct aprs_station *s=&chosen;
    char t[80];
    gfx_rect(8,28,464,204,AROW);
    gfx_rect(8,28,3,204,ACYAN);
    station_map(s,20,38);
    station_icon(s,155,49,0);
    bi_string(171,130,55,15,AWHITE,0,s->call);
    age_text(s->heard_ms,t,sizeof t); bi_string(364,96,55,13,AMUTED,2,t);
    snprintf_(t,sizeof t,"%s   %ux",src_tag(s->src),s->count);
    bi_string(146,314,80,13,ACYAN,0,t);
    pos_text(s->lat,s->lon,t,sizeof t); bi_string(146,314,105,13,AWHITE,0,t);
    dist_text(s,t,sizeof t);
    if (s->brg_deg>=360) snprintf_(t,sizeof t,"-- km");
    bi_string(146,137,130,13,AWHITE,0,t);
    if (s->brg_deg<360) { snprintf_(t,sizeof t,"%03u deg",s->brg_deg);bi_string(283,177,130,13,AWHITE,2,t); }
    gfx_rect(20,148,440,1,ARULE);
    const char *info=s->wx[0]?s->wx:s->comment[0]?s->comment:s->status;
    for(int r=0;r<2 && *info;r++) {
        info=bi_line(t,sizeof t,info,440,13);
        bi_string(20,440,169+r*21,13,AWHITE,0,t);
    }
    bi_string(20,440,219,11,AMUTED,0,s->path);
}
static void panel_details(void)
{
    char lines[10][80]; int count=0;
    if (V.view==V_LIST && chosen.has_pos) { station_card(); return; }
    if (V.view==V_LIST) count=details(&chosen,lines,10);
    else {
        const char *t=selected.text;
        if (V.view==V_MSGS) {
            snprintf_(lines[count++],80,"%s  >  %s   %s",message.from,message.to,
                !message.out?"RX":message.rej?"REJ":message.acked?"ACK":message.tries>=3?"NO ACK":"TX");
            t=message.text;
        }
        while (*t && count<10) {
            t=bi_line(lines[count++],80,t,412,11);
        }
    }
    gfx_rect(8,28,464,204,AROW);
    gfx_rect(8,28,3,204,ACYAN);
    if (V.view==V_LIST) station_icon(&chosen,30,41,0);
    else if (V.view==V_MSGS) aprs_icon(30,41,0,AP_MSG,0);
    else aprs_icon(30,41,selected.tab,selected.code,0);
    for(int i=0;i<count;i++)
        bi_string(48,412,46+19*i,11,i?AWHITE:ACYAN,0,lines[i]);
}
static int hit_panel(int x,int y)
{
    if (V.view==V_REVIEW)
        return y>=238 && y<270 && x>=2 && x<478 && (x-2)%120<116?60+(x-2)/120:0;
    if (V.view==V_QUICK) {
        if (x>=416 && x<472) {
            if (y>=223 && y<267) return 10;
            if (quick_count>5 && y>=27 && y<114) return 22;
            if (quick_count>5 && y>=121 && y<208) return 23;
        }
        if (x>=8 && x<409 && y>=27 && y<267) {
            int i=(y-27)/48;
            if(quick_page*5+i<quick_count)return 50+i;
        }
        return 0;
    }
    if (V.view==V_MODE && x>=416 && x<472 && y>=99 && y<161) return 44;
    if (V.view==V_CLEAR) {
        if (y>=154 && y<194) {
            if (x>=84 && x<236) return 42;
            if (x>=244 && x<396) return 43;
        }
        return 0;
    }
    if (x>=416 && x<472 && y>=170 && y<232 && (V.view==V_MODE || V.sel<0)) return V.view==V_MODE?43:24;
    if (V.view==V_MODE)
        return x>=8 && x<409 && y>=84 && y<228 ? 40+(y-84)/48:0;
    if (x>=2 && x<478 && y>=238 && y<270 && (x-2)%60<56) {
        int key=10+(x-2)/60;
        if (key==12 && (!TX_BUILD || !rad_tx_en || !aprs_m_get(0) || !aprs_m_get(1))) return 0;
        return key;
    }
    if (x>=416 && x<472 && V.sel<0 && nrows()>4) {
        if (y>=28 && y<90) return 22;
        if (y>=99 && y<161) return 23;
    }
    if (V.sel>=0 && V.view==V_LIST && chosen.has_pos && x>=20 && x<132 && y>=38 && y<138) return 25;
    if (x<8 || x>=409 || y<28 || y>=232) return 0;
    if (V.sel>=0) return 0;
    return V.page+(y-28)/51<nrows() ? 30+(y-28)/51:0;
}
static int panel_touch(const struct o705_touch *e)
{
    int key=hit_panel(e->x,e->y);
    if (e->down) {
        if (!pkey) { pkey=key?key:-1; ptime=ms_now(); pressed_seq=aprs_db.seq; }
        if (key!=pkey) pkey=-1;
        rad_ui_mark();return 1;
    }
    int old=pkey;pkey=0;
    rad_ui_mark();
    if (old!=key || !key) return 1;
    if (V.view==V_REVIEW) {
        if(key==60) set_view(V_QUICK);
        else if(key==61) aprs_reply_edit();
        else if(key==63) { set_view(V_LIST);ui_action(A_BACK,0,0); }
        else if(key==62 && reply_ready() && !aprs_send_msg(reply_to,aprs_reply_body)) set_view(V_MSGS);
        return 1;
    }
    if (V.view==V_QUICK && key>=50 && key<55) {
        snprintf_(aprs_reply_body,sizeof aprs_reply_body,"%s",quick_text[quick_page*5+key-50]);
        set_view(V_REVIEW);return 1;
    }
    if (V.view==V_MODE && key==44) { bi_aprs_freq_open();return 1; }
    if (V.view==V_MODE) {
        if ((key==41 || key==42) && (!rad_on || rad_mode!=MIF_FM)) return 1;
        if (key==42 && (!TX_BUILD || !rad_tx_en)) return 1;
        if (key==43 || aprs_mode_select(key-40)) {
            if (mode_inline) { mode_inline=0; set_view(prev_view); }
            else { set_view(V_LIST); ui_action(A_BACK,0,0); }
        }
    } else if (V.view==V_CLEAR) {
        if (key==42) aprsv_action(0,3);
        set_view(prev_view);
    } else if (key==10) { if (!aprsv_back()) ui_action(A_BACK,0,0); }
    else if (key==11 || key==25) {
        if (V.view==V_LIST && V.sel>=0 && chosen.has_pos) {
            map_refresh(); map_project(chosen.lat,chosen.lon,&V.cu,&V.cv);
            V.placed=1; V.z=14;follow=0;
        }
        aprsv_open(5);
        if (V.view==V_LIST && V.sel>=0 && chosen.has_pos) memcpy(station_focus,chosen.call,sizeof station_focus);
    }
    else if (key==12 && TX_BUILD && rad_tx_en) aprsv_action(0,ms_now()-ptime>=600?13:0);
    else if (key==13) aprsv_action(0,1);
    else if (key==14) set_view(V.view==V_MSGS?V_LIST:V_MSGS);
    else if (key==15) set_view(V.view==V_HISTORY?V_LIST:V_HISTORY);
    else if (key==16) { prev_view=V.view; set_view(V_CLEAR); }
    else if (key==17) ui_action(A_GROUP_OPEN,15,0);
    else if (key==24) { prev_view=V.view; mode_inline=1; set_view(V_MODE); }
    else if (key==22 || key==23) panel_turn(key==22?-1:1);
    else if (key>=30 && key<34 && pressed_seq==aprs_db.seq) {
        int row=V.page+key-30,ix[APRS_NST];
        if (row>=nrows()) return 1;
        if (V.view==V_LIST) { order(ix); chosen=aprs_db.st[ix[row]]; }
        else if (V.view==V_MSGS) message=aprs_db.msg[aprs_db.nmsg-1-row];
        else selected=*aprs_history(row);
        V.sel=row;
    }
    return 1;
}
static void panel_button(int x,int y,int w,int h,int k,const char *t,int active,int enabled)
{
    int state=!enabled?-1:k==pkey?2:active?1:0;
    bi_k1(x,y,w,h,t,13,state);
    if (k==22 || k==23) arrow(x+w/2,y+h/2,k==22?2:3,enabled?AWHITE:ui_pal[K_KEYB]);
}
static void panel_draw(struct uiw *w,int full)
{
    if (V.view==V_QUICK || V.view==V_REVIEW) {
        uint32_t key=h32(h32(0x7221+V.view,quick_page),pkey+2*reply_ready()+32);
        if (rad_view_can && (full || w->sig!=key)) {
            w->sig=key;
            reply_draw();
        }
        return;
    }
    int ix[APRS_NST],mode=aprs_m_get(0)?aprs_m_get(1)?2:1:0;
    if (!rad_view_can) return;
    static uint32_t last_frame;
    int n=nrows();
    if (V.page>=n) V.page=n?(n-1)/4*4:0;
    uint32_t frame=h32(h32(h32(h32(17,V.view),V.sel+1),V.page),pkey+1);
    frame=h32(frame,mode+bi_zh*8+rad_tx_en*16+rad_mode*32);
    frame=h32(h32(frame,rad_hz),rad_on+2*rad_theme);
    frame=h32(frame,(n+3)/4);
    if(V.view==V_MODE)frame=h32(h32(frame,aprs_freq()),bi_aprs_status);
    uint32_t hash=h32(h32(frame,ms_now()/5000),aprs_db.seq);
    if (!full && hash==w->sig) return;
    /* A packet usually changes only the rows. Do not rebuild eleven keys
       or clear their backing pixels while the next packet is arriving. */
    int rows_only=!full && frame==last_frame && V.view==V_LIST && V.sel<0 && n>0;
    last_frame=frame;
    w->sig=hash;aprsv_draws++;
    if (rows_only) {
        order(ix);
        int used=0;
        for (;used<4 && V.page+used<n;used++)
            panel_row(used,V.page+used,ix[V.page+used],pkey==30+used || (!used && pkey<30));
        if (used<4) gfx_rect(8,28+used*51,401,204-used*51,ABLACK);
        return;
    }
    gfx_rect(0,0,480,272,ABLACK);
    char text[60];
    const char *label=V.view==V_HISTORY?AZ("APRS 收包历史","APRS RX List"):
        V.view==V_MSGS?AZ("APRS 消息","APRS Messages"):
        V.view==V_MODE?AZ("APRS 模式","APRS Mode"):
        V.view==V_CLEAR?AZ("APRS 清空","Clear APRS"):AZ("APRS 台站","APRS Stations");
    gfx_rect(8,24,464,1,ARULE);
    bi_string(8,184,19,15,ATITLE,0,label);
    if (V.view<V_MODE && V.sel<0) {
        snprintf_(text,sizeof text,"%u / %u",1+V.page/4,n?(n+3)/4:1);
        bi_string(192,96,19,13,AWHITE,1,text);
    }
    const char *state=!mode?"OFF":!aprs_on_freq()?AZ("暂停","Paused"):mode==2?"RX / TX":"RX";
    snprintf_(text,sizeof text,"%u.%03u   %s",rad_hz/1000000,rad_hz/1000%1000,state);
    bi_string(288,184,19,13,AMUTED,2,V.view==V_MODE?state:text);
    if (V.view==V_MODE) {
        int fm=rad_on && rad_mode==MIF_FM;
        unsigned f=aprs_freq();
        if(bi_aprs_status>=2)bi_string(164,152,19,11,AMUTED,1,
              bi_aprs_status==2?AZ("频率已保存","Saved to TF"):AZ("仅本次有效","Session only"));
        if (!fm) snprintf_(text,sizeof text,"%s",AZ("请先切换到 FM","Select FM for APRS"));
        else snprintf_(text,sizeof text,"%u.%03u.%03u  FM   %s",f/1000000,f/1000%1000,f%1000,
                  !aprs_on_freq()?"QSY":TX_BUILD && rad_tx_en?"":AZ("禁发","TX OFF"));
        bi_string(20,377,60,15,AWHITE,0,text);
        const char *labels[]={AZ("关闭","OFF"),AZ("仅收","RX Only"),AZ("收发","RX & TX")};
        for (int i=0;i<3;i++) {
            int y=84+i*48,enabled=i==0 || (fm && (i==1 || (TX_BUILD && rad_tx_en)));
            int sel=i==mode;
            gfx_rect(8,y,401,47,sel || (enabled && pkey==40+i) ? ASEL:AROW);
            gfx_rect(8,y+47,401,1,ARULE);
            if (sel) gfx_rect(8,y,3,47,ACYAN);
            bi_string(20,246,y+30,15,enabled?AWHITE:AMUTED,0,labels[i]);
            if (sel) {
                gfx_rect(375,y+21,15,5,ACYAN);
            } else if (!enabled) bi_string(268,122,y+30,13,AMUTED,2,
                i==2 && fm?AZ("禁发","TX OFF"):"FM");
        }
        panel_button(416,99,56,62,44,AZ("频率","Freq"),0,1);
        panel_button(416,170,56,62,43,AZ("返回","Back"),0,1);
        return;
    }
    if (V.view==V_CLEAR) {
        gfx_rect(68,64,344,146,ARULE);
        gfx_rect(69,65,342,144,AROW);
        bi_string(84,312,102,15,AWHITE,1,AZ("清空台站 消息 收包历史","Clear all APRS records?"));
        snprintf_(text,sizeof text,"%s %u    %s %u    RX %u",AZ("台站","Stations"),aprs_db.nst,AZ("消息","Msg"),aprs_db.nmsg,aprs_hist_n);
        bi_string(84,312,130,13,AMUTED,1,text);
        panel_button(84,154,152,40,42,AZ("确认清空","Clear"),0,1);
        panel_button(244,154,152,40,43,AZ("返回","Back"),0,1);
        return;
    }
    if (V.sel>=0) panel_details();
    else {
        order(ix);
        if (!n) {
            const char *empty=V.view==V_HISTORY?AZ("暂无收包","No packets yet"):V.view==V_MSGS?AZ("暂无消息","No messages"):AZ("暂无台站","No stations");
            gfx_rect(8,28,401,204,AROW);
            bi_string(8,401,116,15,AWHITE,1,empty);
            unsigned f=aprs_freq();
            snprintf_(text,sizeof text,"%u.%03u.%03u  FM   %s",f/1000000,f/1000%1000,f%1000,
                    !mode?AZ("接收关闭","RX OFF"):aprs_on_freq()?"RX":AZ("暂停","Paused"));
            bi_string(8,401,146,13,AMUTED,1,text);
        }
        for (int i=0;i<4 && V.page+i<n;i++)
            panel_row(i,V.page+i,V.view==V_LIST?ix[V.page+i]:0,pkey==30+i || (i==0 && pkey<30));
        panel_button(416,28,56,62,22,"",0,n>4);
        panel_button(416,99,56,62,23,"",0,n>4);
    }
    if (V.sel<0) panel_button(416,170,56,62,24,"APRS",mode!=0,1);
    const char *keys[]={AZ("返回","Back"),AZ("地图","Map"),"BCN","QSY",
        V.view==V_MSGS?AZ("台站","List"):AZ("消息","Msg"),V.view==V_HISTORY?AZ("台站","List"):AZ("收包","RX"),
        AZ("清空","Clear"),AZ("设置","Set")};
    for (int i=0;i<8;i++) panel_button(2+i*60,238,56,32,i+10,keys[i],
        (i==4 && V.view==V_MSGS)||(i==5 && V.view==V_HISTORY),i!=2 || (TX_BUILD && rad_tx_en && mode==2));
}
static void text_rows(struct uiw *w, char lines[][80], int n, int first_accent)
{
    int rows = w->rows > 0 ? w->rows : 8, rh = w->h / rows;
    for (int k = 0; k < n && k < rows; k++)
        uf_text(F_SMALL, w->x + 4, w->y + k * rh + (rh - uf_cap(F_SMALL)) / 2 + uf_cap(F_SMALL), k == 0 && first_accent ? ui_pal[K_ACCENT] : ui_pal[K_TEXT], UF_BLEND, lines[k]);
}
static void list_widget(struct uiw *w, int full)
{
    int rows = w->rows > 0 ? w->rows : 8, rh = w->h / rows, ix[APRS_NST], n = order(ix);
    list_w = w;
    if (!ui_scr[SC_APRS].sd) { panel_draw(w,full); return; }
    uint32_t h = h32(h32(h32(h32(2166136261u, aprs_db.seq), (uint32_t)V.view), (uint32_t)(V.sel + 2 + V.page * 64)), (uint32_t)rad_theme);
    char t[96], a[12], d[16];
    h = h32(h, ms_now() / 10000u);                                  /* (the ages move) */
    if (!full && h == w->sig) return;
    w->sig = h;
    if (!rad_view_can) return;
    aprsv_draws++;
    gfx_rect(w->x, w->y, w->w, w->h, ui_pal[K_BG]);
    uf_clip(w->x, w->y, w->x + w->w, w->y + w->h);
    if (V.view == V_HISTORY) {
        if (!aprs_hist_n) bi_string(10,460,114,15,ui_pal[K_DIM],1,bi_zh?"暂无收包":"No packets yet");
        else if (V.sel>=0) {
            char line[42]; int off=0;
            bi_string(8,460,40,13,ui_pal[K_ACCENT],0,bi_zh?"原始报文    轻触返回":"TNC2    Tap to return");
            for (int r=0;r<9 && selected.text[off];r++) {
                int i=0;
                while (i<41 && selected.text[off]) line[i++]=selected.text[off++];
                line[i]=0;
                bi_string(8,464,59+17*r,11,ui_pal[K_TEXT],0,line);
            }
        } else for (int r=0;r<HIST_PAGE;r++) {
            const struct aprs_hist_entry *p=aprs_history(V.page+r);
            if (p) hist_row(p,40+r*HIST_HEIGHT);
        }
    } else if (V.view == V_LIST && V.sel >= 0 && V.sel < aprs_db.nst) {
        char L[10][80]; int k = details(&aprs_db.st[V.sel], L, 10);
        text_rows(w, L, k, 1);
    } else if (V.view == V_LIST) {
        if (!n && bi_zh && !ui_scr[ui_cur].sd) {
            bi_string(8,464,w->y+20,13,RGB565(195,214,231),0,"呼号             距离       方位       时间       备注");
            gfx_rect(8,w->y+26,464,1,RGB565(37,70,102));
            bi_string(8,464,w->y+w->h/2+8,13,RGB565(195,214,231),1,"暂无台站");
        } else if (!n) uf_text(F_SMALL, w->x + 6, w->y + rh / 2 + uf_cap(F_SMALL) / 2, ui_pal[K_DIM], UF_BLEND, "no stations heard yet (call  km  brg  age  comment)");
        for (int k = 0; k < rows && V.page + k < n; k++) {
            const struct aprs_station *s = &aprs_db.st[ix[V.page + k]];
            int y = w->y + k * rh;
            dist_text(s, d, sizeof d); age_text(s->heard_ms, a, sizeof a);
            snprintf_(t, sizeof t, "%-9s %c %7s %3s %4s  %s", s->call, s->src == SRC_APRS ? ' ' : 'D', d, s->brg_deg == 0xFFFFu ? "" : "", a, s->wx[0] ? s->wx : s->comment[0] ? s->comment : s->status);
            if (s->brg_deg != 0xFFFFu) { char b[6]; snprintf_(b, sizeof b, "%3u", s->brg_deg); memcpy(t + 20, b, 3); }
            if (k & 1) gfx_rect(w->x, y, w->w, rh - 1, ui_pal[K_SHADE]);
            uf_text(F_SMALL, w->x + 4, y + (rh - uf_cap(F_SMALL)) / 2 + uf_cap(F_SMALL), s->src == SRC_APRS ? ui_pal[K_TEXT] : ui_pal[K_CYAN], UF_BLEND, t);
            m_radio_sample();
        }
    } else {
        int m = aprs_db.nmsg;
        if (!m && bi_zh && !ui_scr[ui_cur].sd)
            bi_string(8,464,w->y+w->h/2+8,13,RGB565(195,214,231),1,"暂无消息");
        else if (!m) uf_text(F_SMALL, w->x + 6, w->y + rh / 2 + uf_cap(F_SMALL) / 2, ui_pal[K_DIM], UF_BLEND, "no messages (MENU > APRS > Message to / text / Send)");
        for (int k = 0; k < rows && k < m; k++) {
            const struct aprs_msg *g = &aprs_db.msg[m - 1 - k];
            age_text(g->t_ms, a, sizeof a);
            snprintf_(t, sizeof t, "%4s %s %-9s %s%s", a, g->out ? "to  " : "from", g->out ? g->to : g->from, g->text, g->out ? (g->acked ? (g->rej ? "  [rej]" : "  [ack]") : g->tries >= 3 ? "  [no ack]" : "  [...]") : "");
            uf_text(F_SMALL, w->x + 4, w->y + k * rh + (rh - uf_cap(F_SMALL)) / 2 + uf_cap(F_SMALL), g->out ? ui_pal[K_DIM] : ui_pal[K_ACCENT], UF_BLEND, t);
        }
    }
    uf_clip(0, 0, LCD_W, LCD_H);
}

/* ---------------------------------------------------------------- the map */
static int zmin(void) { return map_pk.ok ? map_pk.zmin : 2; }
static int zmax(void) { return map_pk.ok ? map_pk.zmax : 16; }
static void centre_me(void)
{
    int32_t la, lo;
    if (aprs_my_pos(&la, &lo)) { map_project(la, lo, &V.cu, &V.cv); V.placed = 1; return; }
    for (int i = 0; i < aprs_db.nst; i++) if (aprs_db.st[i].has_pos) { map_project(aprs_db.st[i].lat, aprs_db.st[i].lon, &V.cu, &V.cv); V.placed = 1; return; }
}
static void marker(int x, int y, uint16_t c, int big)
{
    int r = big ? 5 : 3;
    for (int dy = -r; dy <= r; dy++) for (int dx = -r; dx <= r; dx++) {
        int d2 = dx * dx + dy * dy, px = x + dx, py = y + dy;
        if (d2 > r * r + r || px < 0 || py < 0 || px >= LCD_W || py >= LCD_H) continue;
        gfx_fb[py * LCD_W + px] = d2 >= (r - 1) * (r - 1) + 1 ? RGB565(0, 0, 0) : c;
    }
}
/* Keep a selected marker clear of its own callout. On a bare map the
 * missing-data banner gets the space otherwise used by attribution. */
static void station_info(const struct aprs_station *s,int y,int w)
{
    char row[80],time[12],date[16],dist[18];
    gfx_rect(48,y,w,72,ABLACK);
    gfx_rect(48,y,3,72,ACYAN);
    station_icon(s,66,y+12,0);
    snprintf_(row,sizeof row,"%s   %s  %ux",s->call,src_tag(s->src),s->count);
    bi_string(80,w-136,y+17,13,ACYAN,0,row);
    panel_date(s->heard_utc,time,date);
    snprintf_(row,sizeof row,"%s  %s",AZ("收包","RX"),time);
    bi_string(48+w-102,92,y+17,11,AMUTED,2,row);

    pos_text(s->lat,s->lon,row,sizeof row);
    bi_string(59,w-146,y+34,11,AWHITE,0,row);
    if (s->brg_deg<360) {
        dist_text(s,dist,sizeof dist);
        snprintf_(row,sizeof row,"%s  %03u deg",dist,s->brg_deg);
        bi_string(48+w-132,122,y+34,11,AWHITE,2,row);
    }
    const char *info=s->wx[0]?s->wx:s->comment[0]?s->comment:s->status;
    int n=0;
    if (s->speed_kmh>=0) n+=snprintf_(row+n,sizeof row-n,"%d km/h   ",s->speed_kmh);
    if (s->course>=0) n+=snprintf_(row+n,sizeof row-n,"%03d deg   ",s->course);
    if (s->alt_m) n+=snprintf_(row+n,sizeof row-n,"%d m   ",(int)s->alt_m);
    snprintf_(row+n,sizeof row-n,"%s%s%s",s->via,s->via[0] && s->path[0]?" > ":"",s->path);
    bi_string(59,w-21,y+50,11,AMUTED,0,row);
    snprintf_(row,sizeof row,"%c%c    %s   %s",s->sym_tab>=33 && s->sym_tab<=126?s->sym_tab:'-',
              s->sym>=33 && s->sym<=126?s->sym:'-',s->wx[0]?AZ("气象","WX"):AZ("备注","Note"),*info?info:"--");
    bi_string(59,w-21,y+66,11,AWHITE,0,row);
}
/* Each station keeps its true coordinate as a point. Place its G45
 * badge in nearby free space; a tap on either selects this station. */
struct badge_rect { short x,y,w,h; };
static struct badge_rect badges[APRS_NST];
static void station_markers(struct uiw *w,int own_x,int own_y)
{
    struct badge_rect used[2*APRS_NST+2];
    int ix[APRS_NST],n=order(ix),count=0,visible=0;
    int native=!ui_scr[SC_MAP].sd;
    memset(badges,0,sizeof badges);
    int highlighted=V.msel<0 && station_focus[0]?aprs_find(station_focus):V.msel;
    int info=-1;
    for (int r=0;r<n;r++) if (ix[r]==highlighted) {
        for (int p=r;p>0;p--) ix[p]=ix[p-1];
        ix[0]=highlighted;
        break;
    }
    for (int r=0;r<n;r++) {
        int i=ix[r],sx,sy;
        const struct aprs_station *s=aprs_db.st+i;
        if (!s->has_pos || s->killed || !map_screen_xy(w->x,w->y,w->w,w->h,V.z,V.cu,V.cv,s->lat,s->lon,&sx,&sy)) continue;
        ix[visible++]=i;
        used[count++]=(struct badge_rect){sx-3,sy-3,7,7};
    }
    if (own_x>=0) used[count++]=(struct badge_rect){own_x-12,own_y-12,24,24};
    if (native && visible && ix[0]==V.msel) {
        int sy=used[0].y+3;
        int top=map_coverage>0?38:56, y=sy<top+84 ? top+96:top;
        int width=arrows?276:372;
        used[count++]=(struct badge_rect){48,y,width,72};
        info=count-1;
    }
    for (int r=visible-1;r>=0;r--) {
        int i=ix[r],sx=used[r].x+3,sy=used[r].y+3;
        uint16_t ink=native?(i==highlighted?0xfeca:0x5ef3):aprs_db.st[i].src==SRC_APRS?0xd945:0x2adc;
        marker(sx,sy,ink,!native && i==V.msel);
    }
    for (int r=0;r<visible;r++) {
        int i=ix[r],sx=used[r].x+3,sy=used[r].y+3;
        const struct aprs_station *s=aprs_db.st+i;
        int width=uf_width(F_SMALL,s->call)+(native?30:6),height=native?22:15;
        for(int d=0;d<6;d++) {
            int x=d==0?sx+7:d<3?sx-13:d<5?sx+13-width:sx-7-width;
            int y=d==0 || d==5?sy-height+5:(d&1)?sy-height-5:sy+5;
            if (x<w->x || x+width>w->x+w->w || y<w->y+1 || y+height>=w->y+w->h) continue;
            if (native && (y<54 || y+height>229 || (x<190 && y+height>207) ||
               (x+width>422 && y<210) || (arrows && x+width>326 && y>48))) continue;
            int k=0;
            while(k<count && (used[k].x+used[k].w+1<=x || used[k].x>=x+width+1 ||
                             used[k].y+used[k].h+1<=y || used[k].y>=y+height+1)) k++;
            if (k<count) continue;
            used[count++]=badges[i]=(struct badge_rect){x,y,width,height};
            if (native) {
                shade(x,y,width,height);
                station_icon(s,x+13,y+11,1);
            } else gfx_rect(x,y,width,height,ABLACK);
            uf_text(F_SMALL,x+(native?26:3),y+(native?15:11),AWHITE,UF_BLEND,s->call);
            break;
        }
    }
    if (info>=0) station_info(aprs_db.st+V.msel,used[info].y,used[info].w);
}
static void map_widget(struct uiw *w, int full)
{
    uint32_t h;
    int32_t la, lo; int sx, sy;
    int native=!ui_scr[SC_MAP].sd;
    int have=aprs_my_pos(&la,&lo), course=aprs_map_course();
    if (map_refresh()) { V.placed=0; V.msel=-1; full=1; }
    map_w=w;
    if (!V.placed || (have && follow && !V.drag)) {
        if (have) { map_project(la,lo,&V.cu,&V.cv); V.placed=1; }
        else {
            centre_me();
            int z=V.placed ? 0 : map_705_centre(&V.cu,&V.cv);
            if (z) { V.z=map_saved_zoom?map_saved_zoom:z; V.placed=1; }
            else if (!V.placed) { V.cu=V.cv=0x80000000u; V.placed=1; }
        }
    }
    if (V.z < zmin()) V.z = zmin();
    if (V.z > zmax()) V.z = zmax();
    V.z=map_705_zoom(V.z,1);
    h = h32(h32(h32(h32(h32(2166136261u, aprs_db.seq), (uint32_t)V.z), V.cu), V.cv), (uint32_t)(V.msel + 2));
    h=h32(h32(h32(h,rad_hz),rad_mode),arrows+follow*2+have*4+(course+1)*8);
    h=h32(h,rad_theme*2+bi_zh);
    const char *me=aprs_my_symbol();
    if (have) h=h32(h32(h32(h,la),lo),me[0]*256+me[1]);
    if (!rad_view_can || (!full && h == w->sig)) return;
    w->sig = h;
    aprsv_map_draws++;
    map_draw(w->x, w->y, w->w, w->h, V.z, V.cu, V.cv);
    uf_clip(w->x, w->y, w->x + w->w, w->y + w->h);
    if (have && map_screen_xy(w->x, w->y, w->w, w->h, V.z, V.cu, V.cv, la, lo, &sx, &sy)) {
        if (native) aprs_icon(sx,sy,me[0],me[1],1);
        else {
            for (int k = -8; k <= 8; k++) { if (sx + k >= 0 && sx + k < LCD_W) gfx_fb[sy * LCD_W + sx + k] = RGB565(0, 140, 0); if (sy + k >= 0 && sy + k < LCD_H) gfx_fb[(sy + k) * LCD_W + sx] = RGB565(0, 140, 0); }
            marker(sx, sy, RGB565(0, 200, 0), 0);
        }
    } else sx=sy=-1;
    station_markers(w,sx,sy);
    if (!native && V.msel >= 0 && V.msel < aprs_db.nst) {
        char L[6][80]; int k = details(&aprs_db.st[V.msel], L, 4), bh = 14 * k + 6;
        gfx_rect(w->x + 4, w->y + 55, w->w - 64, bh, ui_pal[K_BG]);
        for (int i = 0; i < k; i++) uf_text(F_SMALL, w->x + 8, w->y + 67 + 14 * i, i ? ui_pal[K_TEXT] : ui_pal[K_ACCENT], UF_BLEND, L[i]);
    }
    if (native) {
        hud_draw(have,course);
    } else uf_text(F_SMALL,8,w->h-4,AWHITE,UF_BLEND,"(C) OpenStreetMap contributors");
    uf_clip(0, 0, LCD_W, LCD_H);
}
void aprsv_widget(struct uiw *w, int full) { if (w->type == W_MAP) map_widget(w, full); else list_widget(w, full); }

static void pan(int dx, int dy) { follow=0; int sh = 24 - V.z; V.cu += (uint32_t)(dx * (1 << sh)); V.cv += (uint32_t)(dy * (1 << sh)); rad_ui_mark(); }
static void zoom(int d) { int z = V.z + d; if (z < zmin()) z = zmin(); if (z > zmax()) z = zmax(); z=map_705_zoom(z,d); if (z != V.z) { map_saved_zoom=V.z=z; rad_ui_mark(); } }
int aprsv_knob(int delta) {
    if (ui_cur==SC_APRS && !ui_scr[SC_APRS].sd) { panel_turn(delta); return 1; }
    if (ui_cur==SC_APRS && V.view==V_HISTORY) {
        int pages=(aprs_hist_n+HIST_PAGE-1)/HIST_PAGE;
        if (pages && V.sel<0) {
            V.page=((V.page/HIST_PAGE+pages+delta%pages)%pages)*HIST_PAGE;
            rad_ui_mark();
        }
        return 1;
    }
    if (ui_cur != SC_MAP) return 0;
    zoom(delta > 0 ? 1 : -1); return 1; }
int aprsv_touch(const struct o705_touch *e)
{
    struct uiw *w = map_w;
    if (notice_touch || (aprsv_notice==2 && standby())) return notice_input(e);
    if (ui_cur==SC_APRS && !ui_scr[SC_APRS].sd) return panel_touch(e);
    if (ui_cur != SC_MAP || !w) return 0;
    if (e->down && !V.drag) {
        if (e->x < w->x || e->x >= w->x + w->w || e->y < w->y || e->y >= w->y + w->h) return 0;
        slot=ui_scr[SC_MAP].sd?0:hud_hit(e->x,e->y);
        V.drag = 1; V.dx0 = e->x; V.dy0 = e->y; V.cu0 = V.cu; V.cv0 = V.cv; V.moved = 0; V.t_down = ms_now();
        return 1;
    }
    if (!V.drag) return 0;
    if (e->down) {
        int dx = (int)e->x - V.dx0, dy = (int)e->y - V.dy0, sh = 24 - V.z;
        if (dx * dx + dy * dy > 64) V.moved = 1;
        if (slot) return 1;
        if (V.moved) { follow=0; V.cu = V.cu0 - (uint32_t)(dx * (1 << sh)); V.cv = V.cv0 - (uint32_t)(dy * (1 << sh)); rad_ui_mark(); }
        return 1;
    }
    V.drag = 0;
    if (slot) {
        int k=slot; slot=0;
        if (V.moved || k!=hud_hit(e->x,e->y)) return 1;
        if (k==8 && ms_now()-V.t_down>=500) { arrows=!arrows; rad_ui_mark(); }
        else if (k==17) { if (!aprsv_back()) ui_action(A_BACK,0,0); }
        else if (k==5) aprsv_open(0);
        else aprsv_action(0,k);
        return 1;
    }
    if (arrows && !V.moved) { arrows=0; rad_ui_mark(); return 1; }
    if (!V.moved) {                                                 /* a tap: the nearest marker within 20 px, else none */
        int best = -1, bd = 400, sx, sy;
        for (int i = 0; i < aprs_db.nst; i++) {
            const struct aprs_station *s = &aprs_db.st[i]; int d;
            if (!s->has_pos || s->killed || !map_screen_xy(w->x, w->y, w->w, w->h, V.z, V.cu, V.cv, s->lat, s->lon, &sx, &sy)) continue;
            const struct badge_rect *b=badges+i;
            if (V.dx0>=b->x && V.dx0<b->x+b->w && V.dy0>=b->y && V.dy0<b->y+b->h) { best=i; break; }
            d = (sx - V.dx0) * (sx - V.dx0) + (sy - V.dy0) * (sy - V.dy0);
            if (d < bd || (d==bd && best>=0 && (int32_t)(s->heard_ms-aprs_db.st[best].heard_ms)>0)) { bd = d; best = i; }
        }
        V.msel = best; rad_ui_mark();
    }
    return 1;
}

/* actions (aprs:<n>) and binds (aprs.<n>) of ui/APRS.LAY and ui/MAP.LAY */
int aprsv_action(int a, int arg)
{
    (void)a;
    switch (arg) {
    case 0: aprs_beacon_now(); break;
    case 1: aprs_qsy(); break;
    case 2: V.view = V.view == V_MSGS ? V_LIST : V_MSGS; V.page=0; V.sel = -1; break;
    case 16: V.view = V.view == V_HISTORY ? V_LIST : V_HISTORY; V.page=0; V.sel=-1; break;
    case 3: aprs_db_clear(); V.page=0; V.sel = -1; V.msel = -1; rad_say("APRS: list cleared"); break;
    case 4: aprsv_open(5); break;
    case 5: aprsv_open(0); break;
    case 6: zoom(1); break;
    case 7: zoom(-1); break;
    case 8: V.placed = 0; follow=1; arrows=0; V.msel=-1; station_focus[0]=0; rad_ui_mark(); break;
    case 9: pan(-160, 0); break;
    case 10: pan(160, 0); break;
    case 11: pan(0, -80); break;
    case 12: pan(0, 80); break;
    case 13: aprs_dprs_now(); break;
    case 14: if (V.view==V_HISTORY) { aprsv_knob(1); break; } V.page = V.page + 8 < aprs_db.nst ? V.page + 8 : V.page; break;
    case 15: if (V.view==V_HISTORY) { aprsv_knob(-1); break; } V.page = V.page >= 8 ? V.page - 8 : 0; break;
    default: if (arg == 100 && list_w) {                             /* a list row tapped: its details / back */
                 if (V.view==V_HISTORY) {
                     int row=(ui_last_touch[1]-list_w->y)/HIST_HEIGHT;
                     const struct aprs_hist_entry *p=row<HIST_PAGE ? aprs_history(V.page+row) : 0;
                     if (V.sel>=0) V.sel=-1;
                     else if (p) { V.sel=row; selected=*p; }
                     break;
                 }
                 int ix[APRS_NST], n = order(ix), rows = list_w->rows > 0 ? list_w->rows : 8, r = V.page + (ui_last_touch[1] - list_w->y) / (list_w->h / rows);
                 V.sel = V.sel >= 0 ? -1 : r < n ? ix[r] : -1;
             }
             break;
    }
    rad_ui_mark();
    return 1;
}
int aprsv_bind(int b, int arg, char *o, int cap)
{
    struct aprs_rx_status s; char f[24]; int32_t la, lo;
    (void)b;
    aprs_rx_status(&s);
    switch (arg) {
    case 0:                                                         /* the APRS header */
        if (V.view==V_HISTORY) {
            snprintf_(o,cap,"APRS   RX history   %d/64    UTC   km   deg      %d/%d   MULTI",
                      aprs_hist_n, V.page/HIST_PAGE+1,aprs_hist_n?(aprs_hist_n+7)/8:1);
            return 1;
        }
        rad_freq_text(rad_hz, f, sizeof f);
        snprintf_(o, cap, "APRS %s %s  %s  %u st  %u pk%s", f, rad_mname[rad_mode % MIF_NMODES], s.on ? (s.dcd ? "RX DCD" : "RX") : "RX off", (unsigned)aprs_db.nst, s.frames,
                  aprs_on_freq() ? "" : "  (QSY)");
        return s.on;
    case 1:                                                         /* the map header */
        map_unproject(V.cu, V.cv, &la, &lo); pos_text(la, lo, f, sizeof f);
        snprintf_(o, cap, "MAP z%d  %s  %u st", V.z, f, (unsigned)aprs_db.nst);
        return 0;
    case 16: snprintf_(o,cap,"%s",V.view==V_HISTORY?"LIST":"HIST"); return V.view==V_HISTORY;
    case 2: snprintf_(o, cap, "%s", V.view != V_MSGS ? "MSGS" : "LIST"); return V.view == V_MSGS;
    default: o[0] = 0; return 0;
    }
}
