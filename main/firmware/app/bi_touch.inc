/* Press feedback is composited only into the LCD back buffer. It never
 * dirties the retained canvas, the waterfall, or the menu selection. */
struct tap_box {int16_t x,y,w,h;};
static struct tap_box caps45[64],down45;
static int cap_screen45=-1,ncap45,down_screen45=-1;
static int inside45(struct tap_box a,int x,int y){
    return x>=a.x && x<a.x+a.w && y>=a.y && y<a.y+a.h;
}
void tap45_register(int x,int y,int w,int h,int live){
    if(gfx_fb!=canvas)return;
    if(cap_screen45!=ui_cur){ncap45=0;cap_screen45=ui_cur;}
    for(int i=0;i<ncap45;i++)if(caps45[i].x==x && caps45[i].y==y){
        caps45[i]=(struct tap_box){x,y,live?w:0,h};return;
    }
    if(ncap45<64)caps45[ncap45++]=(struct tap_box){x,y,live?w:0,h};
}
static void compose45(uint16_t *p,int x,int y,int w,int h){
    if(down_screen45!=ui_cur || !down45.w)return;
    int x0=down45.x,y0=down45.y,x1=x0+down45.w,y1=y0+down45.h;
    for(int j=y>y0?y:y0;j<y+h && j<y1;j++){
        int v=j-y0<y1-1-j?j-y0:y1-1-j;
        for(int i=x>x0?x:x0;i<x+w && i<x1;i++){
            int u=i-x0<x1-1-i?i-x0:x1-1-i;
            uint16_t *q=p+j*LCD_W+i;
            /* Neutral inset: lower the face, never paint a selection on press.
             * Keep text contrast and work from the freshly composed pixel so
             * partial redraws during a long hold cannot darken twice. */
            unsigned c=*q;
            unsigned l=((c>>11)+((c>>5)&63)+(c&31)+2)>>2;
            if(u+v<3) l=1;
            else if(j==y1-1) l=7;
            else if(!u || !v) l=2;
            else if(j==y0+1 || u==1) l=1;
            else if(j==y0+2 || u==2) l=2;
            else if(l<10) l=2u;
            else if(l<20) l-=2;
            *q=(uint16_t)((l<<11)|(l<<6)|(l&16?32:0)|l);
        }
    }
}
void tap45_end(void){
    struct tap_box old=down45; down45.w=0;
    if(old.w && down_screen45==ui_cur)gfx_present(old.x,old.y,old.w,old.h);
}
int tap45_inside(int x,int y){return down45.w && down_screen45==ui_cur && inside45(down45,x,y);}
int tap45_active(void){return down45.w!=0;}
int tap45_begin(int x,int y,const struct uiw *w){
    tap45_end();
    struct tap_box r={0};
    if(cap_screen45==ui_cur)for(int i=ncap45-1;i>=0;i--){
        if(!inside45(caps45[i],x,y))continue;
        r=caps45[i];break;
    }
    if(!r.w && w && (w->type==W_KEY || w->type==W_FREQ || w->type==W_TILE || w->type==W_LIST ||
       (w->type==W_LABEL && (w->tap || w->hold)))){
        r=(struct tap_box){w->x,w->y,w->w,w->h};
        if(w->type==W_LIST && w->rows>0){
            r.h=w->h/w->rows;
            if(!r.h || (y-w->y)/r.h>=w->rows)return 0;
            int row=(y-w->y)/r.h;
            int item=rad_menu_page*w->rows+row;
            if(ui_cur==SC_MENU && bi_group_at(item)<0)return 0;
            if(ui_cur==SC_GROUP && item>=rad_menu_count())return 0;
            r.y+=row*r.h;
        }
    }
    if(r.w<=0 || r.h<=0)return 0;
    down45=r;down_screen45=ui_cur;
    gfx_present(r.x,r.y,r.w,r.h);
    touch_beep47();
    return 1;
}
