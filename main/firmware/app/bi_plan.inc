/* Receive aids only. Segment boundaries in 100 Hz, upper edge excluded.
 * Keep the FT8 targets in sync with the actual decoder dial table. */
#include "dg.h"
enum { BP_CW, BP_DATA, BP_BEACON, BP_PHONE };
struct bp_zone { uint32_t lo,hi; unsigned type,regions; };
static const struct bp_zone bp_zones[]={
 {18000,18300,0,7},{18300,18400,1,7},{18400,20000,3,7},
 {35000,35350,0,4},{35000,35700,0,3},{35700,36000,1,3},{35350,36000,1,4},
 {36000,38000,3,7},{38000,39000,3,6},{39000,40000,3,2},
 {53515,53540,0,7},{53540,53665,1,7},
 {70000,70300,0,4},{70000,70400,0,3},{70300,70400,1,4},{70400,70800,1,7},
 {70800,72000,3,7},{72000,73000,3,2},
 {101000,101300,0,7},{101300,101500,1,7},
 {140000,140700,0,7},{140700,140995,1,4},{140995,141005,2,4},{141005,143500,3,4},
 {140700,140990,1,3},{140990,141010,2,3},{141010,141120,1,3},{141120,143500,3,3},
 {180680,180950,0,7},{180950,181095,1,7},{181095,181105,2,7},{181105,181680,3,7},
 {210000,210700,0,7},{210700,211495,1,7},{211495,211505,2,7},{211505,214500,3,7},
 {248900,249150,0,7},{249150,249295,1,7},{249295,249305,2,7},{249305,249900,3,7},
 {280000,280700,0,7},{280700,281900,1,7},{281900,282250,2,7},{282250,290000,3,7},
 {500000,501000,0,7},{501000,501500,3,7},{501500,503500,1,7}
};
static int bp_zone_at(uint32_t hz)
{
    for(unsigned i=0;i<sizeof(bp_zones)/sizeof(*bp_zones);i++){
        const struct bp_zone *z=bp_zones+i;
        if((z->regions&(1u<<bi_plan[1])) && hz>=z->lo*100 && hz<z->hi*100)return (int)i;
    }
    return -1;
}
static int bp_ok(void){
    return rad_on && !rad_tx_st && !rad_xfc && !rad_split && !rad_dtx &&
        xvtr_act<0 && (ui_cur==SC_MAIN || ui_cur==SC_SCOPE || ui_cur==SC_ANALOG || ui_cur==SC_DUAL);
}
static uint32_t bp_pending,bp_time;
static int bp_vfo,bp_mode;
void bi_plan_tune(uint32_t old)
{
    int following=bp_pending==old && bp_mode==rad_mode && bp_vfo==rad_vfo;
    bp_pending=0;
    if(!bi_plan[2] || !bp_ok() || old==rad_hz)return;
    int next=bp_zone_at(rad_hz);
    if(next<0 || (bi_plan[3] && !following && bp_zone_at(old)==next))return;
    bp_pending=rad_hz;bp_time=ms_now();bp_vfo=rad_vfo;bp_mode=rad_mode;
}
void bi_plan_tick(uint32_t t)
{
    if(!bp_pending)return;
    if(!bi_plan[2] || !bp_ok() || bp_pending!=rad_hz || bp_mode!=rad_mode || bp_vfo!=rad_vfo){bp_pending=0;return;}
    if(t-bp_time<210u)return;
    if(t-bp_time>2000u){bp_pending=0;return;}
    int i=bp_zone_at(rad_hz);
    bp_pending=0;
    if(i<0)return;
    const struct bp_zone *z=bp_zones+i;
    if(z->type==BP_CW)rad_mode_set(rad_mode==MIF_CWR?MIF_CWR:MIF_CW);
    if(z->type==BP_PHONE)rad_mode_set(rad_hz<10000000u?MIF_LSB:MIF_USB);
}
static int bp_x(uint32_t hz)
{
    int64_t d=(int64_t)hz-rad_hz;
    int sp=rad_span_hz(rad_span);
    if(d*2<=-sp)return 0;
    if(d*2>=sp)return 480;
    return 240+(int)(d*480/sp);
}
static uint32_t bp_ft(int *cx)
{
    if(!bi_plan[4])return 0;
    for(int i=0;i<RAD_NBAND;i++){
        uint32_t hz=dg_band_dial(DG_FT8,i);
        if(!hz || hz>54000000u)continue;
        int x=bp_x(hz);
        if(x>0 && x<480){*cx=x<19?19:x>461?461:x;return hz;}
    }
    return 0;
}
int bi_plan_height(const struct uiw *w)
{
    if(!bi_plan[0] || !rad_scope || xvtr_act>=0 || !w || w->w!=480 || w->rows<60 ||
       ui_scr[ui_cur].sd || (ui_cur!=SC_MAIN && ui_cur!=SC_SCOPE && ui_cur!=SC_DUAL && ui_cur!=SC_ANALOG))return 0;
    int sp=rad_span_hz(rad_span);
    for(unsigned i=0;i<sizeof(bp_zones)/sizeof(*bp_zones);i++){
        const struct bp_zone *z=bp_zones+i;
        if((z->regions&(1u<<bi_plan[1])) && z->lo*100<rad_hz+sp/2 && z->hi*100+sp/2>rad_hz)return 16;
    }
    int cx;
    return bp_ft(&cx)?16:0;
}
static void bp_draw(int y)
{
    const char *names[]={"CW",BI("数据","DATA"),BI("信标","BCN"),rad_hz<10000000u?"LSB":"USB"};
    static const uint16_t cols[]={C(40,70,92),C(27,78,69),C(95,75,34),C(50,60,78)};
    int cx=0;
    uint32_t ft=bp_ft(&cx);
    gfx_rect(0,y,480,16,BI_SCALE);
    for(unsigned i=0;i<sizeof(bp_zones)/sizeof(*bp_zones);i++){
        const struct bp_zone *z=bp_zones+i;
        if(!(z->regions&(1u<<bi_plan[1])))continue;
        int l=bp_x(z->lo*100),r=bp_x(z->hi*100),k=z->type;
        if(l>=r)continue;
        gfx_rect(l,y,r-l,16,cols[k]);
        if(ft && cx+19>l && cx-19<r){
            if(cx-l>r-cx)r=cx-19;else l=cx+19;
        }
        if(r-l>=text_width(names[k],11)+6)bi_string(l,r-l,y+13,11,FG,1,names[k]);
    }
    if(ft){
        gfx_rect(cx-18,y,36,16,ACC);
        bi_string(cx-18,36,y+13,11,C(8,12,16),1,"FT8");
    }
    gfx_rect(239,y,3,2,ACC);
    gfx_rect(239,y+14,3,2,ACC);
}
int bi_plan_tap(int x,int y)
{
    if(!bi_plan[0])return 0;
    struct uiscr *sc=&ui_scr[ui_cur];
    for(int i=0;i<sc->n;i++){
        const struct uiw *w=sc->w+i;
        if(w->type!=W_SCOPE || y<w->y || y>=w->y+bi_plan_height(w))continue;
        int cx=0;
        uint32_t hz=bp_ft(&cx);
        if(!hz || x<cx-18 || x>=cx+18)return 0;
        if(bp_ok() && !rad_set_freq(hz)){bp_pending=0;owner_ft_open(0);}
        return 1;
    }
    return 0;
}
