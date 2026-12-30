/* SPDX-License-Identifier: GPL-3.0-or-later
 * Included by iqw.c for the USB-only J140 owner bench. No synthesizer control.
 * Nonblocking: iqw_poll executes one bounded slice on every pass. */
#ifndef ATVIF_HOST
#include "owner_voice.h"
#include "ota.h"
#include "ext.h"
extern int tx_enabled(void), txa_is_open(void);
extern int atvif_safe(uint32_t,int);
extern int atvif_ready(void), atvif_offset(int hz);
#endif

/* target RF minus the fixed physical dial minus a 12 kHz analysis beat */
static const struct { const char *name; int offset; } probes[] = {
    {"reference", 488000}, {"image", -3012000}, {"ntsc", 567545},
    {"pal", 1421619}, {"m", 1488000}, {"bg", 2488000},
    {"i", 2987600}, {"dk", 3488000}
};
enum { IF_IDLE, IF_CAPTURE, IF_RESET };
static struct {
    unsigned state, discard, count, clip, seq;
    char point[11];
    uint32_t start, mean, carrier, hz;
    int64_t sum_i, sum_q;
    uint64_t energy;
    const char *result;
} measure;

int atvif_claimed(void) { return measure.state != IF_IDLE; }
static int permitted(void)
{
    return usbcdc_dtr(0) && owner_debug_active() && !owner_usb_phase() &&
           !tx_enabled() && !tx_rx_busy() && !txa_is_open() && !txa_rxlink_on() &&
           !ota_busy() && !vplay_arena_busy() && !iq_is_open() && !ov_claim &&
           owner_usb_home() && owner_usb_mode()==0 && atvif_ready();
}
static void clear_probe(void)
{
    /* Never put a word on a TX-owned path. An RX restart reinitializes
     * 0x12, the FPGA and its routing. Keep the lease through a transient error. */
    if (!rx_running()) {
        measure.result = "receiver-off";
        measure.state = IF_IDLE;
        return;
    }
    if (tx_rx_busy() || off_pending || !atvif_offset(0)) return;
    measure.state = IF_IDLE;
}
static void finish_probe(const char *why)
{
    measure.state = IF_RESET;
    measure.result = why;
    if (W.state != ST_CLOSED) shut("ATV IF finished");
    else if (rx_running() && (tx_rx_busy() || rx_wide_word(0xAB000000u)!=O705_OK))
        off_pending = 1;  /* partial start or auto-close */
    clear_probe();
}

/* 192 kS/s, IQ16 on two lines. One turn per sixteen samples.
 * Q14 reference, 4096-point coherent integration. The normalized outputs
 * are unsigned mean-square complex ADC codes at the wide-IQ port. */
static void take_sample(uint32_t word)
{
    static const int16_t cos16[] = {
        16384,15137,11585,6270,0,-6270,-11585,-15137,
        -16384,-15137,-11585,-6270,0,6270,11585,15137
    };
    if (measure.discard) { measure.discard--; return; }
    int32_t i=(int16_t)word, q=(int16_t)(word>>16);
    unsigned k=measure.count++ & 15u;
    int32_t c=cos16[k], s=cos16[(k+12u)&15u];
    measure.sum_i += i*c + q*s;
    measure.sum_q += q*c - i*s;
    measure.energy += (uint32_t)(i*i)+(uint32_t)(q*q);
    if (i==-32768 || i==32767 || q==-32768 || q==32767) measure.clip++;
}
static void atvif_poll(void)
{
    static uint32_t block[64*4];
    if (!atvif_claimed()) return;
    if (measure.state==IF_RESET) { clear_probe(); return; }
    if (!permitted() || measure.hz!=rx_tuned_hz()) { finish_probe("interrupted"); return; }
    if ((uint32_t)(ms_now()-measure.start)>=850u) { finish_probe("timeout"); return; }
    if (W.state==ST_SYNC) return;
    if (W.state!=ST_RUN || W.mode!=2 || W.gain!=2 || W.pat || W.chk_on) {
        finish_probe("stream"); return;
    }
    unsigned left=(measure.discard+4096u-measure.count)/4u;
    unsigned frames=iqw_read(block,left<64u ? left : 64u);
    if (W.state!=ST_RUN || W.overruns || W.resyncs || W.lost) {
        finish_probe("gap"); return;
    }
    for (unsigned j=0;j<frames*4u;j++) take_sample(block[j]);
    if (measure.count==4096u) {
        /* Divide the sums before squaring, retaining eight fractional bits. */
        int64_t i=measure.sum_i/262144, q=measure.sum_q/262144;
        measure.mean=(uint32_t)(measure.energy>>12);
        measure.carrier=(uint32_t)((i*i+q*q)>>16);
        finish_probe(measure.clip ? "clipped" : "ok");
    }
}
/* A single absolute decimal RF test frequency. No raw register interface. */
static int atvif_pick(const char *point, uint32_t dial, int *delta)
{
    if (*point=='p' && point[1]>='0' && point[1]<='9') {
        uint32_t rf=0;
        for (unsigned i=1;i<=9;++i) {
            if (point[i]<'0' || point[i]>'9') return 0;
            rf=rf*10u+(unsigned)(point[i]-'0');
        }
        if (point[10]) return 0;
        *delta=(int)rf-(int)dial-12000;
        return atvif_safe(dial,*delta);
    }
    if (dial!=438000000u && dial!=178250000u) return 0;
    for (unsigned j=0;j<sizeof probes/sizeof probes[0];j++) {
        if (!strcmp(point,probes[j].name)) {
            *delta=probes[j].offset;
            return atvif_safe(dial,*delta);
        }
    }
    return 0;
}
void atvif_console(int source, const char *args, char *out, int cap)
{
    if (source!=0 || !usbcdc_dtr(0) || !owner_debug_active()) {
        snprintf_(out,cap,"IF705 denied"); return;
    }
    if (!strcmp(args,"cal")) {
        extern void rfp_uhf_report(char *,int);
        extern int rx_bench_fresh(void);
        if (owner_usb_phase() || tx_enabled() || tx_rx_busy() || ota_busy() ||
            !rx_running() || !rx_bench_fresh() || atvif_claimed()) {
            snprintf_(out,cap,"CAL705 unavailable"); return;
        }
        rfp_uhf_report(out,cap); return;
    }
    if (!strncmp(args,"trim ",5)) {
        extern void rfp_uhf_command(const char *,char *,int);
        rfp_uhf_command(args+5,out,cap); return;
    }
    if (!strcmp(args,"stop")) {
        if (measure.state==IF_CAPTURE) finish_probe("cancelled");
    } else if (strcmp(args,"status")) {
        uint32_t dial=rx_tuned_hz();
        int delta=0;
        if (!atvif_pick(args,dial,&delta)) { snprintf_(out,cap,"IF705 invalid"); return; }
        if (atvif_claimed() || W.state!=ST_CLOSED || off_pending || rx_wide_iq || !permitted()) {
            snprintf_(out,cap,"IF705 busy"); return;
        }
        unsigned seq=measure.seq+1u;
        memset(&measure,0,sizeof measure);
        measure.seq=seq; measure.state=IF_CAPTURE; memcpy(measure.point,args,strlen(args)+1);
        measure.hz=dial; measure.start=ms_now(); measure.discard=512; measure.result="waiting";
        if (dial!=rx_tuned_hz()) { measure.result="retune"; measure.state=IF_IDLE; }
        else if (!atvif_offset(delta)) finish_probe("offset");
        else if (atvif_begin()!=O705_OK) finish_probe("start");
    }
    snprintf_(out,cap,"IF705 seq=%u state=%u hz=%u point=%s result=%s n=%u p=%u tone=%u clip=%u rem=%u",
              measure.seq,measure.state,measure.hz,measure.point[0]?measure.point:"-",
              measure.result?measure.result:"idle",measure.count,measure.mean,measure.carrier,measure.clip,
              measure.count==4096u ? (unsigned)(measure.energy & 4095u) : 0u);
}

int iqw_uhf_ok(void)
{
    return usbcdc_dtr(0) && owner_debug_active() && !owner_usb_phase() &&
           !txa_is_open() && !txa_rxlink_on() && !ota_busy() && !vplay_arena_busy() &&
           !iq_is_open() && !ov_claim && owner_usb_home() && !owner_usb_mode() &&
           W.state==ST_CLOSED && !off_pending && !rx_wide_iq && !atvif_claimed();
}
