/* Included in the recovery image only. Never link this into the app. */
int nor31_write(unsigned slot,unsigned addr,const uint8_t *data,int page){
    unsigned base=slot=='A'?0x10000:0x600000;
    unsigned len=page?256:65536;
    if((slot!='A' && slot!='B') || addr<base || addr>=base+0x5f0000 ||
       (addr&65535) || (page && addr!=base) || !data || win_hi || bl_key || in_manual)return 0;
    /* Full-block matches have already compared all bytes on the device.
     * A changed block is read back by program() through the refreshed XIP. */
    if(!memcmp(B31_XIP(addr),data,len))return page?1:2;
    if(page && !all_ff(B31_XIP(addr),256))return 0;
    win_lo=addr;win_hi=addr+len;
    enter_manual();
    if(addr<BL_REGION_LEN)fl_bl_unlock();
    int ok=device31() && (page || !ll_erase(addr));
    for(unsigned i=0;ok && i<len;i+=256)
        if(!all_ff(data+i,256))ok=!ll_program(addr+i,data+i);
    fl_bl_lock();win_lo=win_hi=0;
    leave_manual();fl_xip_refresh(addr,len);
    return ok && (!page || !memcmp(B31_XIP(addr),data,len));
}
