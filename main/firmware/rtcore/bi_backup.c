/* GPL-3.0-or-later. ABI 1 Open705 backup. No NOR commands, no boot request.
 * Back up one exact physical bank, including unused bytes. The Boot-selected
 * address is the only XIP input. Neither the download nor TF chooses it. */
#include "rt.h"
#include "bi_ota.h"
#include "bi_backup.h"

extern uint32_t sd_swaps;
int sd_free_kb(uint32_t *kb);

#define BASE_A  0x18010000u
#define BASE_B  0x18600000u
#define SIZE    (BI_BACKUP_TOTAL / 2u)
#define TAIL    0x1c0000u
#define BLOCK   4096u
_Static_assert(BASE_A + SIZE == BASE_B && BASE_B + SIZE == 0x18bf0000u, "bank ends");
_Static_assert(SIZE % BLOCK == 0 && TAIL % BLOCK == 0, "integral transfer blocks");

enum stage { IDLE, CREATE, INSPECT, REHASH, REWIND, COPY, FIRST_SYNC, FLUSH,
             CLOSE_OUT, REOPEN, COMPARE, CLOSE_IN, LOOKUP, HEADER, CLOSE_PRIOR,
             PARK, ROTATE, PUBLISH, RECYCLE };
enum name { TEMP_FILE, BACKUP, PREVIOUS, PARKED };
static struct {
    FIL *file;
    uint8_t *scratch;
    const uint8_t *source;
    uint32_t swaps, done, scan, packed, tail, wrapped;
    uint8_t stream_sha[32], tail_sha[32];
#if defined(BI_FLOW_LAB) || defined(BI_LAN_REPLAY) || defined(BI_FIELD31)
    uint8_t published_sha[32]; /* independent of history segment hashes */
#endif
    struct bi_cache header;
    sha256_t sha;
    char path[4][17]; /* /OPEN705/BJA.PRT */
    uint8_t phase, opened, prior, retired;
} bk;

/* A removal can happen inside FatFs, before the next sd_poll. Observe
 * SD_INFO1 CD + latched removal/insertion, but leave them for sd_poll to
 * acknowledge. Do not retry close/unlink into an empty or changed slot. */
int bi_card_present(void)
{
    return sd_mounted && (REG16(0xe804e01cu) & 0x38u) == 0x20u;
}
static int mounted(void) { return sd_swaps == bk.swaps && bi_card_present(); }

/* Never walk a large FAT chain in a cancel or failure path. Keep the
 * uncommitted PRT for the next verified attempt. If a rotation was cut,
 * BAK or OLD remains available. A stranded PRE is never overwritten. */
void bi_backup_cancel(void)
{
    if (bk.phase != IDLE && bk.opened && mounted()) (void)f_close(bk.file);
    bk.phase = IDLE;
}

static int valid(const struct bi_cache *h, char region, char slot)
{
    return !memcmp(h->magic, "O7CACHE1", 8) && h->region == region && h->slot == slot
        && h->abi == 1 && h->encoding == 1 && h->load == FW_LOAD && h->entry == FW_LOAD
        && h->raw >= 64 && h->raw <= 0x800000 && !(h->raw & 3)
        && h->packed && h->packed <= TAIL - sizeof *h
        && h->items && h->items <= 12 && h->tail >= 24 + 100*h->items
        && h->tail <= SIZE - TAIL && h->crc == crc32_upd(0, h, 252);
}

const char *bi_backup_begin(char region, char slot, FIL *file, uint8_t *scratch, unsigned cap)
{
    char r, s, version[16];
    uint32_t boot;
    if (bk.phase != IDLE) return "busy";
    if (!bi_card_present()) return "noTF";
    if (!file || !scratch || cap < BLOCK || ((uintptr_t)scratch & 3u)) return "file";
    /* boot_app_target succeeds only when boot.c found exactly one cache and
     * validated its layout and module set. Never probe the opposite bank. */
    if ((slot != 'A' && slot != 'B') || (region != 'J' && region != 'E') ||
        (uintptr_t)boot_bank_base != (slot == 'A' ? BASE_A : BASE_B) ||
        !boot_app_target(&r, &s, &boot, version) || boot != 0x100u ||
        r != region || s != slot) return "boot";
    memset(&bk, 0, sizeof bk);
    bk.source = boot_bank_base;
    bk.swaps = sd_swaps;
    memcpy(&bk.header, boot_cache, sizeof bk.header);
#if BI_OWNER
    if (bk.source != boot_cache) {
        if (r!='J' || boot_cache!=bk.source+256 || bk.header.packed>TAIL-512) return "boot";
        s='*'; /* paths below continue to use actual region, slot */
    }
#endif
    if (!valid(&bk.header, r, s) || memcmp(bk.header.tag, version, 16) ||
        strncmp(bk.header.build, FW_VERSION, 16)) return "boot";
    bk.file = file;
    bk.scratch = scratch;
    for (int i = 0; i < 4; ++i)
        snprintf_(bk.path[i], sizeof bk.path[i], "/OPEN705/B%c%c.%s", region, slot,
                  i == TEMP_FILE ? "PRT" : i == BACKUP ? "BAK" : i == PREVIOUS ? "OLD" : "PRE");
    bk.phase = CREATE;
    return 0;
}

/* Only hash the two stored segments. The RAM digest belongs to the loader.
 * The same byte comparison on the second pass also covers all padding. */
static int source_ok(uint32_t offset, int recycled)
{
    int tail = offset >= TAIL;
    uint32_t first = tail ? TAIL : sizeof bk.header + (recycled ? bk.wrapped : (uint32_t)(boot_cache-bk.source));
    uint32_t end = first + (recycled ? (tail ? bk.tail : bk.packed)
                                      : (tail ? bk.header.tail : bk.header.packed));
    if (offset >= end) return 1;
    uint32_t skip = offset ? 0 : first;
    if (offset == 0 || offset == TAIL) sha256_init(&bk.sha);
    uint32_t n = end-offset < BLOCK ? end-offset : BLOCK;
    sha256_update(&bk.sha, bk.scratch+skip, n-skip);
    if (offset+n < end) return 1;
    uint8_t digest[32];
    sha256_final(&bk.sha, digest);
    const uint8_t *expect = recycled ? (tail ? bk.tail_sha : bk.stream_sha)
                                      : (tail ? bk.header.tail_sha : bk.header.stream_sha);
    return !memcmp(digest, expect, 32);
}

/* DAT v1.11.31 uses J* after a 256-byte prefix. OTA descendants
 * use a bound slot at offset zero. Both are valid older generations. */
/* The device ID lives in a compressed compatibility header. Its byte
 * position is not stable. Pin the whole 256-byte prefix of each paired
 * Japanese build (.31, .34 and .38), including the alignment padding.
 * This is only a file reuse check. Slot, header and both segment digests
 * are still validated independently. A new boot needs a new pair. */
static int wrapped_j140(const uint8_t *p)
{
    static const uint8_t known[][32] = {
        {132,60,80,181,163,245,206,71,122,39,52,234,4,32,178,96,27,21,50,205,139,47,73,84,117,191,54,182,2,216,84,33},
        {70,120,58,161,87,182,52,210,54,149,77,139,130,58,136,251,205,185,102,206,97,199,13,199,15,188,110,219,134,216,65,121},
        {60,238,122,183,164,62,12,133,157,90,121,3,191,59,242,34,104,49,252,206,173,133,246,244,248,108,27,66,62,136,155,210}
    };
    sha256_t h;
    uint8_t sum[32];
    sha256_init(&h);
    sha256_update(&h,p,256);
    sha256_final(&h,sum);
    for (unsigned i=0;i<sizeof known/sizeof known[0];++i)
        if (!memcmp(sum,known[i],sizeof sum)) return 1;
    return 0;
}
static const struct bi_cache *prior_cache(const uint8_t *p)
{
    const struct bi_cache *h=(const void*)p;
    /* A wrapped DAT has '*' in its header. Its bank still comes from Boot. */
    char slot = (uintptr_t)bk.source == BASE_A ? 'A' : 'B';
    if (!memcmp(p, "O7CACHE1", 8))
        return valid(h, bk.header.region, slot) ? h : 0;
    h=(const void*)(p+256);
    if (bk.header.region=='J' && wrapped_j140(p) &&
        valid(h,'J','*') && h->packed<=TAIL-512 &&
        !memcmp(h->tag,"v1.11.",6)) return h;
    return 0;
}
static const char *step(void)
{
    FIL *f = bk.file;
    uint8_t *buf = bk.scratch;
    UINT n;
    FRESULT rc;
    if (!mounted()) return "noTF";
    if (boot_bank_base != bk.source || !boot_cache || memcmp(&bk.header, boot_cache, sizeof bk.header)) return "boot";
    switch (bk.phase) {
    case CREATE: {
        /* Never truncate. Reuse allocated clusters only after checking the
         * old file. Unknown or unrelated files are left byte-for-byte alone. */
        rc = f_open(f, bk.path[TEMP_FILE], FA_READ | FA_WRITE);
        if (rc == FR_OK) {
            bk.opened = 1;
            if (f_size(f) < sizeof bk.header || f_size(f) > SIZE) return "file";
        } else if (rc != FR_NO_FILE) return "file";
        uint32_t kb, used = bk.opened ? f_size(f) : 0;
        int known = sd_free_kb(&kb);
        if (known < 0 || !mounted()) return "noTF";
        if (known && kb < (SIZE - used + 1023u) / 1024u) return "file";
        if (bk.opened) { bk.phase = INSPECT; break; }
        /* Power cut just after publishing the last copy. Preserve the
         * parked generation, with the same checks used in RECYCLE. */
        FILINFO info;
        FRESULT parked=f_stat(bk.path[PARKED],&info);
        if (parked==FR_OK) {
            if (info.fsize!=SIZE || f_open(f,bk.path[PARKED],FA_READ)!=FR_OK) return "file";
            bk.opened = 1;
            bk.prior = PARKED;
            bk.phase = HEADER;
            break;
        }
        if (parked!=FR_NO_FILE) return "file";
        if (f_open(f, bk.path[TEMP_FILE], FA_WRITE | FA_CREATE_NEW) != FR_OK) return "file";
        bk.opened = 1;
        bk.phase = COPY;
        goto copy_block; /* give a new file an identifiable header immediately */
    }
    case INSPECT: {
        /* Only a short interrupted PRT can resume on the current header.
         * Full banks, including PRE after a reset, must pass both digests. */
        if (f_size(f) < SIZE) {
            unsigned want = boot_cache == bk.source ? sizeof bk.header : 512;
            if (f_size(f) < want || f_read(f,buf,want,&n) != FR_OK || n != want ||
                memcmp(buf,bk.source,want)) return "file";
            bk.phase = REWIND;
            break;
        }
    }
    /* fall through */
    case HEADER: {
        if (f_read(f,buf,BLOCK,&n) != FR_OK || n != BLOCK) return "file";
        const struct bi_cache *h=prior_cache(buf);
        if (!h) return "file";
        bk.wrapped=(uint32_t)((const uint8_t*)h-buf);
        bk.packed = h->packed; bk.tail = h->tail;
        memcpy(bk.stream_sha, h->stream_sha, 32);
        memcpy(bk.tail_sha, h->tail_sha, 32);
        if (!source_ok(0, 1)) return "file";
        bk.scan = BLOCK;
        bk.phase = REHASH;
        break;
    }
    case REHASH:
        if (f_read(f, buf, BLOCK, &n) != FR_OK || n != BLOCK || !source_ok(bk.scan, 1)) return "file";
        bk.scan += BLOCK;
        if (bk.scan >= TAIL + bk.tail)
            bk.phase = bk.prior == TEMP_FILE ? REWIND : CLOSE_PRIOR;
        break;
    case REWIND:
        if (f_lseek(f, 0) != FR_OK) return "file";
        bk.phase = COPY;
        break;
    case COPY:
    copy_block:
        memcpy(buf, bk.source + bk.done, BLOCK);
        if (!source_ok(bk.done, 0)) return "corrupt";
        if (f_write(f, buf, BLOCK, &n) != FR_OK || n != BLOCK) return "file";
        bk.done += BLOCK;
        if (bk.done == BLOCK) bk.phase = FIRST_SYNC;
        if (bk.done == SIZE) bk.phase = FLUSH;
        break;
    case FIRST_SYNC:
        if (f_sync(f) != FR_OK) return "file";
        bk.phase = COPY;
        break;
    case FLUSH:
        if (f_sync(f) != FR_OK) return "file";
        bk.phase = CLOSE_OUT;
        break;
    case CLOSE_OUT:
    case CLOSE_IN:
    case CLOSE_PRIOR:
        bk.opened = 0;
        if (f_close(f) != FR_OK) return "file";
        if (bk.phase == CLOSE_OUT) bk.phase = REOPEN;
        else if (bk.phase == CLOSE_IN) { bk.prior = BACKUP; bk.phase = LOOKUP; }
        else if (bk.prior == PARKED) {
            if (!mounted() || f_rename(bk.path[PARKED],bk.path[TEMP_FILE]) != FR_OK) return "file";
            bk.prior = TEMP_FILE;
            bk.phase = CREATE;
        }
        else if (bk.prior == BACKUP) { bk.prior = PREVIOUS; bk.phase = LOOKUP; }
        else bk.phase = PARK;
        break;
    case REOPEN:
        if (f_open(f, bk.path[TEMP_FILE], FA_READ) != FR_OK) return "file";
        bk.opened = 1;
        if (f_size(f) != SIZE) return "corrupt";
#if defined(BI_FLOW_LAB) || defined(BI_LAN_REPLAY) || defined(BI_FIELD31)
        sha256_init(&bk.sha);
#endif
        bk.phase = COMPARE;
        break;
    case COMPARE:
        if (f_read(f, buf, BLOCK, &n) != FR_OK || n != BLOCK) return "file";
        if (memcmp(buf, bk.source + (bk.done - SIZE), BLOCK)) return "corrupt";
#if defined(BI_FLOW_LAB) || defined(BI_LAN_REPLAY) || defined(BI_FIELD31)
        sha256_update(&bk.sha, buf, BLOCK);
        if (bk.done + BLOCK == BI_BACKUP_TOTAL) sha256_final(&bk.sha, bk.published_sha);
#endif
        bk.done += BLOCK;
        if (bk.done == BI_BACKUP_TOTAL) bk.phase = CLOSE_IN;
        break;
    case LOOKUP:
        rc = f_open(f, bk.path[bk.prior], FA_READ);
        if (rc == FR_NO_FILE) { bk.phase = bk.prior == BACKUP ? PUBLISH : ROTATE; break; }
        if (rc != FR_OK) return "file";
        bk.opened = 1;
        if (f_size(f) != SIZE) return "file";
        bk.phase = HEADER;
        break;
    case PARK:
        /* FatFs rename never replaces its target. Keep the previous copy
         * under PRE until BAK has been committed. Each move is one pass. */
        if (f_rename(bk.path[PREVIOUS], bk.path[PARKED]) != FR_OK) return "file";
        bk.retired = 1;
        bk.phase = ROTATE;
        break;
    case ROTATE:
        if (f_rename(bk.path[BACKUP], bk.path[PREVIOUS]) != FR_OK) return "file";
        bk.phase = PUBLISH;
        break;
    case PUBLISH:
        if (f_rename(bk.path[TEMP_FILE], bk.path[BACKUP]) != FR_OK) return "file";
        if (!bk.retired) return "backed";
        bk.phase = RECYCLE;
        break;
    case RECYCLE:
        if (f_rename(bk.path[PARKED], bk.path[TEMP_FILE]) != FR_OK) return "file";
        return "backed";
    default:
        return "file";
    }
    return 0;
}

const char *bi_backup_poll(uint32_t *done)
{
    const char *result = bk.phase == IDLE ? "file" : step();
    if (done) *done = bk.done;
    if (bk.phase != IDLE && !mounted()) result = "noTF";
    if (result) bi_backup_cancel();
    return result;
}

#if defined(BI_FLOW_LAB) || defined(BI_LAN_REPLAY) || defined(BI_FIELD31)
/* Valid only for the just published verified backup. */
const uint8_t *bi_backup_digest(void) { return bk.published_sha; }
#endif
