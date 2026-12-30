/* Receiver panels ported from BI1BIF J140 30276c92 samples/ftx and
 * samples/sstv-*. Native tasks, addresses and RF handlers are not imported.
 * The existing DIGI lifecycle, IQ lease, UTC, columns and modal stack remain. */
#define OD(c,e) (bi_zh ? (c) : (e))
#define OD_INK ui_pal[K_TEXT]
#define OD_DIM ui_pal[K_DIM]
#define OD_CQ ui_pal[K_CUR]
#define OD_ROW ui_pal[K_BG]
#define OD_HEAD ui_pal[K_KEYON]
#define OD_EDGE ui_pal[K_LINE]
#define OD_ACC ui_pal[K_ACCENT]
#define OD_N(a) (int)(sizeof(a)/sizeof((a)[0]))
static int od_is_ft(void) {return dg_mode_cur==DG_FT8 || dg_mode_cur==DG_FT4;}
static int od_panel(void) {
    return (ui_cur==SC_DIGI || ui_cur==SC_DGIMG) && !ui_scr[ui_cur].sd &&
           (od_is_ft() || dg_mode_cur==DG_SSTV);
}
static int od_dirty, od_notice;
static struct rad_vfo od_return;
static void od_mark(void) {od_dirty=1;rad_ui_mark();}
static void od_key(int x,int y,int w,int h,const char *t,int state) {
    bi_k1(x,y,w,h,t,13,state);
}
static int od_hit(int x,int y,int l,int t,int w,int h) {
    return (unsigned)(x-l)<(unsigned)w && (unsigned)(y-t)<(unsigned)h;
}
static uint32_t od_read32(const uint8_t *b) {
    return b[0]|(uint32_t)b[1]<<8|(uint32_t)b[2]<<16|(uint32_t)b[3]<<24;
}
static void od_header(const struct dg_status *st,const struct o705_utc *u,int tall) {
    (void)st;(void)u;(void)tall;
    char f[10];snprintf_(f,sizeof f,"FIL%d",rad_fil);
    bi_rx_head(mname[dg_mode_cur],f);
}
static int od_top(int x,int y,int held) {
    if(od_hit(x,y,8,58,68,24))ui_action(A_DG_MODE,0,0);
    else if(od_hit(x,y,82,58,68,24))ui_action(A_SHEET,SC_FIL,0);
    else if(od_hit(x,y,206,0,76,24)) ui_action(A_DG_TIME,0,0);
    else if(od_hit(x,y,164,24,316,53)) ui_action(A_DG_BAND,held?-1:1,held);
    else return 0;
    return 1;
}
#include "owner_ft.inc"
#include "owner_picture.inc"
static void owner_starting(void) {
    if(od_is_ft() || dg_mode_cur==DG_SSTV) {
        if(!od_return.hz) od_return=(struct rad_vfo){rad_hz,rad_mode,rad_fil};
        if(od_is_ft()) ft_start();
        else pic_start_view();
    }
    od_notice=0;
    od_mark();
}
static void owner_decoder_close(void) {
    if(dgv_running){dg_stop();dgv_running=0;}
    if(!od_return.hz)return;
    rad_mode_set(od_return.mode);
    rad_mode_fil(od_return.mode,od_return.fil);
    if(rad_hz!=od_return.hz)rad_set_freq(od_return.hz);
    od_return.hz=0;
}
static void owner_exit(int to) {
    if(!od_return.hz || (!ui_is_home(to) && to!=SC_SCOPE && to!=SC_APRS && to!=SC_MAP &&
       to!=SC_DATV && to!=SC_FDV && to!=SC_PMR))return;
    owner_decoder_close();
}
void owner_digi_open(int mode) {
    if(mode<DG_FT8 || mode>=DG_NMODES)return;
    if(dgv_running)dg_stop();
    dgv_running=0;dg_mode_cur=mode;dsc_k=0;
    int dest=is_img(mode)?SC_DGIMG:SC_DIGI;
    if(ui_cur!=dest)ui_go(dest);
    else {cwv_screen(ui_cur,ui_cur);start();}
    od_mark();
}
void owner_ft_open(int ft4) {owner_digi_open(ft4?DG_FT4:DG_FT8);}
void owner_sstv_open(void) {owner_digi_open(DG_SSTV);}
void owner_fax_open(void) {owner_digi_open(DG_WEFAX);}
int owner_digi_draw(int full) {
    static uint32_t stamp,previous_state;
    if(!od_panel())return 0;
    take();
    struct dg_status st;struct o705_utc u;
    dg_status(&st);api_utc_get(&u);
    if(!rad_view_can)return 1;
    uint32_t key=h32(h32(h32(rad_hz,rad_fil+rad_mode*8),st.state),u.unix_s);
    key=h32(key,bi_zh+2*rad_vfo+4*rad_s_scale());
    if(od_is_ft()) {
        owner_ft_status();
        key=h32(key,u.ms/100u);
        if(ft_page==FT_SCOPE)key=h32(key,wf_rows);
        if(!full && !od_dirty && stamp==key)return 1;
        if (!ft_hist && (ft_page==FT_LIST || ft_page==FT_SCOPE)) od_header(&st,&u,0);
        uint32_t status=st.state*2u+!!dgv_running;
        ft_draw(&u,full || od_dirty || (!ft_hist && previous_state!=status && !ft_n));
        previous_state=status;
    } else {
        struct dg_image im;
        dg_image(&im);
        key=h32(key,im.changed);
        key=h32(key,(uint32_t)api_album_status);
        if(!full && !od_dirty && stamp==key && !pic.loading)return 1;
        pic_draw(&st,&u,&im);
    }
    stamp=key;od_dirty=0;
    if(od_notice){
        aa_rrect(52,72,376,128,5,OD_ROW,OD_ACC,OD_ROW);
        bi_string(66,348,101,15,OD_CQ,1,od_is_ft()?OD("FT8 / FT4 仅接收","FT8 / FT4 receive only")
                                            :OD("图像模式仅接收","Image mode RX only"));
        gfx_rect(66,111,348,1,OD_EDGE);
        bi_string(66,348,136,13,OD_INK,1,OD("发射已锁定  未启动任何任务","TX locked. No sequence started."));
        od_key(164,153,152,34,OD("返回","Back"),0);
    }
    if(!full)gfx_present(0,0,480,272);
    return 1;
}
int owner_digi_back(void) {
    if(od_panel()){
        if(od_notice){od_notice=0;od_mark();return 1;}
        if(od_is_ft()?ft_back():pic_back())return 1;
    }
    /* Only BACK that actually pops a decoder releases the IQ ring here.
     * Temporary overlays (MENU, MULTI, tuning) keep the running session.
     * The caller restores the invoking page and its original selection. */
    if(ui_cur==SC_DIGI || ui_cur==SC_DGIMG)owner_decoder_close();
    return 0;
}
int owner_digi_touch(int x,int y,int held) {
    if(!od_panel())return 0;
    if(od_notice)od_notice=0;
    else if(od_is_ft())ft_touch(x,y,held);
    else pic_touch(x,y,held);
    od_mark();
    return 1;
}
