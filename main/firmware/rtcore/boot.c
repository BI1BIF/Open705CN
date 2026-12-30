/* open705 product firmware - the bootloader's service block and confirm() (docs/BOOTLOADER.md "Confirmation
 * contract", bootloader 0.2; PRODUCT_FW_PLAN 4.1 step 7).
 *
 * At entry r1 = 0x20004000 = service block: "O705BLSV", u32 version (1), u32 attempt (0xFFFFFFFF = not counted),
 * u32 streak, u32 confirm (address of `int confirm(void)`, ARM), u32 bl_version, char text[32], CRC-32 of the 60 bytes
 * before it. The block is READ once at start (copied out); nothing in 0x20000000-0x20004FFF is ever written.
 *
 * Dual-system Boot 0.1.0 ABI 1 supplies a volatile acknowledgement only.
 * Opening the I/O gate never implies a healthy radio or an accepted OTA. */
#include "rt.h"
#include "bi_health.h"
#include "tx.h"

uint32_t boot_r1;
int bl_confirm_result = -100;
uint32_t bl_version, bl_attempt, bl_streak;
char bl_text[33];
static uint32_t confirm_fn;                 /* 0 = no valid block: nothing to call */
static uint8_t services, called;
static int dual_callback(void)
{
    /* Fixed RAM-only Boot 0.1.0 bridge routine. Do not dispatch to legacy
     * confirm() code that programs an attempt bit inside our application. */
    static const uint32_t ram_only[] = {
        0xe59f3018u, 0xe59f2018u, 0xe5931080u, 0xe1510002u,
        0x13a00000u, 0x15832080u, 0x03a00001u, 0xe12fff1eu,
        0x20004000u, 0x4f4b3735u
    };
    return !memcmp((const void *)0x20004100u, ram_only, sizeof ram_only);
}
enum boot_path boot_path;
const uint8_t *boot_cache;
#if BI_OWNER
const uint8_t *boot_bank_base;
#endif
extern uint8_t __image_end[];
extern int app_home_shown;

/* The loader checks the three hashes before transfer. Match its family and the
 * resident's geometry here. This is a read-only hint, never a write permit:
 * ABI 1 does not identify a temporary TF start or authenticate a package. */
static int identify_cache(void)
{
    const uint8_t *a = (const uint8_t *)0x18010000u, *b = (const uint8_t *)0x18600000u;
    int ia = !memcmp(a, "O7CACHE1", 8), ib = !memcmp(b, "O7CACHE1", 8);
    unsigned offset=0;
#if BI_OWNER
    /* A stock DAT chooses the inactive slot at install time. "*" is valid
     * only in the J140 first-install wrapper. OTA always binds A or B. */
    int wa = !memcmp(a+256, "O7CACHE1J*", 10), wb = !memcmp(b+256, "O7CACHE1J*", 10);
    if (ia+ib+wa+wb != 1) return 0;
    if (wa || wb) { ia=wa; ib=wb; offset=256; }
#endif
    const uint8_t *h = (ia ? a : b)+offset;
    const uint32_t *v = (const uint32_t *)(h + 12);
    if (ia == ib || !bl_family || h[8] != bl_family || h[9] != (offset ? '*' : ia ? 'A' : 'B') ||
        h[10] != 1 || h[11] != 1 || v[0] != FW_LOAD || v[1] != FW_LOAD ||
        v[2] != (uint32_t)__image_end - FW_LOAD || !v[3] || v[3] > 0x1c0000u - 256 - offset ||
        v[4] > 0x430000u || !v[5] || v[5] > 64 || v[4] < 24 + 20 * v[5] ||
        h[36] != 'v' || h[47] || strncmp((const char *)h + 52, FW_VERSION, 16) ||
        ((const uint32_t *)h)[63] != crc32_upd(0, h, 252)) return 0;
#if BI_OWNER
    if (offset && (memcmp(h+36,"v1.11.53",9) || memcmp(h+164,(uint8_t[88]){0},88))) return 0;
    boot_bank_base = h-offset;
#endif
    boot_cache = h;
    if (!mod_cache_init()) { boot_cache = 0; return 0; }
    return 1;
}

/* Read-only J140 D-PRS resources. identify_cache validated the running
 * application's slot geometry and family; never trust a packet, card or
 * resource header as an address. A borrowed/absent stock slot has no art. */
const uint32_t *api_dprs_image(unsigned id)
{
#if BI_OWNER
    if (id>=64 || boot_path!=BOOT_DUAL || bl_family!='J' || !boot_cache) return 0;
    const uint8_t *a=(const uint8_t *)0x18010000u, *b=(const uint8_t *)0x18600000u;
    const uint8_t *self=boot_bank_base;
    if ((self!=a && self!=b) || (boot_cache!=self && boot_cache!=self+256) ||
        boot_cache[8]!='J' || boot_cache[164]) return 0;
    const uint32_t *stock=(const uint32_t *)(self==a?b:a);
    /* J140 resident compressed/uncompressed lengths, plus the start of
     * its compressed stream. No image stride or length comes from NOR. */
    if (stock[0]!=2071676u || stock[1]!=3558076u ||
        stock[2]!=0x9ff018cfu || stock[3]!=0xfcffeee5u) return 0;
    unsigned off=0x51ae60u+4096u*id, header=id?44:32;
    if (off<header || off>0x5f0000u-1024-55*55) return 0;
    const uint32_t *p=stock+off/4, *h=p-header/4;
    if (h[0]!=1 || h[1]!=header || h[2] || h[3]!=0x00370037u || h[4]!=6) return 0;
    return p;
#else
    (void)id;
    return 0;
#endif
}

int boot_app_target(char *region, char *slot, uint32_t *boot_version, char version[16])
{
    if (boot_path != BOOT_DUAL || !boot_cache || !region || !slot || !boot_version || !version) return 0;
    *region = bl_family;
    *slot = (uintptr_t)boot_bank_base == 0x18010000u ? 'A' : 'B';
    *boot_version = bl_version;
    memcpy(version, boot_cache + 36, 16);
    return 1;
}

struct svblock { char magic[8]; uint32_t version, attempt, streak, confirm, bl_version; char text[32]; uint32_t crc; };

#if BI_FIELD31
#include "field31.inc"
#elif BI_LAN_REPLAY
#include "trial31.inc"
#endif
int boot_block_read(void)
{
    const struct svblock *b = (const struct svblock *)boot_r1;
    static const char mg[8] = { 'O', '7', '0', '5', 'B', 'L', 'S', 'V' };
    if (boot_r1 != 0x20004000u) { log_printf("boot: no service block (r1 = %08x): started by the monitor, nothing to confirm", boot_r1); return 0; }
    for (int i = 0; i < 8; i++) if (b->magic[i] != mg[i]) { log_printf("boot: no service block magic at %08x", boot_r1); return 0; }
    if (b->version != 1 || crc32_upd(0, b, 60) != b->crc || b->confirm < 0x20004000u || b->confirm > 0x20004FFCu || (b->confirm & 3)) {
        log_printf("boot: service block invalid (version %u, crc %s, confirm %08x)", b->version, crc32_upd(0, b, 60) == b->crc ? "ok" : "BAD", b->confirm);
        return 0;
    }
    for (int i = 0; i < 32; i++) bl_text[i] = (b->text[i] >= 0x20 && b->text[i] < 0x7F) ? b->text[i] : 0;
    bl_text[32] = 0;
    bl_version = b->bl_version; bl_attempt = b->attempt; bl_streak = b->streak; confirm_fn = b->confirm;
    log_printf("boot: bootloader %s (%x), start %u, %u unconfirmed before", bl_text, bl_version, bl_attempt, bl_streak);
    bl_family_read();
    /* Shared hardware stays protected on absent, damaged or unfamiliar handoffs.
     * Only the upstream emulation harness uses the old two-second path. */
#if !BI_OWNER
    if (confirm_fn == 0x20004100u && bl_version == 0x200u &&
        *(const volatile uint32_t *)0x20005068u != 0x100u &&
        !memcmp(b->text, "open705 boot 0.2", sizeof("open705 boot 0.2"))) {
        boot_path = BOOT_LEGACY_RIG;
        return 1;
    }
#endif
    if (confirm_fn == 0x20004100u && bl_version == 0x100u &&
        !memcmp(b->text, "Boot 0.1.0", sizeof("Boot 0.1.0")) &&
        bl_attempt == 0xffffffffu && !bl_streak &&
        *(const volatile uint32_t *)0x20005068u == bl_version && bl_family && dual_callback()) {
        boot_path = BOOT_DUAL;
        int ok = identify_cache();
#if BI_FIELD31 || BI_LAN_REPLAY
        trial31_start(ok);
#endif
#if BI_FLOW_LAB
        bi_health_start();
#endif
        log_printf("boot: dual %c, module slot %c (read-only)", bl_family, ok ? ((uintptr_t)boot_bank_base == 0x18010000u ? 'A' : 'B') : '-');
        return 1;
    }
    confirm_fn = 0;
    return 0;
}

/* 2026-12-22 (owner: the Japan band plan is the default on radios installed from the JA packages): the FAMILY of the bootloader that started
 * this image. The product firmware is one binary for EU and JA; what differs on a J radio is the bootloader: the JA packages carry the
 * J-keyed build (tools/blrekey.py), whose ICOM ID block (body +0x40, main/bootloader/core/start.S icom_id) holds the J family's model key,
 * and the bootloader, the installer, blupdate and Restore ICOM all refuse anything keyed for the other family (docs/REGIONS.md 4). The
 * bootloader runs from its RAM image at 0x20005000 (main/bootloader/core/link.ld) and hands over from there (r1 = the service block), so
 * its ID block is still in RAM at the hand-over: read ONCE here, at the start, before anything (the module arena 0x20010000.. is above it)
 * may reuse that RAM; nothing is written. Recognised only when the service block was valid, the descriptor "O705BL" is at +0x60 and the
 * version text starts "SX4075 V"; then the model key at +0x40 is compared with the two family keys (RE data = format bytes, the same
 * constants as tools/icom_format.py ID_HDR / ID_HDR_J; no ICOM code). Anything else (no block, another loader, a foreign key, the emulator
 * without a bootloader image): 0 = unknown, and the default band plan stays IARU R1. */
char bl_family;                             /* 'E', 'J' or 0 = unknown */
#define BL_IMG 0x20005000u
void bl_family_read(void)
{
    static const char kE[16] = { 'J','E','B','A','8','8','I','P','1','B','Q','A','Y','3','A','V' };
    static const char kJ[16] = { 'Q','7','0','R','B','T','X','T','F','U','Z','0','L','T','F','2' };
    static const char tag[8] = { 'S','X','4','0','7','5',' ','V' }, mg[6] = { 'O','7','0','5','B','L' };
    const volatile char *b = (const volatile char *)BL_IMG;
    int e = 1, j = 1, t = 1;
    bl_family = 0;
    for (int i = 0; i < 6; i++) if (b[0x60 + i] != mg[i]) t = 0;
    for (int i = 0; i < 8; i++) if (b[0x50 + i] != tag[i]) t = 0;
    for (int i = 0; i < 16; i++) { if (b[0x40 + i] != kE[i]) e = 0; if (b[0x40 + i] != kJ[i]) j = 0; }
    if (t && e) bl_family = 'E'; else if (t && j) bl_family = 'J';
    log_printf("boot: bootloader family %s (ICOM ID block at %08x)", bl_family == 'J' ? "J (Japan)" : bl_family == 'E' ? "E (export)" : "unknown", BL_IMG + 0x40u);
}

int boot_confirmed(void) { return bl_confirm_result == 0 || bl_confirm_result == 1; }
int boot_services_ready(void) { return services; }

static uint8_t active_start;
void boot_active_start(void) { active_start=1; }
void boot_confirm_poll(uint32_t loop_ms)
{
    int r;
    if (called) return;
    unsigned gate=CONFIRM_AFTER_MS;
#if BI_FIELD31
    /* The lighter bridge can release services after settings restore.
     * Charge-only, unpaired and trial entries keep their original gate. */
    if (boot_path==BOOT_DUAL && active_start && paired31 && progress38 &&
        !trial_pending31 && !trial31_phase && hmi_lcd_ok) gate=900;
#endif
    if (loop_ms < gate) return;
    if (!services) {
        services = 1; /* Also permits sensing & charger supervision on a dark wake. */
        if (boot_path == BOOT_DUAL) {
            bl_confirm_result = -101; /* EV_BOOT requests RX, not a successful confirm */
            log_printf("boot: services at %u ms, checking module, panel, sub-CPU and RX health",loop_ms);
        }
    }
    /* Confirmation stays separate from service startup. */
    if (loop_ms < CONFIRM_AFTER_MS) return;
#if BI_FLOW_LAB
    if (boot_path == BOOT_DUAL && !bi_health_poll(loop_ms, app_home_shown && hmi_lcd_ok)) return;
#endif
#if BI_FIELD31 || BI_LAN_REPLAY
#if BI_FIELD31
    /* Only for a paired normal start. Stock sub-CPU has no tune echo.
     * Use the same independent three-sample evidence as trial, not a
     * synthesized tune_ok. Normal start can only acknowledge in RAM. */
    if (boot_path==BOOT_DUAL && active_start && progress38 && paired31 &&
        !trial_pending31 && !trial31_phase) {
        if (!boot_cache || !app_home_shown || !hmi_lcd_ok || !dual_callback() ||
            rad_tx_st || tx_dbg_state || tx_rx_busy() || !trial31_rx()) return;
    } else
#endif
    if (boot_path==BOOT_DUAL && trial31_phase) {
        if (!trial31_ready(loop_ms) || !dual_callback()) return;
    } else
#endif
    if (boot_path == BOOT_DUAL && (!boot_cache || !app_home_shown || !hmi_lcd_ok || !rx_stock_ready() || !dual_callback())) return;
    called = 1;
    if (!confirm_fn) { log_printf("boot: main loop %u ms, no service block: nothing to confirm", loop_ms); return; }
    r = ((int (*)(void))confirm_fn)();
    bl_confirm_result = r;
#if BI_FIELD31
    trial31_accept(r);
#elif BI_LAN_REPLAY
    if (trial31_phase==2 && !r && *(volatile uint32_t*)0x20004080u==0x4f4b3735u) {
        trial31_ack=trial31;
        trial31_phase=3;
    }
#endif
#if BI_FLOW_LAB
    if (boot_path == BOOT_DUAL) bi_health_result(r, loop_ms);
#endif
    if (boot_path == BOOT_DUAL) rtcore_boot_event();
    log_printf("boot: main loop %u ms: confirm() = %d %s", loop_ms, r,
               r == 0 ? "confirmed" : r == 1 ? "was already confirmed" : r == -1 ? "no service block" : r == -2 ? "this start is not counted" :
               r == -3 ? "flash not ready / write protected" : r == -4 ? "the bit did not verify" : "unknown code");
}
