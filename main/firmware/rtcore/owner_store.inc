/* Owner build only. One file with two generations of each independent section.
 * Mounted once before consumers start. Never follow a replacement card into
 * another radio's profile, never import RADIO.CFG, never program NOR / EEPROM. */
#include "bi_trust_vendor/src/optional/monocypher-ed25519.h"
#include "rfpath.h"
#include "tx.h"
extern uint32_t sd_swaps;
int bi_card_present(void);
int sd_put_busy(const char *path);
int wlancfg_check(const char *kv);
int owner_radio_value_ok(const char *line);
enum { KEEP_RX, KEEP_WLAN, KEEP_MEM, KEEP_N };
enum { DISK_NONE=0, DISK_OK=1, DISK_DIRTY=2, DISK_CARD=3, DISK_ERROR=4, DISK_KEY=5, DISK_FOREIGN=6, DISK_PREVIOUS=7 };
struct keep_bank {
    uint32_t start, stride;
    uint32_t magic, seq, changed, tried;
    uint8_t dst, loaded, dirty, status, blocked, retry;
};
#define KEEP_PATH "/OPEN705/BI705.CFG"
static struct keep_bank banks[] = {
    {.start=0, .stride=8192, .magic=0x31524f42},
    {.start=16384, .stride=2048, .magic=0x314e4f42},
    {.start=20480, .stride=4096, .magic=0x314d4f42}
};
enum { RUN_MAX=8128, NET_MAX=1984, FILE_TOTAL=28672 };
struct keep_image {
    uint32_t magic, seq, n, version;
    uint8_t nonce[24], tag[16], bytes[RUN_MAX];
};
#define KEEP_HEAD 56u
_Static_assert(sizeof(struct keep_image)==KEEP_HEAD+RUN_MAX, "TF record layout");
/* Main loop only. The linker and reset code reserve and zero .fastbss. */
static struct keep_image disk __attribute__((section(".fastbss"),aligned(8)));
static struct keep_image other_disk __attribute__((section(".fastbss"),aligned(8)));
static uint32_t own_mount;
static int own_started, own_imported, pref_pending, pending_init;
#if BI_OWNER_BENCH
int ov_dmr_playback(void);
static int pending_language;
#endif
extern int set_editing(void),app_home_shown,rad_state_ready;
extern int owner_fill_settings(int (*put)(const char *));
extern int owner_fill_links(int (*put)(const char *));
static void own_import(void);
uint32_t own_commits[KEEP_N], own_worst_us;
static int own_card(void) { return own_started && sd_swaps==own_mount && bi_card_present(); }

/* Reuse the firmware's full key registry. Exclude metadata, unlocks,
   live queries, suspended transverters and any kind of executable action.
   Credentials, identifiers for connections and radio-bound user trims
   live in the device-bound section. TF cannot restore the live TX permission. */
#include "eepcfg_keys.h"
int btcfg_check(const char *kv);
int owner_pref_valid(const char *kv);
static int own_kind(const char *k,int n)
{
    static const char *const run[] = {
#define OWNER_KEY(longname, abbr) longname,
        KEY_TABLE(OWNER_KEY)
#undef OWNER_KEY
        "micud","mica","micb","dgcw","rpanel","rbcast","gpssys","rshort","rcw","rtools","rrept","rvoice","ftbase",
        "bilang","bitheme","bisface","bibl","bift","biaf","bismetr","bisdial"
    };
    static const char *const skip[] = {"cfgver","eeporig","txmicslot","txair","pmrtx","aprstx",
        "wlanptt","btptt","xvtr1","xvtr2","xvtr3","xvtr4"};
    for (unsigned i=0;i<sizeof skip/sizeof *skip;i++) if (is(k,n,skip[i])) return -1;
    if (is(k,n,"reftrim") || is(k,n,"accelzero")) return KEEP_WLAN;
    if (n>=5 && n<=6 && !memcmp(k,"rstk",4) &&
        ((n==5 && k[4]>='0' && k[4]<='9') || (n==6 && k[4]=='1' && k[5]>='0' && k[5]<='4'))) return KEEP_RX;
    if (n==6 && !memcmp(k,"qtxt",4) && (k[4]=='0' || k[4]=='1') && k[5]>='0' && k[5]<='9') return KEEP_RX;
    int bound=(n>=4 && !memcmp(k,"wlan",4)) || (n>=2 && !memcmp(k,"bt",2) && !is(k,n,"btecho"));
    for (unsigned i=0;i<sizeof run/sizeof *run;i++)
        if (is(k,n,run[i])) return bound?KEEP_WLAN:KEEP_RX;
    return -1;
}
/* Local device binding, not a hardware keystore. Calibration may be copied
 * with physical access. Never seal a password to a shared fallback table. */
static int own_keys(uint8_t key[64])
{
    static const uint8_t domain[]="Open705CN/TF/station/v1";
    if (!cal_from_eeprom() || !memcmp(cal_get(),cal_rom(),CAL_SIZE)) return 0;
    crypto_sha512_hkdf(key,64,cal_get(),CAL_SIZE,domain,sizeof domain-1,domain,sizeof domain-1);
    return 1;
}
static void own_tag(uint8_t tag[16],const struct keep_image *f)
{
    uint8_t sum[64];
    crypto_sha512_ctx ctx;
    crypto_sha512_init(&ctx);
    crypto_sha512_update(&ctx,(const uint8_t *)f,40);
    crypto_sha512_update(&ctx,f->bytes,f->n);
    crypto_sha512_final(&ctx,sum);
    memcpy(tag,sum,16);
}
static const char *const keep_name[KEEP_N]={"receiver","network","channels"};
static const unsigned keep_max[KEEP_N]={RUN_MAX,NET_MAX,4032};
int owner_mem_card(void) { return own_card() && !banks[KEEP_MEM].blocked; }
void owner_mem_changed(void)
{
    if (!own_started) return;
    struct keep_bank *b=banks+KEEP_MEM;
    b->dirty=1; b->changed=ms_now();
    if (!own_card()) b->status=DISK_CARD;
    else if (!b->blocked) b->status=DISK_DIRTY;
}
static int own_seal(int kind,struct keep_image *f)
{
    if (kind!=KEEP_WLAN) { own_tag(f->tag,f); return 1; }
    uint8_t keys[64];
    if (!own_keys(keys)) return 0;
    /* Stable nonce for an identical snapshot. The independent second key
       binds the full plaintext, length, schema and serial, including on
       a restored card where a serial alone would be reused. */
    crypto_sha512_hmac_ctx ctx;
    uint8_t sum[64];
    crypto_sha512_hmac_init(&ctx,keys+32,32);
    crypto_sha512_hmac_update(&ctx,(const uint8_t *)f,16);
    crypto_sha512_hmac_update(&ctx,f->bytes,f->n);
    crypto_sha512_hmac_final(&ctx,sum);
    memcpy(f->nonce,sum,24);
    crypto_wipe(sum,sizeof sum);
    crypto_aead_lock(f->bytes,f->tag,keys,f->nonce,(const uint8_t *)f,16,f->bytes,f->n);
    crypto_wipe(keys,sizeof keys);
    return 1;
}
static int own_unpack(int kind,struct keep_image *f,int apply)
{
    if (kind==KEEP_MEM) return owner_mem_unpack(f->bytes,f->n,apply);
    int ok=1;
    for (int off=0;off<(int)f->n && ok;) {
        int n=0,e=off;
        char kv[O705_SETTING_MAX]={0};
        while (e<(int)f->n && f->bytes[e]!='\n') {
            if (f->bytes[e]<32 || f->bytes[e]>126 || e-off>=O705_SETTING_MAX-1) return 0;
            ++e;
        }
        if (e==(int)f->n) return 0;
        while (off+n<e && f->bytes[off+n]!='=') ++n;
        if (!n || n>31 || off+n==e || own_kind((const char *)f->bytes+off,n)!=kind) return 0;
        memcpy(kv,f->bytes+off,e-off);
        kv[e-off]=0;
        if (kind==KEEP_WLAN) {
            if (kv[0]=='w') ok=wlancfg_check(kv)==1;
            if (kv[0]=='b') ok=btcfg_check(kv)==1;
        } else if (kv[0]=='b' && kv[1]=='i') ok=owner_pref_valid(kv);
        else if (kv[0]=='r') ok=owner_radio_value_ok(kv);
        else if (kv[0]=='q') ok=e-off-n-1<=32;
        if (apply && ok) ok=set_line(kv,n,kv+n+1,e-off-n-1)==O705_OK;
        crypto_wipe(kv,sizeof kv);
        off=e+1;
    }
    return ok;
}
/* 1 good, 0 missing, -1 torn, -2 I/O, -3 unavailable binding,
 * -4 unrelated schema, -5 damaged tag or different station binding. */
static int own_read(int kind,int side,struct keep_image *f)
{
    FIL fp;
    const struct keep_bank *b=banks+kind;
    uint32_t pos=b->start+side*b->stride;
    if (!own_card() || sd_put_busy(KEEP_PATH)) return -2;
    FRESULT rc=f_open(&fp,KEEP_PATH,FA_READ);
    if (rc==FR_NO_FILE || rc==FR_NO_PATH) return 0;
    if (rc!=FR_OK) return -2;
    uint32_t size=f_size(&fp);
    UINT got=0;
    int res=0;
    if (size>FILE_TOTAL) res=-4;
    else if (size>pos) {
        if (size-pos<KEEP_HEAD) res=-1;
        else {
            rc=f_lseek(&fp,pos);
            if (rc==FR_OK) rc=f_read(&fp,f,KEEP_HEAD,&got);
            if (got!=KEEP_HEAD) res=-1;
            else if (!f->magic && !f->n && !f->seq && !f->version) res=0;
            else if (f->magic!=b->magic || f->version!=1) res=-4;
            else if (!f->n || f->n>keep_max[kind] || f->n>size-pos-KEEP_HEAD) res=-1;
            else if (rc==FR_OK) {
                rc=f_read(&fp,f->bytes,f->n,&got);
                res=got==f->n?1:-1;
            }
        }
    }
    if (f_close(&fp)!=FR_OK || !own_card() || rc!=FR_OK) return -2;
    if (res!=1) return res;
    if (kind==KEEP_WLAN) {
        uint8_t keys[64];
        if (!own_keys(keys)) return -3;
        int err=crypto_aead_unlock(f->bytes,f->tag,keys,f->nonce,(const uint8_t *)f,16,f->bytes,f->n);
        crypto_wipe(keys,sizeof keys);
        if (err) return -5;
    } else {
        uint8_t tag[16];
        own_tag(tag,f);
        if (memcmp(tag,f->tag,16)) return -1;
    }
    return own_unpack(kind,f,0)?1:-1;
}
/* Only the read-only settings importers use these helpers. Restrict
 * the fallback to prevalidated card data. No arbitrary commands or secrets. */
int owner_aux_get(const char *key,char *value,int cap)
{
    int n=(int)strlen(key);
    if (!((n>=5 && !memcmp(key,"mic",3)) || streq(key,"ftbase") || (n==6 && !memcmp(key,"qtxt",4)) ||
          (n>4 && (!memcmp(key,"aprs",4) || !memcmp(key,"dprs",4))) ||
          streq(key,"aprs") || streq(key,"dprs") || streq(key,"biaf"))) return 0;
    if (own_kind(key,n)!=KEEP_RX) return 0;
    int i=find(key,n);
    if (i<0) return 0;
    i+=n+1;
    int k=line_end(i)-i;
    if (k>=cap || k<0) return 0;
    memcpy(value,text+i,k); value[k]=0;
    return 1;
}
static int own_default(const char *line);
int owner_ft_seed(int (*save)(const char *));
int owner_quick_seed(int (*save)(const char *));
static void own_start(void)
{
    own_mount=sd_swaps;
    own_started=sd_mounted && boot_path==BOOT_DUAL;
    for (int i=0;i<KEEP_N;i++) {
        struct keep_bank *b=banks+i;
        if (!own_card()) { b->status=DISK_CARD;continue; }
        int a=own_read(i,0,&disk), c=own_read(i,1,&other_disk);
        if (a==-2 || c==-2) { b->blocked=1; b->status=DISK_ERROR; }
        if (a==-3 || c==-3) { b->blocked=1; b->status=DISK_KEY; }
        if (a==1 || c==1) {
            int latest=c==1 && (a!=1 || (int32_t)(other_disk.seq-disk.seq)>0);
            struct keep_image *f=latest?&other_disk:&disk;
            int old=len; /* independent domains; no overlap with defaults */
            if (own_unpack(i,f,1)) {
                b->seq=f->seq; b->dst=1-latest; b->loaded=1;
                if ((latest?a:c)==-4) { b->status=DISK_FOREIGN;b->blocked=1; }
                if (!b->blocked) b->status=a<0 || c<0?DISK_PREVIOUS:DISK_OK;
                log_printf("TF: %s restored, copy %d seq %u",keep_name[i],latest,b->seq);
            } else { len=old;text[len]=0;b->status=DISK_ERROR;b->blocked=1; }
        } else if (a<=-4 || c<=-4) {
            b->status=DISK_FOREIGN; b->blocked=1;
        } else if ((a<0 || c<0) && !b->blocked) {
            /* Both generations unusable: keep the evidence. A default UI
             * must never destroy what could be recovered on a computer. */
            b->status=DISK_ERROR;b->blocked=1;
        }
        crypto_wipe(&disk,sizeof disk);crypto_wipe(&other_disk,sizeof other_disk);
    }
    /* Region is the stored display plan. The TX interlocks check the
       physical model, boot contract, region and allowed bands separately. */
    if (bl_family=='J' && find("region",6)<0) (void)own_default("region=4");
    if (own_card() && !banks[KEEP_RX].loaded && !banks[KEEP_RX].blocked) own_import();
    if (own_card() && !banks[KEEP_RX].blocked && banks[KEEP_RX].status!=DISK_ERROR) {
        pending_init=find("rstate",6)<0 || find("bibl",4)<0 || find("bisface",7)<0 ||
            find("rstk0",5)<0 || find("rrept",5)<0 || find("rvoice",6)<0 || find("timesrc",7)<0 || find("micssb",6)<0;
        int before=len;
        if (owner_ft_seed(own_default) || owner_quick_seed(own_default)) {
            len=before;text[len]=0;banks[KEEP_RX].status=DISK_ERROR;banks[KEEP_RX].blocked=1;
        } else if (len>before) pending_init=1;
    }
}
static void own_changed(const char *k,int n)
{
    int i=own_kind(k,n);
    if (i<0) return;
    struct keep_bank *b=banks+i;
    b->dirty=1;b->changed=ms_now();
    if (!own_card()) b->status=DISK_CARD;
    else if (!b->blocked) b->status=DISK_DIRTY;
}
static int own_link_default(const char *);
static int own_commit(int kind)
{
    struct keep_bank *b=banks+kind;
    FIL fp;
    uint32_t pos=b->start+b->dst*b->stride;
    if (!own_card()) { b->status=DISK_CARD;return 0; }
    if (b->blocked || sd_put_busy(KEEP_PATH)) return 0;
    b->tried=ms_now();b->retry=1;
    uint32_t t0=rt_us_now();
    memset(&disk,0,KEEP_HEAD);
    disk.magic=b->magic;disk.version=1;disk.seq=b->seq+1;
    int ok=0;
    if (kind==KEEP_WLAN && !b->loaded && owner_fill_links(own_link_default)) goto done;
    if (kind==KEEP_MEM) disk.n=owner_mem_pack(disk.bytes);
    else for (int o=0;o<len;) {
        int end=line_end(o), n=0;
        while (o+n<end && text[o+n]!='=') ++n;
        if (own_kind(text+o,n)==kind) {
            if (disk.n+end-o+1u>keep_max[kind]) goto done;
            memcpy(disk.bytes+disk.n,text+o,end-o);
            disk.n+=end-o;disk.bytes[disk.n++]='\n';
        }
        o=end+1;
    }
    if (!disk.n || disk.n>keep_max[kind] || !own_unpack(kind,&disk,0)) goto done;
    if (!own_seal(kind,&disk)) { b->blocked=1;b->status=DISK_KEY;goto done; }
    const UINT amount=KEEP_HEAD+disk.n;
    UINT n=0;
    /* Never truncate the previous generation. Pre-fill the fixed file
       once so a later commit cannot extend the chain through stale data. */
    if (!own_card() || f_open(&fp,KEEP_PATH,FA_WRITE|FA_OPEN_ALWAYS)!=FR_OK) goto done;
    FRESULT rc=FR_OK;
    if (f_size(&fp)>FILE_TOTAL) rc=FR_DENIED;
    if (rc==FR_OK && f_size(&fp)<FILE_TOTAL) {
        static const uint8_t zeros[1024];
        rc=f_lseek(&fp,f_size(&fp));
        while (own_card() && rc==FR_OK && f_tell(&fp)<FILE_TOTAL) {
            UINT need=FILE_TOTAL-f_tell(&fp);
            if (need>sizeof zeros) need=sizeof zeros;
            rc=f_write(&fp,zeros,need,&n);
            if (n!=need) rc=FR_DENIED;
        }
        if (rc==FR_OK && own_card()) rc=f_sync(&fp);
    }
    if (rc==FR_OK && own_card()) rc=f_lseek(&fp,pos);
    n=0;
    if (rc==FR_OK && own_card() && f_tell(&fp)==pos) rc=f_write(&fp,&disk,amount,&n);
    if (f_close(&fp)!=FR_OK || !own_card() || rc!=FR_OK || n!=amount) goto done;
    if (own_read(kind,b->dst,&other_disk)!=1 || other_disk.seq!=disk.seq ||
        other_disk.n!=disk.n || memcmp(other_disk.tag,disk.tag,16)) goto done;
    b->seq=disk.seq;b->dst^=1;b->loaded=1;b->status=DISK_OK;b->dirty=0;b->retry=0;
    if (kind==KEEP_RX) pref_pending=0;
#if BI_OWNER_BENCH
    if (kind==KEEP_RX) pending_language=0;
#endif
    own_commits[kind]++;
    ok=1;
done:
    if (!ok && !b->blocked) b->status=own_card()?DISK_ERROR:DISK_CARD;
    if (kind==KEEP_WLAN) { crypto_wipe(&disk,sizeof disk);crypto_wipe(&other_disk,sizeof other_disk); }
    uint32_t us=rt_us_now()-t0;
    if (us>own_worst_us) own_worst_us=us;
    log_printf("TF: %s %s seq %u (%u us)",keep_name[kind],ok?"saved":"not saved",b->seq,us);
    return ok;
}
static int own_fill(const char *line,int want)
{
    /* A missing default is insert-only. Avoid rescanning the entire
     * settings text inside set_line while filling the first snapshot. */
    if (!line || len<0 || (unsigned)len>CFG_MAX) return -1;
    int n=0;
    while (n<31 && line[n] && line[n]!='=') n++;
    if (!n || line[n]!='=') return -1;
    if (own_kind(line,n)!=want || find(line,n)>=0) return 0;
    int end=n+1;
    while (end<O705_SETTING_MAX && line[end]) {
        if ((unsigned char)line[end]<32 || (unsigned char)line[end]>126) return -1;
        ++end;
    }
    if (end==O705_SETTING_MAX || (unsigned)(end+1)>CFG_MAX-(unsigned)len) return -1;
    memcpy(text+len,line,end);
    len+=end;
    text[len++]='\n';
    text[len]=0;
    return 0;
}
static int own_default(const char *line) {return own_fill(line,KEEP_RX);}
static int own_link_default(const char *line) {return own_fill(line,KEEP_WLAN);}
static int own_complete(void)
{
    /* Complete a first snapshot without sending control commands, changing
     * the active configuration or replacing earlier operator preferences. */
    if (!pending_init || !rad_state_ready || set_editing()) return 1;
    if (owner_fill_settings(own_default)) {
        banks[KEEP_RX].status=DISK_ERROR;return 0;
    }
    pending_init=0;
    banks[KEEP_RX].dirty=1;
    banks[KEEP_RX].changed=ms_now();
    return 1;
}
static void own_poll(void)
{
    if (!own_card() || tx_rx_busy() || bl_confirm_result == -100 || set_editing()) return;
#if BI_OWNER_BENCH
    /* Never defer own_flush() at shutdown. Only idle autosave waits for RX. */
    if (pending_language && ov_dmr_playback()) return;
#endif
    uint32_t now=ms_now();
    if (pending_init && app_home_shown && rad_state_ready && now>=8000u && now-banks[KEEP_RX].changed>=1800u) {
        if (own_complete()) app_state_save(eepcfg_lazy_put);
        return;
    }
    for (int i=KEEP_N-1;i>=0;i--) {
        struct keep_bank *b=banks+i;
        if (!b->dirty || b->blocked || now-b->changed<(i?850u:1800u) ||
            (b->retry && now-b->tried<12000u)) continue;
        (void)own_commit(i);
        return;
    }
}
static int own_flush(void)
{
    if (!own_card()) return O705_ESTATE;
    int err=0;
    if (set_editing()) return O705_EBUSY;
    if (!own_complete()) return O705_EIO;
    if (!banks[KEEP_MEM].loaded && owner_mem_available()) owner_mem_changed();
    for (int i=0;i<KEEP_N;i++) if (banks[i].dirty && !own_commit(i)) err=1;
    return err?O705_EIO:O705_OK;
}
int owner_storage_status(int net)
{
    if (!own_card()) return DISK_CARD;
    return (unsigned)net<KEEP_N?banks[net].status:DISK_ERROR;
}
int owner_restored(void) { return banks[KEEP_RX].loaded; }

static const char *const ui_keys[] = {
    "bilang","bitheme","bisface","bibl","biaf","bift","bismetr","bisdial"
};
/* Previous versions stored small preferences separately. Import them exactly
 * once into RAM, without modifying the old files. After a successful save,
 * the single archive alone is sufficient to restore this build. */
static void own_import(void)
{
    for (unsigned i=0;i<sizeof ui_keys/sizeof *ui_keys;i++) {
        char kv[O705_SETTING_MAX]={0};
        int n=snprintf_(kv,sizeof kv,"%s",ui_keys[i]);
        if (!bi_pref_legacy(kv,sizeof kv) || !owner_pref_valid(kv)) continue;
        if (set_line(kv,n,kv+n+1,(int)strlen(kv+n+1))==O705_OK) own_imported++;
    }
}
int owner_pref_get(char *kv,int cap)
{
    if (streq(kv,"bistore")) {
        snprintf_(kv,cap,"bistore=%d%d%d%d%d",owner_storage_status(0),owner_storage_status(1),
                  cal_from_eeprom()!=0,cal_touch_from_eeprom()!=0,owner_storage_status(2));
        return 1;
    }
    if (streq(kv,"bicard")) {
        snprintf_(kv,cap,"bicard=%d",bi_card_present()!=0);
        return 1;
    }
    for (unsigned i=0;i<sizeof ui_keys/sizeof *ui_keys;i++) if (streq(kv,ui_keys[i])) {
        int o=find(kv,(int)strlen(kv));
        if (!own_card() || pref_pending) snprintf_(kv,cap,"%s=ram",ui_keys[i]);
#if BI_OWNER_BENCH
        else if (pending_language && streq(kv,"bilang")) snprintf_(kv,cap,"bilang=queued");
#endif
        else if (o<0) snprintf_(kv,cap,"%s=none",ui_keys[i]);
        else {
            int n=line_end(o)-o;
            if (n>=cap) return 0;
            memcpy(kv,text+o,n);kv[n]=0;
        }
        return 1;
    }
    return 0;
}
int owner_pref_put(const char *kv)
{
    int detail;
    if (!own_card() || banks[KEEP_RX].blocked) return -O705_EIO;
    if (eepcfg_put(kv,&detail)!=O705_OK) return -O705_EIO;
    if (!banks[KEEP_RX].loaded) banks[KEEP_RX].dirty=1;
#if BI_OWNER_BENCH
    /* eepcfg_put has staged the selected language in the ordinary RAM snapshot.
       Keep both the dirty bit and retry policy; only readback clears the queue. */
    if (banks[KEEP_RX].dirty && ov_dmr_playback() &&
        (streq(kv,"bilang=en") || streq(kv,"bilang=zh"))) {
        pending_language=1;
        return 1;
    }
#endif
    if (pending_init && app_home_shown && rad_state_ready && !set_editing()) {
        if (!own_complete()) return -O705_EIO;
        app_state_save(eepcfg_lazy_put);
    }
    if (banks[KEEP_RX].dirty && !own_commit(KEEP_RX)) { pref_pending=1; return -O705_EIO; }
    pref_pending=0;
    return 1;
}
int owner_capture(void)
{
    app_state_save(eepcfg_lazy_put);
    if (own_imported && !banks[KEEP_RX].loaded) banks[KEEP_RX].dirty=1;
    return own_flush();
}
