/* IC-705 local emulator trial only. No installer, no radio operation. */
#include "svc.h"
#include "../../probes/panel/touch.c"
#include "font.inc"
int menu_active;
void (*oprintf_hook)(const char *line);
extern uint16_t *paint;
#define disp_fb paint
extern void compose_screen(void),present_screen(void);
extern int boot_bank(int),identify(int),current_slot(void);
extern volatile unsigned dual_error,dual_valid[2];

#include "fixture.h"
volatile unsigned trial_target, trial_status, trial_page, trial_bp, trial_draws;
static int touch_on, suppress, n, finger=-1, prior_key=1, ignore=1;
static uint32_t down;
#define BG 0x0882
#define FG 0xf7bf
#define GRAY 0xa59a
#define GOLD 0xfda5
#define CYAN 0x4e9f
#define PANEL 0x1105
#define ON 0x2124
#define X(i) (16+(i)*230)
#define Y 60
#define W 218
#define H 151
static uint16_t mix(uint16_t a,uint16_t b,int k){
    int r=(((a>>11)*(15-k)+(b>>11)*k)+7)/15;
    int g=((((a>>5)&63)*(15-k)+((b>>5)&63)*k)+7)/15;
    int v=(((a&31)*(15-k)+(b&31)*k)+7)/15;
    return r*2048+g*32+v;
}
/* Open705 selector cards */
/* Raster masks are column-major. Existing 4-level text needs only 2 bits.
 * The richer text and graphics retain all 16 available opacity steps. */
static void label(struct label l,int mid,int cy,uint16_t color,uint16_t bg){
    int x0=mid-l.w/2,y0=cy-l.h/2;
    if(x0<0||y0<0||x0+l.w>480||y0+l.h>272)return;
    uint16_t pal[16];
    unsigned mask=(1u<<l.bits)-1;
    for(unsigned i=0;i<=mask;i++)pal[i]=mix(bg,color,l.bits==2?5*i:i);
    unsigned bit=0;
    for(int x=x0;x<x0+l.w;x++){
        for(int y=y0;y<y0+l.h;y++,bit+=l.bits){
            unsigned k=(l.r[bit>>3]>>(bit&7))&mask;
            if(k)disp_fb[480*y+x]=pal[k];
        }
        bit=(bit+7)&~7u;
    }
}

void menu_touch_off(void){if(touch_on){touch_close();touch_on=0;}}

extern const char *lite_tag;
static unsigned glyph(char ch){return ch=='v'?11:ch=='.'?10:(unsigned)(ch-'0');}
static void version(const char *text,int mid,int cy,uint16_t color,uint16_t bg){
    int width=0;
    for(const char *p=text;*p;p++)width+=digits[glyph(*p)].advance;
    int x=mid-width/2;
    for(;*text;text++){
        const struct digit *d=digits+glyph(*text);
        for(int j=0;j<d->h;j++)for(int i=0;i<d->w;i++){
            int k=d->p[j*d->w+i];
            if(k)disp_fb[(cy+7+d->dy+j)*480+x+d->dx+i]=mix(bg,color,k);
        }
        x+=d->advance;
    }
}
/* Same X/Y/W/H as the hit test. Mirror the coverage of one 12 px quadrant. */
static void card_frame(int x,uint16_t c,uint16_t bg){
    disp_rect(x,Y,W,H,c);
    disp_rect(x+3,Y+3,W-6,H-6,bg);
    for(int j=0;j<12;j++)for(int k=0;k<12;k++){
        int dy=23-2*j,dx=23-2*k;
        int alpha=(px_corner[k*6+j/2]>>(4*(j&1)))&15;
        uint16_t pixel=mix(dx*dx+dy*dy>441?BG:bg,c,alpha);
        int l=x+k,r=x+W-1-k,top=480*(Y+j),bottom=480*(Y+H-1-j);
        disp_fb[top+l]=disp_fb[top+r]=disp_fb[bottom+l]=disp_fb[bottom+r]=pixel;
    }
}
#define OPEN_ACCENT 0x077e
/* Direct boot and the selector must use the same housing, screen and prompt.
 * Blend against the actual surface so rounded edges have no dark halo. */
static void open_radio(int mid,int center,uint16_t color,uint16_t bg){
    label(L_radio,mid,center,color,bg);
    label(L_prompt,mid-4,center-2,color,bg);
}
extern int space_mode(void);
static void ascii_line(const char *,int,int);
static void tile(int i){
    int x=X(i),mid=x+W/2,hot=(trial_page==(unsigned)i),disabled=!dual_valid[i];
    uint16_t c=disabled?0x738e:i?OPEN_ACCENT:0xfdc0;
    uint16_t bg=hot&&!disabled?(i?0x0082:0x0860):0;
    if(finger==i)bg=mix(bg,c,2);
    card_frame(x,c,bg);
    /* 16 clear rows inside the top/bottom stroke on idle cards.
     * Open705CN includes a descender, so line up its capitals with IC705. */
    const int radio=Y+49, title=Y+97, revision=Y+125;
    if(i)open_radio(mid,radio,c,bg);
    else{
        label(L_radio,mid,radio,c,bg);
        label(L_icom,mid-4,radio+2,disabled?GRAY:0xffff,bg);
        label(L_dot,mid-24,radio-10,disabled?GRAY:0xf0a5,bg);
    }
    if(hot&&!disabled)label(L_checked,x+W-24,Y+H-27,c,bg);
    label(i?L_open705cn:L_ic705,mid,title+(i?3:0),disabled?GRAY:0xffff,bg);
    if(!i && space_mode())ascii_line("TF J140.O7",mid-55,revision-8);
    else if(disabled)label(L_bad2,mid,revision,0xff0c,bg);
    else if(i)version(lite_tag?lite_tag:"v1.10.0",mid,revision,0xce59,bg);
    else label(LAB_E?L_factory_E:L_factory_J,mid,revision,0xce59,bg);
}

static void control(int id,int x,int y,int w,int h,struct label l,uint16_t fg) {
    uint16_t bg=finger==id?mix(PANEL,fg,3):PANEL;
    disp_rrect(x,y,w,h,finger==id?fg:0x422a);
    disp_rrect(x+1,y+1,w-2,h-2,bg);
    label(l,x+w/2,y+h/2,fg,bg);
}

#include "menu.inc"
extern volatile unsigned dual_phase;
static unsigned drawn,bar_y,lead;
static void advance_bar(unsigned x){
    if(x<=drawn || x>448)return;
    disp_rect(16+drawn,bar_y,x-drawn,6,trial_page?CYAN:GOLD);
    drawn=x;
}
/* Reserve the remaining span for boot_bank. No painting on the rescue menu. */
void startup_span(unsigned x){
    if(trial_target==2 && (bar_y==178 || (bar_y==225 && trial_status==1 && dual_phase==7)) && x<=376 && x>drawn){
        lead=x;
        advance_bar(x);
    }
}
static void begin_bar(unsigned y){
    bar_y=y;lead=0;
    disp_rect(16,y,448,6,0x29c9);
    disp_rect(16,y,4,6,trial_page?CYAN:GOLD);
    drawn=4;
}
void progress_bytes(unsigned done,unsigned total){
    /* 1 slot, 2 shared data, 3 decompression, 4 unpacked program, 6 committed. */
    static const uint16_t stock[]={4,197,320,368,440,440,448};
    static const uint16_t app[]={4,128,246,288,444,444,448};
    const uint16_t *end=trial_page?app:stock;
    unsigned phase=dual_phase;
    if(phase==9){
        if(total==0x5f0000u)startup_span(4+132*done/total);
        if(total==0x3c0000u)startup_span(136+84*done/total);
        return;
    }
    if(phase==7 || phase==8){
        if(total==0x5f0000u)startup_span(4+(phase==7?238:39)*done/total);
        if(phase==8 && total==0x3c0000u)startup_span(43+25*done/total);
        return;
    }
    if(trial_status!=1 || !phase || phase>6 || !total || done>total)return;
    unsigned start=end[phase-1],x=start+(end[phase]-start)*done/total;
    advance_bar(lead+(448-lead)*x/448);
}
static void compose_menu(void){
    if(!disp_is_on())return;
    disp_rect(0,0,480,272,BG);
    if(tf_page){maint_draw();trial_draws++;return;}
    label(L_split,27,29,0xfdc0,BG);
    label(L_title,45+L_title.w/2,19,FG,BG);
    label(L_entryBeta,45+L_title.w/2,41,GRAY,BG);
    control(5,TF_X,TOP_Y,TOP_W,TOP_H,L_fromtf,CYAN);
    control(2,FACTORY_X,TOP_Y,TOP_W,TOP_H,L_restore,GRAY);
    tile(0);tile(1);
    if(trial_status==1){
        begin_bar(225);
    }else disp_rect(16,227,448,1,0x21a6);
    label(trial_status==1?L_hold:dual_error==10?L_readOnly:dual_error==9?L_faultTag:dual_error==8?L_repair:dual_error==7?L_denied:dual_error?L_fail2:L_tip,240,249,trial_status==1||dual_error?GOLD:GRAY,BG);
    if((finger==0||finger==1) && progress==198){
        disp_rect(X(finger)+10,Y+H-9,198,3,finger?CYAN:GOLD);
        disp_rect(0,236,480,30,BG);
        label(L_release,240,249,FG,BG);
    }
    trial_draws++;
}
void menu_redraw(void){
    compose_screen();
    compose_menu();
    present_screen();
}
static void choose(int i){
    if(i>=2){action(i);return;}
    if(!dual_valid[i]||dual_error>=9)return;
    trial_page=i;trial_target=i+1;trial_status=1;menu_redraw();
    op_inhibit=1;dual_error=boot_bank(i);op_inhibit=0;
    if(dual_error!=7)dual_valid[i]=0;
    if(dual_valid[!i])trial_page=!i;
    trial_status=2;suppress=1;prior_key=ignore=1;menu_redraw();
}
#include "startup.inc"
void menu_enter(const char *why){
    (void)why;menu_active=1;identify(0);identify(1);int slot=current_slot();
    /* Never re-enable a slot that just failed its full integrity check. */
    if(dual_error && dual_error<7)dual_valid[1]=0;
    trial_page=slot==1;
    if(slot==-2)dual_error=8;
    if(slot==-1)dual_error=9;
    if((REG32(0x3fefa010u)&0xff0000u)!=0xeb0000u)dual_error=10;
     if(!dual_valid[trial_page])trial_page=!trial_page;
    if(disp_is_on()){touch_open();touch_on=1;suppress=1;}
    menu_redraw();
}
void menu_poll(void){
    static uint32_t last;
    uint32_t now=ms_now();
    if(!menu_active||op_inhibit||now-last<10)return;
    last=now;
    int key=pwrk_pressed();
    if(ignore){
        if(!key){
            ignore=0;prior_key=0;
        }
        return;
    }
    if(key&&!prior_key){down=now;prior_key=1;if(finger!=-1){finger=-1;menu_redraw();}suppress=1;}
    if(key)return;
    if(prior_key){
        prior_key=0;unsigned delta=now-down;
        if(tf_page){choose(3);return;}
        if(delta>=1500)choose(trial_page);
        else if(delta>=30&&delta<800){if(dual_valid[!trial_page])trial_page=!trial_page;trial_status=0;menu_redraw();}
        return;
    }
    if(!touch_on)return;
    if(!touch_pen()){
        suppress=0;n=0;
        if(finger>=0){
            int f=finger;
            finger=-1;
            if(f<2 && (progress<198 || now-last_hold>150u)){
                trial_page=f;trial_status=0;menu_redraw();
            }else choose(f);
        }
        return;
    }
    if(suppress)return;
    uint16_t rx,ry;int x,y;
    if(touch_read(&rx,&ry))return; /* pen rose mid-conversion: process the release at the next sample */
    touch_to_screen(rx,ry,&x,&y);
    int hit= y>=Y&&y<Y+H ? (x>=X(0)&&x<X(0)+W?0:x>=X(1)&&x<X(1)+W?1:-1) : -1;
    hit=action_hit(x,y,hit);
    if(hit<0||(hit<2&&(!dual_valid[hit]||dual_error>=9))||(finger>=0&&hit!=finger)){
        suppress=1;n=0;if(finger>=0){finger=-1;menu_redraw();}return;
    }
    if(finger==RESTORE_ID){hold_tick(now);return;}
    if(finger==0||finger==1){
        if(now-last_hold>150u){
            finger=-1;suppress=1;n=0;menu_redraw();return;
        }
        last_hold=now;
        unsigned t=now-begin_hold;
        unsigned width=t>=1500u?198u:t*198u/1500u;
        if(width>progress){
            disp_rect(X(finger)+10+progress,Y+H-9,width-progress,3,finger?CYAN:GOLD);
            progress=width;
            if(width==198)menu_redraw();
        }
        return;
    }
    if(n<3&&++n==3){
        finger=hit;
        if(hit==RESTORE_ID||hit<2){begin_hold=last_hold=now;progress=0;}
        menu_redraw();
    }
}
int menu_cmd(int argc,char **argv){(void)argc;(void)argv;return -1;}

