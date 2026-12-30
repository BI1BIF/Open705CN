/* open705 product firmware - the pictures of the image decoders to the SD card (20261218, O705_MSG_IMG_SAVE, docs/API.md). GPL-3.
 * The application's SSTV / WEFAX decoder (main/firmware/dg) hands over a finished RGB565 picture in its arena; this writes it as an
 * uncompressed 24-bit BMP \OPEN705\IMG\<prefix><nnnn>.BMP (nnnn the first free number) in the background: the name search, the
 * header and then a few rows each main-loop pass (BMP rows bottom-up, padded to 4 bytes), so no pass is long (the watchdog,
 * rtcore/tick.c late_tick). In-chip only: the address must lie in the decoder arena (an external session is refused, extport.c). */
#include "rt.h"
#include "api.h"
#include "fatfs/ff.h"

#define ARENA_LO 0x20700000u
#define ARENA_HI 0x20900000u
#define ROWS_PASS 4u

static struct {
    uint8_t  st;                                   /* 0 idle, 1 find a name, 2 write rows, 3 close */
    uint16_t w, h, y, num;
    uint32_t addr, t0, saved, failed;
    char     prefix[6], path[40];
    int      album;
    uint32_t epoch;
    FIL      f;
} S;
uint32_t imgsave_us_max;                           /* (tests) the longest imgsave_poll */

int imgsave_cmd(const struct o705_img_save *m)
{
    uint32_t i, bytes = (uint32_t)m->w * m->h * 2u;
    int album=!memcmp(m->prefix,"HIST",4);
    if (album) {
        uint32_t epoch;
        memcpy(&epoch,m->prefix+4,4);
        if(epoch!=api_album_epoch)return O705_ESTATE;
        if(m->w!=320 || m->h!=240 || S.st || !sd_mounted){api_album_status=-2;return O705_EBUSY;}
    }
    if (S.st) return O705_EBUSY;
    if (!sd_mounted) return O705_ESTATE;
    if (!m->w || !m->h || m->w > 2048u || m->h > 2048u || m->addr < ARENA_LO || m->addr + bytes > ARENA_HI || (m->addr & 1u)) return O705_EINVAL;
    for (i = 0; i < (album?4u:5u) && m->prefix[i]; i++) {
        char c = m->prefix[i];
        if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))) return O705_EINVAL;
        S.prefix[i] = c;
    }
    if (!i) return O705_EINVAL;
    S.prefix[i] = 0;
    S.w = m->w; S.h = m->h; S.addr = m->addr; S.y = 0; S.num = 1; S.t0 = ms_now();
    S.album=album; S.epoch=api_album_epoch;
    if(album){f_mkdir("/IC-705");f_mkdir("/IC-705/Picture");}
    else {f_mkdir("/OPEN705"); f_mkdir("/OPEN705/IMG");}
    S.st = 1;
    return O705_OK;
}

static void put32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }
static void fail(const char *what, int fr)
{
    log_printf("img: %s not saved: %s (FatFs %d)", S.path, what, fr);
    if (S.st >= 2) f_close(&S.f);
    if(S.album && S.epoch==api_album_epoch)api_album_status=-2;
    S.st = 0; S.failed++;
}

void imgsave_poll(void)
{
    uint32_t t0, stride;
    if (!S.st) return;                              /* (idle: nothing, not even the clock) */
    t0 = rt_us_now(); stride = ((uint32_t)S.w * 3u + 3u) & ~3u;
    if(S.album) {
        /* J140 sstv-archive.h bitmap_header. Never truncate an owner's slot,
         * even after a failed stat or after losing the card. */
        static const uint8_t hd[66]={
            0x42,0x4d,0x42,0x58,0x02,0,0,0,0,0,66,0,0,0,40,0,0,0,
            0x40,1,0,0,0x10,0xff,0xff,0xff,1,0,16,0,3,0,0,0,0,0x58,2,0,
            0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
            0,0xf8,0,0,0xe0,7,0,0,0x1f,0,0,0};
        int fr;UINT wr;
        if(S.epoch!=api_album_epoch){fail("receiver exited",0);return;}
        if(S.st==1) {
            snprintf_(S.path,sizeof S.path,"/IC-705/Picture/SSTV%04u.BMP",S.num);
            fr=f_open(&S.f,S.path,FA_WRITE|FA_CREATE_NEW);
            if(fr==FR_EXIST){if(++S.num>8){fail("album full",fr);api_album_status=-3;}return;}
            if(fr!=FR_OK){fail("open",fr);return;}
            S.st=2;fr=f_write(&S.f,hd,sizeof hd,&wr);
            if(fr!=FR_OK || wr!=sizeof hd){fail("header",fr);return;}
        } else if(S.st==2){
            fr=f_write(&S.f,(const void *)(S.addr+640u*S.y),2560u,&wr);
            if(fr!=FR_OK || wr!=2560u){fail("rows",fr);return;}
            S.y+=4;if(S.y==240)S.st=3;
        } else {
            fr=f_close(&S.f);S.st=0;
            if(fr!=FR_OK){S.failed++;api_album_status=-2;}
            else{S.saved++;api_album_status=S.num;}
        }
    } else if (S.st == 1) {                                /* one name a pass: the first free number */
        FILINFO fi;
        snprintf_(S.path, sizeof S.path, "/OPEN705/IMG/%s%04u.BMP", S.prefix, S.num);
        if (f_stat(S.path, &fi) == FR_OK) { if (++S.num > 9999u) fail("no free number", 0); return; }
        {
            uint8_t hd[54]; UINT wr; int fr;
            memset(hd, 0, sizeof hd);
            hd[0] = 'B'; hd[1] = 'M'; put32(hd + 2, 54u + stride * S.h); put32(hd + 10, 54u);
            put32(hd + 14, 40u); put32(hd + 18, S.w); put32(hd + 22, S.h); hd[26] = 1; hd[28] = 24;
            put32(hd + 34, stride * S.h); put32(hd + 38, 2835u); put32(hd + 42, 2835u);
            fr = f_open(&S.f, S.path, FA_WRITE | FA_CREATE_ALWAYS);
            if (fr != FR_OK) { fail("open", fr); return; }
            S.st = 2;
            fr = f_write(&S.f, hd, sizeof hd, &wr);
            if (fr != FR_OK || wr != sizeof hd) { fail("header", fr); return; }
        }
    } else if (S.st == 2) {                         /* rows, bottom-up */
        static uint8_t row[ROWS_PASS * (2048u * 3u + 4u)];
        uint32_t k, x, n = 0;
        UINT wr; int fr;
        for (k = 0; k < ROWS_PASS && S.y < S.h; k++, S.y++) {
            const uint16_t *p = (const uint16_t *)(S.addr + (uint32_t)(S.h - 1u - S.y) * S.w * 2u);
            uint8_t *o = row + n;
            for (x = 0; x < S.w; x++) {
                uint16_t c = p[x];
                o[3u * x] = (uint8_t)((c << 3) | ((c >> 2) & 7u));                  /* B */
                o[3u * x + 1u] = (uint8_t)(((c >> 3) & 0xFCu) | ((c >> 9) & 3u));    /* G */
                o[3u * x + 2u] = (uint8_t)(((c >> 8) & 0xF8u) | (c >> 13));          /* R */
            }
            for (x = S.w * 3u; x < stride; x++) o[x] = 0;
            n += stride;
        }
        fr = f_write(&S.f, row, n, &wr);
        if (fr != FR_OK || wr != n) { fail("write", fr); return; }
        if (S.y >= S.h) S.st = 3;
    } else {
        int fr = f_close(&S.f);
        S.st = 0;
        if (fr != FR_OK) { S.failed++; log_printf("img: %s not saved: close (FatFs %d)", S.path, fr); }
        else { S.saved++; log_printf("img: saved %s (%ux%u, %u ms)", S.path, S.w, S.h, ms_now() - S.t0); }
    }
    t0 = rt_us_now() - t0;
    if (t0 > imgsave_us_max) imgsave_us_max = t0;
}
