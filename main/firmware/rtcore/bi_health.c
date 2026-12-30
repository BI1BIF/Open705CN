/* GPL-3.0-or-later. Offline OTA trial only. Neither test mailbox is an ABI,
 * storage location, radio command, or release source. Both live in zeroed
 * application BSS. An ordinary boot has no trial and cannot acknowledge. */
#include "bi_health.h"
#if BI_FLOW_LAB
#include "rt.h"
#include "ifdsp.h"
#include "tx.h"

#define SLOT_SIZE 0x5f0000u
#define STEP      8192u
#define LIMIT_MS  30000u
_Static_assert(SLOT_SIZE % STEP == 0, "whole pages");

enum { OFF, HASH, WAIT, DONE, BAD_TRIAL, BAD_SLOT, TIMEOUT, REJECTED, BAD_RX, LOST_LOCK };
enum { MODULES=1, SUB=2, TUNED=4, FPGA=8, LOCK=16, RX=32, UI=64, NO_TX=128, DIRECT=256 };
/* The external trial controller writes once before boot_block_read. The
 * generation and challenge are matched again by that controller on return.
 * CRC detects a torn delivery, not authenticity. */
struct trial {
    uint32_t magic, generation;
    uint8_t challenge[16], digest[32];
    uint32_t crc;
};
volatile struct trial bi_trial;
static struct trial request;
static sha256_t hash;
/* Observation of a new tuning command on the simulated board, never a write
 * into RX state. The application checks the frequency plan and physical
 * lock pin independently. No receiver data are supplied by this mailbox. */
volatile struct { uint32_t seq, hz, word, lo, serial, tick, path; } bi_observation;
uint32_t bi_ticket, bi_phase, bi_scanned, bi_flags, bi_ack_ms, bi_sample_ms, bi_ack_loop_ms;
static uint32_t freq, tune_ms, samples, last, last_tick, fp_word, local_osc;
extern int rad_tx_en, rad_tx_st;
extern uint8_t tx_dbg_state;

void bi_health_start(void)
{
    static const uint8_t zero[16];
    request = bi_trial;
    if (!request.magic) return;
    bi_phase = BAD_TRIAL;
#if !BI_FLOW_NEW
    return; /* The recovery build cannot acknowledge a candidate. */
#endif
    if (request.magic != 0x3154374fu || !request.generation ||
        !memcmp(request.challenge, zero, 16) ||
        crc32_upd(0, &request, 56) != request.crc) return;
    bi_phase = BAD_SLOT;
    if (boot_path != BOOT_DUAL || bl_family != 'J' || boot_cache != (const uint8_t *)0x18010000u ||
        boot_cache[9] != 'A' || *(volatile const uint32_t *)0x20004080u) return;
    sha256_init(&hash);
    bi_phase = HASH;
}

void bi_health_begin_tune(void)
{
    if (bi_phase != HASH && bi_phase != WAIT) return;
    ++bi_ticket;
    bi_flags &= MODULES;
    samples = freq = bi_sample_ms = 0;
    tune_ms = ms_now();
}

/* Board observation bits: direct ADC path + oscillator disabled (1|2),
 * mixer path + oscillator enabled (4|8). Loss of lock alone never proves
 * direct sampling. Require a matching route, word and LO from this tune. */
static int route(uint32_t hz)
{
    return hz < IFD_F_LOCK ? bi_observation.path == 3u && !bi_observation.lo &&
           bi_observation.word == hz : bi_observation.path == 12u && bi_observation.lo;
}

int bi_health_feedback(uint32_t hz, uint32_t word, uint32_t lo)
{
    if (bi_phase != HASH && bi_phase != WAIT) return 0;
    bi_flags |= SUB;
    if (!bi_ticket || bi_observation.seq != bi_ticket || bi_observation.hz != hz ||
        ms_now() - tune_ms >= 300u || bi_observation.word != word ||
        !bi_observation.serial || tick_ms - bi_observation.tick >= 100u) return 0;
    bi_flags |= FPGA;
    if (bi_observation.lo != lo || !route(hz)) return 0;
    freq = hz; fp_word = word; local_osc = lo;
    last = bi_observation.serial; last_tick = bi_observation.tick;
    bi_flags |= TUNED;
    return 1;
}

static int observed(void)
{
    return freq && route(freq) && bi_observation.seq == bi_ticket && bi_observation.hz == freq &&
           bi_observation.word == fp_word && bi_observation.lo == local_osc &&
           tick_ms - bi_observation.tick < 200u;
}

void bi_health_sample(void)
{
    if (bi_phase != HASH && bi_phase != WAIT) return;
    /* Renew only on a newer board observation associated with this exact
     * tune and a distinct meter poll. Never reuse the initial write echo. */
    if (!observed() || (!!ifd_pll_locked() != (freq >= IFD_F_LOCK)) ||
        (int32_t)(bi_observation.serial - last) <= 0 ||
        (int32_t)(bi_observation.tick - last_tick) <= 0) { samples = 0; return; }
    last = bi_observation.serial;
    last_tick = bi_observation.tick;
    if (tick_ms - bi_sample_ms >= 300u) samples = 0;
    ++samples;
    bi_sample_ms = tick_ms;
}

int bi_health_poll(uint32_t loop_ms, int ui_ok)
{
    if (bi_phase != HASH && bi_phase != WAIT) return 0;
    if (loop_ms >= LIMIT_MS) { bi_phase = TIMEOUT; return 0; }
    if (rad_tx_en || rad_tx_st || tx_dbg_state) { bi_phase = BAD_RX; return 0; }
    if (freq && (!route(freq) || (!!ifd_pll_locked() != (freq >= IFD_F_LOCK)))) { bi_phase = LOST_LOCK; return 0; }
    if (bi_phase == HASH) {
        uint8_t digest[32];
        sha256_update(&hash, boot_cache + bi_scanned, STEP);
        bi_scanned += STEP;
        if (bi_scanned != SLOT_SIZE) return 0;
        sha256_final(&hash, digest);
        if (memcmp(digest, request.digest, 32)) { bi_phase = BAD_SLOT; return 0; }
        bi_phase = WAIT;
        bi_flags |= MODULES;
    }
    /* Exclusive evidence: an observed direct path or a locked mixer. */
    bi_flags &= MODULES | SUB | TUNED | FPGA;
    bi_flags |= NO_TX;
    if (ui_ok) bi_flags |= UI;
    if (freq == rx_tuned_hz() && observed())
        bi_flags |= freq < IFD_F_LOCK ? DIRECT : LOCK;
    if (!observed()) bi_flags &= ~FPGA;
    if (samples >= 2 && rx_stock_ready() && tick_ms - bi_sample_ms < 300u) bi_flags |= RX;
    if (bi_flags != (MODULES | SUB | TUNED | FPGA | RX | UI | NO_TX |
                     (freq < IFD_F_LOCK ? DIRECT : LOCK))) return 0;
    if (memcmp((const void *)&bi_trial, &request, sizeof request) ||
        *(volatile const uint32_t *)0x20004080u) { bi_phase = REJECTED; return 0; }
    return 1;
}

void bi_health_result(int result, uint32_t loop_ms)
{
    bi_phase = REJECTED;
    if (!result && *(volatile const uint32_t *)0x20004080u == 0x4f4b3735u) {
        bi_phase = DONE;
        bi_ack_ms = tick_ms;
        bi_ack_loop_ms = loop_ms;
    }
}
#endif
