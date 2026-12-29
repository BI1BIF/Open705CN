/* open705 - rade_bpf_process() for the Cortex-A9 in NEON (GitHub issue #6, docs/FREEDV_RADE.md section 15). GPL-3.0-or-later.
 *
 * rade_c 5f4b682 (main/rade/rade_c/src/rade_bpf.c, BSD-2-Clause) filters in blocks of RADE_BPF_CHUNK samples over a contiguous
 * window, so that "the compiler vectorizes on its own". GCC does not vectorize float loops for ARMv7 NEON without
 * -funsafe-math-optimizations (NEON flushes denormals), and the firmware's flags do not allow that, so on the A9 upstream's block loop
 * is as slow as the old one. This file is upstream's function with the FIR loop written in NEON intrinsics; upstream's own is
 * compiled beside it as rade_bpf_process_c (main/rade/rade.mk) and stays the reference: module RADEB compares the two bit for bit.
 *
 * Bit for bit: every output lane keeps upstream's order, y[i] = ((0 + h[0] x0) + h[1] x1) + ..., a VMUL then a VADD per tap (no
 * fused multiply-add: the A9 has none, -ffp-contract=off). NEON flushes denormals to zero; the firmware runs VFP with FZ set too
 * (the FPSCR of the main loop and the modules), so the scalar code does the same. The mixers stay upstream's scalar loops. */
#include "config.h"
#include <string.h>
#include <arm_neon.h>
#include "rade_bpf.h"
#include "rade_dsp.h"

void rade_bpf_process(rade_bpf *bpf, RADE_COMP *y, const RADE_COMP *x, int n)
{
    const int ntap = bpf->ntap;
    RADE_COMP phase = bpf->phase;
    const RADE_COMP phase_inc = bpf->phase_inc;
    float *win_re = bpf->win_re, *win_im = bpf->win_im;
    float *ph_re = bpf->ph_re, *ph_im = bpf->ph_im;
    float *yb_re = bpf->yb_re, *yb_im = bpf->yb_im;
    const float *h = bpf->h;

    for (int off = 0; off < n; off += RADE_BPF_CHUNK) {
        const int len = (n - off < RADE_BPF_CHUNK) ? n - off : RADE_BPF_CHUNK;
        int i = 0;

        memcpy(win_re, bpf->mem_re, sizeof(float) * (ntap - 1));
        memcpy(win_im, bpf->mem_im, sizeof(float) * (ntap - 1));
        for (int j = 0; j < len; j++) {                 /* (upstream: mix down, x read before any y of the block is written) */
            phase = rade_cmul(phase, phase_inc);
            ph_re[j] = phase.real;
            ph_im[j] = phase.imag;
            win_re[ntap - 1 + j] = x[off + j].real * phase.real - x[off + j].imag * phase.imag;
            win_im[ntap - 1 + j] = x[off + j].real * phase.imag + x[off + j].imag * phase.real;
        }

        /* FIR: 8 outputs at a time, 4 accumulators, the taps in upstream's order */
        for (; i + 8 <= len; i += 8) {
            const float *pr = &win_re[ntap - 1 + i], *pi = &win_im[ntap - 1 + i];
            float32x4_t r0 = vdupq_n_f32(0.0f), r1 = r0, m0 = r0, m1 = r0;
            for (int k = 0; k < ntap; k++) {
                const float32x4_t hk = vdupq_n_f32(h[k]);
                r0 = vaddq_f32(r0, vmulq_f32(hk, vld1q_f32(pr - k)));
                r1 = vaddq_f32(r1, vmulq_f32(hk, vld1q_f32(pr - k + 4)));
                m0 = vaddq_f32(m0, vmulq_f32(hk, vld1q_f32(pi - k)));
                m1 = vaddq_f32(m1, vmulq_f32(hk, vld1q_f32(pi - k + 4)));
            }
            vst1q_f32(&yb_re[i], r0); vst1q_f32(&yb_re[i + 4], r1);
            vst1q_f32(&yb_im[i], m0); vst1q_f32(&yb_im[i + 4], m1);
        }
        for (; i < len; i++) {                          /* the block's last len % 8 outputs: upstream's scalar loop */
            float ar = 0.0f, ai = 0.0f;
            for (int k = 0; k < ntap; k++) {
                ar += h[k] * win_re[ntap - 1 + i - k];
                ai += h[k] * win_im[ntap - 1 + i - k];
            }
            yb_re[i] = ar; yb_im[i] = ai;
        }

        for (int j = 0; j < len; j++) {                 /* mix back up: y = y_bb * conj(phase) */
            y[off + j].real = yb_re[j] * ph_re[j] + yb_im[j] * ph_im[j];
            y[off + j].imag = yb_im[j] * ph_re[j] - yb_re[j] * ph_im[j];
        }
        memcpy(bpf->mem_re, &win_re[len], sizeof(float) * (ntap - 1));
        memcpy(bpf->mem_im, &win_im[len], sizeof(float) * (ntap - 1));
    }
    {   /* (upstream: keep |phase| at 1; the same expression, 1.0 a double) */
        float phase_mag = rade_cabs(phase);
        phase = rade_cscale(phase, 1.0 / phase_mag);
    }
    bpf->phase = phase;
}
