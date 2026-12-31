/* Full-height 4:3 experimental ATV viewer. Kept within Picture. */
#include "atv.h"
#include "dg.h"
static struct {
    unsigned picture,vision,sound,active,scan,best,score,deadline,show_state;
    int pending;
    unsigned mismatch;
    int audio,trim,silent,running,nofm,mix;
    unsigned start,step,gain,painted,last,oldspan,shown,raw_time;
    int pressed,menu,dirty,was_muted,was_scope,wfm_fil,caller;
} av;
static const unsigned avsteps[]={10000,1000,100000,1000000};
static const char *const avlabel[]={"10k","1k","100k","1M"};
static const char *const avnorm[]={"AUTO","M","B/G","I","D/K"};
static const char *const avv[]={"AUTO","PAL","NTSC","PAL Color"};
static const int avoffset[]={0,4500000,5500000,5999600,6500000};
int av_active(void){return av.running;}
static unsigned av_if(void)
{
    return av.picture+(av.audio?avoffset[av.active]+av.trim*1000:0);
}
static void av_tune(void)
{
    /* A same-channel change of picture format keeps only the last
       confirmed video gain. All sync, sound and tuning state is reset. */
    unsigned warm=atv.status==ATV_LOCK && atv.auto_gain && !atv.sound &&
                  !av.audio && av.picture==atv.hz ? atv.gain : 1;
    if(!rad_muted)rad_set_mute(1);
    atv_request(0,0,0);
    av.dirty=1;
    unsigned hz=av_if();
    if(!o705_sub_plan(av.picture)){
        av.scan=0;atv.status=ATV_RANGE;
        return;
    }
    if(!o705_sub_plan(hz) || (hz!=rad_hz && rad_set_freq(hz))){
        atv.status=ATV_RANGE;
        return;
    }
    /* WFM and the video stream both need SSIF3. Release WFM only for
       a real tune and restore the user's filter when leaving. */
    if(rad_mode==MIF_WFM)rad_mode_fil(MIF_FM,2);
    atv_request(1,hz,av.gain);
    if(atv.auto_gain)atv.gain=warm;
    atv.vision=av.vision;atv.ntsc=av.vision==2;
    atv.sound=av.audio?av.active:0;
    atv.color=!av.audio && av.vision==3;
    atv.probe=av.audio && av.scan;
    atv.mix=av.mix?av.active:0;
    atv.mix_trim=av.mix?av.trim:0;
    atv.mix_mute=av.scan || av.silent;
    av.deadline=av.mix?0:ms_now()+1800;
}
static void av_rescore(void)
{
    av.score=av.best=av.nofm=0;
    av.scan=(av.audio || av.mix) && !av.sound;
    av.active=av.sound?av.sound:4;
    av.deadline=0;
}
static void av_audio_tune(void)
{
    av_rescore();
    if(av.mix && atv_companion(av.active,av.trim))return;
    av_tune();
}
static void av_set(unsigned hz)
{
    if(!av.audio && hz!=av.picture && atv.hz==av.picture &&
       atv.vision==av.vision && rad_mode!=MIF_WFM && atv_follow(hz)){
        if(!rad_set_freq(hz)){
            av.picture=hz;
            if(av.mix && !av.sound){
                av.scan=1;av.best=av.score=av.nofm=av.deadline=0;
                av.active=4;
            }
            return;
        }
        atv_request(0,0,0);
    }
    av.picture=hz;av_rescore();av_tune();
}
/* One bounded, visible 1 kHz-grid correction on IF -> PAL colour.
   No background VFO writes, no crossing a stock LO boundary. Manual
   tuning always wins. Follow smaller residuals in the PAL mixer. */
static void av_vision(unsigned vision)
{
    unsigned hz=av.picture;
    if(!av.audio && vision==3 && !atv.color && !atv.ntsc &&
       atv.status==ATV_LOCK && atv.hz==hz && rad_hz==hz &&
       atv.rf_valid && atv.rf_consistent>=3 && ms_now()-atv.rf_seen<300u &&
       !rad_tx_st && !rad_tx_en && !rad_rit && !rad_xfc){
        int q=atv.rf_peak_hz;
        if(q>=-6000 && q<=6000 && (q<=-750 || q>=750)){
            int step=(q>0?q+500:q-500)/1000;
            int64_t next=(int64_t)hz+step*1000;
            if(next>=MIF_F_MIN && next<=MIF_F_MAX && next/1000000==hz/1000000 &&
               o705_sub_plan((unsigned)next)) hz=(unsigned)next;
        }
    }
    av.vision=vision;
    if(!av.audio)av_set(hz);
}
static void av_scan(unsigned t)
{
    if(!av.scan)return;
    if(av.mix){
        /* Nothing here retunes the image. Wait for stable video first,
           then discard the previous channel's queued FM before scoring. */
        if(atv.status!=ATV_LOCK){av.deadline=0;return;}
        if(!av.deadline){
            if(av.active!=atv.mix && !atv_companion(av.active,av.trim))return;
            av.deadline=(t+180u)|1u;return;
        }
        if((int32_t)(t-av.deadline)<0)return;
        if(atv.mix_ready && atv.mix_score>av.score){
            av.score=atv.mix_score;av.best=av.active;
        }
        unsigned next=av.active>1?av.active-1:av.best?av.best:4;
        if(next!=atv.mix && !atv_companion(next,av.trim))return;
        if(av.active==1){av.scan=0;av.nofm=!av.best;}
        av.active=next;av.deadline=(t+180u)|1u;
        return;
    }
    if(atv.status<ATV_BUSY && (int32_t)(t-av.deadline)<0 &&
       !(atv.status==ATV_LOCK && atv.fields>=5) && atv.fields<20)return;
    if(atv.status==ATV_LOCK && atv.quality>av.score){
        av.best=av.active;av.score=atv.quality;
    }
    if(av.active>1)av.active--;
    else {
        av.scan=0;
        if(!av.best){
            atv_request(0,0,0);av.nofm=av.dirty=1;
            if(rad_hz!=av.picture)rad_set_freq(av.picture);
            atv.status=ATV_NO_DATA;return;
        }
        av.active=av.best;
    }
    av_tune();
}
/* The radio message strip is not drawn on the Picture list.
 * Use this same check for the visible row and both activation paths. */
static const char *av_blocked(void)
{
    if(rad_tx_st || rad_tx_en)return BI("请先禁发","Disable TX first");
    if(!rad_on)return BI("请先打开接收","Turn RX on");
    if(xvtr_act>=0)return BI("请关闭变频","Turn XVTR off");
    if(fdvw_running())return BI("请退出 FreeDV","Exit FreeDV first");
    if(datv_running)return BI("请退出 DATV","Exit DATV first");
    if(rad_rit)return BI("请关闭 RIT","Turn RIT off");
    if(rad_xfc)return BI("请松开 XFC","Release XFC");
    return 0;
}
static unsigned av_scope_error,av_changed,av_percent;
static int av_failure;
static const char *av_reason(int rc)
{
    if(rc==AV_RESTORE)return BI("接收恢复失败 禁发","RX restore failed / TX off");
    if(rc==AV_TIMEOUT)return BI("加载超时","Load timeout");
    if(rc==AV_STALLED)return BI("加载无进度","Loader stalled");
    if(rc==AV_IQ)return BI("IQ 忙","IQ busy");
    if(rc==AV_STOP)return BI("接收未停止","RX stop failed");
    if(rc==AV_START-O705_RXW_FPGA)return BI("FPGA 加载失败","FPGA failed");
    if(rc==AV_START-O705_RXW_DSP)return BI("DSP 加载失败","DSP failed");
    if(rc==AV_START-O705_RXW_SUBCPU)return BI("子控无应答","Sub CPU unavailable");
    if(rc<=AV_START)return BI("接收启动失败","RX start failed");
    if(rc==AV_RAM)return BI("模块内存不足","Module RAM full");
    if(rc<=AV_LOAD)return BI("模块加载失败","Module failed");
    return BI("接收忙","Receiver busy");
}
static const char *av_hint(void)
{
    const char *reason=av_blocked();
    if(reason)return reason;
    if(av_failure)return av_reason(av_failure);
    if(av_scope_error && rad_scope && ms_now()-av_scope_error<5000u)
        return BI("频谱忙 请重试","Scope busy, retry");
    return 0;
}
/* Keep the caller alive under the receive-only ATV viewer. The Picture
   menu has its own status row. Other pickers use their noninteractive header. */
static const char *av_warning;
static unsigned av_when;
static int av_origin;
static void av_warn(const char *text)
{
    if(ui_cur!=SC_MODE && ui_cur!=SC_DGMODE && ui_cur!=SC_FUNC)return;
    av_origin=ui_cur; av_warning=text; av_when=ms_now();
    rad_ui_fresh();
}
void av_banner(void)
{
    if(!av_warning)return;
    if(ui_cur!=av_origin || ms_now()-av_when>=3000u){
        av_warning=0; rad_ui_fresh(); return;
    }
    if(!rad_view_can)return;
    gfx_rect(0,0,480,22,BG);
    bi_string(0,480,17,13,AMBER,1,av_warning);
    gfx_present(0,0,480,22);
}
void owner_pmr_open(void)
{
    const char *reason=av_blocked();
    if(!reason && dgv_running && ui_cur==SC_GROUP)reason=BI("请退出数字解码","Exit DIGI first");
    if(reason){ av_warn(reason); return; }
    av_warning=0;
    if(dgv_running){dg_stop();dgv_running=0;}
    if(dv_mode)owner_dv_set(VOFF);
    ui_go(SC_PMR);
}
void av_open(void)
{
    if(av_active())return;
    const char *reason=av_blocked();
    av_scope_error=0;av_failure=0;
    if(reason){log_printf("ATV: blocked %s, mode=%d",reason,rad_mode);av_warn(reason);rad_say("ATV %s",reason);return;}
    av_warning=0; memset(&av,0,sizeof av);av.caller=ui_cur;
    av.wfm_fil=rad_mode==MIF_WFM?rad_fil:0;
    av.start=rad_hz;av.oldspan=rad_span;av.was_scope=rad_scope;
    av.was_muted=rad_muted;av.gain=16;
    if(rad_scope && rad_scope_set(0)){
        av_scope_error=ms_now();av_warn(BI("频谱忙 请重试","Scope busy, retry"));rad_ui_mark();return;
    }
    /* The Picture group can still have a background USB-D (FT8 etc.)
       decoder. Use the same shutdown here as in MODE and FUNCTION.
       atv_profile will still refuse an unrelated owner.
       A decoder under a picker still owns IQ. Leaving the picker restarts
       the previous decoder through dgv_screen() only if the user returns. */
    if(dgv_running){
        log_printf("ATV: stop background decoder first, mode=%d",rad_mode);
        dg_stop();dgv_running=0;
    }
    if(!rad_muted)rad_set_mute(1);
    /* RDS acquires SSIF3 on every WFM poll. Leave WFM before asking
       for a profile, so its normal owner can release the IQ stream.
       Never tear a stream away from an unrelated decoder. */
    av.running=1; /* do not save temporary FM in the band stack */
    if(av.wfm_fil)rad_mode_fil(MIF_FM,2);
    av_percent=0;av_changed=ms_now();av.silent=av.was_muted;gfx_overlay_off();av.pending=1;av.deadline=ms_now();rad_ui_fresh();
}
void av_close(void)
{
    if(!av_active())return;
    log_printf("ATV: close page=%d/%d on=%d pending=%d rc=%d dial=%u target=%u",
               ui_cur,av.caller,rad_on,av.pending,av_failure,rad_hz,atv.hz);
    if(!rad_muted)rad_set_mute(1);
    if((!av.pending || av_percent==100) && rad_view_can){
        gfx_fill(BG);bi_string(0,480,138,13,FG,1,BI("正在切换  仅接收","Switching to radio / RX only"));
        gfx_present(0,0,480,272);
    }
    atv_request(0,0,0);
    if(rad_hz!=av.start && rad_on)rad_set_freq(av.start);
    int ok=atv_profile(0)>0;
    if(!ok)av_failure=AV_RESTORE;
    if(av.wfm_fil && rad_on)rad_mode_fil(MIF_WFM,av.wfm_fil);
    av.running=0;
    if(av_failure)av_warn(av_reason(av_failure));
    rad_span=av.oldspan;
    if(ok && av.was_scope && rad_on && !rad_scope)rad_scope_set(1);
    if(ok && !av.was_muted && rad_muted)rad_set_mute(0);
    rad_ui_fresh();
}
void av_key(int bit)
{
    if(av.pending){if(bit==10)av_close();return;}
    if(bit==10 || (bit==1 && av.menu)){
        if(av.menu){av.menu=0;av.dirty=1;}
        else av_close();
    } else if(bit==1){av.step=(av.step+1)%4;av.dirty=1;}
    else if(bit==6){av.menu=!av.menu;av.dirty=1;}
}
void av_knob(int delta)
{
    if(av.pending)return;
    if(!delta)return;
    if(av.menu){
        int g=(int)av.gain+delta;
        av.gain=g<0?0:g>16?16:(unsigned)g;
        av_set(av.picture);return;
    }
    int64_t hz=(int64_t)av.picture+(int64_t)delta*avsteps[av.step];
    if(hz>=MIF_F_MIN && hz<=MIF_F_MAX)av_set((unsigned)hz);
}
static int av_hit(int x,int y)
{
    if(av.menu && x>=9 && x<354 && y>=26 && y<231 && (y-26)%35<30)
        return 6+(y-26)/35;
    if(av.menu && x>=9 && x<354 && y>=236 && y<270)return 12;
    if(x<367 || x>=477)return 0;
    if(!av.menu && !av.audio && y>=88 && y<149)return 13;
    if(y>=207 && y<235)return 1;
    if(y>=239 && y<268)return 2;
    if(av.menu && y>=88 && y<196 && (y-88)%36<32)return 3+(y-88)/36;
    return 0;
}
void av_touch(int x,int y,int phase)
{
    if(av.pending)return;
    if(!phase)av.pressed=av_hit(x,y);
    else if(phase==1 && av_hit(x,y)!=av.pressed)av.pressed=0;
    else if(phase==2) {
        int k=av.pressed;av.pressed=0;
        if(!k)return;
        if(k==1 && !av.menu)av.step=(av.step+1)%4;
        else if(k==2)av.menu=!av.menu;
        else if(k==3){av.gain=av.gain==16?atv.gain:16;av_set(av.picture);}
        else if(k==4)av_set(175250000u);
        else if(k==5)av_set(av.start);
        else if(k==1)av_set(av.picture);
        else if(k==6){
            if(av.audio)av.audio=0;
            else if(av.mix){av.mix=0;av.audio=1;}
            else {av.mix=1;av.trim=av.trim/2*2;}
            av_set(av.picture);
        }
        else if(k==13)av_vision(av.vision==3?0:3);
        else if(k==7)av_vision((av.vision+1)%4);
        else if(k==8){av.sound=(av.sound+1)%5;if(av.audio || av.mix)av_audio_tune();}
        else if(k==9 || k==10){
            int trim=av.trim+(k==9?-1:1)*(av.mix?2:1);
            if(trim>=-50 && trim<=50){av.trim=trim;if(av.audio || av.mix)av_audio_tune();}
        }else if(k==11)av.silent=!av.silent;
        else if(k==12)av_set(471250000u);
        av.dirty=1;
    }
}
static void av_video(void){atv_detail_draw(gfx_fb);}
/* Rolling unsynchronised AM samples. Flat input stays flat.
 * No stored snow frame, pseudo-random texture or RF lock assumption. */
static void av_raw_video(const uint8_t *samples,unsigned n)
{
    int Z=n>=182*136?2:n>=91*68?4:8;
    unsigned NX=(363+Z-1)/Z, NY=272/Z;
    if(n<NX*NY){gfx_rect(0,0,363,272,0);return;}
    const uint8_t *p=samples+n-NX*NY;
    int sum=0,dev=0;
    for(int j=0;j<512;j++)sum+=p[j];
    int mid=sum/512;
    for(int j=0;j<512;j++)dev+=p[j]>mid?p[j]-mid:mid-p[j];
    int gain=12288/(1+dev/512);
    uint16_t lut[256];
    for(int j=0;j<256;j++){
        int v=112+((j-mid)*gain>>8);
        if(v<0)v=0;
        if(v>255)v=255;
        lut[j]=C(v,v,v);
    }
    for(int y=0;y<272;y+=Z){
        uint16_t *out=gfx_fb+y*480;
        for(int x=0;x<363;x+=Z){
            uint16_t c=lut[*p++];
            for(int j=0;j<Z && x+j<363;j++)out[x+j]=c;
        }
        for(int r=1;r<Z;r++)memcpy(out+480*r,out,363*sizeof *out);
    }
}
static void av_graph(void)
{
    if(atv.color){
        bi_string(367,109,104,11,atv.rgb && atv.status==ATV_LOCK?ACC:DIM,1,
            atv.rgb && atv.status==ATV_LOCK?"PAL Color":"PAL   Y");
        bi_k1(367,114,110,32,"IF 48k",13,0);
        return;
    }
    for(int i=0;i<=6;i++)gfx_rect(367+18*i,88,1,60,RULE);
    for(int i=0;i<=4;i++)gfx_rect(367,88+15*i,109,1,RULE);
    int prev=0;
    for(int x=0;x<109;x++){
        int h=atv.status==ATV_SEARCH || atv.status==ATV_LOCK ? atv.spectrum[x] : 0;
        for(int y=1;y<h;y++)gfx_fb[(148-y)*480+367+x]=aa_mix(ACC,BG,1+y*6/(h+1));
        if(h || prev)gfx_rect(367+x,148-(prev>h?prev:h),1,(prev>h?prev-h:h-prev)+1,ACC);
        prev=h;
    }
    if(!av.audio){
        if(!atv.rf_valid){bi_string(369,100,122,11,DIM,1,atv.rf_frames?BI("无明显峰","No peak"):BI("等待频谱","Waiting RF"));return;}
        gfx_rect(421,88,1,60,DIM);
        int x=421+atv.rf_peak_hz*109/48000;
        if(x<368)x=368;
        if(x>474)x=474;
        gfx_rect(x,89,1,59,ACC);
        char peak[24];int q=atv.rf_peak_hz;
        snprintf_(peak,sizeof peak,"%c%d.%dk",q<0?'-':'+',((q<0)?-q:q)/1000,((q<0)?-q:q)%1000/100);
        gfx_rect(368,89,105,14,BG);
        bi_string(369,52,101,11,DIM,0,"IF48k");
        bi_string(421,53,101,11,ACC,2,peak);return;
    }
    gfx_rect(421,88,1,60,ACC);
    for(int i=0;i<4;i++)gfx_rect(418+i,86+i,7-2*i,1,ACC);
}
static void av_frequency(void)
{
    char f[18];snprintf_(f,sizeof f,"%u.%03u",av.picture/1000000u,av.picture/1000u%1000u);
    int x=422-(int)((strlen(f)-1)*16+6)/2;
    for(int i=0;f[i];i++){
        if(f[i]=='.'){gfx_rect(x+1,68,4,4,FG);x+=6;continue;}
        const struct glyph *entry=glyph(28,f[i]);
        if(entry) {
            const struct glyph_shape *g=&glyph_shapes[entry->shape];
            /* The 28 px face has 22 px advance. Resample its coverage,
               preserving a two-pixel gutter between adjacent digits. */
            const uint8_t *data=coverage_bytes(entry,g);
            for(int y=0;y<g->h;y++)for(int j=0;j<14;j++){
                /* Integrate pixel coverage, including partial end pixels.
                   Nearest-neighbour decimation dropped entire stems. */
                int start=j*g->w,end=start+g->w,sum=0;
                for(int u=start;u<end;){
                    int col=u/14,v=(col+1)*14;
                    if(v>end)v=end;
                    int p=y*g->w+col;
                    sum+=(v-u)*(p&1 ? data[p/2]&15 : data[p/2]>>4);
                    u=v;
                }
                int a=(sum+g->w/2)/g->w;
                if(a)gfx_fb[(72+g->y+y)*480+x+1+j]=aa_mix(FG,BG,a+(a>>3));
            }
        }
        x+=16;
    }
}
static void av_settings(void)
{
    char str[28];
    const char *labels[]={BI("接收模式","Receive"),BI("图像制式","Video standard"),
        BI("伴音制式","Sound standard"),BI("伴音微调","Sound trim"),"",BI("伴音输出","Speaker")};
    const char *opts[]={av.audio?BI("仅伴音","Audio only"):av.mix?BI("图像 + 伴音","Video + audio"):BI("仅图像","Video only"),
        avv[av.vision],avnorm[av.sound],av.mix?"- 2 kHz":"- 1 kHz",av.mix?"+ 2 kHz":"+ 1 kHz",av.silent?BI("关","Off"):BI("开","On")};
    gfx_rect(0,0,363,272,BG);
    bi_string(12,160,19,13,ACC,0,BI("ATV 接收","ATV receiver"));
    bi_string(163,187,19,11,DIM,2,BI("旋钮 调整增益","Dial adjusts gain"));
    for(int i=0;i<6;i++){
        int y=26+35*i;
        gfx_rect(9,y,345,30,BI_EMPTY);
        bi_string(19,173,y+21,13,FG,0,labels[i]);
        bi_string(196,147,y+21,13,ACC,2,opts[i]);
        if(i==4){
            snprintf_(str,sizeof str,"%s%d kHz",av.trim>0?"+":"",av.trim);
            bi_string(19,160,y+21,13,DIM,0,str);
        }
    }
    bi_k1(9,236,345,34,"471.250 MHz",13,0);
}
static void av_sound_view(int locked)
{
    char f[42];unsigned hz=av_if();
    gfx_rect(0,0,363,272,0);
    bi_string(12,339,78,15,FG,1,BI("仅伴音","Audio only"));
    if(!av.nofm){
        snprintf_(f,sizeof f,"%u.%04u MHz",hz/1000000,hz/100%10000);
        bi_string(10,343,125,19,FG,1,f);
        snprintf_(f,sizeof f,"%s   FM   %s   %s",avnorm[av.active],av.active==1?"25 kHz":"50 kHz",av.active==1?"75 us":"50 us");
        bi_string(10,343,155,13,DIM,1,f);
    }
    const char *msg=av.nofm?BI("未找到伴音","No sound carrier"):av.scan?BI("搜索","Searching"):
        atv.status==ATV_RANGE?BI("超出范围","Out of range"):atv.status>=ATV_BUSY?BI("接收未就绪","Receiver busy"):
        !locked?BI("等待信号","Waiting for signal"):av.silent?BI("静音","Muted"):BI("接收","Receiving");
    bi_string(10,343,195,15,locked && !av.scan?ACC:DIM,1,msg);
}
void av_draw(unsigned now)
{
    if(!av_active())return;
    if(ui_cur!=av.caller || !rad_on){av_close();return;}
    if(av.pending){
        if(av.pending==1){
            if(!rad_view_can)return;
            gfx_fill(BG);bi_string(0,480,138,13,FG,1,BI("ATV 正在加载  仅接收","ATV  Loading / RX only"));
            gfx_present(0,0,480,272);
            av.pending=2;return;
        }
        unsigned t=ms_now(),elapsed=t-av.deadline,p=mod_tv_progress();
        if(p>av_percent){
            av_percent=p;av_changed=t;
            if(rad_view_can){
                gfx_rect(130,158,220,3,RULE);
                gfx_rect(130,158,180*p/100,3,ACC);
                if(p==100)bi_string(0,480,181,11,DIM,1,"FPGA / DSP");
                gfx_present(130,158,220,p==100?30:3);
            }
        }
        /* Give the new LCD rectangle and final receiver messages a
           scheduler turn before the synchronous hardware handoff. */
        if(p==100 && t-av_changed<30u)return;
        int s=elapsed>30000u?AV_TIMEOUT:t-av_changed>8000u?AV_STALLED:atv_profile(1);
        if(!s || ((s==AV_IQ || s==-1) && t-av_changed<1500u && !rad_tx_st && !rad_tx_en))return;
        if(s<0){
            log_printf("ATV: switch rc=%d after %u ms, loaded %u%%",s,ms_now()-av.deadline,p);
            av_failure=s;av_close();return;
        }
        av.pending=0;av_set(rad_hz);return;
    }
    /* A dial event precedes the state sample from the same RT pass.
       Give its SET_FREQ one bounded round trip. No stale video, new
       writes, or hardware restart on an unconfirmed old echo. */
    if(atv.hz && rad_hz!=atv.hz){
        unsigned t=ms_now();
        if(!av.mismatch){
            av.mismatch=t?t:1;
            log_printf("ATV: dial echo %u, target %u",rad_hz,atv.hz);
        }else if((int32_t)(t-av.mismatch)>=250)av_close();
        return;
    }
    av.mismatch=0;
    if(av.mix)atv.mix_mute=av.scan || av.silent;
    atv_poll();
    av_scan(now);
    int mute=(!av.audio && !av.mix) || av.scan || av.silent || atv.status!=ATV_LOCK ||
             (av.mix && !atv.mix_ready);
    if(mute!=rad_muted)rad_set_mute(mute);
    int fresh=!av.audio && !av.menu && atv.status==ATV_LOCK && av.shown!=atv.pictures;
    if(!rad_view_can || (!av.dirty && !fresh && now-av.last<80))return;
    av.last=now;
    int live=(atv.status==ATV_SEARCH||atv.status==ATV_LOCK),locked=atv.status==ATV_LOCK;
    const uint8_t *raw=0;
    unsigned rn=atv_raw(&raw);
    int snow=!av.menu && atv.status==ATV_SEARCH && !av.audio;
    if(!snow)av.raw_time=0;
    int redraw=(snow && (rn || av.raw_time)) || av.dirty || av.show_state!=atv.ntsc || av.painted!=atv.status || (!av.menu && locked && av.shown!=atv.pictures);
    av.show_state=atv.ntsc;av.shown=atv.pictures;
    av.painted=atv.status;av.dirty=0;
    if(redraw){
        if(av.menu)av_settings();
        else if(!o705_sub_plan(av.picture)){
            gfx_rect(0,0,363,272,0);
            bi_string(0,363,126,13,AMBER,1,BI("此频率无图像接收","ATV unavailable here"));
            bi_string(0,363,154,13,DIM,1,BI("旋钮调频 或在设置中选频率","Tune or choose a preset in Settings"));
        }
        else if(av.audio)av_sound_view(locked);
        else if(locked)av_video();
        else if(atv.status==ATV_SEARCH){
            /* Bridge only raw noise, never hold a decoded picture or lock.
               Expire even with no further tuning events. */
            if(rn>=46*34){av_raw_video(raw,rn);av.raw_time=ms_now();}
            else if(!av.raw_time || ms_now()-av.raw_time>250u){
                gfx_rect(0,0,363,272,0);av.raw_time=0;
            }
        }
        else{
            gfx_rect(0,0,363,272,0);
            const char *state=atv.status==ATV_NO_DATA?BI("宽带流停止","Stream stopped"):
                atv.status==ATV_BUSY?BI("接收未就绪","Receiver busy"):
                atv.status==ATV_RANGE?BI("无接收","Out of range"):
                BI("等待接收","Starting receiver");
            bi_string(0,363,135,15,DIM,1,state);
            bi_string(0,363,158,11,DIM,1,av.vision==3?"PAL Color":av.vision==0?"AUTO   MONO":atv.ntsc?"525 / 60   MONO":"625 / 50   MONO");
        }
    }
    gfx_rect(363,0,117,272,BG);
    gfx_rect(369,10,7,5,live?GREEN:DIM);gfx_rect(370,9,5,7,live?GREEN:DIM);
    bi_string(381,34,18,13,FG,0,live?BI("接收","RX"):BI("等待","Idle"));
    gfx_rect(417,7,1,13,EDGE);
    bi_string(424,52,18,bi_zh?13:11,AMBER,1,BI("禁发","TX OFF"));
    bi_string(368,47,37,13,DIM,0,"ATV");bi_string(420,55,37,13,DIM,2,"MHz");
    av_frequency();gfx_rect(367,81,109,1,EDGE);
    char line[40];
    if(av.menu){
        snprintf_(line,sizeof line,"%s %u",av.gain==16?BI("自动","Auto"):BI("增益","Gain"),atv.gain);
        bi_k1(367,88,110,32,line,13,0);
        bi_k1(367,124,110,32,"175.250",13,0);
        snprintf_(line,sizeof line,"%u.%03u",av.start/1000000,av.start/1000%1000);
        bi_k1(367,160,110,32,line,13,0);
        bi_k1(367,207,110,28,BI("重试","Retry"),13,0);
        bi_k1(367,239,110,29,BI("返回","Back"),13,0);
    }else{
        av_graph();
        if(atv.color)snprintf_(line,sizeof line,"G%u",atv.gain);
        else rad_s_text(line,sizeof line);
        char *s=line+(line[0]==127);
        for(int k=0;s[k];k++)if(s[k]==' '){s[k]=0;break;}
        int left=text_width(s,11)>25?414:393;
        bi_string(367,left-368,169,11,FG,0,live?s:"--");
        for(int i=0;i<12;i++){
            int w=(476-left)/12;
            gfx_rect(left+i*w,157,w-1,11,live && (atv.color?i*15<(int)atv.gain*12:i*255<rad_s_scale()*12)?GREEN:BI_EMPTY);
        }
        gfx_rect(367,175,109,1,EDGE);
        bi_string(367,63,193,11,FG,0,av.audio?avnorm[av.active]:locked?(atv.ntsc?"NTSC":"PAL"):avv[av.vision]);
        if(av.mix && locked)
            bi_string(423,54,193,11,mute?DIM:ACC,2,av.silent?BI("静音","Mute"):
                av.scan?BI("搜索","Seek"):atv.mix_ready?avnorm[av.active]:BI("无伴音","No FM"));
        else bi_string(430,47,193,11,locked && !av.scan?ACC:DIM,2,locked && !av.scan?BI("锁定","Lock"):live?BI("搜索","Seek"):"--");
        gfx_rect(367,200,109,1,EDGE);
        snprintf_(line,sizeof line,"%s %s",BI("微调","Tune"),avlabel[av.step]);
        bi_k1(367,207,110,28,line,13,1);
        bi_k1(367,239,110,29,"",13,0);
        const char *label=BI("设置","Settings");
        int cx=422-(text_width(label,13)+19)/2;
        static const uint16_t gear[]={0x0e0,0x4e4,0xffe,0x7fc,0x71c,0xe0e,0xe0e,0xe0e,0x71c,0x7fc,0xffe,0x4e4,0x0e0};
        for(int j=0;j<13;j++)for(int i=0;i<13;i++)
            if(gear[j]&(1u<<i))gfx_fb[(247+j)*480+cx+i]=FG;
        bi_string(cx+19,476-cx-19,259,13,FG,0,label);
    }
    gfx_present(redraw?0:363,0,redraw?480:117,272);
}
