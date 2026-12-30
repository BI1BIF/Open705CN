/* Two short bars read left to right: day, night. Only the eight HF bands
 * in the source have indicators. No guessed local time or GPS dependency. */
static uint8_t band_levels45[8];
static int band_pair45(int band){
    static const int8_t group[]={-1,-1,0,-1,0,1,1,2,2,3,3,-1,-1,-1,-1};
    return owner_rx_tab || (unsigned)band>=15?-1:group[band]*2;
}
static uint16_t band_color45(int code){
    return code==3?C(78,224,157):code==2?C(250,196,82):code==1?C(246,109,105):C(108,115,122);
}
static void band_mark45(int x,int y,int width,int level){
    uint16_t c=band_color45(level);
    gfx_rect(x,y,width,3,c);
    gfx_rect(x-1,y+1,1,1,c);gfx_rect(x+width,y+1,1,1,c);
}
static void band_head45(struct uiw *w,int full){
    uint32_t stamp=0;
    int status=owner_rx_tab?0:api_hf45_view(band_levels45,&stamp);
    if(!dirty(w,full,stamp^(unsigned)(status+4)^(owner_rx_tab<<10)))return;
    int y=w->y;
    gfx_rect(w->x,y,w->w,w->h,BG);
    if(owner_rx_tab){
        bi_string(9,200,y+15,13,DIM,0,BI("收听频率","Listening presets"));
        bi_string(305,166,y+15,11,DIM,2,"MHz");return;
    }
    bi_string(8,138,y+15,13,FG,0,BI("HF 传播    日 / 夜","HF    Day / Night"));
    const char *const legend[]={BI("优","Good"),BI("中","Fair"),BI("差","Poor")};
    for(int k=0;k<3;k++){
        int x=161+54*k;
        band_mark45(x,y+9,9,3-k);
        bi_string(x+15,40,y+15,bi_zh?13:11,DIM,0,legend[k]);
    }
    char time[32];
    if(stamp)snprintf_(time,sizeof time,"N0NBH  %02u:%02u UTC",stamp/3600u%24u,stamp/60u%60u);
    const char *note=stamp?time:status==-2?BI("等待时钟","Waiting for UTC"):
        status==-1?BI("未联网","Offline"):status==-3?BI("暂无数据","Unavailable"):BI("更新中","Updating");
    bi_string(318,154,y+15,!stamp && bi_zh?13:11,DIM,2,note);
}
static void band_tile45(struct uiw *w,const char *name,const char *val,int current,int cursor){
    int x=w->x,y=w->y,b=w->w,h=w->h,p=band_pair45(w->barg);
    bi_k1(x,y,b,h,0,13,(current||cursor)?2:0);
    if(current)gfx_rect(x+2,y+8,2,h-16,ACC);
    int fs=owner_rx_tab?13:15;
    if(text_width(name,fs)>b-12)fs=11;
    bi_string(x+8,b-12,y+18,fs,current?ACC:FG,0,name);
    if(p>=0){
        band_mark45(x+b-33,y+10,10,band_levels45[p]);
        band_mark45(x+b-18,y+10,10,band_levels45[p+1]);
    }
    char shortval[32];
    if(text_width(val,11)>b-12){
        snprintf_(shortval,sizeof shortval,"%s",val);
        char *q=shortval;
        while(*q && *q!=' ')q++;
        while(q-shortval>2 && q[-1]=='0' && q[-2]!='.' && text_width(shortval,11)>b-12){
            char *d=q-1;do {*d=d[1];}while(*d++);q--;
        }
        val=shortval;
    }
    int pad=text_width(val,11)>b-12?4:8;
    bi_string(x+pad,b-pad-2,y+h-6,11,current?FG:DIM,0,val);
}
