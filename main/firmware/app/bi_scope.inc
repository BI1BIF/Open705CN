static void scope_other(struct uiw *w,int full)
{
    char hz[24],mode[32];
    uint32_t f=rad_other.hz;
    ui_bind_text(B_MODE_SUB,0,mode,sizeof mode);
    if (!dirty(w,full,hash(f,mode)^rad_vfo)) return;
    snprintf_(hz,sizeof hz,"%u.%03u.%03u",f/1000000,f/1000%1000,f%1000);
    gfx_rect(w->x,w->y,w->w,w->h,BI_SCALE); gfx_rect(0,w->y,480,1,RULE);
    bi_string(9,62,w->y+29,13,DIM,0,rad_vfo?"VFO A":"VFO B");
    bi_string(86,165,w->y+32,19,FG,0,hz);
    bi_string(257,106,w->y+29,text_width(mode,13)>106?11:13,DIM,1,mode);
    gfx_rect(368,w->y+9,1,27,RULE);
    bi_string(374,98,w->y+29,13,DIM,2,BI("仅显示","No dual RX"));
}

/* Geometry and action rectangles are defined together in the four built-in
 * .LAY files. SD layouts and overlay buffers still use their own dispatch. */
static int bi_scope_widget(struct uiw *w,int full)
{
    int picker=(ui_cur==SC_BAND || ui_cur==SC_MODE || ui_cur==SC_FIL) &&
               (w->bind==B_MODE || w->bind==B_FILW);
    if (!picker && ui_cur!=SC_MAIN && ui_cur!=SC_SCOPE && ui_cur!=SC_ANALOG && ui_cur!=SC_DUAL) return 0;
    if (w->bind==B_FREQ_SUB) { scope_other(w,full); return 1; }
    if (w->type!=W_KEY) return 0;
    int analog=ui_cur==SC_ANALOG;
    if (w->bind==B_MODE || w->bind==B_FILW) {
        char t[24];
        ui_bind_text(w->bind,0,t,sizeof t);
        int wide=rad_mode==MIF_WFM;
        if (dirty(w,full,hash(wide,t))) {
            struct uiw key=*w;
            if (wide && w->bind==B_FILW) return 1;
            if (!wide && w->bind==B_MODE && !full) {
                /* An external mode change can split the WFM cap in-place. */
                int gap=analog?2:6;
                gfx_rect(w->x+w->w,w->y,gap,w->h,BG);
                gfx_present(w->x+w->w,w->y,gap,w->h);
            }
            if (wide) {
                key.w=analog?138:142;
                gfx_rect(w->x,w->y,key.w,w->h,BG);
            }
            int mark=picker?(ui_cur==SC_MODE && w->bind==B_MODE) ||
                (ui_cur==SC_FIL && w->bind==B_FILW):w->bind==B_MODE;
            bi_keycap(&key,t,picker?19:13,mark);
            if (wide && !full) gfx_present(key.x,key.y,key.w,key.h);
        }
        return 1;
    }
    if (w->bind==B_VFO) return 0;
    char t[32]={0};
    if (w->tap==A_SCREEN) snprintf_(t,sizeof t,"%s",BI("波段","BAND"));
    else if (w->bind==B_KNOB) snprintf_(t,sizeof t,"SQL %d%%",rad_percent(rad_sql));
    else {
        int state=ui_bind_text(w->bind,w->barg,t,sizeof t);
        if (w->bind==B_PAMPV) {
            int p=rfp_preamp();
            if (bi_zh) snprintf_(t,sizeof t,"%s",rfp_att()?p==2?"P2衰减":p?"P1衰减":"衰减":p==2?"前放 2":p?"前放 1":"前放关");
        } else if (w->bind==B_AGCV && bi_zh && state) snprintf_(t,sizeof t,"AGC关");
    }
    /* The view digit already encodes the mode. Seeding with it would
     * cancel the changed first character of 2D/3D during a partial draw. */
    if (dirty(w,full,hash(0,t))) bi_keycap(w,t,13,w->bind==B_VIEWV);
    return 1;
}
