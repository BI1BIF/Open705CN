/* Four N0NBH band groups, day/night in source order, not local RF strength.
 * One in-flight read. No OTA HTTP state, location, callsign or SD dependency. */
#include "hf45_root.inc"
static const char hf_host[]="www.hamqsl.com",hf_ca[]="ic705-hf-2ce1cb0b.der";
static const char hf_query[]="GET /solarxml.php HTTP/1.1\r\nHost: www.hamqsl.com\r\nAccept-Encoding: identity\r\nConnection: close\r\n\r\n";
enum {HF_IDLE,HF_CLOCK,HF_CA,HF_WRITE,HF_DNS,HF_IP,HF_TLS,HF_START,HF_CONNECT,HF_SEND,HF_READ};
static struct {
    uint32_t start,last,ip,displayed,updated,stamp,poll;
    uint8_t stage,asked,failed,levels[8];
    int fd,n,sent;
    struct wli_fsw fs;
    struct wli_tls tls;
    char data[4097];
} hf45;
static const char *hf_find(const char *s,const char *pat){
    for(;*s;s++){
        unsigned i=0;while(pat[i] && s[i]==pat[i])i++;
        if(!pat[i])return s+i;
    }
    return 0;
}
static int hf_match(const char *s,const char *p){
    while(*p)if(*s++!=*p++)return 0;
    return 1;
}
static int hf_num(const char **s,int n){
    int x=0;
    for(int i=0;i<n;i++){
        int k=**s-'0';if((unsigned)k>9)return -1;
        x=x*10+k;(*s)++;
    }
    return x;
}
static uint32_t hf_date(const char *s){
    if(!s)return 0;
    while(*s==' ')s++;
    int d=hf_num(&s,1);
    if(d<0)return 0;
    if(*s!=' '){int second=hf_num(&s,1);if(second<0)return 0;d=10*d+second;}
    if(d<1 || *s++!=' ')return 0;
    static const char *const mo[]={"Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"};
    int m=0;while(m<12 && !hf_match(s,mo[m]))m++;
    if(m>=12 || s[3]!=' ')return 0;
    s+=4;int y=hf_num(&s,4);
    if(y<2024 || y>2099 || *s++!=' ')return 0;
    int hr=hf_num(&s,2),mi=hf_num(&s,2);
    if((unsigned)hr>23 || (unsigned)mi>59 || !hf_match(s," GMT</updated>"))return 0;
    unsigned days=0;
    for(int i=1970;i<y;i++)days+=365+(i%4==0);
    static const int md[]={31,28,31,30,31,30,31,31,30,31,30,31};
    for(int i=0;i<=m;i++){
        int last=md[i]+(i==1 && !(y%4));
        if(i==m){if(d>last)return 0;days+=d-1;}
        else days+=last;
    }
    return days*86400u+hr*3600u+mi*60u;
}
static int hf_parse(const char *s,uint32_t now){
    uint32_t stamp=hf_date(hf_find(s,"<updated>"));
    if(!stamp || now>stamp+900 || stamp>now+300)return 0;
    const char *p=hf_find(s,"<calculatedconditions>");
    const char *end=p?hf_find(p,"</calculatedconditions>"):0;
    if(!end || !hf_find(end,"</solar>"))return 0;
    static const char *const names[]={"80m-40m","30m-20m","17m-15m","12m-10m"};
    uint8_t levels[8]={0};int count=0;
    for(int i=0;i<8;i++){
        char pattern[56];snprintf_(pattern,sizeof pattern,"<band name=\"%s\" time=\"%s\">",names[i/2],i&1?"night":"day");
        const char *q=hf_find(p,pattern);if(!q || q>=end)continue;
        while(*q==' ')q++;
        levels[i]=hf_match(q,"Good</band>")?3:hf_match(q,"Fair</band>")?2:hf_match(q,"Poor</band>")?1:0;
        if(levels[i])count++;
    }
    if(!count)return 0;
    memcpy(hf45.levels,levels,8);hf45.stamp=stamp;hf45.updated=now;
    return 1;
}
/* Accept exact Content-Length, bounded chunks, or complete EOF. */
static int hf_body(int eof,uint32_t now){
    char *s=hf45.data,*body=(char *)hf_find(s,"\r\n\r\n");
    if(!body)return eof?-1:0;
    if(!hf_match(s,"HTTP/1.1 200 ") && !hf_match(s,"HTTP/1.0 200 "))return -1;
    int n=hf45.n-(int)(body-s);
    for(char *c=s;c<body;c++)if(*c>='A' && *c<='Z' && c>=s+12)*c+='a'-'A';
    const char *cl=hf_find(s,"\r\ncontent-length:");
    const char *te=hf_find(s,"\r\ntransfer-encoding:");
    if(te && te<body){
        if(cl && cl<body)return -1;
        while(*te==' ')te++;
        if(!hf_match(te,"chunked\r\n"))return -1;
        int i=0;
        for(;;){
            int size=0,j=i;
            while(i<n && body[i]!='\r'){
                if(!((body[i]>='0' && body[i]<='9') || ((body[i]|32)>='a' && (body[i]|32)<='f')))return -1;
                int v=body[i]>='0' && body[i]<='9'?body[i]-'0':(body[i]|32)-'a'+10;
                if((unsigned)v>15 || (v<10 && body[i]>'9') || size>256 || i-j>=6)return -1;
                size=size*16+v;i++;
            }
            if(i+2>n || i+size+4>n)return eof?-1:0;
            if(i==j || size>4096 || !hf_match(body+i,"\r\n") || !hf_match(body+i+2+size,"\r\n"))return -1;
            if(!size)break;
            i+=size+4;
        }
        int wr=0;i=0;
        while(i<n){
            unsigned size=0;
            while(body[i]!='\r'){char c=body[i++];size=16*size+(c>='0' && c<='9'?c-'0':(c|32)-'a'+10);}
            i+=2;if(!size)break;
            while(size--)body[wr++]=body[i++];
            i+=2;
        }
        body[wr]=0;
    }else if(cl && cl<body){
        while(*cl==' ')cl++;
        int len=0;while(*cl>='0' && *cl<='9'){len=10*len+*cl++-'0';if(len>4096)return -1;}
        if(!len || !hf_match(cl,"\r\n") || n>len)return -1;
        if(n<len)return eof?-1:0;
    }else if(!eof)return 0;
    return hf_parse(body,now)?1:-1;
}
static void hf_stop(int ok){
    if(hf45.stage && hf45.fd>=0 && wli_up())wli_close(hf45.fd);
    if(hf45.tls.st && wli_up())wli_close(hf45.tls.sd);
    hf45.stage=0;hf45.fd=-1;hf45.tls.st=0;hf45.failed=!ok;hf45.last=ms_now();
}
static int hf_valid(uint32_t now){
    return hf45.stamp && now>=hf45.updated && now-hf45.updated<=900 &&
        hf45.stamp<=now+300 && now<=hf45.stamp+900;
}
/* A UI read cannot start a synchronous network operation. */
int api_hf45_view(uint8_t *levels,uint32_t *stamp){
    struct o705_utc u;hf45.displayed=ms_now();hf45.asked=1;
    memset(levels,0,8);*stamp=0;
    if(!api_utc_get(&u))return -2;
    if(hf_valid(u.unix_s)){memcpy(levels,hf45.levels,8);*stamp=hf45.stamp;return 1;}
    return !wlansvc_sta_up()?-1:hf45.stage?2:hf45.failed?-3:0;
}
static void hf_poll45(void){
    struct o705_utc u;uint32_t t=ms_now();int r;
    if(!hf45.asked || t-hf45.poll<15u)return;
    if(!hf45.stage && t-hf45.displayed>1000u){hf45.asked=0;return;}
    hf45.poll=t;
    if(!wlansvc_sta_up() || !api_utc_get(&u) || ota_busy() || tx_rx_busy() ||
       (hf45.stage && t-hf45.start>35000u)){
        if(hf45.stage==HF_WRITE && hf45.fs.st && wli_up()){
            hf45.fs.st=2;wli_fs_step(&hf45.fs);
        }
        if(hf45.stage)hf_stop(0);
        return;
    }
    switch(hf45.stage){
    case HF_IDLE:
        if(t-hf45.displayed>1000u || (hf45.last && t-hf45.last<(hf45.failed?90000u:300000u)))return;
        if(hf_valid(u.unix_s) && u.unix_s+60<hf45.stamp+900)return;
        hf45.start=t;hf45.fd=-1;hf45.n=hf45.sent=0;hf45.stage=HF_CLOCK;return;
    case HF_CLOCK:{
        uint32_t dt[6];hf_civil(u.unix_s,dt);
        if(wli_date_set(dt)<0)break;
        hf45.stage=HF_CA;return;}
    case HF_CA:
        if(wli_fs_size(hf_ca)==(int)sizeof hf_der45){hf45.stage=HF_DNS;return;}
        hf45.fs=(struct wli_fsw){.name=hf_ca,.data=hf_der45,.len=sizeof hf_der45};
        hf45.stage=HF_WRITE;return;
    case HF_WRITE:
        r=wli_fs_step(&hf45.fs);if(r==WLI_AGAIN)return;
        if(r)break;
        hf45.stage=HF_DNS;return;
    case HF_DNS:
        r=wli_dns_start(hf_host,&hf45.ip);if(r==WLI_E_BUSY)return;
        if(r)break;
        hf45.stage=HF_IP;return;
    case HF_IP:
        r=wli_dns_poll(&hf45.ip);if(r==WLI_AGAIN)return;
        if(r)break;
        hf45.tls=(struct wli_tls){.host=hf_host,.ca=hf_ca,.suites=(1u<<16)|(1u<<17)|(1u<<8)|(1u<<12)|(1u<<13)};
        hf45.stage=HF_TLS;return;
    case HF_TLS:
        r=wli_tls_step(&hf45.tls);if(r==WLI_AGAIN)return;
        if(r)break;
        hf45.fd=hf45.tls.sd;hf45.stage=HF_START;return;
    case HF_START:
        if(wli_connect_start(hf45.fd,hf45.ip,443))break;
        hf45.stage=HF_CONNECT;return;
    case HF_CONNECT:
        r=wli_connect_poll(hf45.fd);if(r==WLI_AGAIN)return;
        if(r)break;
        hf45.stage=HF_SEND;return;
    case HF_SEND:
        if(!wli_send_room())return;
        r=wli_send(hf45.fd,hf_query+hf45.sent,sizeof hf_query-1-hf45.sent);
        if(r==WLI_E_AGAIN)return;
        if(r<=0 || (unsigned)r>sizeof hf_query-1-hf45.sent)break;
        hf45.sent+=r;if((unsigned)hf45.sent==sizeof hf_query-1)hf45.stage=HF_READ;
        return;
    case HF_READ:{
        int room=4096-hf45.n;if(room<=0)break;
        r=wli_recv_n(hf45.fd,hf45.data+hf45.n,room>384?384:room);
        if(r==WLI_E_AGAIN)return;
        if(r==WLI_E_CLOSED)r=0;
        if(r<0 || r>room)break;
        for(int i=0;i<r;i++)if(!hf45.data[hf45.n+i]){hf_stop(0);return;}
        hf45.n+=r;hf45.data[hf45.n]=0;
        r=hf_body(!r,u.unix_s);if(!r)return;
        hf_stop(r==1);return;}
    }
    hf_stop(0);
}
