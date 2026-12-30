__attribute__((optimize("O2"))) static uint32_t lzss(uint8_t *dst, const uint8_t *src, uint32_t csz, uint32_t osz)
{
    const uint8_t *end = src + csz;
    uint32_t out = 0, flags = 0;
    uint32_t next_draw=32768;
    while (out < osz) {
        if(out>=next_draw){
            progress_bytes(out,osz);
            next_draw+=32768;
        }
        flags >>= 1;
        if (!(flags & 0x100u)) {
            if (src >= end) break;
            flags = *src++ | 0xFF00u;
        }
        if (flags & 1u) {
            if (src >= end) break;
            dst[out++] = *src++;
        } else {
            if (end - src < 2) break;
            uint32_t pos = src[0] | ((uint32_t)(src[1] & 0xF0u) << 4), len = (src[1] & 0x0Fu) + 3u;
            src += 2;
            /* The window starts at 0xFEE and is initially zero. A reference
             * to its current write offset points 4096 bytes back. Reading the
             * output in order also handles overlapping references. */
            uint32_t distance = 1u + ((0xFEEu + out - pos - 1u) & 0xFFFu);
            if (len > osz - out) len = osz - out;
            uint32_t stop = out + len;
            while (out < stop && out < distance) dst[out++] = 0;
            while (out < stop) {
                dst[out] = dst[out - distance];
                out++;
            }
        }
    }
    return out;
}

