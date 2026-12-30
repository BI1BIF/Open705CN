/* J140 samples/ftx/v140_operating.c, j140_rx_view.c and j140_tx.c
 * layouts and on-card formats. Preserve shared UTC, mycall, mygrid, GPS.
 * The profile records contain preference data only. No armed state exists. */
#include "owner_dx.inc"
extern char rad_sp_grid[7];
enum { FT_LIST,FT_DETAIL=3,FT_LOG,FT_SCOPE=6 };
static int ft_page, ft_clear, ft_hist, ft_n, ft_logoff, ft_logcount, ft_dirty;
static uint32_t ft_pending, ft_asked_at;
struct ft_item {struct dg_line l;char call[15];uint16_t grid,dx;};
static struct ft_item ft_rx[48],ft_detail;
static struct {
    uint8_t mode,tries,first,limit,style,timed,order,cool,signal,parity,cq;
    char call[13],grid[9],include[7],exclude[7];
    uint16_t hz;
} ft;
static unsigned ft_pack(void) {
    return ft.mode|ft.tries<<2|ft.first<<6|ft.limit<<7|ft.style<<9|ft.timed<<11|
           ft.order<<12|ft.cool<<14|ft.signal<<16|ft.parity<<17|ft.cq<<18;
}
static int ft_reply(const char *k,const char *v) {
    if(!streq(k,"bift"))return 0;
    unsigned val=0;
    for(;*v;v++){
        unsigned d=(unsigned)(*v-'0');
        if(d>9 || val*10+d>0x7ffff){if(ft_dirty==1){ft_dirty=3;od_mark();}return 1;}
        val=val*10+d;
    }
    if(ft_dirty==1){
        if(ft_pending==val){ft_dirty=2;od_mark();}
    } else if(!ft_dirty && (val&3)<=2 && ((val>>2)&15)>=1 && ((val>>2)&15)<=9 &&
              ((val>>7)&3)<=2 && ((val>>9)&3)>=1 && ((val>>9)&3)<=2) {
        ft.mode=val&3;ft.tries=(val>>2)&15;ft.first=(val>>6)&1;ft.limit=(val>>7)&3;
        ft.style=(val>>9)&3;ft.timed=(val>>11)&1;ft.order=(val>>12)&3;ft.cool=(val>>14)&3;
        ft.signal=(val>>16)&1;ft.parity=(val>>17)&1;ft.cq=(val>>18)&1;od_mark();
    }
    return 1;
}
static void ft_pref(int write) {
    struct o705_setting s={0};
    if(write){
        ft_dirty=1;ft_pending=ft_pack();ft_asked_at=api_time_ms();
        snprintf_(s.kv,sizeof s.kv,"bift=%u",ft_pending);
        if(app_cmd(O705_MSG_SETTINGS_PUT,&s,sizeof s,0)){ft_dirty=3;return;}
        memset(&s,0,sizeof s);
    }
    snprintf_(s.kv,sizeof s.kv,"bift");
    if(app_cmd(O705_MSG_SETTINGS_GET,&s,sizeof s,0) && write)ft_dirty=3;
}
static int ft_grid(const char *s) {
    if((unsigned)(s[0]-'A')>=18 || (unsigned)(s[1]-'A')>=18 ||
       (unsigned)(s[2]-'0')>=10 || (unsigned)(s[3]-'0')>=10 || !memcmp(s,"RR73",4))return 0;
    return 1+180*((s[0]-'A')*10+s[2]-'0')+(s[1]-'A')*10+s[3]-'0';
}
static int ft_record(const char *path,uint8_t *b,unsigned n) {
    if(api_file_size(path)!=(int)n || api_file_read(path,0,b,n)!=(int)n)return 0;
    unsigned h=2166136261u;
    for(unsigned i=0;i<n-4;i++)h=h32(h,b[i]);
    return h==od_read32(b+n-4);
}
/* Loading preferences is also used by the main settings menu. It must
 * not acquire IQ, reset the live decoder's lines or change the VFO. */
static void ft_base(void)
{
    uint8_t b[36];unsigned seq=0,station=0;
    ft.mode=1;ft.tries=3;ft.style=2;ft.timed=1;ft.order=1;ft.limit=2;ft.signal=1;ft.hz=1500;
    char aux[68];
    int archived=owner_aux_get("ftbase",aux,sizeof aux) && strlen(aux)==66;
    for(int i=0;!archived && i<2;i++) {
        char path[30];
        snprintf_(path,sizeof path,"/IC-705/FTU%d.CFG",i);
        if(ft_record(path,b,36) && od_read32(b)==0x31555446u &&
           (int32_t)(od_read32(b+4)-seq)>0 && b[8]<3 && b[9] && b[9]<10 && b[10]<2 &&
           b[11]<3 && (b[12]==1 || b[12]==2) && b[13]<2 && b[14]<4 &&
           (!b[15]||b[15]==10||b[15]==30||b[15]==60) && b[16]<2 && !b[23] && !b[30]) {
            seq=od_read32(b+4);ft.mode=b[8];ft.tries=b[9];ft.first=b[10];ft.limit=b[11];ft.style=b[12];
            ft.timed=b[13];ft.order=b[14];ft.cool=b[15]==60?3:b[15]==30?2:!!b[15];ft.signal=b[16];
            memcpy(ft.include,b+17,7);memcpy(ft.exclude,b+24,7);
        }
        snprintf_(path,sizeof path,"/IC-705/FTX%d.CFG",i);
        if(ft_record(path,b,36) && (od_read32(b)==0x31585446u || od_read32(b)==0x32585446u) &&
           (int32_t)(od_read32(b+4)-station)>0 && !b[19] && !b[24] && b[25]<2 && b[26]<2 && b[27]<2 &&
           (!b[20] || ft_grid((const char *)b+20))) {
            unsigned hz=b[28]+256u*b[29];int valid=1;
            for(int k=8;k<19 && b[k];k++)if(!(b[k]>='A' && b[k]<='Z') && !(b[k]>='0' && b[k]<='9') && b[k]!='/')valid=0;
            if(hz<200 || hz>2800 || !valid)continue;
            station=od_read32(b+4);ft.hz=hz;ft.parity=b[25];
            memcpy(ft.call,b+8,12);memcpy(ft.grid,b+20,5);
        }
    }
    /* The station and prefix filters used to live only in FTX/FTU.
     * The fallback holds data fields exclusively, never an armed action. */
    if(archived) {
        uint8_t z[33]={0};
        for(unsigned i=0;i<66;i++) {
            unsigned c=(unsigned)(uint8_t)aux[i];
            if(c>='0' && c<='9')c-='0';
            else if(c>='a' && c<='f')c=c-'a'+10;
            else return;
            z[i/2]=(uint8_t)((z[i/2]<<4)|c);
        }
        if(!z[11] && !z[16] && !z[23] && !z[30]) {
            for(int i=0;i<31;i++)if(z[i] && (z[i]<32 || z[i]>126))return;
            unsigned hz=z[31]+256u*z[32];
            if(!station && hz>=200 && hz<=2800) {
                memcpy(ft.call,z,12);memcpy(ft.grid,z+12,5);ft.hz=hz;
            }
            if(!seq){memcpy(ft.include,z+17,7);memcpy(ft.exclude,z+24,7);}
        }
    }
}
int owner_ft_seed(int (*save)(const char *))
{
    ft_base();
    uint8_t z[33]={0};
    char kv[84];static const char hex[]="0123456789abcdef";
    const char *v[4]={ft.call,ft.grid,ft.include,ft.exclude};
    const int start[4]={0,12,17,24};
    for(int j=0;j<4;j++)for(int i=0;v[j][i];i++) {
        if(v[j][i]<32 || v[j][i]>126)break;
        z[start[j]+i]=(uint8_t)v[j][i];
    }
    z[31]=(uint8_t)ft.hz;z[32]=(uint8_t)(ft.hz>>8);
    memcpy(kv,"ftbase=",7);
    for(unsigned i=0;i<sizeof z;i++){kv[7+2*i]=hex[z[i]>>4];kv[8+2*i]=hex[z[i]&15];}
    kv[73]=0;
    if(save(kv))return -1;
    snprintf_(kv,sizeof kv,"bift=%u",ft_pack());
    return save(kv);
}
void owner_ft_load(void)
{
    static int asked;
    uint8_t b[8];
    dx_card=api_file_size(DX_PATH)==587776 && api_file_read(DX_PATH,0,b,8)==8 && !memcmp(b,"BIFT1DX1",8);
    if(!ft.tries)ft_base();
    if(!asked){asked=1;ft_pref(0);}
}
static void ft_start(void) {
    ft_page=ft_clear=ft_hist=ft_n=ft_logoff=0;
    struct dg_status st;dg_status(&st);last_seq=st.lines;nl=wf_n=0;
    owner_ft_load();
}
static const char *ft_own(void) {return *rad_sp_call?rad_sp_call:ft.call;}
static const char *ft_my_grid(void) {return *rad_sp_grid?rad_sp_grid:ft.grid;}
static int ft_km(unsigned g) {
    if(!g)return -1;
    int32_t la,lo;
    int home=ft_grid(ft_my_grid());
    if(home){la=(home-1)%180*1000000-89500000;lo=(home-1)/180*2000000-179000000;}
    else if(!aprs_my_pos(&la,&lo))return -1;
    return dg_grid_km(la,lo,(int32_t)((g-1)%180)*1000000-89500000,(int32_t)((g-1)/180)*2000000-179000000);
}
static void owner_rx_line(const struct dg_line *l) {
    if(!od_is_ft() || l->mode!=dg_mode_cur)return;
    if(ft_n==48){memmove(ft_rx,ft_rx+1,47*sizeof *ft_rx);ft_n--;}
    struct ft_item *r=&ft_rx[ft_n++];
    memset(r,0,sizeof *r);r->l=*l;r->l.text[39]=0;
    const char *p=r->l.text;
    while(*p && *p!=' ')p++;
    while(*p==' ')p++;
    for(int j=0;j<2;j++){
        int n=0,digit=0;
        while(*p && *p!=' '){
            if(*p>='0' && *p<='9')digit=1;
            if(n<14)r->call[n++]=*p;
            p++;
        }
        r->call[n]=0;
        while(*p==' ')p++;
        if(digit && n>=3 && (n!=4 || !ft_grid(r->call)))break;
        r->call[0]=0;
        if(!dx_prefix(l->text,"CQ "))break;
    }
    r->dx=dx_id(r->call);
    const char *q=r->l.text+strlen(r->l.text);
    if(q>=r->l.text+5 && q[-5]==' ')r->grid=ft_grid(q-4);
    if(!r->grid && r->call[0])for(int i=ft_n-2;i>=0;i--)
        if(streq(ft_rx[i].call,r->call) && ft_rx[i].grid){r->grid=ft_rx[i].grid;break;}
    od_mark();
}
static int ft_order[48];
static int ft_index(void) {
    int n=0;
    for(int i=ft_n-1;i>=0;i--){
        const struct ft_item *r=ft_rx+i;
        if(ft.cq && !dx_prefix(r->l.text,"CQ "))continue;
        if(*ft.include && !dx_prefix(r->call,ft.include))continue;
        if(*ft.exclude && dx_prefix(r->call,ft.exclude))continue;
        int j=n++;
        while(ft.signal && j>0 && ft_rx[ft_order[j-1]].l.utc_s==r->l.utc_s &&
            ft_rx[ft_order[j-1]].l.snr<r->l.snr){ft_order[j]=ft_order[j-1];j--;}
        ft_order[j]=i;
    }
    return n;
}
static const char *ft_mode(void) {
    return ft.mode==0?OD("手动","MAN"):ft.mode==1?OD("半自动","SEMI"):OD("全自动","AUTO");
}
/* Keep the flag, slot and number columns fixed in live and history. */
static void ft_row(int y,int h,const struct ft_item *r) {
    const struct dg_line *l=&r->l;
    char b[24],label[10];
    int base=y+(h+11)/2;
    int slot=(((l->utc_s%60)*1000+500)/(dg_mode_cur==DG_FT4?7500:15000))&1;
    bi_string(8,13,base,11,OD_DIM,0,slot?"B":"A");
    const char *q=dx_art(r->dx,r->call,24,y+(h-12)/2,label);
    bi_string(46,203,base,11,dx_prefix(l->text,"CQ ")?OD_CQ:OD_INK,0,l->text);
    bi_string(254,85,base,11,OD_DIM,0,q);
    snprintf_(b,sizeof b,"%d",l->snr);bi_string(340,32,base,11,OD_INK,2,b);
    snprintf_(b,sizeof b,"%u",l->audio_hz);bi_string(376,42,base,11,OD_INK,2,b);
    int km=ft_km(r->grid);if(km<0)snprintf_(b,sizeof b,"--");else snprintf_(b,sizeof b,"%d",km);
    bi_string(423,49,base,11,OD_DIM,2,b);
}
static void ft_title(const char *t) {
    char b[32];
    snprintf_(b,sizeof b,"%s   %s",mname[dg_mode_cur],t);
    bi_string(8,204,19,13,OD_ACC,0,b);
    gfx_rect(0,23,480,1,OD_EDGE);
}
static void ft_field(int row,const char *k,const char *v,int grey) {
    int y=27+48*row;
    uint16_t fg=grey?aa_mix(OD_DIM,OD_EDGE,8):OD_INK;
    gfx_rect(8,y,401,47,ui_pal[K_KEY]);
    gfx_rect(8,y+47,401,1,OD_EDGE);
    bi_string(20,202,y+31,15,fg,0,k);
    if (*v!='>') bi_string(221,173,y+30,13,grey?fg:OD_ACC,2,v);
    else for(int i=-6;i<=6;i++)gfx_rect(392-(i<0?-i:i),y+24+i,3,1,OD_ACC);
}
static const char *ft_field_get(const char *b,const char *key,char *out,int cap) {
    out[0]=0;
    for(int i=0;i<320 && b[i];i++)if(b[i]=='<' && dx_prefix(b+i,key)){
        int n=0; i+=strlen(key);
        while(i<320 && b[i]>='0' && b[i]<='9'){n=n*10+b[i++]-'0';if(n>=cap)return out;}
        if(i>=320 || b[i++]!='>' || i+n>320)return out;
        for(int k=0;k<n;k++)out[k]=b[i+k]>=32 && b[i+k]<127?b[i+k]:'?';
        out[n]=0;return out;
    }
    return out;
}
static char ft_logs[7][55];
static void ft_readlog(void) {
    const char *path="/IC-705/FTLOG.ADI",header[]="IC-705 FT log\r\n<ADIF_VER:5>3.1.6 <EOH>\r\n";
    char b[321];int h=(int)sizeof header-1,n=api_file_size(path);
    ft_logcount=0;
    if(n<h+320 || api_file_read(path,0,b,h)!=h || memcmp(b,header,h))return;
    ft_logcount=(n-h)/320;
    if(ft_logoff>=ft_logcount)ft_logoff=(ft_logcount-1)/7*7;
    for(int i=0;i<7 && i+ft_logoff<ft_logcount;i++){
        char c[14],g[9],date[9],time[7],band[8],mode[6],sub[6];
        int off=h+320*(ft_logcount-1-i-ft_logoff);
        if(api_file_read(path,off,b,320)!=320 || memcmp(b+313,"<EOR>",5)){
            snprintf_(ft_logs[i],55,"--");continue;
        }
        b[320]=0;
#define FIELD(tag,dst) ft_field_get(b,"<" tag ":",dst,sizeof dst)
        FIELD("CALL",c);FIELD("GRIDSQUARE",g);FIELD("QSO_DATE",date);FIELD("TIME_ON",time);
        FIELD("BAND",band);FIELD("MODE",mode);FIELD("SUBMODE",sub);
#undef FIELD
        time[4]=0;
        snprintf_(ft_logs[i],55,"%s  %s   %s  %s  %s  %s",date,time,c,g,band,*sub?sub:mode);
    }
}
/* A single segmented footer, shared with the receiver. Keep ten rows in
 * history. Live occupies seven rows, or four with the waterfall open. */
static void ft_key(int col,const char *label,int state) {
    od_key(2+96*col,238,92,32,label,state);
}
static void ft_table(const struct o705_utc *u,int repaint) {
    int n=ft_index(),history=ft_hist!=0,scope=!history && ft_page==FT_SCOPE;
    int y=history?25:84, pitch=history?19:18,rows=history?10:scope?4:7;
    char t[40];
    if(history){
        if(!repaint)return;
        if(ft_hist>1 && (ft_hist-1)*10>=n)ft_hist=n?(n+9)/10:1;
        gfx_fill(OD_ROW);
        ft_title(OD("接收历史","History"));
        snprintf_(t,sizeof t,"%d / %d",ft_hist,n?(n+9)/10:1);
        bi_string(190,100,19,13,OD_ACC,1,t);
    }
    gfx_rect(0,y,480,23,OD_HEAD);
    bi_string(8,108,y+16,13,OD_ACC,0,ft.cq?OD("仅看 CQ","CQ only"):OD("接收报文","Messages"));
    if(!history) {
        unsigned len=dg_mode_cur==DG_FT4?7500u:15000u,ms=u->unix_s%60u*1000+u->ms;
        unsigned left=(len-ms%len+99)/100;
        if(u->source){
            snprintf_(t,sizeof t,"%s   %c %u.%u s",ft_mode(),(ms/len)&1?'B':'A',left/10,left%10);
            gfx_rect(0,y+21,480*(ms%len)/len,2,OD_ACC);
        }else snprintf_(t,sizeof t,"%s  %s",ft_mode(),OD("等待授时","Wait UTC"));
        bi_string(108,134,y+16,11,OD_DIM,2,t);
    }
    bi_string(254,85,y+16,11,OD_DIM,0,"QTH");
    bi_string(340,32,y+16,11,OD_DIM,2,"dB");
    bi_string(376,42,y+16,11,OD_DIM,2,"Hz");
    bi_string(423,49,y+16,11,OD_DIM,2,"km");
    if(repaint){
        gfx_rect(0,y+23,480,272-y-23,OD_ROW);
        for(int i=0;i<rows && n;i++){
            int line=y+23+pitch*i,j=history?(ft_hist-1)*10+i:i;
            if (j<n) {
                if (i&1) gfx_rect(0,line,480,pitch,ui_pal[K_KEYON]);
                ft_row(line,pitch,&ft_rx[ft_order[j]]);
            }
            m_radio_sample();
        }
        if(!n) {
            struct dg_status st;dg_status(&st);
            const char *state=history?OD("暂无记录","No history"):
                !dgv_running || st.state==DG_ST_FAULT?OD("解码已停止","Decoder stopped"):
                st.state==DG_ST_WAIT_TIME?OD("等待授时","Waiting for UTC"):
                st.state==DG_ST_WAIT_IQ?OD("等待信号","Waiting for IQ"):
                OD("等待解码","Waiting for decodes");
            bi_string(8,464,history?148:scope?150:176,13,OD_DIM,1,state);
        }
        if(history){
            if(ft_clear){
                od_key(2,238,236,32,OD("取消","Cancel"),0);
                od_key(242,238,236,32,OD("确认清空历史","Clear RX history"),0);
            }else{
                od_key(2,238,116,32,OD("上页","Prev"),ft_hist>1?0:-1);
                od_key(122,238,116,32,OD("下页","Next"),10*ft_hist<n?0:-1);
                od_key(242,238,116,32,OD("清空","Clear"),ft_n?0:-1);
                od_key(362,238,116,32,OD("最新","Live"),0);
            }
        }else{
            ft_key(0,OD("历史","History"),0);ft_key(1,OD("呼叫","Call"),-1);
            ft_key(2,ft.parity?OD("时隙 B","Slot B"):OD("时隙 A","Slot A"),0);
            ft_key(3,OD("日志","QSO log"),0);
            ft_key(4,OD("瀑布图","Waterfall"),scope);
        }
    }
    if(scope){
        struct uiw w={.x=0,.y=180,.w=480,.h=55};
        wfall(&w,1);
    }
}
static void ft_draw(const struct o705_utc *u,int repaint) {
    char b[64];
    if(ft_page==FT_LIST || ft_page==FT_SCOPE){ft_table(u,repaint);return;}
    if(!repaint)return;
    gfx_fill(OD_ROW);
    od_key(416,223,56,44,OD("返回","Back"),0);
    if(ft_page==FT_DETAIL) {
        struct dg_line *l=&ft_detail.l;
        ft_title(OD("接收详情","RX DETAIL"));
        ft_field(0,ft_detail.call,ft_detail.grid?OD("已知网格","Grid known"):"--",0);
        gfx_rect(8,75,401,47,ui_pal[K_KEY]);
        bi_string(20,378,105,13,OD_CQ,0,l->text);
        snprintf_(b,sizeof b,"%02u:%02u:%02u",l->utc_s/3600u%24u,l->utc_s/60u%60u,l->utc_s%60u);
        ft_field(2,"UTC",l->utc_s?b:"--",0);
        snprintf_(b,sizeof b,"%d dB   %u Hz",l->snr,l->audio_hz);ft_field(3,"SNR / AF",b,0);
        snprintf_(b,sizeof b,"%d ms",l->dt_cs*10);ft_field(4,"DT",b,0);
        od_key(416,27,56,44,OD("应答","Reply"),-1);
        return;
    }
    if(ft_page==FT_LOG) {
        ft_title(OD("通联日志","QSO LOG"));
        if(!ft_logcount)bi_string(6,386,166,13,OD_DIM,1,OD("未读到通联日志","No readable FTLOG.ADI"));
        for(int i=0;i<7 && i+ft_logoff<ft_logcount;i++) {
            bi_string(10,396,49+i*34,11,OD_INK,0,ft_logs[i]);gfx_rect(8,60+i*34,401,1,OD_EDGE);
        }
        od_key(416,27,56,87,OD("上页","PREV"),ft_logoff?0:-1);
        od_key(416,121,56,87,OD("下页","NEXT"),ft_logoff+7<ft_logcount?0:-1);
        return;
    }
}

/* The stock MENU renderer supplies the language-independent selection
 * rail, page counter, touch handling and MULTI navigation. */
enum { FTS_SORT,FTS_CQ,FTS_INCLUDE,FTS_EXCLUDE,FTS_DX,
       FTS_CALL,FTS_GRID,FTS_SLOT,FTS_AUDIO,FTS_TARGET,
       FTS_MODE,FTS_STYLE,FTS_TRIES,FTS_ORDER,FTS_FIRST,
       FTS_LIMIT,FTS_COOL,FTS_TIMER };
static const char *const ft_names[][2]={
    {"排序","Sort"},{"报文","Messages"},{"包含","Include"},{"排除","Exclude"},{"地区","Regions"},
    {"本台呼号","My call"},{"本台网格","My grid"},{"时隙","Time slot"},{"音频","Audio"},{"指定呼号","Target call"},
    {"通联模式","Operating mode"},{"启动方式","Start as"},{"重试次数","Retries"},{"顺序","Order"},{"多人呼叫","Callers"},
    {"重试到限","Retry limit"},{"冷却","Cooldown"},{"定时","Timer"}
};
_Static_assert(OD_N(ft_names)==OWNER_FT_ROWS && (int)FTS_CALL==(int)OWNER_FT_CALL &&
               (int)FTS_GRID==(int)OWNER_FT_GRID,"FT settings keyboard indices");
const char *owner_ft_name(int i) {
    return (unsigned)i<OWNER_FT_ROWS?ft_names[i][!bi_zh]:"";
}
static int ft_inactive(int i) {
    return (ft.mode==2)?i==FTS_FIRST:(i==FTS_STYLE || i==FTS_ORDER || i==FTS_LIMIT);
}
void owner_ft_value(int i,char *out,int cap) {
    static const char *const orders[][2]={{"首个","First"},{"信号最强","Strongest"},{"距离最近","Nearest"},{"距离最远","Farthest"}};
    static const char *const cool[]={"24 h","10 min","30 min","60 min"};
    const char *v="--";
    if(!ft_inactive(i))switch(i){
    case FTS_SORT:v=ft.signal?OD("信号","Signal"):OD("时间","Arrival");break;
    case FTS_CQ:v=ft.cq?OD("仅看 CQ","CQ only"):OD("全部","All");break;
    case FTS_INCLUDE:if(*ft.include)v=ft.include;break;
    case FTS_EXCLUDE:if(*ft.exclude)v=ft.exclude;break;
    case FTS_DX:v=dx_card?"FTDX.PAK":OD("内置","Built in");break;
    case FTS_CALL:if(*ft_own())v=ft_own();break;
    case FTS_GRID:v=*ft_my_grid()?ft_my_grid():"GPS";break;
    case FTS_SLOT:v=ft.parity?"B":"A";break;
    case FTS_AUDIO:snprintf_(out,cap,"%u Hz",ft.hz);return;
    case FTS_TARGET:v=OD("禁发","RX only");break;
    case FTS_MODE:v=ft_mode();break;
    case FTS_STYLE:v=ft.style==2?"CQ":OD("找台","Find");break;
    case FTS_TRIES:snprintf_(out,cap,"%u",ft.tries);return;
    case FTS_ORDER:v=orders[ft.order][!bi_zh];break;
    case FTS_FIRST:v=ft.first?OD("首个","First"):OD("选择","Pick");break;
    case FTS_LIMIT:v=ft.limit==2?"CQ":ft.limit?OD("下一个","Next"):OD("停止","Stop");break;
    case FTS_COOL:v=cool[ft.cool];break;
    case FTS_TIMER:v=ft.timed?"45 / 5 min":OD("连续","Continuous");break;
    }
    snprintf_(out,cap,"%s",v);
}
int owner_ft_status(void) {
    if(ft_dirty==1 && api_time_ms()-ft_asked_at>2200){ft_dirty=3;od_mark();}
    return ft_dirty;
}
void owner_ft_set(int i) {
    od_mark();
    if(ft_inactive(i))return;
    switch(i){
    case FTS_SORT:ft.signal^=1;break;
    case FTS_CQ:ft.cq^=1;break;
    case FTS_SLOT:ft.parity^=1;break;
    case FTS_MODE:ft.mode=(ft.mode+1)%3;break;
    case FTS_STYLE:ft.style=3-ft.style;break;
    case FTS_TRIES:ft.tries=ft.tries%9+1;break;
    case FTS_ORDER:ft.order=(ft.order+1)%4;break;
    case FTS_FIRST:ft.first^=1;break;
    case FTS_LIMIT:ft.limit=(ft.limit+1)%3;break;
    case FTS_COOL:ft.cool=(ft.cool+1)%4;break;
    case FTS_TIMER:ft.timed^=1;break;
    default:return;
    }
    ft_pref(1);
}
/* Keep the previous live presentation (messages alone or with scope)
 * across history, log and details. No separate FT settings overlay. */
static int ft_live;
static int ft_back(void) {
    if(ft_page==FT_LOG || ft_page==FT_DETAIL)ft_page=ft_live;
    else if(ft_clear)ft_clear=0;
    else if(ft_hist)ft_hist=0;
    else if(ft_page==FT_SCOPE)ft_page=FT_LIST;
    else return 0;
    od_mark();return 1;
}
static int ft_hit(int x,int y) {
    if(x<0 || x>=480)return -1;
    if(ft_page==FT_LIST || ft_page==FT_SCOPE){
        if(y>=238 && y<270){
            int w=ft_clear?240:ft_hist?120:96;
            if(x%w>=2 && x%w<w-2)return x/w;
        }
        if(ft_clear)return -1;
        int top=ft_hist?48:107,pitch=ft_hist?19:18;
        int rows=ft_hist?10:ft_page==FT_SCOPE?4:7;
        if(y>=top && y<top+pitch*rows)return 10+(y-top)/pitch;
    }else if(x>=416 && x<472){
        if(y>=223 && y<267)return 5;
        if(y>=27 && y<(ft_page==FT_LOG?114:71))return 6;
        if(ft_page==FT_LOG && y>=121 && y<208)return 7;
    }
    return -1;
}
int owner_ft_release(int y) {
    return od_panel() && od_is_ft() && (od_notice || ft_hist ||
           (ft_page!=FT_LIST && ft_page!=FT_SCOPE) || y>=84);
}
int owner_ft_cancel_drag(int x0,int y0,int x,int y) {
    return owner_ft_release(y0) && ft_hit(x0,y0)!=ft_hit(x,y);
}
static void ft_touch(int x,int y,int held) {
    if(!ft_hist && (ft_page==FT_LIST || ft_page==FT_SCOPE) && y<84){od_top(x,y,held);return;}
    int k=ft_hit(x,y);
    if(k<0)return;
    if(ft_clear){
        if(k==1){ft_n=0;ft_hist=1;}
        ft_clear=0;
    }else if(k==5)ft_back();
    else if(k==6 || k==7){
        if(ft_page==FT_DETAIL)od_notice=1;
        else {
            if(k==6 && ft_logoff)ft_logoff-=7;
            if(k==7 && ft_logoff+7<ft_logcount)ft_logoff+=7;
            ft_readlog();
        }
    }else if(k>=10){
        int row=k-10+(ft_hist?10*(ft_hist-1):0);
        if(row<ft_index()){
            ft_detail=ft_rx[ft_order[row]];ft_live=ft_page;ft_page=FT_DETAIL;
        }
    }else if(ft_hist){
        if(k==0 && ft_hist>1)ft_hist--;
        if(k==1 && 10*ft_hist<ft_index())ft_hist++;
        if(k==2 && ft_n)ft_clear=1;
        if(k==3)ft_back();
    }else switch(k){
    case 0:ft_hist=1;break;
    case 1:od_notice=1;break;
    case 2:owner_ft_set(FTS_SLOT);break;
    case 3:ft_live=ft_page;ft_page=FT_LOG;ft_logoff=0;ft_readlog();break;
    case 4:ft_page=ft_page==FT_SCOPE?FT_LIST:FT_SCOPE;break;
    }
}
