/* Same rectangles for drawing and hit testing. */
#define TF_X 154
#define FACTORY_X 313
#define TOP_W 151
#define TOP_Y 8
#define TOP_H 42
extern volatile unsigned tf_count;
extern const char *tf_name(unsigned);
extern int tf_scan(void),tf_run(unsigned);
extern void tf_stop(void);
volatile unsigned tf_page,tf_state,first;
volatile unsigned restore_confirmed;
#define LIST_W 328
#define NAV_X 356
#define NAV_W 108
#define NAV_Y(next) (55+(next)*90)
#define NAV_H 52
#define RESTORE_ID 11
#define HOLD_MS 2000u
void menu_redraw(void);
static uint32_t begin_hold,last_hold;
static unsigned progress;
static int inside(int x,int y,int x0,int y0,int w,int h){
    return (unsigned)(x-x0)<(unsigned)w && (unsigned)(y-y0)<(unsigned)h;
}
static void ascii_line(const char *s,int x,int y){
    for(int i=0;s[i];i++){
        unsigned c=(unsigned)s[i]-32u;
        if(c>=64)return;
        for(int r=0;r<17;r++)for(int j=0;j<11;j++)
            if(ascii_rows[c][r]&(1u<<j))disp_fb[(y+r)*480+x+i*11+j]=FG;
    }
}
static void file_row(unsigned row){
    int y=55+row*50;
    int pressed=finger==(int)(row+6);
    uint16_t bg=pressed?0x0926:PANEL;
    disp_rrect(16,y,LIST_W,42,pressed?CYAN:0x29c9);
    disp_rrect(17,y+1,LIST_W-2,40,bg);
    ascii_line(tf_name(first+row),34,y+13);
    for(int k=0;k<=6;k++){
        disp_rect(322-k,y+20-k,2,2,CYAN);
        disp_rect(322-k,y+20+k,2,2,CYAN);
    }
}
static int available(int next){return next?first+3<tf_count:first!=0;}
static void nav(int next){
    int y=NAV_Y(next),hot=finger==9+next;
    uint16_t c=available(next)?CYAN:0x63ad,bg=hot?0x0926:PANEL;
    disp_rrect(NAV_X,y,NAV_W,NAV_H,hot?c:0x29c9);
    disp_rrect(NAV_X+1,y+1,NAV_W-2,NAV_H-2,bg);
    label(next?L_next:L_prev,422,y+26,c,bg);
    for(int k=0;k<=7;k++){
        disp_rect(380-k,y+26+(next?1:-1)*(4-k),1+2*k,1,c);
    }
}
static void counter(void){
    unsigned page=first/3+1,total=(tf_count+2)/3;
    char s[8];unsigned len=0;
    if(page>=10)s[len++]='1';
    s[len++]='0'+page%10;
    s[len++]=' ';s[len++]='/';s[len++]=' ';
    if(total>=10)s[len++]='1';
    s[len++]='0'+total%10;s[len]=0;
    ascii_line(s,410-(int)(len*11/2),118);
}
static void confirm_button(void){
    control(RESTORE_ID,246,214,218,42,restore_confirmed?L_done:
            finger==RESTORE_ID && progress==200?L_release:L_longpress,restore_confirmed?GRAY:GOLD);
    if(finger==RESTORE_ID && progress)disp_rect(255,249,progress,3,GOLD);
}
static void hold_tick(uint32_t now){
    if(now-last_hold>150u){finger=-1;suppress=1;n=0;progress=0;menu_redraw();return;}
    last_hold=now;
    unsigned elapsed=now-begin_hold;
    unsigned width=elapsed>=HOLD_MS?200:elapsed/10;
    /* The LCD scans this buffer directly. Never repaint a whole button per tick. */
    if(width>progress){
        disp_rect(255+progress,249,width-progress,3,GOLD);
        progress=width;
        if(width==200)menu_redraw();
    }
}
extern int space_confirm(int);
static int space_busy;
static int asking(void){return tf_page==1 && (tf_state==8||tf_state==9);}
/* Only a preview can offer a destructive action. Light taps and POWER
 * always return or cancel. The normal stock-derived application has no
 * path from its read-only verification screen to the writer. */
static void space_draw(void){
    int ask=tf_state==8||tf_state==9;
    const char *title=tf_state==7?"TF = FLASH   OK":tf_state==8?"TF -> IC705 J1.40":
                      tf_state==9?"TF -> OPEN705CN":"FLASH OK";
    ascii_line(title,240-strlen(title)*11/2,58);
    ascii_line("9.6875 MIB",185,92);
    if(ask){
        ascii_line(tf_state==8?"REPLACE OPEN705CN DATA":"REPLACE IC705 + FONTS",tf_state==8?119:125,131);
        ascii_line("KEEP POWER + TF",158,164);
        control(3,16,214,218,42,L_back,FG);
        confirm_button();
    }else control(3,16,214,448,42,L_back,FG);
}

static void maint_draw(void){
    if(space_busy){
        ascii_line("TF -> FLASH",180,86);
        ascii_line("KEEP POWER + TF",158,124);
        return;
    }
    if(tf_page==1 && tf_state>=7){space_draw();return;}
    if(tf_page==2){
        label(L_restore,240,30,FG,BG);
        label(L_remove,240,91,GOLD,BG);
        label(L_instead,240,128,FG,BG);
        label(L_off,240,164,GRAY,BG);
        control(3,16,214,218,42,L_back,FG);
        confirm_button();
        return;
    }else{
        label(L_fromtf,16+L_fromtf.w/2,28,CYAN,BG);
        label(L_once,464-L_once.w/2,28,GRAY,BG);
        if(tf_state==0){
            for(unsigned i=0;i<3 && i+first<tf_count;i++)file_row(i);
            nav(0);counter();nav(1);
        }else{
            label(tf_state==1?L_none:tf_state==2?L_empty:tf_state==3?L_readfail:
                tf_state==4?L_wrongfile:tf_state==6?L_selectIcom:L_load,240,123,tf_state==5?CYAN:GOLD,BG);
        }
    }
    if(tf_state!=5)control(3,16,214,448,42,L_back,FG);
}
static int action_hit(int x,int y,int hit){
    if(!tf_page){
        if(inside(x,y,TF_X,TOP_Y,TOP_W,TOP_H))return 5;
        if(inside(x,y,FACTORY_X,TOP_Y,TOP_W,TOP_H))return 2;
        return hit;
    }
    if(tf_page==2||asking()){
        if(inside(x,y,16,214,218,42))return 3;
        return !restore_confirmed && inside(x,y,246,214,218,42)?RESTORE_ID:-1;
    }
    if(inside(x,y,16,214,448,42))return 3;
    if(tf_page==1 && !tf_state){
        for(int i=0;i<2;i++)
            if(available(i) && inside(x,y,NAV_X,NAV_Y(i),NAV_W,NAV_H))return 9+i;
        for(unsigned i=0;i<3 && i+first<tf_count;i++)
            if(inside(x,y,16,55+i*50,LIST_W,42))return 6+i;
    }
    return -1;
}
static void action(int id){
    finger=-1;suppress=1;n=0;
    if(id==3){
        if(tf_page==1)tf_stop();
        tf_page=tf_state=first=restore_confirmed=0;
    }else if(id==RESTORE_ID){
        if(asking() && progress==200 && ms_now()-last_hold<=150u){
            int extra=tf_state==9;
            tf_state=5;space_busy=op_inhibit=1;menu_redraw();
            tf_state=space_confirm(extra);tf_stop();space_busy=0;
            op_inhibit=0;prior_key=ignore=1;
            if(tf_state==10){dual_error=0;identify(1);trial_page=1;}
        }
        /* The separate factory boot replacement screen is still a demo. */
        if(tf_page==2 && progress==200 && ms_now()-last_hold<=150u)restore_confirmed=1;
    }else if(id==2){tf_page=2;restore_confirmed=0;}
    else if(id==9)first-=3;
    else if(id==10)first+=3;
    else{
        tf_page=1;tf_state=5;op_inhibit=1;
        menu_redraw();
        tf_state=id==5?tf_scan():tf_run(first+id-6);
        if(tf_state)tf_stop();
        /* A failed internal seal belongs on the selector, not a card error. */
        if(tf_state==11){
            tf_page=tf_state=first=0;
            trial_page=0;
            trial_status=2;
        }
        op_inhibit=0;
        prior_key=ignore=1;
    }
    menu_redraw();
}

