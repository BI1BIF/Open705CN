/* The incoming view is an immutable snapshot. A later packet must not
 * replace the addressee under a finger or reuse a previous position. */
static struct aprs_msg incoming;
static char reply_to[10];
char aprs_reply_body[61];
static int is_message,quick_page,quick_count;
static char quick_text[20][33];
static void panel_button(int,int,int,int,int,const char *,int,int);
static void notice_close(void)
{
    int owned=aprsv_notice==2;
    aprsv_notice=0;
    if (notice_touch) notice_touch=-1;
    if (owned) gfx_overlay_off();
}
void aprsv_notice_receive(int station,int personal)
{
    if (station<0 || station>=aprs_db.nst || aprsv_notice || !standby()) return;
    const struct aprs_station *s=aprs_db.st+station;
    if (s->src!=SRC_APRS) return;
    if (personal && aprs_db.nmsg) {
        incoming=aprs_db.msg[aprs_db.nmsg-1];
        if (incoming.out || !aprs_call_eq(incoming.from,s->call) ||
            !aprs_call_eq(incoming.to,aprs_db.mycall)) return;
    } else if (!s->has_pos || s->killed || s->seq!=aprs_db.position_seq ||
        s->lat < -90000000 || s->lat > 90000000 || s->lon < -180000000 || s->lon > 180000000) return;
    notice=*s;is_message=personal;
    notice_hz=rad_hz;
    aprsv_notice=1;
    rad_ui_mark();
}
/* Same cached renderer as the station card. Only called on first paint. */
static void station_map(const struct aprs_station *s,int x,int y)
{
    uint32_t u,v;
    map_project(s->lat,s->lon,&u,&v);
    map_refresh();
    int z=map_705_zoom(13,1);
    if (map_pk.ok && z>map_pk.zmax) z=map_pk.zmax;
    if (map_pk.ok && z<map_pk.zmin) z=map_pk.zmin;
    map_draw(x,y,112,80,z,u,v);
    gfx_rect(x,y+80,112,20,ABLACK);
    if (map_coverage>0) {
        station_icon(s,x+56,y+40,1);
        if (!map_caption(x+16,y+81,u,v))
            bi_string(x,112,y+95,11,AMUTED,1,AZ("无地名","No label"));
    } else {
        bi_string(x,112,y+42,13,AWHITE,1,AZ("地图","Map"));
        bi_string(x,112,y+66,11,AMUTED,1,map_pk.ok?AZ("范围外","Out of range"):AZ("未加载","No data"));
    }
}
static void pos_row(int y,int lon,int32_t val)
{
    char t[24];
    unsigned a=(val<0?-val:val),minutes=(a%1000000*6+500)/1000;
    snprintf_(t,sizeof t,"%u %02u.%02u'%c",a/1000000+minutes/6000,minutes/100%60,minutes%100,
              lon?(val<0?'W':'E'):(val<0?'S':'N'));
    bi_string(184,70,y,13,AMUTED,0,lon?AZ("经度","LON"):AZ("纬度","LAT"));
    bi_string(254,172,y,13,AWHITE,2,t);
}
static void lines_at(const char *s,int x,int y,int w,int n)
{
    char t[80];
    while (*s && n--) {
        s=bi_line(t,sizeof t,s,w,13);
        bi_string(x,w,y,13,AWHITE,0,t);y+=20;
    }
}
static const char *sender(void) {return notice.via[0]?notice.via:notice.call;}
int aprsv_notice_draw(uint32_t now,int busy)
{
    if (busy || !rad_view_can || !standby() || rad_hz!=notice_hz ||
        (aprsv_notice==2 && (int32_t)(now-notice_time)>=10000)) { notice_close(); return 0; }
    if (aprsv_notice==2) return 1;
    if (gfx_overlay_on()) { notice_close(); return 0; }
    char t[72];
    uint16_t *save=gfx_fb;
    gfx_fb=gfx_ovl;
    gfx_rect(42,27,396,234,ARULE);
    gfx_rect(43,28,394,232,ABLACK);
    gfx_rect(43,28,394,30,AROW);
    gfx_rect(43,28,3,30,ACYAN);
    bi_string(54,234,50,15,ATITLE,0,is_message?AZ("APRS 消息","APRS MESSAGE"):
              notice.type==AP_WX?AZ("APRS 气象","APRS WEATHER"):AZ("APRS 位置","APRS POSITION"));
    snprintf_(t,sizeof t,"%u.%03u FM",notice_hz/1000000,notice_hz/1000%1000);
    bi_string(290,136,50,13,AMUTED,2,t);
    if (is_message) {
        aprs_icon(66,79,0,AP_MSG,0);
        bi_string(84,158,85,15,AWHITE,0,incoming.from);
        snprintf_(t,sizeof t,"TO  %s",incoming.to);
        bi_string(243,183,85,13,ACYAN,2,t);
        gfx_rect(54,95,372,1,ARULE);
        lines_at(incoming.text,54,119,372,3);
    } else {
        station_map(&notice,54,66);
        dist_text(&notice,t,sizeof t);
        if(notice.dist_m<10000) snprintf_(t,sizeof t,"%u.%02u km",notice.dist_m/1000,notice.dist_m/10%100);
        bi_string(54,112,187,13,ACYAN,1,notice.dist_m==0xffffffffu?"-- km":t);
        if (notice.brg_deg<360) {
            /* 16 cardinal and intercardinal bearings. Screen north is up. */
            static const int8_t wave[]={0,6,11,15,16,15,11,6,0,-6,-11,-15,-16,-15,-11,-6};
            int j=(notice.brg_deg*2+22)/45;
            int dx=wave[j&15],dy=-wave[(j+4)&15];
            for(int y=-9;y<=9;y++)for(int x=-9;x<=9;x++){
                int f=x*dx+y*dy,r=x*dy-y*dx;
                if(f<120 && f>-66 && (r<0?-r:r)*2<120-f && (r<0?-r:r)+f>-10)
                    gfx_fb[(201+y)*480+74+x]=r>0?0xfac9:0xf941;
            }
            snprintf_(t,sizeof t,"%03u deg",notice.brg_deg);
        } else snprintf_(t,sizeof t,"--");
        bi_string(84,67,207,11,AMUTED,1,t);
        gfx_rect(174,66,1,144,ARULE);
        station_icon(&notice,196,78,0);
        bi_string(214,212,84,15,AWHITE,0,notice.call);
        pos_row(107,0,notice.lat);pos_row(129,1,notice.lon);
        bi_string(184,242,151,11,AMUTED,0,notice.type==AP_WX?AZ("气象","WEATHER"):AZ("备注","COMMENT"));
        lines_at(notice.type==AP_WX?notice.wx:notice.comment,184,171,242,2);
    }
    snprintf_(t,sizeof t,"%s%s%s",sender(),notice.path[0]?">":"",notice.path);
    bi_string(is_message?54:184,is_message?372:242,210,11,AMUTED,0,t);
    panel_button(54,218,120,34,-2,AZ("详情","Details"),0,1);
    panel_button(180,218,120,34,-2,AZ("快捷回复","Quick reply"),0,1);
    panel_button(306,218,120,34,-2,AZ("返回","Back"),0,1);
    gfx_fb=save;
    gfx_overlay(42,27,396,234,0x0821u);
    notice_time=ms_now(); aprsv_notice=2; aprsv_notice_draws++;
    return 1;
}
/* Formal v1.10.0 APRT0/APRT1. Read-only. Never create or modify either file. */
static int load_quick(void)
{
    static struct { uint32_t magic,seq; char rows[20][33]; uint32_t sum; } bank;
    static const char *const defaults[]={"QSL 73","TNX FOR REPORT","HELLO","GOOD COPY","PSE REPEAT"};
    uint32_t last=0;int found=0;
    int archived=owner_aux_get("qtxt00",quick_text[0],33) && quick_text[0][0];
    for(int b=0;!archived && b<2;b++) {
        const char *path=b?"/IC-705/APRT1.CFG":"/IC-705/APRT0.CFG";
        int n=api_file_size(path);if(n==-4)n=api_file_size(path);
        if(n!=sizeof bank || api_file_read(path,0,&bank,sizeof bank)!=sizeof bank ||
           bank.magic!=0x31545841u || (found && (int32_t)(bank.seq-last)<=0)) continue;
        uint32_t h=2166136261u;
        for(unsigned i=0;i<sizeof bank-4;i++) h=h32(h,((const unsigned char *)&bank)[i]);
        int k=0;while(k<20 && !bank.rows[k][32])k++;
        if(h!=bank.sum || k!=20)continue;
        memcpy(quick_text,bank.rows,sizeof quick_text);last=bank.seq;found=1;
    }
    int from_file=found;
    quick_count=0;quick_page=0;
    if(!found) {
        memset(quick_text,0,sizeof quick_text);
        for(int j=0;j<20;j++) {
            char key[12];snprintf_(key,sizeof key,"qtxt%02d",j);
            if(!owner_aux_get(key,quick_text[j],33) || !quick_text[j][0])break;
            found=1;
        }
    }
    if(found) for(int j=0;j<20;j++) {
        char *p=quick_text[j];
        int i=0;
        while(p[i]>=32 && p[i]<127 && p[i]!=123 && p[i]!=125 && p[i]!=126 && p[i]!=124) i++;
        if(!i || p[i])continue;
        if(j!=quick_count)memcpy(quick_text[quick_count],p,33);
        quick_count++;
    }
    if(!quick_count)from_file=0;
    if(!quick_count)for(int j=0;j<5;j++)
        snprintf_(quick_text[quick_count++],33,"%s",defaults[j]);
    return from_file;
}
/* Bring validated custom quick replies with the profile. No history, no
 * contacts or pending messages. The v1.10.0 source files stay untouched. */
int owner_quick_seed(int (*save)(const char *))
{
    if(load_quick()) for(int i=0;i<quick_count;i++) {
        char kv[52];
        snprintf_(kv,sizeof kv,"qtxt%02d=%s",i,quick_text[i]);
        if(save(kv)) return -1;
    }
    return 0;
}
static int notice_input(const struct o705_touch *e)
{
    int x=e->x-54;
    int hit=x>=0 && x<372 && x%126<120 && e->y>=218 && e->y<252 ? x/126+1 :
            !is_message && x>=0 && x<112 && e->y>=66 && e->y<166 ? 4 :
            e->x>=43 && e->x<437 && e->y>=28 && e->y<215 ? 1:-1;
    if (e->down) {
        if (!notice_touch) notice_touch=hit;
        else if (notice_touch!=hit) notice_touch=-1;
        return 1;
    }
    int k=notice_touch;notice_touch=0;
    if (aprsv_notice!=2 || k!=hit || k<1) return 1;
    notice_close();
    if (!standby() || k==3 || rad_hz!=notice_hz) return 1;
    if (k==4) {
        map_refresh();map_project(notice.lat,notice.lon,&V.cu,&V.cv);
        V.placed=1;V.z=14;follow=0;aprsv_open(5);
        memcpy(station_focus,notice.call,sizeof station_focus);
    } else if(k==2 && !ui_scr[SC_APRS].sd) {
        snprintf_(reply_to,sizeof reply_to,"%s",sender());aprs_reply_body[0]=0;
        load_quick();aprsv_open(0);V.view=V_QUICK;
    } else {
        aprsv_open(is_message?1:0);
        chosen=notice;if(is_message)message=incoming;
        V.sel=0;
    }
    return 1;
}

static int reply_ready(void)
{
    return TX_BUILD && rad_tx_en && aprs_m_get(0) && aprs_m_get(1) &&
        aprs_on_freq() && rad_hz==notice_hz && aprs_db.mycall[0] &&
        !aprs_call_eq(aprs_db.mycall,reply_to) && reply_to[0] && aprs_reply_body[0];
}
static void reply_draw(void)
{
    char t[32];
    gfx_fill(ABLACK);
    bi_string(8,180,19,15,ATITLE,0,AZ("快捷回复","Quick reply"));
    gfx_rect(8,24,464,1,ARULE);
    if (V.view==V_QUICK) {
        snprintf_(t,sizeof t,"%u / %u",1+quick_page,(quick_count+4)/5);
        bi_string(200,80,19,13,AWHITE,1,t);
        bi_string(288,184,19,13,AMUTED,2,reply_to);
        for (int i=0;i<5;i++) {
            int j=quick_page*5+i,y=27+i*48;
            if(j>=quick_count)break;
            gfx_rect(8,y,401,47,pkey==50+i?ASEL:AROW);
            gfx_rect(8,y+47,401,1,ARULE);
            snprintf_(t,sizeof t,"%02u",j+1);
            bi_string(20,28,y+30,13,AMUTED,1,t);
            bi_string(60,316,y+30,13,AWHITE,0,quick_text[j]);
            arrow(391,y+23,1,AMUTED);
        }
        if(quick_count>5) {
            panel_button(416,27,56,87,22,"",0,1);
            panel_button(416,121,56,87,23,"",0,1);
        }
        panel_button(416,223,56,44,10,AZ("返回","Back"),0,1);
    } else {
        int ok=reply_ready();
        bi_string(280,192,19,13,AMUTED,2,ok?"APRS":AZ("禁发","TX OFF"));
        gfx_rect(8,28,464,47,AROW);
        gfx_rect(8,28,3,47,ACYAN);
        bi_string(20,138,58,13,AMUTED,0,AZ("收件人","To"));
        bi_string(166,294,58,15,AWHITE,2,reply_to);
        lines_at(aprs_reply_body,20,108,440,3);
        gfx_rect(8,182,464,1,ARULE);
        if(!ok)bi_string(20,440,212,13,AMUTED,0,AZ("仅接收  未发送","Receive only. Not sent."));
        const char *keys[]={AZ("短语","Phrases"),AZ("编辑","Edit"),AZ("发送","Send"),AZ("返回","Back")};
        for(int i=0;i<4;i++)panel_button(2+i*120,238,116,32,60+i,keys[i],0,i!=2||ok);
    }
}
