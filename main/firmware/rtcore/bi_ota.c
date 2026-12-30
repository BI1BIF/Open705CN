/* GPL-3.0-or-later. Application OTA for the IC-705 bridge layout.
 * This translation unit REPLACES upstream ota.c. ota.h remains the RT API.
 * No application bank writes, slot switching or sub-CPU operations. After approval, paired builds persist only the grant and reboot. */
#include "rt.h"
#include "mstamp.h"
#include "api.h"
#include "wlan.h"
#include "tx.h"
#include "ota.h"
#include "mod.h"
#include "o705mod.h"
#include "fatfs/ff.h"
#include "bi_ota.h"
#include "bi_backup.h"
#include "bi_trust.h"
#include "bi_ota_http.h"

#define TEMP "/OPEN705/BIAPP.PRT"
#define SAVED "/OPEN705/BIAPP.BIP"
#define TAIL_OFFSET 0x1c0000u
#define BANK_BYTES  0x5f0000u
#define BOOT_010    0x100u

extern uint32_t sd_swaps;
extern int sd_mounted;
int sd_free_kb(uint32_t *kb);
int sdput_active(void);
extern int boot_app_target(char *, char *, uint32_t *, char [16]) __attribute__((weak));
uint32_t ota_poll_us_max;

enum phase { OFF, CHECK, AUTH, DOWNLOAD, READBACK, BACKUP, RESCUE, HANDOFF };
static struct {
    enum phase phase;
    const char *status;
    const struct bi_ota_feed *feed;
    char region, slot, current[16];
    uint32_t boot, swaps, start, done, length;
    uint8_t opened, created, ready, local, beta;
    FIL file;
    sha256_t hash;
    struct bi_manifest manifest;
    uint32_t entries, module_index;
    uint8_t accepted_sha[32], dir[24+12*20], header[80];
} job;
static const char *ota_status(void) { return job.status ? job.status : "idle"; }

static uint32_t le32(const uint8_t *p)
{
    return p[0] | ((uint32_t)p[1]<<8) | ((uint32_t)p[2]<<16) | ((uint32_t)p[3]<<24);
}
static int zeros(const void *p, unsigned n)
{
    const uint8_t *b = p;
    while (n--) if (*b++) return 0;
    return 1;
}
/* Boot permits vX.Y or vX.Y.Z with a total length of <=11. Require canonical
 * components so the signed tag has only one spelling and no path characters. */
static int version_number(const char s[16], uint32_t *value)
{
    uint32_t v = 0;
    unsigned p = 1, parts = 0;
    if (*s != 'v' || s[11]) return 0;
    for (;;) {
        if (!dig(s[p]) || (s[p]=='0' && dig(s[p+1]))) return 0;
        unsigned field = 0;
        do {
            field = field*10u + (unsigned)(s[p++]-'0');
            if (field > 999u) return 0;
        } while (dig(s[p]));
        v = v*1000u + field;
        parts++;
        if (!s[p]) break;
        if (parts == 3 || s[p++] != '.') return 0;
    }
    if (parts < 2 || !zeros(s+p,16-p)) return 0;
    *value = parts == 2 ? v*1000u : v;
    return 1;
}

static int build_valid(const char b[16])
{
    for (int k=0; k<11; k++) if (k==8 ? b[k]!='v' : !dig(b[k])) return 0;
    return zeros(b+11,5);
}
static const char *check_manifest(void)
{
    const struct bi_manifest *m = &job.manifest;
    const struct bi_cache *h = &m->cache;
    uint32_t from, to;

    /* Channel is inside the signed bytes. Never infer it from a tag,
     * redirect, prerelease flag, filename or an earlier request. */
    if (memcmp(m->magic,job.beta ? "O705BT01" : "O705UP01",8) || m->kind != 1 || m->layout != 1 ||
        m->min_boot != BOOT_010 || m->min_boot > job.boot ||
        m->mod_abi != O705_MODAPI_ABI || m->mod_minor != O705_MODAPI_MINOR ||
        memcmp(h->magic,"O7CACHE1",8) || h->region != job.region || h->slot != job.slot ||
        h->abi != 1 || h->encoding != 1 || h->load != FW_LOAD || h->entry != FW_LOAD ||
        h->raw < 64 || h->raw > 0x800000 || (h->raw & 3u) ||
        !h->packed || h->packed > TAIL_OFFSET-sizeof *h ||
        !h->items || h->items > 12 || h->items != mod_manifest_n ||
        h->tail < 24+100*h->items || h->tail > BANK_BYTES-TAIL_OFFSET ||
        !build_valid(h->build) || h->crc != crc32_upd(0,h,252) || !zeros(h->reserved,sizeof h->reserved) ||
        zeros(h->stream_sha,32) || zeros(h->tail_sha,32) || zeros(h->ram_sha,32) ||
        !version_number(job.current,&from) || !version_number(h->tag,&to)) return "incompatible";
    for (unsigned i = 0; i < 12; ++i) {
        const char *n = m->modules[i];
        if (i >= h->items) {
            if (!zeros(n,12)) return "incompatible";
        } else {
            unsigned k = strlen(mod_manifest[i].name);
            if (!k || k >= 12 || memcmp(n,mod_manifest[i].name,k) || !zeros(n+k,12-k)) return "incompatible";
        }
    }
    /* A signed stable successor may graduate the running Beta at
     * the same numeric version. A stable build never takes its peer Beta. */
#if BI_CHANNEL_BETA
    if (to == from && !job.beta) return 0;
#endif
    return to == from ? "current" : to < from ? "incompatible" : 0;
}

/* Validate the actual tail as it is read back. The signed order matches the
 * active module set, not arbitrary names in a downloaded path. Check bounds,
 * directory CRC, spacing and each O705MODZ header before reporting 'saved'.
 * Loading/decompressing the app and modules remains Boot/installer work. */
static int directory_valid(void)
{
    const uint8_t *d = job.dir;
    const struct bi_cache *h = &job.manifest.cache;
    uint32_t min = job.entries;
    if (memcmp(d,"O705MDIR",8) || le32(d+8) != 1 || le32(d+12) != h->items ||
        le32(d+16) != h->tail ||
        le32(d+20) != crc32_upd(crc32_upd(0,d,20),d+24,20*h->items)) return 0;
    for (unsigned i=0; i<h->items; i++) {
        const uint8_t *q = d+24+20*i;
        uint32_t offset = le32(q+12), len = le32(q+16);
        if (memcmp(q,job.manifest.modules[i],12) || offset != ((min+15u)&~15u) ||
            offset > h->tail || len <= 80 || len > h->tail-offset) return 0;
        min = offset+len;
    }
    return min == h->tail;
}
static int module_bytes(uint32_t pos, const uint8_t *b, unsigned len)
{
    const uint32_t end = pos+len;
    if (pos < job.entries) {
        unsigned n = end < job.entries ? len : job.entries-pos;
        memcpy(job.dir+pos,b,n);
        if (end < job.entries) return 1;
        if (!directory_valid()) return 0;
    }
    while (job.module_index < job.manifest.cache.items) {
        const uint8_t *q = job.dir+24+20*job.module_index;
        const uint32_t start = le32(q+12);
        if (end <= start) break;
        uint32_t at = pos > start ? pos : start;
        uint32_t stop = end < start+80 ? end : start+80;
        if (at >= stop) return 0;
        memcpy(job.header+(at-start),b+(at-pos),stop-at);
        if (stop < start+80) break;
        if (memcmp(job.header,"O705MODZ",8) || memcmp(job.header+8,q,12) ||
            le32(job.header+76) != crc32_upd(0,job.header,76) ||
            le32(job.header+32) != le32(q+16)-80u) return 0;
        job.module_index++;
    }
    return 1;
}

int ota_busy(void) { return job.phase != OFF; }
static int same_card(void) { return job.swaps == sd_swaps && bi_card_present(); }
static void finish(const char *status)
{
    if (ota_busy()) {
        bi_trust_cancel();
        if (job.phase == BACKUP) bi_backup_cancel();
        if (!job.local) {
            h_close();
            H.st = H_IDLE;
            if (caw.name && caw.st && wli_up()) { caw.st = 2; (void)wli_fs_step(&caw); }
            if (caw.name) { caw.name = 0; ca_i = ca_written = 0; }
        }
        if (same_card()) {
            /* Never unlink a long cluster chain in one UI tick. A failed
             * full-size download remains untrusted and can only be reused
             * after a fresh check for the identical signed manifest. */
            int empty = job.created && job.opened && !f_size(&job.file);
            int closed = !job.opened || f_close(&job.file)==FR_OK;
            if (empty && closed && same_card()) (void)f_unlink(TEMP);
        }
    }
    if (ota_busy() && !same_card()) status = "noTF";
    job.phase = OFF;
    job.opened = job.created = job.ready = 0;
    job.status = status;
    fbn = 0;
}

static const char *environment(int online)
{
    char why[96];
    struct o705_utc utc;
    if (!same_card()) return "noTF";
    if (online && !wlansvc_sta_up()) return "noWiFi";
    if (online && !api_utc_get(&utc)) return "noUTC";
    if (tx_rx_busy() || sdput_active()) return "busy";
    if (!power_ota_ok(why,sizeof why)) return "power";
    return 0;
}
static int sink(const uint8_t *p, int n)
{
    if (n <= 0 || (uint32_t)n > job.length-job.done) {
        H.why = "unexpected size";
        return -1;
    }
    if (job.phase == CHECK) memcpy((uint8_t *)&job.manifest+job.done,p,(unsigned)n);
    else {
        if ((unsigned)n > sizeof fbuf-(unsigned)fbn) return -1;
        memcpy(fbuf+fbn,p,(unsigned)n);
        fbn += n;
    }
    job.done += n;
    return 0;
}
static void start_readback(void)
{
    job.done = job.module_index = 0;
    job.entries = 24+20*job.manifest.cache.items;
    job.phase = READBACK;
    job.status = "verify";
    sha256_init(&job.hash);
}

static void manifest_digest(uint8_t digest[32])
{
    sha256_init(&job.hash);
    sha256_update(&job.hash,(const uint8_t *)&job.manifest,sizeof job.manifest);
    sha256_final(&job.hash,digest);
}
#if defined(BI_FIELD31) || defined(BI_LAN_REPLAY)
#include "file_cycle.inc"
#endif
static const char *open_partial(void)
{
    FILINFO fi;
    uint32_t free_kb, total=sizeof job.manifest+job.length;
#if defined(BI_FIELD31) || defined(BI_LAN_REPLAY)
    const char *problem=archive31(SAVED,0);
    if (problem) return problem;
    /* A temporary file from an interrupted download never supersedes
     * the new signed offer. Preserve it when the manifest changed. */
    if (f_stat(TEMP,&fi)==FR_OK) {
        UINT n=0;
        if (f_open(&job.file,TEMP,FA_READ)!=FR_OK) return "file";
        int reuse=f_read(&job.file,fbuf,sizeof job.manifest,&n)==FR_OK &&
            n==sizeof job.manifest && !memcmp(fbuf,&job.manifest,n) && fi.fsize<=total;
        if (!same_card() || f_close(&job.file)!=FR_OK) return "file";
        if (!reuse && (problem=archive31(TEMP,0))) return problem;
    }
#endif
    FRESULT rc=f_stat(SAVED,&fi);
    if (rc==FR_OK) return "exists";
    if (rc!=FR_NO_FILE) return "file";
    rc=f_stat(TEMP,&fi);
    if (rc!=FR_OK && rc!=FR_NO_FILE) return "file";
    if (rc==FR_OK && (fi.fsize<sizeof job.manifest || fi.fsize>total)) return "partial";
    uint32_t extra=total-(rc==FR_OK?fi.fsize:0);
    if (sd_free_kb(&free_kb)==1 && free_kb<(extra+BANK_BYTES)/1024u+256u) return "space";
    if (!same_card()) return "noTF";
    if (rc==FR_OK) {
        UINT n;
        if (f_open(&job.file,TEMP,FA_OPEN_EXISTING|FA_READ|FA_WRITE)!=FR_OK) return "file";
        if (f_read(&job.file,fbuf,sizeof job.manifest,&n)!=FR_OK ||
            n!=sizeof job.manifest || memcmp(fbuf,&job.manifest,n) ||
            f_size(&job.file)!=fi.fsize || f_lseek(&job.file,0)!=FR_OK) {
            if (same_card()) (void)f_close(&job.file);
            return "partial";
        }
    } else if (f_open(&job.file,TEMP,FA_CREATE_NEW|FA_WRITE)!=FR_OK) return "file";
    job.opened=job.created=1;
    return 0;
}

static const char *begin(int download, int local)
{
    char r, s, version[16] = {0}, path[192];
    uint32_t boot;
    FILINFO fi;
    const char *err;
    if (!download) { job.swaps = sd_swaps; job.ready = 0; }
    job.local = local;
    if ((err = environment(!local))) return err;
    if (!boot_app_target || !boot_app_target(&r,&s,&boot,version) ||
        (r != 'J' && r != 'E') || (s != 'A' && s != 'B') || boot != BOOT_010) return "boot";
    if ((local || download) && f_stat("/OPEN705/CMD.TXT",&fi) != FR_NO_FILE) return "busy";
    if (!download) {
        job.region = r; job.slot = s; job.boot = boot;
        memcpy(job.current,version,16);
        job.feed = bi_ota_source ? bi_ota_source() : 0;
        if (!job.feed || !job.feed->repo || !*job.feed->repo || strlen(job.feed->repo)>100 ||
            !job.feed->verify || streq(job.feed->repo,"sq6emm/open705")) return "source";
        if (local) {
            unsigned n;
            if (f_open(&job.file,SAVED,FA_READ) != FR_OK) return "missing";
            job.opened = 1;
            job.phase = AUTH;
            job.start = ms_now();
            if (f_read(&job.file,&job.manifest,sizeof job.manifest,&n) != FR_OK ||
                n != sizeof job.manifest) return "corrupt";
            job.status = "auth";
            return 0;
        }
#if BI_LAN_OWNER
        snprintf_(path,sizeof path,"/open705/%s/O705-%c%c.BIM",
                  job.beta ? "beta" : "stable",r,s);
#else
        snprintf_(path,sizeof path,"/%s/releases/download/open705-%s/O705-%c%c.BIM",
                  job.feed->repo,job.beta ? "beta" : "stable",r,s);
#endif
        job.length = sizeof job.manifest;
    } else {
        if (!job.ready || job.region != r || job.slot != s || memcmp(version,job.current,16)) return "incompatible";
        /* The user approved this exact previously authenticated offer. */
        uint8_t digest[32];
        manifest_digest(digest);
        if (memcmp(job.accepted_sha,digest,sizeof digest)) return "signature";
        if ((err = check_manifest())) return err;
        job.length = job.manifest.cache.packed+job.manifest.cache.tail;
        if ((err=open_partial())) return err;
#if BI_LAN_OWNER
        snprintf_(path,sizeof path,"/open705/%s%s/O705-%c%c.BID",
                  job.beta ? "beta-" : "",job.manifest.cache.tag,r,s);
#else
        snprintf_(path,sizeof path,"/%s/releases/download/open705-%s%s/O705-%c%c.BID",
                  job.feed->repo,job.beta ? "beta-" : "",job.manifest.cache.tag,r,s);
#endif
    }
    memset(&H,0,sizeof H);
    H.sd = -1;
    job.start = ms_now();
    job.done = 0;
    job.ready = 0;
    job.phase = download ? DOWNLOAD : CHECK;
    job.status = download ? "download" : "check";
    if (download) { memcpy(fbuf,&job.manifest,sizeof job.manifest); fbn = sizeof job.manifest; }
    return h_start(GH_WEB,path,0,sink) ? "source" : 0;
}

static int flush(unsigned len)
{
    UINT n;
    if (len && (f_write(&job.file,fbuf,len,&n) != FR_OK || n != len)) return 0;
    fbn -= (int)len;
    if (fbn) memmove(fbuf,fbuf+len,(unsigned)fbn);
    return 1;
}

static void readback(void)
{
    const struct bi_cache *c = &job.manifest.cache;
    uint32_t limit = job.done < c->packed ? c->packed : job.length;
    unsigned n = limit-job.done, got;
    uint8_t digest[32];
    if (n > 4096u) n = 4096u;
    if (f_read(&job.file,fbuf,n,&got) != FR_OK || got != n) { finish("file"); return; }
    if (job.done >= c->packed && !module_bytes(job.done-c->packed,fbuf,n)) { finish("corrupt"); return; }
    sha256_update(&job.hash,fbuf,n);
    job.done += n;
    if (job.done < limit) return;
    sha256_final(&job.hash,digest);
    if (job.done == c->packed) {
        if (memcmp(digest,c->stream_sha,32)) { finish("corrupt"); return; }
        sha256_init(&job.hash);
        return;
    }
    if (job.module_index != c->items || memcmp(digest,c->tail_sha,32)) { finish("corrupt"); return; }
    job.opened = 0;
    if (f_close(&job.file) != FR_OK || (!job.local && (!same_card() || f_rename(TEMP,SAVED) != FR_OK))) { finish("file"); return; }
    job.created = 0;
    job.phase = BACKUP;
    job.status = "backup";
    job.done = 0;
    job.length = BI_BACKUP_TOTAL;
    const char *err = bi_backup_begin(job.region,job.slot,&job.file,fbuf,sizeof fbuf);
    if (err) finish(err);
}

static void poll_job(void)
{
    const char *err = environment(job.phase == CHECK || job.phase == DOWNLOAD);
    if (err) { finish(err); return; }
    if (ms_now()-job.start > (job.phase == CHECK ? 90000u : 1800000u)) { finish("timeout"); return; }
    if (job.phase == AUTH) {
        int result=bi_trust_step(job.feed,&job.manifest,fbuf,sizeof fbuf);
        if (result<0) return;
        if (result!=1) { finish("signature"); return; }
        err = check_manifest();
        if (err) { finish(err); return; }
        if (job.local) {
            job.length = job.manifest.cache.packed+job.manifest.cache.tail;
            if (f_size(&job.file) != sizeof job.manifest+job.length) { finish("corrupt"); return; }
            start_readback();
        } else {
            manifest_digest(job.accepted_sha);
            finish("ready");
            job.ready = 1;
        }
        return;
    }
    if (job.phase == BACKUP) {
        err = bi_backup_poll(&job.done);
        if (err) { finish(err); job.ready = streq(err,"backed"); }
        else if (job.done >= BANK_BYTES) job.status = "compare";
        return;
    }
    if (job.phase == READBACK) { readback(); return; }
    if (fbn >= FB_FLUSH) { if (!flush(FB_FLUSH)) finish("file"); return; }
    h_step();
    if (H.st == H_FAIL) {
        /* A missing channel asset is not evidence that we are up to date. */
#if BI_LAN_OWNER
        if (H.why && streq(H.why,"LAN not found")) { finish("noLAN"); return; }
#endif
        finish(job.phase==CHECK && H.status==404 ? "noFeed" : "network");
        return;
    }
    if (H.st != H_DONE) return;
    if (job.done != job.length) { finish("corrupt"); return; }
    if (job.phase == CHECK) {
        job.phase = AUTH;
        job.status = "auth";
        return;
    }
    /* Finish the last write in its own pass. Use FatFs's close + reopen
     * path and hash the bytes on the card rather than the input buffer. */
    if (fbn) { if (!flush((unsigned)fbn)) finish("file"); return; }
    job.opened = 0;
    if (f_close(&job.file) != FR_OK || f_open(&job.file,TEMP,FA_READ) != FR_OK) { finish("file"); return; }
    job.opened = 1;
    unsigned n;
    if (f_size(&job.file) != sizeof job.manifest+job.length ||
        f_read(&job.file,fbuf,sizeof job.manifest,&n) != FR_OK || n != sizeof job.manifest ||
        memcmp(fbuf,&job.manifest,n)) { finish("corrupt"); return; }
    start_readback();
}

#if defined(BI_FLOW_LAB) || defined(BI_LAN_REPLAY) || defined(BI_FIELD31)
/* The reset line and the card record form a pair. No bootloader command
 * file is emitted. The independent installer must re-check the signed
 * package, active bank, protected layout, backup and journal itself. */
#define REQ_TMP "/OPEN705/BIOTA.TMP"
#define REQ_OUT "/OPEN705/BIOTA.REQ"
#if !BI_FIELD31
volatile uint32_t bi_flow_reboot;
#else
extern int field31_ready(void);
extern int tx_enabled(void);
#endif
extern int app_take_install(const char *tag);
struct flow_req {
    char magic[8];
    uint32_t boot;
    char region, slot, abi, beta;
    char current[16], target[16];
    uint8_t manifest[32], bank[32];
    uint32_t bytes, crc;
};
_Static_assert(sizeof(struct flow_req)==120,"flow request ABI");
static const char *handoff_gate(void)
{
    char r,s,ver[16];
    uint32_t bl;
    const char *err=environment(0);
    if (err) return err;
    if (!boot_app_target || !boot_app_target(&r,&s,&bl,ver) || bl!=BOOT_010 ||
        r!='J' || (s!='A' && s!='B') || job.region!=r || job.slot!=s || job.boot!=bl ||
        memcmp(job.current,ver,16) || !job.feed ||
#if BI_FIELD31
        !field31_ready() || !streq(job.feed->repo,"BI1BIF/IC-705-Firmware") || tx_enabled())
#else
        !streq(job.feed->repo,"simulated/bi-ota"))
#endif
        return "boot";
    return 0;
}
#if BI_FIELD31
#include "grant31.inc"
#endif
static const char *post_request(void)
{
    struct flow_req req;
    FILINFO fi;
    UINT n;
    const char *err=handoff_gate();
    if (err) return err;
    if ((err=check_manifest())) return err;
#if defined(BI_FIELD31) || defined(BI_LAN_REPLAY)
    if (f_stat("/OPEN705/CMD.TXT",&fi)!=FR_NO_FILE) return "busy";
    if ((err=archive31(REQ_OUT,1)) || (err=archive31(REQ_TMP,1))) return err;
#endif
    if (f_stat("/OPEN705/CMD.TXT",&fi)!=FR_NO_FILE ||
        f_stat(REQ_OUT,&fi)!=FR_NO_FILE || f_stat(REQ_TMP,&fi)!=FR_NO_FILE) return "busy";
    if (f_stat(SAVED,&fi)!=FR_OK || fi.fsize!=sizeof job.manifest+
        job.manifest.cache.packed+job.manifest.cache.tail) return "corrupt";
    req.bytes=fi.fsize;
    if (f_stat(job.slot=='A'?"/OPEN705/BJA.BAK":"/OPEN705/BJB.BAK",&fi)!=FR_OK || fi.fsize!=BANK_BYTES) return "corrupt";
    memcpy(req.magic,"BIFLOW01",8);
    req.boot=job.boot;
    req.region=job.region; req.slot=job.slot; req.abi=1; req.beta=job.beta;
    memcpy(req.current,job.current,16);
    memcpy(req.target,job.manifest.cache.tag,16);
    manifest_digest(req.manifest);
    memcpy(req.bank,bi_backup_digest(),32);
    req.crc=crc32_upd(0,&req,sizeof req-4);
    if (!same_card() || f_open(&job.file,REQ_TMP,FA_WRITE|FA_CREATE_NEW)!=FR_OK) return "file";
    int ok=f_write(&job.file,&req,sizeof req,&n)==FR_OK && n==sizeof req && f_sync(&job.file)==FR_OK;
    if (!same_card() || f_close(&job.file)!=FR_OK || !ok) return "file";
    if (!same_card() || f_open(&job.file,REQ_TMP,FA_READ)!=FR_OK) return "file";
    ok=f_size(&job.file)==sizeof req && f_read(&job.file,fbuf,sizeof req,&n)==FR_OK &&
        n==sizeof req && !memcmp(fbuf,&req,n);
    if (!same_card() || f_close(&job.file)!=FR_OK || !ok) return "file";
    if ((err=handoff_gate())) return err;
    if (f_rename(REQ_TMP,REQ_OUT)!=FR_OK) return "file";
#if BI_FIELD31
    if ((err=prepare31(&req))) return err;
    job.phase=RESCUE;
    job.start=ms_now();
    job.status="verify";
    return 0;
#else
    job.start=ms_now();
    job.phase=HANDOFF;
    job.status="reboot";
    return 0;
#endif
}
#endif

void ota_poll(void)
{
#if defined(BI_FLOW_LAB) || defined(BI_LAN_REPLAY) || defined(BI_FIELD31)
    #if BI_FIELD31
    if (job.phase==RESCUE) {
        const char *err=handoff_gate();
        if (!err && ms_now()-job.start>30000u) err="timeout";
        if (!err) err=check_rescue31();
        if (err) finish(err);
        return;
    }
#endif
    if (job.phase==HANDOFF) {
        const char *err=handoff_gate();
        if (err) finish(err);
        else if (ms_now()-job.start>=850u) {
#if BI_FIELD31
            grant_reset31();
#else
            bi_flow_reboot=1;
#endif
        }
        return;
    }
#endif
    if (!wlansvc_sta_up()) { date_set = ca_written = 0; }
    if (!ota_busy()) {
        if (job.ready && !same_card()) finish("noTF");
        return;
    }
    uint32_t t = ccnt_read();
    poll_job();
    uint32_t us = (ccnt_read()-t)/(CPU_HZ/1000000u);
    if (us > ota_poll_us_max) ota_poll_us_max = us;
}

int ota_put(const char *kv)
{
    if (!starts(kv,"ota")) return 0;
#if defined(BI_FLOW_LAB) || defined(BI_LAN_REPLAY) || defined(BI_FIELD31)
    if (job.phase==HANDOFF) return -O705_ESTATE;
    if (streq(kv,"otainstall=1")) {
        if (!app_take_install(job.manifest.cache.tag) || ota_busy() ||
            !job.ready || !streq(ota_status(),"backed")) return -O705_EDENIED;
        const char *err=post_request();
        if (err) { finish(err); return -O705_EDENIED; }
        return 1;
    }
#endif
    if (streq(kv,"otacancel=1") || streq(kv,"otaget=0")) { if (ota_busy()) finish("cancelled"); return 1; }
    int get = streq(kv,"otaget=1");
    int local = streq(kv,"otalocal=1");
    int beta = streq(kv,"otacheck=2");
    if (!get && !local && !beta && !streq(kv,"otacheck=1")) return -O705_EDENIED;
    if (ota_busy()) return -O705_ESTATE;
#if BI_FIELD31
    if ((get || local) && !field31_ready()) { finish("boot");return -O705_EDENIED; }
#endif
    if (get && (!job.ready || !streq(ota_status(),"ready"))) return -O705_ESTATE;
    /* A check selects exactly one channel, never a saved preference.
     * Download reuses the authenticated offer. TF defaults to stable. */
    if (!get) job.beta = beta;
    const char *why = begin(get,local);
    if (why) { finish(why); return -O705_EDENIED; }
    return 1;
}

int ota_get(char *kv, int cap)
{
    unsigned pct = job.phase >= DOWNLOAD ? job.done*100u/job.length : streq(ota_status(),"backed") ? 100u : 0u;
    const char *target = job.ready || job.phase >= DOWNLOAD ? job.manifest.cache.tag : "";
    if (streq(kv,"otaui")) {
        char r='-', s='-', v[16] = {0};
        uint32_t boot;
        const struct bi_ota_feed *feed = bi_ota_source ? bi_ota_source() : 0;
        if (!boot_app_target || !boot_app_target(&r,&s,&boot,v) || boot != BOOT_010) {
            r = s = '-'; v[0] = 0;
        }
        v[15] = 0;
        snprintf_(kv,cap,"otaui=%s|%u|%s|%s|%c%c|%u|%u",ota_status(),pct,*v?v:"--",target,r,s,
#if BI_FIELD31
                  feed && field31_ready()?2u:0u,
#else
                  feed && feed->repo && streq(feed->repo,"simulated/bi-ota") ? 1u : 0u,
#endif
                  (unsigned)job.beta);
    }
    else if (streq(kv,"otastat")) snprintf_(kv,cap,"otastat=%s",ota_status());
    else if (streq(kv,"otatarget")) snprintf_(kv,cap,"otatarget=%s",target);
    else if (streq(kv,"otapct")) snprintf_(kv,cap,"otapct=%u",pct);
    else if (streq(kv,"otalist")) snprintf_(kv,cap,"otalist=0");
    else if (streq(kv,"otapick")) snprintf_(kv,cap,"otapick=-1");
    else if (streq(kv,"otavar")) snprintf_(kv,cap,"otavar=app");
    else return 0;
    return 1;
}

int ota_console(const char *a, char *o, int cap)
{
    while (*a == ' ') a++;
    if (streq(a,"check")) ota_put("otacheck=1");
    else if (streq(a,"cancel")) ota_put("otacancel=1");
    else if (*a && !streq(a,"stat") && !streq(a,"status"))
        return snprintf_(o,cap,"ota: stat | check | cancel (no install)");
    return snprintf_(o,cap,"ota: %s, app download only, max %u us",ota_status(),ota_poll_us_max);
}
