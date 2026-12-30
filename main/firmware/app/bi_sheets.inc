/* Bilingual pickers and keyboards. Input continues to use the normal layout
   objects and bindings, including masked text, dial entry and empty keys. */
extern void fil_diagram(const struct uiw *w,int on);
static const char *sheet_text(const char *s)
{
    static const struct sub_word words[]={
        {"--:--:-- no time","--:--:-- 未同步"},
        {"BACK","返回"},
        {"BAND","波段"},
        {"BCN","信标"},
        {"CANCEL","取消"},
        {"CAPS","大写"},
        {"CLEAR","清除"},
        {"CLR","清空"},
        {"DEL","删除"},
        {"ENTER","确定"},
        {"FAST","快"},
        {"FREEZE","冻结"},
        {"FREQ","频率"},
        {"HIDE","隐藏"},
        {"HIST","历史"},
        {"LIST","列表"},
        {"LIVE","实时"},
        {"MAP","地图"},
        {"ME","本台"},
        {"MID","中"},
        {"MODE","模式"},
        {"MSGS","消息"},
        {"OFF","关"},
        {"OK","确定"},
        {"ON","开"},
        {"QUICK","快捷"},
        {"RX off","接收 关"},
        {"RX on","接收 开"},
        {"SCAN","扫描"},
        {"SCOPE","频谱"},
        {"SETUP","设置"},
        {"SHIFT","切换"},
        {"SHOW","显示"},
        {"SLOW","慢"},
        {"SPACE","空格"},
        {"SYS","全部星座"},
        {"TIME","时间"},
        {"TX off","发射 关"},
        {"TX on","发射 开"},
        {"USB audio","USB 音频"},
        {"USED","仅已用"},
        {"ZERO","调零"},
        {"aviation","航空"},
        {"decoder","解码"},
        {"decoder fault","解码器故障"},
        {"keyboard","键盘"},
        {"no filter choice","不可选"},
        {"no signal path (IQ)","无 IQ 信号"},
        {"no time sync","未同步时间"},
        {"now A","当前 A"},
        {"now B","当前 B"},
        {"picture","图像"},
        {"weather fax","气象传真"},
    };
    return bi_zh?sub_lookup(words,COUNT(words),s):s;
}
#include "bi_band45.inc"
#include "bi_icons48.inc"
static void sheet_tile(struct uiw *w,int st,char *t)
{
    static const char *const func[]={"前置放大","衰减","噪声抑制","降噪","AGC",
                                     "滤波器","静音","VFO A/B","频谱","均衡器"};
    char *part[3]={t,"",""};
    int n=1,x=w->x,y=w->y,b=w->w,h=w->h;
    for (char *p=t;*p && n<3;p++) if (*p=='|') { *p=0; part[n++]=p+1; }
    if (!*t) { gfx_rect(x,y,b,h,BG); return; }
    const char *name=part[0],*v=sheet_text(part[1]);
    if (bi_zh && w->bind==B_FN_TILE && (unsigned)w->barg<COUNT(func)) {
        int id=owner_fn_id(w->barg);
        if (id<COUNT(func)) name=func[id];
        if (id==10) name="地图";
        if (id==11) name="收包记录";
        if (id==17) v="解码";
    }
    int current=st==1,cursor=rad_sel==w->barg;
    if (w->bind==B_BANDSHEET && ui_cur==SC_BAND && !ui_scr[SC_BAND].sd){
        band_tile45(w,name,v,current,cursor);return;
    }
    if (w->bind==B_FDV) cursor=st==2;
    if (w->bind==B_DGTILE) cursor=rad_sel%DGV_PAGE==w->barg;
    if (w->bind==B_MODETILE && ui_cur==SC_MODE && !ui_scr[SC_MODE].sd && w->barg==19)
        name=BI("数字解码","Decode");
    if (((ui_cur==SC_FUNC && w->bind==B_FN_TILE) ||
         (ui_cur==SC_DGMODE && w->bind==B_DGTILE)) && !ui_scr[ui_cur].sd) {
        int id=w->bind==B_FN_TILE?owner_fn_id(w->barg):20+rad_sel/DGV_PAGE*DGV_PAGE+w->barg;
        if (id==12) id=43; /* same TV symbol as Decode > ATV */
        if (id==19) name=BI("数字解码","Decode");
        const char *v2=part[2];
        if(id==9 && bi_zh && n==3) {
            v=streq(part[1],"TX on")?"发 开":"发 关";
            v2=streq(part[2],"RX on")?"收 开":"收 关";
        }
        icon_tile48(w,id,cursor,current,name,v,v2);
        return;
    }
    bi_k1(x,y,b,h,0,13,cursor?2:current);
    if (current && cursor) gfx_rect(x+(b-28)/2,y+h-4,28,2,ACC);
    if (w->bind==B_FILTILE) {
        char fil[8]; snprintf_(fil,sizeof fil,"FIL%d",(int)w->barg+1);
        bi_string(x,b,y+24,13,current?ACC:DIM,1,fil);
        bi_string(x,b,y+58,19,FG,1,name);
        bi_string(x,b,y+84,13,DIM,1,v);
        fil_diagram(w,current);
        return;
    }
    int fs=w->bind==B_BANDSHEET?13:15;
    if (text_width(name,fs)>b-6) fs=13;
    if (text_width(name,fs)>b-6) fs=11;
    int top=y+(h+fs)/2-(n==1?0:n==2?10:19);
    bi_string(x,b,top,fs,current?ACC:FG,1,name);
    if (n>=2) {
        int sz=(h<=57 || text_width(v,13)>b-6)?11:13;
        bi_string(x+2,b-4,top+(h<=57?18:22),sz,DIM,1,v);
    }
    if (n>=3) bi_string(x,b,top+42,13,DIM,1,sheet_text(part[2]));
}
extern void gnssv_label(int arg,char *o,int cap);
extern void motion_label(int arg,char *o,int cap);
static int bi_sheet_widget(struct uiw *w,int full)
{
    if(ui_cur==SC_BAND && !ui_scr[SC_BAND].sd && w->type==W_LABEL && w->y==78){
        band_head45(w,full);return 1;
    }
    if ((ui_cur==SC_GPS || ui_cur==SC_MOTION) && w->y==0 && !ui_scr[ui_cur].sd) {
        if (w->bind==B_UTC) top(w,full,0);
        return 1;
    }
    if (w->type==W_LABEL && (ui_cur==SC_GPS || ui_cur==SC_MOTION) &&
        (w->bind==B_GNSS || w->bind==B_ACCEL || !w->bind)) {
        char label[100]={0};
        if (!w->bind) snprintf_(label,sizeof label,"%s",ui_cur==SC_GPS?"GPS":BI("水平仪","LEVEL"));
        else if (w->bind==B_GNSS) gnssv_label(w->barg,label,sizeof label);
        else motion_label(w->barg,label,sizeof label);
        if (dirty(w,full,hash(1,label))) {
            int fs=text_width(label,13)>w->w-2 || !bi_zh?11:13;
            gfx_rect(w->x,w->y,w->w,w->h,BG);
            bi_string(w->x,w->w,w->y+(w->h+fs)/2-1,fs,!w->bind?ACC:w->y==0?DIM:FG,w->align,label);
        }
        return 1;
    }
    if (ui_cur==SC_FDV && w->type==W_LABEL && (w->bind==B_FDV || w->bind==B_TX)) {
        char message[100]={0};
        int st=ui_bind_text(w->bind,w->barg,message,sizeof message);
        const char *text=message;
        if (w->bind==B_TX && !rad_tx_en && !owner_mic_ready()) text=BI("禁发","OFF");
        else if (bi_zh) {
            if (w->barg==2) {
                if (streq(text,"waiting for RX")) text="等待接收";
                else if (streq(text,"SYNC")) text="已同步";
                else if (streq(text,"no sync")) text="未同步";
                else if (streq(text,"fault - restarting")) text="重启中";
                else if (streq(text,"off")) text="关";
            } else if (w->barg==5 && !st && streq(text,"(no text yet)")) text="暂无文本";
        }
        int fs=w->bind==B_TX?11:w->barg==5?15:13;
        if (text_width(text,fs)>w->w-3) fs=11;
        if (dirty(w,full,hash(1,text)^st)) {
            gfx_rect(w->x,w->y,w->w,w->h,BG);
            bi_string(w->x,w->w,w->y+(w->h+fs)/2,fs,w->bind==B_TX?AMBER:
                w->barg==0 || w->barg==5?ACC:st?FG:DIM,w->bind==B_TX?1:0,text);
        }
        return 1;
    }
    if (ui_cur==SC_PMR && w->type==W_LABEL && (!w->bind || w->bind==B_PMR || w->bind==B_MSG)) {
        char t[116]={0};
        int st=w->bind?ui_bind_text(w->bind,w->barg,t,sizeof t):0;
        int j=w->bind==B_PMR?w->barg:-1;
        const char *s=w->bind?t:w->text;
        if (bi_zh) {
            if (j==2 && streq(t,"no tone")) s="无亚音";
            if (j==3 && streq(t,"BUSY")) s="信道忙";
            if (j==5) s=st?"扫描中":"扫描";
            if (j==6 && prefix(t,"RX only:")) s="仅接收   禁发   PMR446 需使用符合要求的手持设备";
            if (w->bind==B_MSG && prefix(t,"PMR446 CH ") && contains(t,"RX only"))
                snprintf_(t,sizeof t,"PMR446   信道 %d   仅接收",pmr_ch);
        }
        int fs=j==0?19:j==1 || j==3?15:13;
        if (text_width(s,fs)>w->w) fs=11;
        if (dirty(w,full,hash(1,s))) {
            gfx_rect(w->x,w->y,w->w,w->h,BG);
            bi_string(w->x,w->w,w->y+(w->h+fs)/2,fs,j==3 && st?AMBER:
                !w->bind || j==0 || j==2 || w->bind==B_MSG?ACC:j==6?DIM:FG,w->align,s);
        }
        return 1;
    }
    int picker=ui_cur==SC_BAND || ui_cur==SC_MODE || ui_cur==SC_FIL;
    int dg=ui_cur==SC_DIGI || ui_cur==SC_DGIMG || ui_cur==SC_DGMODE || ui_cur==SC_DGSUB;
    int bottom=w->type==W_KEY && w->y>=220 && (ui_cur==SC_APRS || ui_cur==SC_MAP ||
        ui_cur==SC_GPS || ui_cur==SC_MOTION || ui_cur==SC_PMR || ui_cur==SC_FDV || ui_cur==SC_DATV);
    if (picker) { if (w->y<76) return 0; }
    else if (!dg && !bottom && ui_cur!=SC_FUNC && ui_cur!=SC_KBD && ui_cur!=SC_FREQ) return 0;
    if (w->type==W_SEP) {
        if (dirty(w,full,1)) gfx_rect(w->x,w->y,w->w,w->h,EDGE);
        return 1;
    }
    if (w->type!=W_TILE && w->type!=W_KEY && w->type!=W_LABEL) return 0;
    char tmp[96]={0};
    int st=0;
    if (w->bind) st=ui_bind_text(w->bind,w->barg,tmp,sizeof tmp);
    if (w->bind==B_MSG) {
        if (ui_cur==SC_FREQ && bi_aprs_input)
            snprintf_(tmp,sizeof tmp,"%s",bi_aprs_input==2?BI("频率无效","Invalid frequency"):BI("确定保存   QSY 切换","Save first, QSY to tune"));
        else bi_live_message(tmp,sizeof tmp);
    }
    if (bi_zh && w->bind==B_DGPAGE)
        snprintf_(tmp,sizeof tmp,"更多    %d / %d",rad_sel/DGV_PAGE+1,(dgv_ntiles()+DGV_PAGE-1)/DGV_PAGE);
    const char *s=w->bind?tmp:w->text;
    if(ui_cur==SC_FUNC && !ui_scr[SC_FUNC].sd && w->tap==A_FN_GO && w->targ==10 && rad_fn_page)
        s="PMR446";
    if(ui_cur==SC_DGMODE && !ui_scr[SC_DGMODE].sd && w->bind==B_DG_MODE && w->type==W_KEY)
        s=BI("返回","Back");
    unsigned sig45=hash(1,s)^((st+16*rad_sel)*2654435761u);
    if(w->bind==B_BANDSHEET){
        int p=band_pair45(w->barg);
        if(p>=0)sig45^=(band_levels45[p]+4*band_levels45[p+1])*65537u;
    }
    if (!dirty(w,full,sig45)) return 1;
    if (w->type==W_TILE) { sheet_tile(w,st,tmp); return 1; }
    if (w->type==W_KEY) {
        if (!*s) { gfx_rect(w->x,w->y,w->w,w->h,BG); return 1; }
        if (ui_cur==SC_BAND && w->y>=220 && !ui_scr[SC_BAND].sd) {
            const char *name=w->tap==A_BAND_TAB?(w->targ?BI("广播 / 航空","Broadcast"):BI("业余波段","Amateur")):
                w->tap==A_FREQ_ENTRY?BI("输入频率","Keypad"):BI("返回","Back");
            bi_keycap(w,name,13,w->tap==A_BAND_TAB && owner_rx_tab==w->targ);
            return 1;
        }
        if (ui_cur==SC_FUNC && !ui_scr[SC_FUNC].sd && w->tap==A_FN_GO && (w->targ==10 || w->targ==11)) {
            bi_keycap(w,sheet_text(s),13,rad_sel==w->targ);
            return 1;
        }
        if (w->tap==A_FN_PAGE) {
            bi_keycap(w,s,15,rad_fn_page==w->targ);
            return 1;
        }
        if (w->bind!=B_KBD_KEY) s=sheet_text(s);
        if (w->bind==B_APRS && w->barg==16 && bi_zh && st) s="台站";
        if (w->bind==B_DG_MODE) {
            st=0;
            /* Keep the decoder and its variant on the same physical key. */
            if (w->h>=32 && text_width(tmp,11)>w->w-8) {
                char *v=tmp;
                while (*v && *v!=' ') ++v;
                if (*v) {
                    *v++=0;
                    surface(w,"",11,0);
                    bi_string(w->x+2,w->w-4,w->y+(w->h>=40?17:14),11,FG,1,tmp);
                    bi_string(w->x+2,w->w-4,w->y+(w->h>=40?34:28),11,DIM,1,v);
                    return 1;
                }
            }
        }
        if (bi_zh && w->bind==B_FDV && w->barg==11) s=st?"测试开":"测试";
        int fs=w->bind==B_KBD_KEY || (ui_cur==SC_FREQ && s[0] && !s[1])?15:13;
        if (text_width(s,fs)>w->w-4) fs=11;
        surface(w,s,fs,st || (w->flags&1));
        return 1;
    }
    int x=w->x,y=w->y,b=w->w,h=w->h,fs=13;
    uint16_t c=ACC;
    if (dg) {
        if (w->bind==B_DG_INFO && !bi_zh) {
            if (streq(s,"no signal path (IQ)")) s="No IQ";
            else if (streq(s,"no time sync")) s="No sync";
            else if (streq(s,"decoder fault")) s="Fault";
        } else s=sheet_text(s);
        fs=11;
        c=w->bind==B_DG_MODE?ACC:w->bind==B_DG_INFO || w->bind==B_MSG?AMBER:FG;
    } else if (ui_cur==SC_FUNC) {
        gfx_rect(x,y,b,h,BG);
        bi_string(x,162,19,13,BI_HEADING,0,BI("功能","FUNCTION"));
        bi_string(190,100,19,13,BI_HEADING,1,rad_fn_page?"2 / 2":"1 / 2");
        bi_string(320,152,19,13,DIM,2,rad_mname[rad_mode]);
        return 1;
    }
    else if (ui_cur==SC_FREQ && !w->bind) {
        s=y==0?BI("直接输入频率","Enter frequency"):y<60?BI("输入","Input"):BI("预览   MHz","Preview   MHz");
        if (!y && bi_aprs_input) s=BI("APRS 自定义频率","APRS Custom Frequency");
        if (y>0) c=DIM;
    } else if (w->bind==B_EDIT_NAME) s=bi_sub_label(s);
    else if (w->bind==B_ENTRY || w->bind==B_ENTRY_TUNE || w->bind==B_KBD_TEXT) {
        c=w->bind==B_ENTRY_TUNE?ACC:FG;
        fs=ui_cur==SC_FREQ?15:13;
        if (w->bind==B_KBD_TEXT) while (*s && text_width(s,fs)>b-6) s++;
    } else c=w->bind==B_MSG?AMBER:DIM;
    gfx_rect(x,y,b,h,BG);
    if (w->bind==B_KBD_TEXT) gfx_rect(x,y+h-1,b,1,EDGE);
    if (text_width(s,fs)>b-4) fs=11;
    /* The 17 px status strip clears every CJK row, including the ascender. */
    int base=y+(h+fs)/2;
    if (dg && w->bind==B_MSG && h==17) {
        base=y+13;
        for (const char *p=s;*p;++p) if ((unsigned char)*p>=128) { base=y+15; break; }
    }
    bi_string(x+2,b-4,base,fs,c,w->align,s);
    return 1;
}
