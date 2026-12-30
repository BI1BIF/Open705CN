#include "api.h"
#include "worker.h"
static FIL rescue_file;
static unsigned confirm_bar;
static unsigned ropen(const char *name){
    if(interrupted()||f_open(&rescue_file,name,FA_READ)!=FR_OK)return 0;
    return f_size(&rescue_file);
}
static int rread(void *p,unsigned n){
    UINT got=0;
    return !interrupted() && f_read(&rescue_file,p,n,&got)==FR_OK && got==n && !interrupted();
}
static int rclose(void){return f_close(&rescue_file)==FR_OK && !interrupted();}
static void rprogress(unsigned n,unsigned total){
    extern void startup_span(unsigned);
    if(total && n<=total)startup_span(!confirm_bar?68+n*308/total:
           n<=total/4?220+448*n/total:332+44*(4*n-total)/(3*total));
    bg_poll();
}
static const Api31 api31={ropen,rread,rclose,rprogress};
volatile unsigned rescue_status;
static int dispatch31(unsigned slot){
    /* All application scratch, no resident service or stack here. */
    uint8_t *dst=(uint8_t *)0x20200000;
    memset(dst,0,0x40000);
    fs_timed_out=0;
    if(sd_init())return 0;
    (void)sd_card_poll();
    if(f_mount(&tf_fs,"",1)!=FR_OK ||
       ropen("/OPEN705/BIRESC.BIN")!=WORKER_BYTES || !rread(dst,WORKER_BYTES) ||
       !rclose() || !matches(dst,WORKER_BYTES,B31_XIP(0x3fd0)))return 0;
    unsigned ctl;
    __asm__ volatile("mrc p15,0,%0,c1,c0,0":"=r"(ctl));
    if(ctl&4)for(unsigned i=0;i<0x40000;i+=32)
        __asm__ volatile("mcr p15,0,%0,c7,c10,1"::"r"(dst+i):"memory");
    __asm__ volatile("dsb sy\nmcr p15,0,%0,c7,c5,0\ndsb sy\nisb"::"r"(0):"memory");
    return ((int(*)(const Api31 *,unsigned))WORKER_ENTRY)(&api31,slot);
}
int supervise31(void){
    Root r;
    int state=boot31_read(&r);
    if(!state)return 1;
    inhibit31=1;
    if(state<0 || physical()<0 || !identify(0) ||
       r.slot!=(reversed?'B':'A') || (REG32(0x3fefa010u)&0xff0000u)!=0xeb0000u)return 0;
    if(r.stage==4 || r.stage==6){
        extern volatile unsigned startup_menu;
        /* The POWER selector may go straight to the independently verified
         * Icom image. Keep inhibit31 set until Open or TF actually needs it.
         * Never stage an application across a menu or TF operation. */
        memcpy(expected_bank,r.stage==4?r.next:r.old,32);
        seal_pending=1;
        if(startup_menu && bl_started)return 1;
        if(!check_seal(1))return 0;
    }else{
        extern volatile unsigned startup_menu;
        if(startup_menu || !bl_started)return 0;
        /* The hint is for progress only. It never authorizes a promotion. */
        confirm_bar=r.stage==3 && !memcmp(&r,B31_XIP(B31_SECTOR(r.seq)+256),sizeof r);
        dual_phase=confirm_bar?9:8;
        int ok=paired(0);
        dual_phase=0;
        if(!ok)return 0;
        rescue_status=dispatch31(r.slot);
        tf_stop();
        if(rescue_status<3 || rescue_status>5)return 0;
    }
    extern volatile unsigned trial_target;
    snapshot38=(trial_target==2);
    inhibit31=0;
    return 1;
}
