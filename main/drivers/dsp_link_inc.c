/* open705 diagnostic firmware - the IF-DSP command link and its receive-only word guard
 * (main/probes/audio_common/dsplink.c, unchanged) compiled into this image by inclusion. A file of its own:
 * its register macros (SPCR, SPDR8, ...) collide with those of main/probes/dsp_common/dspfpga.h. */
#include "../probes/audio_common/dsplink.c"

#if BI_OWNER_BENCH
/* Only after a valid C6 RX header. The IF-DSP already owns the bus and its
 * entire 252-byte DMA is armed. This path must never issue a status poll
 * (80000000) mid-payload. Header and two pads stay on the normal path. */
int dl_scope40_word(uint32_t *w)
{
    if (!dl_hsk0()) return DL_E_NOREPLY;
    gap(5);
    if (!dl_hsk0()) return DL_E_NOREPLY;
    int r = xfer(0xFFFFFFFFu, w);
    gap(r == DL_OK ? 16 : 160);
    return r;
}
#endif
