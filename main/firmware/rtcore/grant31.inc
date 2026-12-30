/* Include in bi_ota.c after the request ABI is defined. */
#include "pair31.h"
#include "journal.h"
extern int field31_ready(void),field34_progress(void),field38_progress(void);
static Root grant31;
static const char *prepare31(const struct flow_req *r)
{
    if (!rx_stock_for_ptt(rx_tuned_hz())) return "busy";
    if (!field31_ready() || !same_card() || job.region!='J') return "boot";
    Root old;
    int n=boot31_read(&old);
    if (n<0 || (n && ((old.stage!=4 && old.stage!=6) || old.slot!=(uint32_t)job.slot ||
             old.seq>=0xfffffff0u || old.epoch==0xffffffffu))) return "boot";
    memset(&grant31,0,sizeof grant31);
    grant31.stage=1; grant31.seq=n?old.seq+1:1; grant31.epoch=n?old.epoch+1:1;
    grant31.slot=job.slot;
    memcpy(grant31.old,r->bank,32);
    sha256_init(&job.hash);
    sha256_update(&job.hash,(const uint8_t*)r,sizeof *r);
    sha256_final(&job.hash,grant31.reqhash);
    /* Attempt identity, not a secret. Epoch never wraps. */
    uint32_t clocks[2]={ms_now(),ccnt_read()};
    uint8_t sum[32];
    sha256_init(&job.hash);
    sha256_update(&job.hash,(const uint8_t*)&grant31,112);
    sha256_update(&job.hash,(const uint8_t*)clocks,sizeof clocks);
    sha256_final(&job.hash,sum);
    memcpy(grant31.token,sum,16);
    grant31.crc=crc32_upd(0,&grant31,128);
    return !zeros(grant31.token,16)?0:"boot";
}
static uint32_t rescue_off;
static const char *check_rescue31(void)
{
    const unsigned bytes=field38_progress()?WORKER38_BYTES:field34_progress()?WORKER34_BYTES:PAIR_BYTES;
    if (!job.opened) {
        if (f_open(&job.file,"/OPEN705/BIRESC.BIN",FA_READ)!=FR_OK) return "rescue";
        job.opened=1;
        if (f_size(&job.file)!=bytes) return "rescue";
        rescue_off=0;
        sha256_init(&job.hash);
    }
    UINT got;
    uint32_t take=bytes-rescue_off;
    if (take>4096) take=4096;
    if (f_read(&job.file,fbuf,take,&got)!=FR_OK || got!=take) return "rescue";
    sha256_update(&job.hash,fbuf,take);
    rescue_off+=take;
    if (rescue_off!=bytes) return 0;
    uint8_t sum[32];
    sha256_final(&job.hash,sum);
    job.opened=0;
    if (!same_card() || f_close(&job.file)!=FR_OK || memcmp(sum,field38_progress()?worker38:field34_progress()?worker34:pair_rescue,32)) return "rescue";
    job.phase=HANDOFF;
    job.status="reboot";
    job.start=ms_now();
    return 0;
}
static void grant_reset31(void)
{
    int detail=0;
    state_flush();
    if (handoff_gate() || !field31_ready()) { finish("busy"); return; }
    if (rx_running() && rx_command(O705_MSG_RX_STOP,0,0,&detail)!=O705_OK) {
        finish("busy");return;
    }
    if (!same_card() || tx_rx_busy()) { finish("busy");return; }
    safe_state();
    if (!boot31_grant(&grant31)) log_printf("ota: unable to persist install request");
    /* Readback errors can still mean a write was committed. Only Boot
     * arbitrates this outcome, never continue using the old session. */
    plat_reset();
}
