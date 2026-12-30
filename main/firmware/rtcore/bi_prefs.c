/* Original per-preference files remain readable for migration and rollback.
 * BI_OWNER writes only its consolidated profile. Other targets retain
 * their own alternating-record writer. */
#include "rt.h"
#include "fatfs/ff.h"
int sd_put_busy(const char *path);

struct pref { uint32_t id, seq, value, check; };
struct pref_store { const char *path[2]; uint32_t id, max; };
/* Sidecar preserves .35 rollback: that reader rejects unknown keys in KEEP_RX. */
/* .38 validates every KEEP_RX key and would reject the whole station
 * archive on rollback. Keep this one new preference in alternating files. */
/* 105 quarter-hour offsets each. One atomic pair, not part of .38 KEEP_RX. */
static const struct pref_store timezone_pair={{"/OPEN705/BITZO0.CFG","/OPEN705/BITZO1.CFG"},0x315A5442,11024};
static const struct pref_store click = {{"/OPEN705/BITAP0.CFG","/OPEN705/BITAP1.CFG"},0x31505442,2021};
static const struct pref_store voice_gain = {{"/OPEN705/BIVGA0.CFG","/OPEN705/BIVGA1.CFG"},0x31475642,6};
/* Per-protocol ID and target (group + NAC/RAN). No TX permissions.
 * Legacy readers reject unknown keys in KEEP_RX on rollback. */
static const struct pref_store direct_pref[]={
    {{"/OPEN705/BIPID0.CFG","/OPEN705/BIPID1.CFG"},0x31495042,0xfffffb},
    {{"/OPEN705/BIPTG0.CFG","/OPEN705/BIPTG1.CFG"},0x31545042,0xffffffe},
    {{"/OPEN705/BINID0.CFG","/OPEN705/BINID1.CFG"},0x31494e42,0xfffe},
    {{"/OPEN705/BINTG0.CFG","/OPEN705/BINTG1.CFG"},0x31544e42,0x3ffffe},
};
static int valid_direct(const struct pref_store *s,unsigned x)
{
    if (x>s->max) return 0;
    if (s==direct_pref+1 && ((x>>16)==0xf7e || (x>>16)==0xf7f)) return 0;
    return (s!=direct_pref+1 && s!=direct_pref+3) || (x&65535u)<65535u;
}
/* Wall selection is separate from KEEP_RX so older builds can read it unchanged. */
static const struct pref_store wall = {{"/OPEN705/BIWAL0.CFG","/OPEN705/BIWAL1.CFG"},0x314c5742,599};
static const struct pref_store plan = {{"/OPEN705/BIPLN0.CFG","/OPEN705/BIPLN1.CFG"},0x314e5042,63};
static const struct pref_store language = { { "/OPEN705/BIUI0.CFG", "/OPEN705/BIUI1.CFG" }, 0x31495542, 1 };
static const struct pref_store theme    = { { "/OPEN705/BITH0.CFG", "/OPEN705/BITH1.CFG" }, 0x31485442, 21 };
static const struct pref_store face     = { { "/OPEN705/BISM0.CFG", "/OPEN705/BISM1.CFG" }, 0x314d5342, 1 };
/* BAF1. Indices 0..4 keep the SQ6EMM ordering, larger values are Hz.
   An invalid but intact newer record must not hide a valid older one. */
static const struct pref_store af = { { "/OPEN705/BIAF0.CFG", "/OPEN705/BIAF1.CFG" }, 0x31464142, O705_RX_HI_HZ };
static const struct pref_store ft = { { "/OPEN705/BIFT0.CFG", "/OPEN705/BIFT1.CFG" }, 0x31544642, 0x7ffff };
static const struct pref_store light = { { "/OPEN705/BIBL0.CFG", "/OPEN705/BIBL1.CFG" }, 0x314c4242, 0x7fffff };
static int light_valid(unsigned v)
{
    unsigned normal=v&127u, dim=(v>>7)&127u;
    return normal<=100 && dim && dim<=normal && ((v>>14)&15u)<12 && ((v>>18)&15u)<12;
}
static const struct pref_store dial     = { { "/OPEN705/BISD0.CFG", "/OPEN705/BISD1.CFG" }, 0x31445342, 2 };
static const struct pref_store meter    = { { "/OPEN705/BISF0.CFG", "/OPEN705/BISF1.CFG" }, 0x32465342, 3 };
static uint32_t guard(const struct pref *p) { return ~(p->id ^ p->seq ^ p->value); }
static int read_one(const struct pref_store *s, int slot, struct pref *p)
{
    FIL f; UINT n = 0;
    if (!sd_mounted || sd_put_busy(s->path[slot])) return -1;
    FRESULT r = f_open(&f, s->path[slot], FA_READ);
    if (r == FR_NO_FILE || r == FR_NO_PATH) return 0;
    if (r != FR_OK) return -1;
    int length_ok = f_size(&f) == sizeof *p;
    r = f_read(&f, p, sizeof *p, &n);
    if (f_close(&f) != FR_OK || r != FR_OK) return -1;
    return length_ok && n == sizeof *p && p->id == s->id && valid_direct(s,p->value) &&
           (s!=&plan || (p->value&6)!=6) && (s!=&af || p->value<5 || o705_rx_ok(p->value)) &&
           (s!=&light || light_valid(p->value)) && p->check == guard(p);
}
static int current(const struct pref_store *s, struct pref *p)
{
    struct pref b;
    int aok = read_one(s,0,p), bok = read_one(s,1,&b);
    if (aok < 0 || bok < 0) return -2;
    if (bok && (!aok || (int32_t)(b.seq - p->seq) > 0)) { *p = b; return 1; }
    return aok ? 0 : -1;
}
int bi_pref_legacy(char *kv, int cap)
{
    if(streq(kv,"bitap")){
        struct pref p; int slot=current(&click,&p);
        if(slot>=0)snprintf_(kv,cap,"bitap=%u",(unsigned)p.value);
        else snprintf_(kv,cap,"bitap=%s",slot==-1?"none":"ram");
        return 1;
    }
    if(streq(kv,"bitzo")){
        struct pref p;
        int found=current(&timezone_pair,&p);
        if(found>=0)snprintf_(kv,cap,"bitzo=%u",(unsigned)p.value);
        else snprintf_(kv,cap,"bitzo=%s",found==-1?"none":"ram");
        return 1;
    }
    if(!memcmp(kv,"bivp",4) && kv[4]>='0' && kv[4]<='3' && !kv[5]){
        struct pref p;
        char suffix=kv[4];
        int found=current(direct_pref+(suffix-'0'),&p);
        if(found>=0)snprintf_(kv,cap,"bivp%c=%u",suffix,(unsigned)p.value);
        else snprintf_(kv,cap,"bivp%c=%s",suffix,found==-1?"none":"ram");
        return 1;
    }
    if(streq(kv,"bivga")){
        struct pref p;
        int found=current(&voice_gain,&p);
        if(found>=0)snprintf_(kv,cap,"bivga=%u",(unsigned)p.value);
        else snprintf_(kv,cap,"bivga=%s",found==-1?"none":"ram");
        return 1;
    }
    if(streq(kv,"bipln") || streq(kv,"biwal")){
        struct pref p;
        int found=current(kv[2]=='w'?&wall:&plan,&p);
        if(found>=0)snprintf_(kv+5,cap-5,"=%u",(unsigned)p.value);
        else snprintf_(kv+5,cap-5,"=%s",found==-1?"none":"ram");
        return 1;
    }
    if (streq(kv,"bisface")) {
        struct pref p;
        int i=current(&meter,&p);
        /* v1.11.25 stored the mode and dial separately. Never migrate on
           read. Keep those files intact for a manual rollback. */
        if (i==-1) {
            i=current(&face,&p);
            if (i>=0 && p.value) {
                i=current(&dial,&p);
                if (i==-1) { i=0; p.value=1; }
                else if (i>=0) ++p.value;
            }
        }
        if (i>=0) snprintf_(kv,cap,"bisface=%u",(unsigned)p.value);
        else snprintf_(kv,cap,"bisface=%s",i==-1?"none":"ram");
        return 1;
    }
    if (streq(kv,"bicard")) { snprintf_(kv,cap,"bicard=%d",sd_mounted != 0); return 1; }
    const struct pref_store *s = streq(kv,"bibl") ? &light : streq(kv,"biaf") ? &af : streq(kv,"bift") ? &ft : streq(kv,"bitheme") ? &theme : streq(kv,"bismetr") ? &face :
                                 streq(kv,"bisdial") ? &dial : streq(kv,"bilang") ? &language : 0;
    if (!s) return 0;
    const char *key = s == &light ? "bibl" : s == &af ? "biaf" : s == &ft ? "bift" : s == &theme ? "bitheme" : s == &face ? "bismetr" : s == &dial ? "bisdial" : "bilang";
    struct pref p;
    int i = current(s,&p);
    if (s!=&language && i>=0) snprintf_(kv,cap,"%s=%u",key,(unsigned)p.value);
    else snprintf_(kv,cap,"%s=%s",key,i < 0 ? (i == -1 ? "none" : "ram") : p.value ? "zh" : "en");
    return 1;
}
static int pref_command(const char *kv, int apply)
{
    const struct pref_store *s;
    unsigned value;
    int direct=0;
    if(!memcmp(kv,"bivp",4) && kv[4]>='0' && kv[4]<='3' && kv[5]=='='){
        direct=1; s=direct_pref+(kv[4]-'0'); value=0;
        if(!kv[6])return -O705_EINVAL;
        for(int i=6;kv[i];i++){
            unsigned d=(unsigned)(kv[i]-'0');
            if(i>14 || d>9)return -O705_EINVAL;
            value=value*10+d;
        }
        if(!valid_direct(s,value))return -O705_EINVAL;
    } else if(!memcmp(kv,"bitzo=",6) || !memcmp(kv,"bitap=",6) || !memcmp(kv,"biwal=",6)){
        s=kv[2]=='w'?&wall:kv[3]=='a'?&click:&timezone_pair;value=0;
        if(!kv[6])return -O705_EINVAL;
        for(int i=6;kv[i];i++){
            unsigned d=(unsigned)(kv[i]-'0');
            if(i>10 || d>9)return -O705_EINVAL;
            value=value*10+d;
        }
        if(value>s->max)return -O705_EINVAL;
    } else if(!memcmp(kv,"bivga=",6)){
        s=&voice_gain;
        value=(unsigned)(kv[6]-'0');
        if(value>s->max || kv[7])return -O705_EINVAL;
    } else if(!memcmp(kv,"bipln=",6)){
        s=&plan;value=0;
        if(!kv[6])return -O705_EINVAL;
        for(int i=6;kv[i];++i){
            unsigned d=(unsigned)(kv[i]-'0');
            if(d>9 || i>7)return -O705_EINVAL;
            value=value*10+d;
        }
        if(value>63 || (value&6)==6)return -O705_EINVAL;
    } else if (!memcmp(kv,"bibl=",5) || !memcmp(kv,"bift=",5) || !memcmp(kv,"biaf=",5)) {
        if (!kv[5]) return -O705_EINVAL;
        s = kv[2]=='a' ? &af : kv[2]=='b' ? &light : &ft; value = 0;
        for (int j = 5; kv[j]; j++) {
            unsigned d = (unsigned)(kv[j]-'0');
            if (d > 9 || value > (s->max-d)/10u) return -O705_EINVAL;
            value = value * 10 + d;
        }
        if (s==&light && !light_valid(value)) return -O705_EINVAL;
        if (s==&af && value>=5 && !o705_rx_ok(value)) return -O705_EINVAL;
    } else if (!memcmp(kv,"bitheme=",8)) {
        s = &theme;
        value = (unsigned)(kv[8]-'0');
        if (value>9) return -O705_EINVAL;
        if (kv[9]) {
            unsigned last=(unsigned)(kv[9]-'0');
            if (!value || last>9 || kv[10]) return -O705_EINVAL;
            value=value*10+last;
        }
        if (value>s->max) return -O705_EINVAL;
    } else if (!memcmp(kv,"bisface=",8) && kv[8]>='0' && kv[8]<='3' && !kv[9]) {
        s = &meter;
        value = (unsigned)(kv[8]-'0');
    } else if (streq(kv,"bismetr=0") || streq(kv,"bismetr=1")) {
        s = &face;
        value = (unsigned)(kv[8]-'0');
    } else if (!memcmp(kv,"bisdial=",8) && kv[8]>='0' && kv[8]<='2' && !kv[9]) {
        s = &dial;
        value = (unsigned)(kv[8]-'0');
    } else if (streq(kv,"bilang=zh") || streq(kv,"bilang=en")) {
        s = &language;
        value = streq(kv,"bilang=zh");
    } else return 0;
    if (!apply) return 1;
#if BI_OWNER
    if(!direct && s!=&wall && s!=&plan && s!=&timezone_pair && s!=&voice_gain && s!=&click)return owner_pref_put(kv);
#endif
    struct pref p, test; FIL f; UINT n = 0;
    int i = current(s,&p);
    if (i == -2) return -O705_EIO;
    if (i >= 0 && p.value == value) return 1;
    p.id = s->id; p.seq = i < 0 ? 1 : p.seq + 1; p.value = value; p.check = guard(&p);
    int slot = i == 0 ? 1 : 0;
    if (f_open(&f,s->path[slot],FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) return -O705_EIO;
    int ok = f_write(&f,&p,sizeof p,&n) == FR_OK && n == sizeof p;
    if (f_close(&f) != FR_OK || !ok || read_one(s,slot,&test) != 1 ||
        p.seq != test.seq || p.value != test.value) return -O705_EIO;
    return 1;
}
int bi_pref_get(char *kv, int cap)
{
#if BI_OWNER
    if (owner_pref_get(kv,cap)) return 1;
#endif
    return bi_pref_legacy(kv,cap);
}
int bi_pref_put(const char *kv) { return pref_command(kv,1); }
int owner_pref_valid(const char *kv) { return pref_command(kv,0)==1; }
