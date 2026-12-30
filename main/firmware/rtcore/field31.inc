/* J140 paired recovery. The boot sector is personalized at build time.
 * A bridge version string alone does not imply that it has a journal.
 * Every writable decision is made by journal.c in the two reserved sectors. */
#include "pair31.h"
#include "journal.h"
_Static_assert(sizeof(Root)==132,"J140 recovery ABI");
static int paired31,trial_pending31,progress34,progress38;
int field38_progress(void) { return progress38; }
int field34_progress(void) { return progress34; }
static Root trial31;
static sha256_t trial31_hash;
uint32_t trial31_phase, trial31_scanned;
extern int trial31_rx(void),rad_tx_en,rad_tx_st;
extern uint8_t tx_dbg_state;
int field31_ready(void) { return paired31 && !trial_pending31 && boot_services_ready() && app_home_shown && hmi_lcd_ok; }
int field31_pending(void) { return trial_pending31; }
static void trial31_start(int ok)
{
    if (!ok || bl_family!='J' || !boot_bank_base || !boot_cache) return;
    sha256_t h;
    uint8_t sum[32];
    sha256_init(&h);
    for (unsigned i=0;i<65536;i+=4096) {
        sha256_update(&h,(const void*)(0x18000000u+i),4096);
        wdt_feed();
    }
    sha256_final(&h,sum);
    progress34=!memcmp(sum,boot34,32);
    static const uint8_t boot_latency[32]={154,194,183,2,37,207,146,237,144,180,171,141,25,154,230,104,31,8,15,55,224,173,78,41,79,24,188,71,173,108,160,192};
    progress38=!memcmp(sum,boot38,32) || !memcmp(sum,boot_latency,32);
    if (!progress38 && !progress34 && memcmp(sum,pair_boot,32)) return;
    Root a;
    int n=boot31_read(&a);
    if (n<0) return;
    unsigned slot=(uintptr_t)boot_bank_base==0x18010000u?'A':'B';
    if (!n || (a.slot==slot && (a.stage==4 || a.stage==6))) { paired31=1; return; }
    if (a.stage!=3 || a.slot!=slot) return;
    trial_pending31=1;
    trial31_phase=9;
    if (boot_cache!=boot_bank_base || boot_cache[9]!=slot ||
        !a.epoch || !a.seq || !memcmp(a.token,(uint8_t[16]){0},16) ||
        crc32_upd(0,&a,128)!=a.crc || *(volatile uint32_t*)0x20004080u) return;
    trial31=a;
    sha256_init(&trial31_hash);
    trial31_phase=1;
}
static void trial31_revert(void)
{
    /* No Proof. Boot sees the pending attempt on the next reset. */
    safe_state();
    plat_reset();
}
static int trial31_ready(uint32_t ms)
{
    if (ms>=30000 || trial31_phase==9 || rad_tx_en || rad_tx_st || tx_dbg_state ||
        *(volatile uint32_t*)0x20004080u) { trial31_revert(); return 0; }
    if (trial31_phase==1) {
        uint8_t sum[32];
        /* A populated scope leaves fewer than 380 main-loop passes in
         * the trial window. Use 190 bounded slices, only during trial.
         * Keep the full bank digest, RX proof and hard timeout. */
        enum { SLICE = 32768, BANK_BYTES = 0x5f0000 };
        _Static_assert(BANK_BYTES % SLICE == 0, "whole trial hash slices");
        if (trial31_scanned > BANK_BYTES-SLICE) { trial31_phase=9; return 0; }
        sha256_update(&trial31_hash,boot_bank_base+trial31_scanned,SLICE);
        trial31_scanned+=SLICE;
        if (trial31_scanned!=BANK_BYTES) return 0;
        sha256_final(&trial31_hash,sum);
        if (memcmp(sum,trial31.next,32)) { trial31_phase=9; return 0; }
        trial31_phase=2;
    }
    if (!app_home_shown || !hmi_lcd_ok || !trial31_rx()) return 0;
    Root current;
    if (boot31_read(&current)!=1 || memcmp(&current,&trial31,sizeof current)) {
        trial31_phase=9; return 0;
    }
    return 1;
}
static void trial31_accept(int result)
{
    if (!trial_pending31) return;
    if (result || trial31_phase!=2 || *(volatile uint32_t*)0x20004080u!=0x4f4b3735u ||
        !boot31_prove(&trial31)) { trial31_revert(); return; }
    trial31_phase=3;
    trial_pending31=0;
    /* Boot will promote on the next boot. Do not grant a second install until then. */
}
