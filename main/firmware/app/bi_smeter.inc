/* The 159 x 48 window belongs to MAIN, SCOPE and DUAL. Decoder headers keep 36 rows. The built-in
 * ANALOG page reflows all four faces into its 206 x 86 aperture. Input values are
 * from the calibrated RX scale (S9=120, +20=160, +40=201). */
static int s_units16(int raw)
{
    /* 16 per S, then 16 per 10 dB. Above +40 the text remains live. */
    if (raw<=0) return 0;
    if (raw<=120) return (raw*9*16+60)/120;
    if (raw>=201) return 13*16;
    return 9*16+((raw-120)*4*16+40)/81;
}
/* Positions are Q16 meter.c full scale. SWR uses reflection coefficient,
 * never a linear interpolation of the SWR readout. */
static const char *tx_tick(int m,int i)
{
    if(m==MT_SWR) {
        return i==0?"1":i==5?"1.5":i==9?"2":i==13?"3":i==17?"5":i==21?"9":0;
    }
    if(m==MT_COMP) return i==0?"0":i==9?"10":i==17?"20":i==26?"30":0;
    int k=i==0?0:i==6?1:i==13?2:i==20?3:i==26?4:-1;
    static const char *const text[][5]={
        {"0","2.5","5","7.5","10"},{"0","25","50","75","100"},
        {"0","1","2","3","4"},{"0","4","8","12","16"}};
    return k<0?0:text[m==MT_PO?0:m==MT_ALC?1:m==MT_ID||m==MT_IIN?2:3][k];
}
static void s_legend(int unit,int x,int base,uint16_t colour)
{
    static const char *const marks[]={"S","1","3","5","7","9","+20","+40"};
    int m=rad_meter_shown();
    const char *s=m==MT_S?marks[(unit+1)/2]:tx_tick(m,m==MT_SWR?(unit==8?17:unit==10?21:unit*2):unit*2);
    if (!s) return;
    int size=m==MT_S?9:11;
    int w=text_width(s,size);
    bi_string(x-w/2,w,base,size,colour,0,s);
}
static void s_segments(int pos,const char *label,int low)
{
    /* 27 cells. Each line through a major division hits its cell centre. */
    for (int i=0;i<27;i++) {
        int x=8+(i*137+13)/26;
        uint16_t col=i*8+16<=pos ? DIM : ACC;
        gfx_rect(x,32,4,6,pos>0 && i*8<=pos ? low?DIM:col : BI_EMPTY);
        if (i&1) continue;
        int u=i/2;
        if(rad_meter_shown()!=MT_S) {
            int major=rad_meter_shown()==MT_SWR?(i==16 || i==20):(i==20 || i==26);
            gfx_rect(x+2,39,1,major?4:2,DIM);
            if(major) s_legend(u,x+2,55,FG);
            continue;
        }
        gfx_rect(x+2,39,1,(u&1)?4:2,DIM);
        if ((u==0 || (u&1)) && !(label && u<7))
            s_legend(u,x+2,55,u?DIM:FG);
    }
    if (label) bi_string(6,72,56,11,low?DIM:FG,0,label);
}
/* Narrow instrument window, bearing below the aperture. Use the radio's
 * existing movement and damping. Needle never writes into a digit. */
static int s_arc_y(int x)
{
    int dx=x-79*16;
    return 43*16+(dx*dx+3760)/7520;
}
static void s_pointer(int pos,const char *label,int low)
{
    uint16_t hot=DIM;
    int px=0,py=0;
    aa_clip(0,24,158,59);
    for (int i=0;i<=26;i++) {
        int u=i/2,x=17*16+(i*124*16+13)/26,y=s_arc_y(x);
        uint16_t col=i>18?hot:FG;
        if (i) aa_line(px,py,x,y,col);
        int marked=rad_meter_shown()==MT_S?!(i&1) && (u&1):rad_meter_shown()==MT_SWR?(i==16 || i==20):i==20 || i==26;
        int len=marked?4:i&1?2:3;
        aa_line(x,y,x+(x-79*16)*len/235,y-len*16,col);
        if (marked && !(label && u<7)) {
            int centre=(x+(x-79*16)*10/235+8)/16;
            s_legend(u,centre,(y+8)/16-6,col);
        }
        px=x; py=y;
    }
    if (label) bi_string(4,75,37,11,low?DIM:FG,0,label);
    else s_legend(0,9,49,FG);
    int x=17*16+(pos*124+6)/13,y=s_arc_y(x);
    int foot=x-(x-79*16)*(57*16-y)/(114*16);
    uint16_t pen=low?DIM:ACC;
    aa_line(x-4,y-4*16,foot-9,57*16,pen);
    aa_line(x+5,y-4*16,foot+9,57*16,pen);
    aa_clip(0,0,LCD_W,LCD_H);
}
/* A2: a recessed amber scale with two diffused lamps. Symmetric horizontal
 * and vertical profiles avoid a face bitmap, floating point or extra RAM. */
static void s_lit_paper(int large)
{
    static const uint8_t falloff[73]={
        16,13,11,9,8,7,6,5,4,4,3,3,2,2,2,1,1,1,1,0,0,0,0,0,
        0,0,0,0,0,0,0,1,1,1,1,1,1,2,2,2,2,2,2,3,3,3,3,3,
        3,3,3,4,4,4,4,4,4,4,4,4,4,4,5,5,5,5,5,5,5,5,5,5,5
    };
    static const uint8_t light[30]={
        17,21,23,25,26,27,28,29,29,30,30,31,31,31,31,
        31,31,30,30,29,28,27,26,25,24,23,22,20,17,13
    };
    static const uint16_t lamp[32]={
        C(91,43,10), C(103,50,12), C(115,57,12), C(128,64,13),
        C(141,71,14), C(154,78,15), C(166,85,16), C(179,92,17),
        C(191,99,18), C(203,106,20), C(215,113,22), C(227,121,25),
        C(238,128,28), C(246,136,33), C(250,144,37), C(253,152,41),
        C(255,159,46), C(255,166,52), C(255,173,59), C(255,180,65),
        C(255,187,73), C(255,193,82), C(255,198,91), C(255,203,99),
        C(255,208,108), C(255,212,117), C(255,216,126), C(255,220,136),
        C(255,224,146), C(255,228,156), C(255,232,166), C(255,236,179)
    };
    if (large==1) {
        aa_rrect(5,25,198,83,4,C(120,69,27),C(83,52,25),BG);
        for (int y=0;y<79;y++) {
            int v=light[(y*29+39)/78];
            uint16_t *row=gfx_fb+(27+y)*LCD_W;
            for (int x=0;x<97;x++) {
                int n=v-falloff[(x*3+2)/4];
                row[7+x]=row[200-x]=lamp[n<0?0:n];
            }
        }
        return;
    }
    int h=large==2?42:30;
    aa_rrect(5,26,148,h+2,3,C(123,67,16),C(96,58,23),BG);
    for (int j=0;j<h;j++) {
        uint16_t *row=gfx_fb+(27+j)*LCD_W;
        for (int k=0;k<73;k++) {
            int n=light[j*29/(h-1)]-falloff[k];
            row[6+k]=row[151-k]=lamp[n<0?0:n];
        }
    }
    gfx_rect(9,27+h,140,1,C(170,99,25));
}

/* A2 and A3 use one virtual bearing per face. Positions, graduations and
 * blade centre use Q4 pixel coordinates measured from the same origin. */
struct s_ray { int x,y,axis; };
static struct s_ray s_ray_at(int pos,int hanging)
{
    int radius=(hanging?192:291)*16;
    int mid=hanging?652:724, sign=hanging?-1:1;
    int dx=((pos-104)*60*16)/104;
    /* Sagitta to < 1/16 px over this span. */
    int sag=(dx*dx+radius)/(2*radius);
    sag+=(sag*sag+radius)/(2*radius);
    return (struct s_ray){79*16+dx,mid+sign*sag,mid+sign*radius};
}
static int s_ray_x(struct s_ray r,int y)
{
    return r.x+((r.x-79*16)*(y-r.y))/(r.y-r.axis);
}
static void s_blade(struct s_ray r,int hanging,uint16_t col)
{
    int y0=hanging?27:56,dy=hanging?1:-1;
    int last=(r.y+8)/16+dy*4;
    int length=(last-y0)*dy;
    for (int i=0;i<=length;i++) {
        int y=y0+i*dy,x=s_ray_x(r,y*16+8);
        int half=hanging?30-(22*i)/length:18-(8*i)/length;
        /* One anti-aliased tapered blade, including the last tick. */
        int a=x-half,b=x+half;
        for (int k=a/16;k<=(b-1)/16;k++) {
            int l=k*16,u=l+16;
            int cover=(b<u?b:u)-(a>l?a:l);
            aa_px(k,y,col,rad_aa?cover:cover>=8?16:0);
        }
    }
}
static void s_dial(int pos,const char *label,int low)
{
    int hanging=bi_s_dial==2,night=rad_theme==TH_NIGHT;
    int dir=hanging?1:-1;
    uint16_t inkc=hanging?FG:C(46,25,10);
    uint16_t red=hanging?C(255,196,77):C(146,31,12);
    uint16_t pen=hanging?C(255,115,10):C(206,32,6);
    if (night) { inkc=FG; red=FG; pen=FG; }
    else if (hanging) {
        uint16_t tint=BI_SCALE; red=DIM; pen=ACC;
        gfx_rect(6,27,146,30,tint);
    } else s_lit_paper(0);
    aa_clip(6,27,152,57);
    struct s_ray prev={0};
    for (int i=0;i<=26;i++) {
        struct s_ray r=s_ray_at(i*8,hanging);
        uint16_t colour=i>18?red:inkc;
        int marked=rad_meter_shown()==MT_S?(i%4)==2:rad_meter_shown()==MT_SWR?(i==16 || i==20):i==20 || i==26, u=i/2;
        if (i && !hanging) aa_line(prev.x,prev.y,r.x,r.y,colour);
        int y=r.y+dir*(marked?4:i&1?1:2)*16;
        int x=s_ray_x(r,y);
        aa_line(r.x,r.y,x,y,colour);
        if (marked) {
            aa_line(r.x+6,r.y,x+6,y,colour);
            if (!label || u>=7) {
                int centre=(s_ray_x(r,r.y+dir*155)+8)/16;
                s_legend(u,centre,(r.y+8)/16+(hanging?15:-6),colour);
            }
        }
        prev=r;
    }
    if (label) bi_string(8,74,hanging?56:39,11,inkc,0,label);
    else s_legend(0,12,hanging?51:49,inkc);
    s_blade(s_ray_at(pos,hanging),hanging,low?(night?DIM:aa_mix(inkc,pen,9)):pen);
    aa_clip(0,0,LCD_W,LCD_H);
}
/* Expanded instrument. The tick, number and pointer share a single
 * virtual pivot. +40 is the end of this scale, the readout stays live.
 * No layers may paint over the mode buttons starting at x=211. */
static struct s_ray wide_ray(int pos,int inverted)
{
    int mid=(inverted?73:68)*16;
    int dx=(pos-104)*76*16/104;
    int radius=(inverted?228:212)*16;
    int sag=(dx*dx+radius)/(radius*2);
    sag+=(sag*sag+radius)/(radius*2);
    int sign=inverted?-1:1;
    return (struct s_ray){104*16+dx,mid+sign*sag,mid+sign*radius};
}
static int wide_x(struct s_ray r,int y)
{
    return r.x+(r.x-104*16)*(y-r.y)/(r.y-r.axis);
}
/* Home instruments. No fictitious compression reading: no COMP source. */
static int face_valid(int m)
{
    if(m==MT_COMP || (m==MT_SWR && rad_mval[m]<10)) return 0;
    if(m==MT_VDPA && !rad_mval[m] && power_vd_mv()<0) return 0;
    if(m==MT_IIN && !rad_mval[m] && power_iin_ma()<0) return 0;
    return 1;
}
static void face_value(int m,char *s,int n)
{
    if(!face_valid(m)) {
        const char *unit=m==MT_COMP?" dB":m==MT_VDPA?" V":m==MT_IIN?" A":"";
        snprintf_(s,n,"%s --%s",meter_defs[m].name,unit);
        return;
    }
    rad_meter_text_of(m,s,n);
    if(m==MT_PO || m==MT_ID || m==MT_VD || m==MT_VDPA || m==MT_IIN) {
        int k=(int)strlen(s);
        for(int j=k-1;j>0 && k+1<n;j--) {
            if(s[j]!='W' && s[j]!='A' && s[j]!='V')continue;
            if(s[j-1]<'0' || s[j-1]>'9')continue;
            for(int z=k;z>=j;z--)s[z+1]=s[z];
            s[j]=' ';break;
        }
    }
    if(m==MT_SWR) {
        int k=(int)strlen(s);
        if(k+3<n) {s[k++]=':';s[k++]='1';s[k]=0;}
    }
}
/* DM32: one cell per S level, six overload cells (+10...+60),
 * direct dBm and S readings below. Keep the 705 calibration. */
static void home_cells(int wide,int m,int valid,int q,const char *value)
{
    int start=wide?9:6,end=wide?197:153;
    int top=wide?49:40,h=wide?17:10;
    int y=wide?43:36,foot=wide?97:69;
    static const char *const ticks[]={"S1","3","5","7","9","+20","+40","+60"};
    int level=0;
    char db[20]="",v[24]="--";
    if(m==MT_S && valid) {
        int fl=0,t=rad_s_dbm10(&fl),over=t+(rad_hz<30000000u?730:930);
        level=over<0?900+over*100/60:900+over;
        snprintf_(db,sizeof db,"%s%d dBm",fl?"<":"",(t<0?t-5:t+5)/10);
        rad_s_text(v,sizeof v);
        for(int j=0;v[j];j++) {if(v[j]==127)v[j]='<';if(v[j]==' '){v[j]=0;break;}}
    } else if(m!=MT_S && valid) level=(q*1500+MQ/2)/MQ;
    for(int i=0;i<15;i++){
        int x=start+i*(end-start)/15,z=start+(i+1)*(end-start)/15;
        if(m==MT_S){if(i==8)z-=1;if(i==9)x+=1;}
        int width=z-x-1,frac=level-i*100;
        int lit=frac<=0?0:frac>=100?width:(frac*width+50)/100;
        int hot=m==MT_S?i>=9:(m==MT_SWR || m==MT_ALC) && i>=8;
        uint16_t col=hot?C(255,168,55):m==MT_S?GREEN:ACC;
        if(rad_theme==TH_NIGHT)col=FG;
        gfx_rect(x,top,width,h,BI_EMPTY);
        if(lit)gfx_rect(x,top,lit,h,col);
        if(m==MT_S && !(i&1)){
            int c=(x+z)/2,sz=wide?11:9;
            int w=text_width(ticks[i/2],sz);
            int l=c-w/2;
            /* Leave a real gutter between the three signed dB captions
               even when +60 is clamped against the right bezel. */
            if (i>8) l=end-w-((14-i)/2)*(wide?26:20);
            if(l<start)l=start;
            if(l+w>end)l=end-w;
            bi_string(l,w,y,sz,i==8?FG:hot?col:DIM,0,ticks[i/2]);
            gfx_rect(c,top+h+1,1,wide?4:2,i==8?FG:DIM);
        }
    }
    if(m==MT_S) {
        bi_string(start,wide?88:67,foot,wide?13:11,FG,0,v);
        bi_string(wide?98:74,wide?99:79,foot,wide?13:11,DIM,2,db);
    } else {
        for(int i=0;i<=26;i++){
            const char *s=tx_tick(m,i);
            if(!s)continue;
            int x=start+(i*(end-start-1)+13)/26;
            int sz=11,w=text_width(s,sz),left=x-w/2;
            if(left<start)left=start;
            if(left+w>end)left=end-w;
            bi_string(left,w,y,sz,DIM,0,s);
            gfx_rect(x,top+h+1,1,wide?4:2,DIM);
        }
        bi_string(start,end-start,foot,wide?13:11,FG,1,value);
    }
}
/* Same label position in RX and TX. Units are engraved at the last
 * numbered division, SWR 9:1 is at rho=.8, not at full deflection. */
static const char *face_mark(int m,int i)
{
    static const char *const last[MT_N]={"","10W","9:1","100%","30dB","4A","16V","16V","4A"};
    if(!i)return 0;
    return i==(m==MT_SWR?21:26)?last[m]:tx_tick(m,i);
}
static const char *face_name(int m,const char *value)
{
    return m==MT_VD && value[1]=='b'?"Vbat":meter_defs[m].name;
}
/* The 9px native atlas only has S and numeric graduations. Engrave
 * the three long names on the same 9px grid without changing that atlas.
 * One byte per row, high bit first. W and M use the full eight columns. */
static void small_legend(int m,const char *s,int base,uint16_t col)
{
    static const char order[]="WRALCOMP";
    static const uint8_t rows[][9]={
        {0x81,0x81,0x81,0x99,0x99,0xbd,0xa5,0xe7,0x42},
        {0xf8,0xcc,0xcc,0xcc,0xf8,0xd8,0xcc,0xcc,0xc4},
        {0x30,0x30,0x78,0x48,0xcc,0xcc,0xfc,0xcc,0xcc},
        {0xc0,0xc0,0xc0,0xc0,0xc0,0xc0,0xc0,0xc0,0xfc},
        {0x78,0xcc,0xc0,0xc0,0xc0,0xc0,0xc0,0xcc,0x78},
        {0x78,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0x78},
        {0xc3,0xe7,0xe7,0xff,0xdb,0xdb,0xc3,0xc3,0xc3},
        {0xf8,0xcc,0xcc,0xcc,0xf8,0xc0,0xc0,0xc0,0xc0}
    };
    int x=8;
    if(m!=MT_SWR && m!=MT_ALC && m!=MT_COMP) {
        bi_string(x,40,base,11,col,0,face_name(m,s));return;
    }
    for(const char *a=meter_defs[m].name;*a;a++){
        if(*a=='S'){bi_string(x,7,base,9,col,0,"S");x+=8;continue;}
        int k=0;while(order[k] && order[k]!=*a)k++;
        if(!order[k])continue;
        for(int j=0;j<9;j++)for(int i=0;i<8;i++)
            if(rows[k][j] & (128>>i))aa_px(x+i,base-9+j,col,16);
        x+=(*a=='W'||*a=='M')?9:7;
    }
}
/* Presentation coordinates only. IC-705 calibration still supplies the
 * logical S reading. S1 starts the dial, S9 is at 70%, +40 at full scale. */
static int home_s_position(int pos)
{
    if(pos<=16)return 0;
    if(pos<=144)return ((pos-16)*146+64)/128;
    if(pos>=208)return 208;
    return 146+((pos-144)*62+32)/64;
}
static void wide_dial(int m,const char *value,int pos,int valid,int lit,int hanging,uint16_t main,uint16_t minor)
{
    int dir=hanging?1:-1;
    struct s_ray prev={0};
    aa_clip(7,27,201,106);
    if(m!=MT_S)bi_string(10,48,hanging?86:68,11,main,0,face_name(m,value));
    for (int i=0;i<=26;i++) {
        if(m==MT_S && i<2)continue;
        struct s_ray r=wide_ray(m==MT_S?home_s_position(i*8):i*8,hanging);
        int major=m==MT_S?i%4==2:tx_tick(m,i)!=0, len=major?7:(i&1)?3:5;
        int hot=m==MT_S?i>18:(m==MT_SWR || m==MT_ALC) && i>=13;
        uint16_t color=hot?(lit?C(151,39,14):DIM):major?main:minor;
        if (i>(m==MT_S?2:0) && !hanging) aa_line(prev.x,prev.y,r.x,r.y,color);
        int y=r.y+dir*len*16,x=wide_x(r,y);
        aa_line(r.x,r.y,x,y,color);
        if (major && i) {
            aa_line(r.x+9,r.y,x+9,y,color);
            int cx=(wide_x(r,r.y+dir*240)+8)/16;
            const char *const marks[]={"S1","3","5","7","9","+20","+40"};
            const char *s=m==MT_S?marks[i/4]:face_mark(m,i);
            int size=m==MT_S && i>18?9:11;
            int w=text_width(s,size);
            int left=cx-w/2;
            if(left<9)left=9;
            if(left+w>198)left=198-w;
            bi_string(left,w,(r.y+8)/16+(hanging?21:-10),size,
                      hot && lit?C(150,33,13):main,0,s);
        }
        prev=r;
    }
    if (valid) {
        struct s_ray r=wide_ray(pos,hanging);
        int y0=hanging?46:105;
        int end=(r.y+8)/16+dir*6;
        int n=(end-y0)*dir;
        uint16_t col=lit?C(207,34,9):ACC;
        for (int j=0;j<=n;j++) {
            int y=y0+j*dir,x=wide_x(r,y*16+8);
            int w=25-16*j/n;
            int left=x-w,right=x+w;
            for (int k=left/16;k<=(right-1)/16;k++) {
                int a=k*16,b=a+16;
                int fill=(b<right?b:right)-(a>left?a:left);
                aa_px(k,y,col,rad_aa?fill:fill>=8?16:0);
            }
        }
    }
    aa_clip(0,0,LCD_W,LCD_H);
}
void bi_wide_meter(int full)
{
    static uint32_t last;
    if (!rad_view_can) return;
    int m=rad_meter_shown();
    int valid=rad_on && rad_meter_hz && rad_meter_r==MIF_OK && !mif_held() &&
           (rad_meter.raw || ms_now()-rad_t_start>=3000u);
    int q=rad_needle_q16(m);
    q=q<0?0:q>MQ?MQ:q;
    int raw=valid?rad_s_scale():0;
    int pos=valid?s_units16(bi_s_analog?(q*255+MQ/2)/MQ:raw):0;
    char value[26]="";
    if(m!=MT_S) {
        valid=face_valid(m);
        pos=(q*208+MQ/2)/MQ;
        face_value(m,value,sizeof value);
    }
    /* Keep the RX arc steady through S9. Only segmented faces print
     * dBm and need updates for changes below the needle resolution. */
    uint32_t h=hash(1,value)*257u+pos;
    if(m==MT_S && valid && !bi_s_analog) h=h*701u+(unsigned)rad_s_dbm10(0);
    h=h*32u+m*2+valid;
    h=h*512u+rad_theme*16+bi_s_analog*8+bi_s_dial*2+rad_dbm;
    if (!full && h==last) return;
    last=h;
    int hanging=bi_s_analog && bi_s_dial==2;
    int lit=bi_s_analog && bi_s_dial==1 && rad_theme!=TH_NIGHT;
    uint16_t main=lit?C(48,26,9):FG,minor=lit?C(110,62,26):DIM;
    gfx_rect(0,24,206,86,BG);
    if (lit) s_lit_paper(1);
    if (hanging) aa_rrect(5,25,198,83,3,BI_SCALE,EDGE,BG);
    if(bi_s_analog) {
        if(m!=MT_S) {
            const char *d=value;
            while(*d && *d!=' ')d++;
            bi_string(12,178,43,13,main,0,*d?d+1:value);
        }
        wide_dial(m,value,m==MT_S?home_s_position(pos):pos,valid,lit,hanging,main,minor);
    } else home_cells(1,m,valid,q,value);
    gfx_present(0,24,206,86);
}
/* Same radius and graduations as the early A2. Keep the dial fixed
 * through RX/TX. Only explicit RX text overrides use a second line. */
static void home_face(int m,int pos,int valid,int low,int q,const char *s)
{
    int inv=bi_s_dial==2,lit=bi_s_dial==1 && rad_theme!=TH_NIGHT;
    uint16_t scale_ink=lit?C(46,25,10):FG,pen=lit?C(206,32,6):ACC;
    int header=m==MT_S && (!valid || rad_dbm || low);
    gfx_rect(0,24,159,48,BG);
    if(!bi_s_analog){home_cells(0,m,valid,q,s);return;}
    if(lit)s_lit_paper(2);
    else if(inv)aa_rrect(5,26,148,44,3,BI_SCALE,EDGE,BG);
    aa_clip(6,27,152,69);
    if(header)bi_string(9,140,39,11,scale_ink,1,s);
    if(m!=MT_S)small_legend(m,s,inv?58:49,scale_ink);
    int dir=inv?1:-1;
    struct s_ray prev={0},needle=s_ray_at(pos,inv);
    int offset=header?(inv?11:13):(inv?3:9);
    needle.y+=offset*16;needle.axis+=offset*16;
    static const char *const marks[]={"S1","3","5","7","9","+20","+40"};
    for(int i=0;i<=26;i++){
        if(m==MT_S && i<2)continue;
        struct s_ray r=s_ray_at(m==MT_S?home_s_position(i*8):i*8,inv);
        r.y+=offset*16;r.axis+=offset*16;
        const char *mark=m==MT_S?(i%4==2?marks[i/4]:0):face_mark(m,i);
        int hot=m==MT_S?i>18:(m==MT_SWR || m==MT_ALC) && i>=13;
        uint16_t col=hot?(lit?C(146,31,12):DIM):scale_ink;
        int len=(mark || (!i && m!=MT_S))?(header?4:6):(i&1)?2:3;
        if(i>(m==MT_S?2:0) && !inv)aa_line(prev.x,prev.y,r.x,r.y,col);
        int y=r.y+dir*len*16,x=s_ray_x(r,y);
        aa_line(r.x,r.y,x,y,col);
        if(mark){
            aa_line(r.x+6,r.y,x+6,y,col);
            int size=m==MT_S && i>18?9:11;
            int w=text_width(mark,size),cx=(s_ray_x(r,r.y+dir*150)+8)/16;
            int left=cx-w/2;
            if(m==MT_SWR && i==5)left=34;
            if(m==MT_SWR && i==21)left+=4;
            /* Leave a visible gap before the three-digit percent mark. */
            if(m==MT_ALC && i==20)left-=inv?7:5;
            if(m==MT_PO && i==20)left-=2;
            if(left<8)left=8;
            int edge=m==MT_ALC?151:150;
            if(left+w>edge)left=edge-w;
            int base=(r.y+8)/16+(inv?len+12:-len-2);
            if(m!=MT_S && inv && base<59)base=59;
            bi_string(left,w,base,size,col,0,mark);
        }
        prev=r;
    }
    if(valid){
        int y0=inv?(header?40:28):68,stop=(needle.y+8)/16+dir*(header?3:5);
        int n=(stop-y0)*dir;
        for(int i=0;i<=n && n>0;i++){
            int y=y0+i*dir,x=s_ray_x(needle,y*16+8),w=(inv?27:20)-(inv?20:13)*i/n;
            for(int k=(x-w)/16;k<=(x+w-1)/16;k++){
                int l=k*16,r=l+16;
                aa_px(k,y,low?DIM:pen,(r<x+w?r:x+w)-(l>x-w?l:x-w));
            }
        }
    }
    aa_clip(0,0,LCD_W,LCD_H);
}
void bi_meter(int full)
{
    static uint32_t last;
    if (!rad_view_can) return;
    char s[32]; rad_meter_label(s,sizeof s);
    if (s[0]==127) s[0]='<';
    int m=rad_meter_shown(), q=rad_needle_q16(m);
    /* The last meter sample may still be valid in RAM after RX_STOP. */
    if (m==MT_S && !rad_on) { s[0]=s[1]='-'; s[2]=0; }
    if (q<0) q=0;
    if (q>MQ) q=MQ;
    int valid=m==MT_S && rad_on && rad_meter_hz && rad_meter_r==MIF_OK && !mif_held()
        && (rad_meter.raw || ms_now()-rad_t_start>=3000u);
    int low=valid && rad_s_floor(), raw=valid?rad_s_scale():0;
    int pos=valid?s_units16(bi_s_analog?(q*255+MQ/2)/MQ:raw):m==MT_S?0:(q*12+MQ/2)/MQ;
    /* Make room for the lower-bound prefix on three-digit dBm values. */
    if (valid && rad_dbm && text_width(s,11)>71) {
        for (char *c=s;*c;c++) if (*c==' ') {
            while ((*c=c[1])!=0) c++;
            break;
        }
    }
    const char *label=valid && (rad_dbm || low || (!bi_s_analog && raw>201))?s:0;
    if(m!=MT_S) {
        valid=face_valid(m);pos=(q*208+MQ/2)/MQ;
        face_value(m,s,sizeof s);label=s;
    }
    uint32_t h=hash(1,s)*257u+pos;
    if(m==MT_S && valid) h=h*701u+(unsigned)rad_s_dbm10(0);
    h=h*64u+m*4+bi_s_analog*2+valid;
    if (valid && bi_s_analog) h=h*4u+bi_s_dial;
    if (!full && last==h) return;
    last=h;
    if(ui_cur==SC_MAIN || ui_cur==SC_SCOPE || ui_cur==SC_DUAL) {
        home_face(m,m==MT_S?home_s_position(pos):pos,valid,low,q,s);
        if (!full) gfx_present(0,24,159,48);
        return;
    }
    gfx_rect(0,24,159,36,BG);
    gfx_rect(158,29,1,31,RULE);
    if (valid) {
        if (bi_s_analog && bi_s_dial) s_dial(pos,label,low);
        else if (bi_s_analog) s_pointer(pos,label,low);
        else s_segments(pos,label,low);
    } else {
        /* Invalid RX, off, HELD and the other meter choices are not S0. */
        int wide=text_width(s,13)>65;
        bi_string(8,wide?82:65,49,wide?11:13,m==MT_S?DIM:FG,0,s);
        for (int i=0;i<12;i++)
            gfx_rect(wide?92+5*i:79+6*i,38,wide?4:5,8,i<pos?ACC:BI_EMPTY);
    }
    if (!full) gfx_present(0,24,159,36);
}
