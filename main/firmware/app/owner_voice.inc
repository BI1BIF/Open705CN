/* SPDX-License-Identifier: GPL-3.0-or-later */
struct voice_config dv_cfg={.group=9,.color=1,.slot=1,.dest="CQCQCQ"};
int dv_mode;
int owner_dv_selected(void) { return rad_mode==MIF_FM?dv_mode:VOFF; }
const char *owner_dv_name(void)
{
    static const char *const names[]={"FM","DMR","YSF","D-STAR","P25","NXDN"};
    return names[owner_dv_selected()];
}
int owner_dv_ready(void)
{
    if (!dv_mode) return 1;
    if (dv_mode>VNX || (dv_mode>VDS && !direct_valid(dv_mode,&ov_direct[dv_mode-VP25]))) return 0;
    return owner_dv_selected() && dv_mode==ov_status.mode && ov_status.hz==rad_hz &&
        (ov_status.state==OV_READY || ov_status.state==OV_TX) &&
        ((rad_hz>=144000000u && rad_hz<146000000u) || (rad_hz>=430000000u && rad_hz<440000000u));
}
const char *owner_dv_status(void)
{
    if (!dv_mode) return bi_zh?"已关闭":"Off";
    if (!owner_dv_selected()) return bi_zh?"等待 FM":"Need FM";
    if (ov_status.state==OV_FAULT) return bi_zh?"模块异常":"Module error";
    if (ov_status.state==OV_PATH) return bi_zh?"音频未就绪":"No audio path";
    if (ov_status.mode!=dv_mode || ov_status.hz!=rad_hz || ov_status.state==OV_LOAD)
        return bi_zh?"正在加载":"Loading";
    if (dv_mode>=VP25 && ov_status.state==OV_INVALID) {
        const struct voice_config *q=&ov_direct[dv_mode-VP25];
        if (!q->id) return bi_zh?"请设本机 ID":"Set own ID";
        if (!q->group) return bi_zh?"请设组号":"Set TG";
        return bi_zh?"仅接收":"RX only";
    }
    if (ov_status.state==OV_INVALID) return dv_mode==VDMR?(bi_zh?"请设本机 ID":"Set own ID"):
        (bi_zh?"请检查呼号":"Check call");
    if (ov_status.state==OV_TX) return bi_zh?"发射中":"On air";
    if (owner_dv_ready())
        return (rad_tx_en || owner_mic_ready())?(bi_zh?"手咪直通":"Mic simplex"):(bi_zh?"接收待机":"Listening");
    return bi_zh?"仅接收":"RX only";
}
void owner_dv_set(int mode)
{
    if (mode<VOFF || mode>VNX || rad_tx_st==2) return;
    if (dv_mode!=mode && rad_tx_en) rad_tx_enable(0);
    dv_mode=mode;
    if (mode) rad_mode_set(MIF_FM);
    rad_ui_mark();
}
static void dv_pack(char *o,int cap)
{
    snprintf_(o,cap,"rvoice=v1;%d,%u,%u,%u,%u,%u,%u,%s,%s",
              dv_mode,dv_cfg.id,dv_cfg.group,dv_cfg.color,dv_cfg.slot,dv_cfg.dgid,
              dv_cfg.filter,dv_cfg.call,dv_cfg.dest);
}
static int dv_parse(const char *p,int apply)
{
    static const uint32_t hi[]={VNX,0xfffffb,0xfffffb,15,2,99,1};
    uint32_t v[7];
    struct voice_config tmp={0};
    if (!rs_lit(&p,"v1;")) return 0;
    for (unsigned i=0;i<7;i++)
        if (!rs_num(&p,(i==2 || i==4)?1:0,hi[i],&v[i]) || !rs_lit(&p,",")) return 0;
    tmp.id=v[1]; tmp.group=v[2]; tmp.color=v[3]; tmp.slot=v[4]; tmp.dgid=v[5]; tmp.filter=v[6];
    for (int f=0;f<2;f++) {
        char *s=f?tmp.dest:tmp.call;
        int n=0;
        while (*p && *p!=',') {
            char c=*p++;
            if (n>=(f?8:10) || !((c>='0'&&c<='9') || (c>='A'&&c<='Z') || c=='/')) return 0;
            s[n++]=c;
        }
        if ((!f && !rs_lit(&p,",")) || (f && (!n || *p))) return 0;
    }
    if (apply) { dv_cfg=tmp; dv_mode=v[0]; }
    return 1;
}
