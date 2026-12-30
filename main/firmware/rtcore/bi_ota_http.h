/* GPL-3.0-or-later. Transport only, extracted from sq6emm/open705 v0.12
 * rtcore/ota.c (30599e056d0e). No release parser, updater or reboot code.
 * Smaller redirect allowlist. A fresh request is mandatory after interruption.
 * Close a TLS socket even if cancelled between its option-setting steps. */
#include "ota_ca.inc"

#define GH_API      "api.github.com"
#if BI_LAN_OWNER
#define GH_WEB "open705.lan:17051"
#elif defined(BI_LAN_REPLAY)
/* Only in an isolated owner bench using an independent temporary signing key.
 * No DNS, redirection, or fallback to/from the public GitHub transport. */
#define GH_WEB "192.168.1.77:17051"
#else
#define GH_WEB "github.com"
#endif
#define OTA_SUITES  ((1u << 16) | (1u << 17) | (1u << 8) | (1u << 12) | (1u << 13))   /* ECDHE-RSA-AES128/256-GCM, ECDHE-RSA-AES128-SHA256,
                                                                                         * RSA-AES128/256-GCM: what all three hosts accept
                                                                                         * (openssl, 2026-12-24); no SHA-1 CBC (refused) */
#define CA_GH       "/cert/open705/usertrust_rsa.der"
#define CA_LE       "/cert/open705/isrg_root_x1.der"
#define DNS_MS      6000u
#define CONN_MS     25000u                  /* TCP + the TLS handshake (RSA 4096 roots: the module needs seconds) */
#define IDLE_MS     20000u                  /* no byte for this long = the connection is lost */
#define MAX_REDIR   4
static int up(char c) { return c >= 'A' && c <= 'Z'; }
static int dig(char c) { return c >= '0' && c <= '9'; }
static int hexd(char c) { return dig(c) || (c >= 'a' && c <= 'f'); }
static char lc(char c) { return up(c) ? (char)(c + 32) : c; }
static int starts(const char *s, const char *p) { while (*p) if (*s++ != *p++) return 0; return 1; }
static int ends(const char *s, const char *e) { int a = (int)strlen(s), b = (int)strlen(e); return a >= b && streq(s + a - b, e); }
static void cpy(char *d, int cap, const char *s) { int i = 0; for (; s[i] && i < cap - 1; i++) d[i] = s[i]; d[i] = 0; }
#define OTA_RAM __attribute__((section(".rings"), aligned(8)))
/* ================================================================ one HTTPS GET in steps */
enum { H_IDLE, H_DNS, H_CONN, H_SEND, H_HEAD, H_BODY, H_DONE, H_FAIL };
enum { CH_SIZE, CH_EXT, CH_DATA, CH_CR, CH_TRAIL, CH_END };
typedef int (*sink_fn)(const uint8_t *p, int n);           /* the body's bytes: < 0 = stop (the reason in H.why) */
static struct {
    uint8_t st, redirs, chunked, ch, ca_alt, api, net_err;
    int sd;
    char host[48], path[1536];
    uint32_t ip, t, t_act, range;
    char req[1800]; int rlen, rpos;
    char line[1600]; int ll; uint8_t ltrunc, gotstat;
    int status; int64_t clen; uint32_t got, chunk_left, cr_start, cr_total; uint8_t has_cr;
    char loc[1600]; uint8_t has_loc;
    int rl_remaining; uint32_t rl_reset;
    int tls;                                /* sl_Connect's status of the last connection */
    uint8_t dns_try; uint32_t t_retry;      /* 20261225: the DNS lookup tried again (a failed one, twice, 2 s apart) */
    uint8_t cs;                             /* H_CONN's step: 0 the date, 1 the CA files, 2 the TLS socket, 3 sl_Connect awaited */
    struct wli_tls ts;
    const char *why;
    sink_fn sink;
} H OTA_RAM;                                /* (ota_init: zeroed, sd = -1) */
#define RX_ASK 512                          /* bytes asked of the module a receive (one short SPI message, ~6 ms on RSPI1) */
#define FB_FLUSH 8192                       /* the card gets 8 kB writes, each in a main-loop pass of its own */
static uint8_t rb[RX_ASK] OTA_RAM;
static uint8_t fbuf[FB_FLUSH + 1024] OTA_RAM;
static int fbn;
static uint8_t date_set; static uint32_t date_t;   /* 20261225: the module's date set since its power-up, when (again after 6 h) */
static uint8_t ca_written;                  /* both CA files on the module since it was powered up (wlansvc_sta_up dropped = again) */

static int host_ok(const char *h)
{
    return streq(h, GH_WEB) || streq(h, "release-assets.githubusercontent.com");
}
static const char *ca_for(const char *h, int alt)
{
    int le = ends(h, ".githubusercontent.com");
    return (le ^ alt) ? CA_LE : CA_GH;
}
static void h_close(void)
{
    if (H.sd >= 0) { if (wli_up()) wli_close(H.sd); H.sd = -1; }
    if (H.ts.st) { if (wli_up()) wli_close(H.ts.sd); H.ts.st = 0; }
}
static void h_fail(const char *why, int net) { h_close(); H.why = why; H.net_err = (uint8_t)net; H.st = H_FAIL; log_printf("ota: %s: %s", H.host, why); }
#if BI_LAN_OWNER
#include "bi_lan.h"
#endif
static int h_start(const char *host, const char *path, uint32_t range, sink_fn sink)
{
    if (!host_ok(host) || strlen(host) >= sizeof H.host || strlen(path) >= sizeof H.path) return -1;
    h_close();
    cpy(H.host, sizeof H.host, host); cpy(H.path, sizeof H.path, path);
    H.range = range; H.sink = sink; H.redirs = 0; H.ca_alt = 0; H.why = 0; H.net_err = 0; H.api = streq(host, GH_API);
    H.st = H_DNS; H.t = 0; H.ip = 0; H.cs = 0; H.dns_try = 0; H.t_retry = 0;
#if BI_LAN_OWNER
    if (!streq(host,GH_WEB) || !starts(path,"/open705/")) return -1;
    if (ends(path,".BID")) {
        if (!lan_valid(lan_peer)) return -1;
        H.st=H_CONN; H.ip=lan_peer;
    } else if (!ends(path,".BIM")) return -1;
#elif defined(BI_LAN_REPLAY)
    if (!streq(host,GH_WEB) || !starts(path,"/simulated/bi-ota/releases/download/open705-")) return -1;
    H.st = H_CONN; H.ip = 0xc0a8014du;
#endif
    return 0;
}
static struct wli_fsw caw;                  /* the CA file being written, one module command a pass */
static uint8_t ca_i;
static int ca_step(void)                    /* WLI_AGAIN = more, 0 = both files on the module, < 0 = failed */
{
    int r;
    if (ca_written) return 0;
    if (!caw.name) { memset(&caw, 0, sizeof caw); caw.name = ca_i ? CA_LE : CA_GH; caw.data = ca_i ? ca_isrg_x1 : ca_usertrust_rsa;
                     caw.len = ca_i ? (int)sizeof ca_isrg_x1 : (int)sizeof ca_usertrust_rsa; }
    r = wli_fs_step(&caw);
    if (r == WLI_AGAIN) return r;
    if (r < 0) { log_printf("ota: CA file %s not written: %s (%d)", caw.name, wli_errstr(r), r); caw.name = 0; ca_i = 0; return r; }
    caw.name = 0;
    if (++ca_i < 2) return WLI_AGAIN;
    ca_i = 0; ca_written = 1;
    log_printf("ota: the pinned roots written to the module (%s %u bytes, %s %u bytes)", CA_GH, (unsigned)sizeof ca_usertrust_rsa, CA_LE, (unsigned)sizeof ca_isrg_x1);
    return 0;
}
static void civil(uint32_t unix_s, uint32_t v[6])           /* year, month, day, hour, min, sec (H. Hinnant's civil_from_days, as utc.c) */
{
    int32_t z = (int32_t)(unix_s / 86400u) + 719468, era = z / 146097, doe = z - era * 146097, yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    int32_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153;
    uint32_t r = unix_s % 86400u, mo = (uint32_t)(mp < 10 ? mp + 3 : mp - 9);
    v[0] = (uint32_t)(yoe + era * 400 + (mo <= 2)); v[1] = mo; v[2] = (uint32_t)(doy - (153 * mp + 2) / 5 + 1);
    v[3] = r / 3600u; v[4] = r / 60u % 60u; v[5] = r % 60u;
}
static int build_req(void)
{
    char rg[40];
    rg[0] = 0;
    if (H.range) snprintf_(rg, sizeof rg, "Range: bytes=%u-\r\n", H.range);
    for (const char *q = H.path; *q; q++) if ((uint8_t)*q <= ' ' || (uint8_t)*q >= 0x7F) return -1;     /* (no header injection) */
    H.rlen = snprintf_(H.req, sizeof H.req, "GET %s HTTP/1.1\r\nHost: %s\r\nUser-Agent: open705/%s\r\nAccept: %s\r\n%sAccept-Encoding: identity\r\n%sConnection: close\r\n\r\n",
                       H.path, H.host, FW_VERSION, H.api ? "application/vnd.github+json" : "*/*", H.api ? "X-GitHub-Api-Version: 2022-11-28\r\n" : "", rg);
    H.rpos = 0;
    return H.rlen < (int)sizeof H.req - 1 ? 0 : -1;
}
static int ieq_pfx(const char *l, const char *k)             /* l starts with k (lower case), case-insensitive */
{
    while (*k) if (lc(*l++) != *k++) return 0;
    return 1;
}
static const char *hv(const char *l, const char *k)          /* "Key: value" -> value */
{
    if (!ieq_pfx(l, k)) return 0;
    l += strlen(k);
    while (*l == ' ' || *l == '\t') l++;
    return l;
}
static uint32_t u32_of(const char *s) { uint32_t v = 0; while (dig(*s)) v = v * 10u + (uint32_t)(*s++ - '0'); return v; }
static void head_line(void)
{
    const char *v;
    H.line[H.ll] = 0;
    if (!H.gotstat) {
        H.gotstat = 1;
        if (starts(H.line, "HTTP/1.") && H.line[8] == ' ' && dig(H.line[9]) && dig(H.line[10]) && dig(H.line[11])) H.status = (int)u32_of(H.line + 9);
        else H.status = -1;
        return;
    }
    if ((v = hv(H.line, "content-length:"))) H.clen = dig(*v) ? (int64_t)u32_of(v) : -1;
    else if ((v = hv(H.line, "transfer-encoding:"))) { for (const char *q = v; *q; q++) if (ieq_pfx(q, "chunked")) H.chunked = 1; }
    else if ((v = hv(H.line, "location:"))) { if (H.ltrunc) H.has_loc = 2; else { cpy(H.loc, sizeof H.loc, v); H.has_loc = 1; } }
    else if ((v = hv(H.line, "content-range:"))) {                 /* bytes a-b/total */
        if (ieq_pfx(v, "bytes ")) { const char *q = v + 6; H.cr_start = u32_of(q); while (dig(*q)) q++; if (*q == '-') { q++; while (dig(*q)) q++; }
                                    if (*q == '/') { H.cr_total = u32_of(q + 1); H.has_cr = 1; } }
    }
    else if ((v = hv(H.line, "x-ratelimit-remaining:"))) H.rl_remaining = (int)u32_of(v);
    else if ((v = hv(H.line, "x-ratelimit-reset:"))) H.rl_reset = u32_of(v);
}
static int body(const uint8_t *p, int n)                    /* the de-chunked body to the sink: 1 = the body ended, 0 = more, < 0 = stop */
{
    int i = 0;
    if (!H.chunked) {
        if (H.clen >= 0 && (int64_t)H.got + n > H.clen) { H.why = "extra data"; return -1; }
        if (n > 0) { if (H.sink(p, n) < 0) return -1; H.got += (uint32_t)n; }
        return H.clen >= 0 && (int64_t)H.got >= H.clen;
    }
    while (i < n) {
        char c = (char)p[i];
        switch (H.ch) {
        case CH_SIZE:
            if (hexd(lc(c))) { if (H.chunk_left > 0x0FFFFFFFu) { H.why = "chunked encoding: chunk too long"; return -1; }
                               H.chunk_left = H.chunk_left * 16u + (uint32_t)(dig(c) ? c - '0' : lc(c) - 'a' + 10); i++; break; }
            if (c == ';' || c == ' ') { H.ch = CH_EXT; i++; break; }
            if (c == '\r') { i++; break; }
            if (c == '\n') { i++; H.ch = H.chunk_left ? CH_DATA : CH_TRAIL; H.ll = 0; break; }
            H.why = "chunked encoding: bad chunk size"; return -1;
        case CH_EXT: if (c == '\n') { H.ch = H.chunk_left ? CH_DATA : CH_TRAIL; H.ll = 0; } i++; break;
        case CH_DATA: {
            int k = n - i;
            if ((uint32_t)k > H.chunk_left) k = (int)H.chunk_left;
            if (H.sink(p + i, k) < 0) return -1;
            H.got += (uint32_t)k; H.chunk_left -= (uint32_t)k; i += k;
            if (!H.chunk_left) H.ch = CH_CR;
            break; }
        case CH_CR: if (c == '\n') H.ch = CH_SIZE; i++; break;
        case CH_TRAIL:                       /* trailer lines until an empty one */
            if (c == '\n') { if (H.ll == 0) { H.ch = CH_END; return 1; } H.ll = 0; }
            else if (c != '\r') H.ll++;
            i++; break;
        default: return 1;
        }
    }
    return 0;
}
static void __attribute__((unused)) redirect(void)
{
    char *u = H.loc, *s;
    int hl;
    h_close();
    if (H.has_loc != 1) { h_fail(H.has_loc ? "redirect: the address is too long" : "redirect without an address", 0); return; }
    if (++H.redirs > MAX_REDIR) { h_fail("too many redirects", 0); return; }
    if (!starts(u, "https://")) { h_fail("redirect to an address that is not https", 0); return; }
    u += 8;
    for (s = u; *s && *s != '/'; s++) { }
    hl = (int)(s - u);
    if (hl < 1 || hl >= (int)sizeof H.host || *s != '/') { h_fail("redirect: no host", 0); return; }
    memcpy(H.host, u, (size_t)hl); H.host[hl] = 0;
    for (int i = 0; i < hl; i++) H.host[i] = lc(H.host[i]);
    if (!host_ok(H.host)) { log_printf("ota: redirect to %s refused", H.host); h_fail("redirect to a host that is not GitHub's", 0); return; }
    if (strlen(s) >= sizeof H.path) { h_fail("redirect: the address is too long", 0); return; }
    cpy(H.path, sizeof H.path, s);
    H.api = 0; H.ca_alt = 0; H.cs = 0;
    H.st = H_DNS; H.t = 0; H.dns_try = 0; H.t_retry = 0;
}
static int cert_err(int st) { return st == -688 || st == -342 || st == -343 || st == -346 || st == -468 || st == -454 || st == -456; }
static const char *tls_text(int st)
{
    switch (st) {
    case -453: return "TLS: the server was NOT verified - refused";
    case -461: return "TLS: certificate date check failed (the time?)";
    case -688: case -342: case -346: case -468: return "TLS: the server certificate is not signed by a pinned root";
    case -722: return "TLS: the certificate is not for this host";
    case -340: case -370: return "TLS: handshake failed (no common protocol / cipher)";
    case -467: return "TLS: a certificate of the chain is revoked";
    case -454: case -456: return "TLS: the root certificate file on the module is missing / bad";
    case -462: return "TLS: handshake timed out";
    case -111: return "connection refused";
    default: return "TLS: connect failed";
    }
}
static void h_step(void)
{
    uint32_t now = ms_now();
    int r;
    switch (H.st) {
    case H_DNS:
#if BI_LAN_OWNER
        lan_find(now); return;
#else
        if (!H.t) {
            if (H.t_retry && now - H.t_retry < 2000u) return;     /* (a failed lookup: the next try 2 s later) */
            H.t_retry = 0;
            r = wli_dns_start(H.host, &H.ip);
            if (r == WLI_E_BUSY) return;
            if (r < 0) { log_printf("ota: DNS lookup: %s (%d)", wli_errstr(r), r); h_fail("DNS lookup not sent", 1); return; }
            H.t = ms_stamp_of(now);
            if (r == 1) { H.st = H_CONN; H.t = 0; }
            return;
        }
        r = wli_dns_poll(&H.ip);
        if (r == WLI_AGAIN) { if (now - H.t > DNS_MS) h_fail("DNS: no answer", 1); return; }
        if (r < 0) {
            if (H.dns_try < 2) {            /* 20261225 (the radio): a lookup fails now and then and the next one answers */
                H.dns_try++; H.t = 0; H.t_retry = ms_stamp_of(now);
                log_printf("ota: DNS lookup of %s: %s (%d), again in 2 s", H.host, wli_errstr(r), r);
                return;
            }
            log_printf("ota: DNS lookup of %s: %s (%d)", H.host, wli_errstr(r), r);
            h_fail("DNS: name not found", 1); return;
        }
        H.st = H_CONN; H.t = 0;
        return;
#endif
    case H_CONN:
#if BI_LAN_OWNER || defined(BI_LAN_REPLAY)
#if BI_LAN_OWNER
        if (!lan_valid(H.ip)) { h_fail("LAN subnet changed",1); return; }
#endif
        if (!H.cs) {
            H.sd=wli_tcp_open();
            if (H.sd<0 || wli_connect_start(H.sd,H.ip,17051)<0) { h_fail("LAN connect",1); return; }
            H.t=ms_stamp_of(now); H.cs=1; return;
        }
        r=wli_connect_poll(H.sd);
        if (r==WLI_AGAIN) { if(now-H.t>CONN_MS) h_fail("LAN timeout",1); return; }
        if (r || build_req()<0) { h_fail("LAN request",1); return; }
        H.st=H_SEND; H.t_act=now; return;
#endif
        if (H.cs == 0) {                    /* the module's date (certificate validity), one command */
            struct o705_utc u; uint32_t v[6];
            if (!api_utc_get(&u)) { h_fail("the time is not known (GPS / NTP): certificates cannot be checked", 0); return; }
            if (date_set && now - date_t < 6u * 3600u * 1000u) { H.cs = 1; return; }   /* 20261225: the module keeps its date while powered:
                                                             * set once per power-up (and every 6 h), not before every connection (~86 ms a time) */
            civil(u.unix_s, v);
            if ((r = wli_date_set(v)) < 0) { log_printf("ota: module date not set: %s (%d)", wli_errstr(r), r); h_fail("the module's date could not be set", 1); return; }
            date_set = 1; date_t = now;
            H.cs = 1;
            return;
        }
        if (H.cs == 1) {                    /* the pinned roots on the module (once per power-up of it), one file command a pass */
            r = ca_step();
            if (r == WLI_AGAIN) return;
            if (r < 0) { h_fail("the root certificates could not be written to the module", 1); return; }
            memset(&H.ts, 0, sizeof H.ts);
            H.ts.ca = ca_for(H.host, H.ca_alt); H.ts.host = H.host; H.ts.suites = OTA_SUITES;
            H.cs = 2;
            return;
        }
        if (H.cs == 2) {                    /* the TLS socket and its options, one command a pass */
            r = wli_tls_step(&H.ts);
            if (r == WLI_AGAIN) return;
            if (r < 0) { log_printf("ota: TLS socket: %s (%d, option %u)", wli_errstr(r), r, H.ts.opt); h_fail("no TLS socket", 1); return; }
            H.sd = H.ts.sd;
            if (H.ts.no_store) log_printf("ota: the module refused SL_SO_SECURE_DISABLE_CERTIFICATE_STORE (older service pack): its catalog is checked too");
            if ((r = wli_connect_start(H.sd, H.ip, 443)) < 0) { h_fail("connect not sent", 1); return; }
            H.t = ms_stamp_of(now); H.cs = 3;
            return;
        }
        r = wli_connect_poll(H.sd);
        if (r == WLI_AGAIN) { if (now - H.t > CONN_MS) h_fail("connect / TLS handshake: no answer in 25 s", 1); return; }
        H.tls = r;
        if (r != 0) {
            log_printf("ota: %s:443 with %s: sl_Connect %d", H.host, ca_for(H.host, H.ca_alt), r);
            if (cert_err(r) && !H.ca_alt) {                         /* (the other pinned root, once) */
                h_close(); H.ca_alt = 1; H.cs = 2; memset(&H.ts, 0, sizeof H.ts);
                H.ts.ca = ca_for(H.host, 1); H.ts.host = H.host; H.ts.suites = OTA_SUITES;
                log_printf("ota: trying the other pinned root");
                return;
            }
            h_fail(tls_text(r), r == -111 || r == -462);
            return;
        }
        log_printf("ota: TLS 1.2 to %s verified (%s)", H.host, ca_for(H.host, H.ca_alt));
        if (build_req() < 0) { h_fail("request too long", 0); return; }
        H.st = H_SEND; H.t_act = now;
        return;
    case H_SEND:
        if (!wli_send_room()) { if (now - H.t_act > IDLE_MS) h_fail("send: no module buffer", 1); return; }
        r = wli_send(H.sd, H.req + H.rpos, H.rlen - H.rpos > 512 ? 512 : H.rlen - H.rpos);   /* (512 a pass: a short SPI message) */
        if (r < 0) { h_fail("send failed", 1); return; }
        H.rpos += r; H.t_act = now;
        if (H.rpos >= H.rlen) {
            H.st = H_HEAD; H.ll = 0; H.ltrunc = 0; H.gotstat = 0; H.status = 0; H.clen = -1; H.chunked = 0; H.ch = CH_SIZE; H.chunk_left = 0;
            H.got = 0; H.has_loc = 0; H.has_cr = 0; H.cr_start = H.cr_total = 0; H.rl_remaining = -1; H.rl_reset = 0;
        }
        return;
    case H_HEAD: case H_BODY: {
        uint32_t c0 = ccnt_read();
        for (int k = 0; k < 4 && H.st != H_FAIL && H.st != H_DONE; k++) {          /* up to 4 receives of 512 bytes a pass while under ~6 ms */
            if (k && (ccnt_read() - c0) / (CPU_HZ / 1000u) >= 6u) return;
            if (fbn >= FB_FLUSH) return;    /* (the card write first: ota_poll does it in a pass of its own) */
            int i = 0;
            r = wli_recv_n(H.sd, rb, RX_ASK);
            if (r == WLI_E_AGAIN) { if (now - H.t_act > IDLE_MS) h_fail("no data for 20 s (connection lost)", 1); return; }
            if (r < 0) { h_fail("receive failed (connection lost)", 1); return; }
            H.t_act = now;
            if (r == 0) {                   /* the server closed */
                if (H.st == H_BODY && !H.chunked && H.clen < 0) { H.st = H_DONE; h_close(); return; }
                log_printf("ota: closed by the server after %u body bytes (status %d, length %d, chunked %u, chunk state %u, %u left)", H.got, H.status, (int)H.clen, H.chunked, H.ch, H.chunk_left);
                h_fail(H.st == H_HEAD ? "the server closed before the answer" : "the connection ended before the end of the file", 1);
                return;
            }
            if (H.st == H_HEAD) {
                for (; i < r; i++) {
                    char c = (char)rb[i];
                    if (c == '\n') {
                        if (H.ll == 0 || (H.ll == 1 && H.line[0] == '\r')) { i++; H.st = H_BODY; break; }
                        if (H.line[H.ll - 1] == '\r') H.ll--;
                        head_line(); H.ll = 0; H.ltrunc = 0;
                    } else if (H.ll < (int)sizeof H.line - 1) H.line[H.ll++] = c; else H.ltrunc = 1;
                }
                if (H.st != H_BODY) continue;
                /* the head is complete */
                if (H.status == 301 || H.status == 302 || H.status == 303 || H.status == 307 || H.status == 308) {
#if BI_LAN_OWNER || defined(BI_LAN_REPLAY)
                    h_fail("LAN redirect denied",0);
#else
                    redirect();
#endif
                    return; }
                if ((H.status == 403 || H.status == 429) && H.rl_remaining == 0) {
                    static char w[72]; uint32_t v[6];
                    civil(H.rl_reset, v);
                    snprintf_(w, sizeof w, "GitHub rate limit (60 an hour): try again after %02u:%02u UTC", v[3], v[4]);
                    h_fail(w, 0); return;
                }
                if (H.status != 200) { static char w[40]; snprintf_(w, sizeof w, "HTTP status %d", H.status); h_fail(w, H.status >= 500); return; }
                if (H.has_cr) { h_fail("partial response", 0); return; }
                if (H.status == 200 && H.range) { log_printf("ota: the server ignored the range: from byte 0 again"); H.range = 0; if (H.sink(0, -1) < 0) { h_fail(H.why ? H.why : "restart refused", 0); return; } }
            }
            if (i < r) {
                int e = body(rb + i, r - i);
                if (e < 0) { h_fail(H.why ? H.why : "stopped", 0); return; }
                if (e > 0) { H.st = H_DONE; h_close(); return; }
            } else if (H.st == H_BODY && !H.chunked && H.clen == 0) { H.st = H_DONE; h_close(); return; }

        }
        return; }
    default: return;
    }
}
