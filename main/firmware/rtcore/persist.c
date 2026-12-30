/* GPL-3.0-or-later. Link separately with section GC. Uses the normal
 * main/bootloader/core/flash.c SPI primitives. No boot service dependency. */
#include "journal.h"
#include "svc.h"
static uint32_t ticks31(void){
    uint32_t x;
    __asm__ volatile("mrc p15, 0, %0, c9, c13, 0":"=r"(x));
    return x;
}
static uint32_t ms31(void){
    static uint32_t last,partial,ms;
    uint32_t now=ticks31(),delta=now-last;
    last=now;
    ms+=delta/(CPU_HZ/1000u);
    partial+=delta%(CPU_HZ/1000u);
    if(partial>=CPU_HZ/1000u){partial-=CPU_HZ/1000u;ms++;}
    return ms;
}
#define ms_now ms31
#define ccnt_read ticks31
#if defined(B31_RECOVERY_ONLY)
#define key_tick() ((void)0)
#else
/* The application watchdog period is shorter than the worst sector erase.
 * Service its existing counter only within the bounded SPI wait. */
#define key_tick() ((void)(REG16(WDT_WTCNT)=0x5a00u))
#endif
#include "flash.c"
static int device31(void){
    uint8_t id[3],s=0,b=0,c=0;
    if(rd_bytes(0x9f,id,3)||rd_bytes(0x05,&s,1))return 0;
    unsigned v=((unsigned)id[0]<<16)|((unsigned)id[1]<<8)|id[2];
    if(v==0x9d6018u)return s==0x40u;
    return v==0xef4018u && !(s&0x9f) && !rd_bytes(0x35,&b,1) &&
          (b&0xc3)==2 && !rd_bytes(0x15,&c,1) && !(c&4) && c!=255;
}
int boot31_persist(const Root *root,int proof){
    uint8_t page[256],blank[256];
    if(!root || (unsigned)proof>1 || in_manual || win_hi || bl_key)return 0;
    uint32_t base=B31_SECTOR(root->seq),pos=base+proof*256;
    if(proof && (!all_ff(B31_XIP(pos),256) || memcmp(B31_XIP(base),root,132)))return 0;
    memset(blank,255,256);memcpy(page,blank,256);memcpy(page,root,132);
    uint32_t flags;
    __asm__ volatile("mrs %0,cpsr\ncpsid if\ndsb sy\nisb":"=r"(flags)::"memory");
    win_lo=base;win_hi=base+4096;
    int ok=0;
    enter_manual();
    if(!device31() || guard(pos,256))goto done;
    if(!proof){
        if(guard(base,4096) || wren())goto done;
        REG32(SB_SMCMR)=0x20u<<16; REG32(SB_SMADR)=base;
        REG32(SB_SMENR)=0x4700; REG32(SB_SMCR)=1;
        if(wait_tend()||wait_wip(3000))goto done;
        /* Never overwrite a preexisting proof after a failed erase. */
        if(ll_verify(base+256,blank,256))goto done;
    }
    if(ll_verify(pos,blank,256) || !device31() || ll_program(pos,page))goto done;
    ok=1;
done:
    win_lo=win_hi=0;
    leave_manual();fl_xip_refresh(base,4096);
    __asm__ volatile("dsb sy\nisb\nmsr cpsr_c,%0"::"r"(flags):"memory","cc");
    return ok && !memcmp(B31_XIP(pos),page,256) &&
        all_ff(B31_XIP(pos+256),base+4096-pos-256);
}
