/* Legacy flag art and the province rules come from J140. An optional
 * FTDX.PAK stores the full exact-call and longest-prefix tables separately
 * from IMAGE. Only one bucket and one flag are needed per lookup. */
#include "owner_ft_flags.h"
#define DX_CN 46
#define FT_CHINA 1
#define FT_REGIONS 16
#define FT_PROVINCE_SERIES 134655u
#include "owner_ft_qth.h"
#define DX_PATH "/OPEN705/FTDX.PAK"
static int dx_card;
static const char *const dx_zh[]={
    "--","中国","日本","韩国","美国","加拿大","德国","法国","意大利","英国","澳洲","西班牙","荷兰","波兰","丹麦","奥地利","瑞士",
    "中国台湾","新疆","西藏","北京","黑龙江","吉林","辽宁","天津","内蒙古","河北","山西","上海","山东","江苏","浙江",
    "江西","福建","安徽","河南","湖北","湖南","广东","广西","海南","四川","重庆","贵州","云南","陕西","甘肃","宁夏","青海"
};
static const char *const dx_en[]={
    "--","CHINA","JAPAN","KOREA","USA","CANADA","GERMANY","FRANCE","ITALY","UK","AUSTRALIA","SPAIN","NETHERL.","POLAND","DENMARK","AUSTRIA","SWISS",
    "CN-TW","XJ","XZ","BJ","HLJ","JL","LN","TJ","NM","HEB","SX","SH","SD","JS","ZJ","JX","FJ","AH","HEN","HUB","HUN","GD","GX","HI","SC","CQ","GZ","YN","SN","GS","NX","QH"
};
static int dx_prefix(const char *s,const char *p){
    while(*p)if(*s++!=*p++)return 0;
    return 1;
}
static int dx_find(const char *s,int prefix) {
    uint8_t b[512];unsigned h=2166136261u^prefix,n=0;
    while(s[n]){h=h32(h,s[n]);n++;}
    if(!n || n>13 || api_file_read(DX_PATH,512*(1+(h&1023)),b,sizeof b)!=sizeof b)return 0;
    for(int i=0;i<512 && b[i];i+=16)
        if(b[i+14]==prefix && b[i+15]<=246 && !memcmp(b+i,s,n+1))return b[i+15];
    return 0;
}
static int dx_id(const char *s) {
    if(!*s || *s=='<')return 0;
    char call[15];snprintf_(call,sizeof call,"%s",s);
    int id=dx_card?dx_find(call,0):0;
    char *part=call;
    if(!id)for(char *p=call;*p;p++)if(*p=='/'){
        *p++=0;
        if(!*p || streq(p,"MM") || streq(p,"AM"))return 0;
        if(!streq(p,"P") && !streq(p,"M") && !streq(p,"QRP") && !(*p>='0' && *p<='9' && !p[1])) {
            if(strlen(p)==strlen(call))return 0;
            if(strlen(p)<strlen(call))part=p;
        }
        break;
    }
    if(dx_card){
        for(int n=strlen(part);n && !id;part[--n]=0)id=dx_find(part,1);
        if(id)return id+64;
    }
    if(dx_prefix(s,"B") && s[1]>='A' && s[1]<='Y' && s[2]>='0' && s[2]<='9')return 1;
    if(*s=='J' && s[1]>='A' && s[1]<='S' && s[1]!='T')return 2;
    if(dx_prefix(s,"HL") || dx_prefix(s,"DS"))return 3;
    if(*s=='K'||*s=='W'||*s=='N')return 4;
    if(dx_prefix(s,"VE")||dx_prefix(s,"VA"))return 5;
    if(*s=='D' && s[1]>='A' && s[1]<='R')return 6;
    if(*s=='F')return 7;
    if(*s=='I')return 8;
    if(*s=='G'||*s=='M')return 9;
    if(dx_prefix(s,"VK"))return 10;
    if(dx_prefix(s,"EA"))return 11;
    if(dx_prefix(s,"PA"))return 12;
    if(dx_prefix(s,"SP"))return 13;
    if(dx_prefix(s,"OZ"))return 14;
    if(dx_prefix(s,"OE"))return 15;
    if(dx_prefix(s,"HB"))return 16;
    return 0;
}
static const char *dx_art(int id,const char *call,int x,int y,char *label) {
    if(id>64){
        uint8_t b[256];unsigned n=0;
        if(api_file_read(DX_PATH,512*1025+256*(id-65),b,sizeof b)!=sizeof b)return "--";
        for(int i=0;i<192;i++){
            unsigned c=b[32+i/2]>>(4*(i&1))&15;
            gfx_fb[(y+i/16)*480+x+i%16]=(uint16_t)(b[2*c]|b[2*c+1]<<8);
        }
        while(n<8 && b[128+n]>=32 && b[128+n]<127){label[n]=b[128+n];n++;}
        label[n]=0;
        if(id!=64+DX_CN)return label;
        id=1;
    } else if(id)for(int i=0;i<108;i++) {
        unsigned c=flag_pixels[id-1][i/2]>>(4*(i&1))&15;
        gfx_fb[(y+2+i/12)*480+x+2+i%12]=flag_colors[c];
    }
    unsigned place=qth_id(id,call);
    return bi_zh?dx_zh[place]:dx_en[place];
}
