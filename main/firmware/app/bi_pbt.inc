/* Native popup in POPUP.LAY's original rectangle. Dotted nominal passband
 * behind the filled live trapezoid. Coordinates are audio Hz (DSP word 20).
 * FM/DV read back their fixed presets. No gain response is fabricated. */
static void pbt45_plot(int x,int y,int b,int h)
{
    int a,z,lo,hi;
    char t[32];
    gfx_rect(x,y,b,h,RULE);
    gfx_rect(x+1,y+1,b-2,h-2,BG);
    if (!rad_fil_edges(rad_mode,rad_fil,&a,&z) || !rad_pass_edges(&lo,&hi)) {
        bi_string(x,b,y+h/2+5,13,DIM,1,"WFM   /   FIXED");
        return;
    }
    const int fixed=rad_mode==MIF_FM || rad_mode==MIF_DV;
    int mid=(a+z)/2, shift=rad_shift;
    int span=(z-a)*3/4;
    if(span<600) span=600;
    while(mid-span>lo || mid+span<hi) span+=500;
    int c=x+b/2, scale=(b-44)/2;
    int n0=c+(a-mid)*scale/span, n1=c+(z-mid)*scale/span;
    int l=c+(lo-mid)*scale/span, r=c+(hi-mid)*scale/span;
    if(r<=l) r=l+1;
    snprintf_(t,sizeof t,"FIL%d",rad_fil);
    bi_string(x+10,49,y+18,13,DIM,0,t);
    snprintf_(t,sizeof t,"BW  %d Hz",hi-lo);
    bi_string(x+62,122,y+18,13,rad_pop_kind==5||rad_mode==MIF_AM?ACC:FG,0,t);
    if(fixed || rad_mode==MIF_AM) snprintf_(t,sizeof t,"%s",rad_mname[rad_mode]);
    else snprintf_(t,sizeof t,"SFT  %s%d Hz",shift>0?"+":"",shift);
    bi_string(x+181,b-191,y+18,13,rad_pop_kind==4&&rad_mode!=MIF_AM&&!fixed?ACC:FG,2,t);
    int bottom=y+h-21, top=y+31;
    gfx_rect(x+12,bottom,b-24,1,RULE);
    for(int j=-4;j<=4;j++) gfx_rect(c+j*scale/4,bottom+1,1,j%2?2:4,DIM);
    for(int j=0;j<bottom-top;j++){
        int pad=j*9/(bottom-top);
        gfx_rect(l-pad,top+j,r-l+1+2*pad,1,aa_mix(ACC,BG,10-7*j/(bottom-top)));
    }
    for(int i=l-8;i<=r+8;i++){
        int d=i<l?l-i:i>r?i-r:0;
        int yt=top+(bottom-top)*d/9;
        gfx_rect(i,yt,1,d?4:2,ACC);
    }
    for(int i=n0;i<=n1;i+=4) gfx_rect(i,top-5,2,1,DIM);
    for(int i=0;i<=1;i++) {
        int edge=i?n1:n0;
        for(int j=top-5;j<bottom;j+=4) gfx_rect(edge,j,1,2,DIM);
    }
    gfx_rect(c,top-7,1,bottom-top+7,FG);
    int centre=(l+r)/2;
    if (centre!=c) gfx_rect(centre,top+2,1,bottom-top-2,ACC);
    snprintf_(t,sizeof t,"%d",lo);
    bi_string(x+12,80,y+h-5,11,FG,0,t);
    snprintf_(t,sizeof t,"%d",hi);
    bi_string(x+b-92,80,y+h-5,11,FG,2,t);
    bi_string(x+95,b-190,y+h-5,11,DIM,1,"Hz");
}
