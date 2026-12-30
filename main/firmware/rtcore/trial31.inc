/* Offline service handoff. No ABI extension in the shared RAM window.
 * The independent recovery supervisor retains the authenticated record.
 * Neither FAT nor a console operation can populate this mailbox. */
struct trial31_record {
    uint32_t seq,stage,epoch,slot;
    uint8_t reqhash[32],old[32],next[32],token[16];
    uint32_t crc;
};
_Static_assert(sizeof(struct trial31_record)==132,"recovery record");
volatile struct trial31_record trial31_in, trial31_ack;
static struct trial31_record trial31;
static sha256_t trial31_hash;
uint32_t trial31_phase, trial31_scanned;
extern int trial31_rx(void), rad_tx_en, rad_tx_st;
extern uint8_t tx_dbg_state;
static void trial31_start(int ok)
{
    trial31=trial31_in;
    if (!trial31.seq) return;
    trial31_phase=9;
    if (!ok || boot_cache!=boot_bank_base || bl_family!='J' || trial31.stage!=3 ||
        !trial31.epoch || trial31.slot!=boot_cache[9] ||
        memcmp(boot_cache+36,"v1.11.53",9) ||
        !memcmp(trial31.token,(uint8_t[16]){0},16) ||
        crc32_upd(0,&trial31,128)!=trial31.crc || *(volatile uint32_t*)0x20004080u) return;
    sha256_init(&trial31_hash);trial31_phase=1;
}
static int trial31_ready(uint32_t ms)
{
    if (trial31_phase!=1 && trial31_phase!=2) return 0;
    if (ms>=30000 || rad_tx_en || rad_tx_st || tx_dbg_state ||
        *(volatile uint32_t*)0x20004080u ||
        memcmp((const void*)&trial31_in,&trial31,sizeof trial31)) {
        trial31_phase=9;return 0;
    }
    if (trial31_phase==1) {
        uint8_t hash[32];
        sha256_update(&trial31_hash,boot_bank_base+trial31_scanned,16384);
        trial31_scanned+=16384;
        if (trial31_scanned!=0x5f0000) return 0;
        sha256_final(&trial31_hash,hash);
        if (memcmp(hash,trial31.next,32)) {trial31_phase=9;return 0;}
        trial31_phase=2;
    }
    return app_home_shown && hmi_lcd_ok && trial31_rx();
}
