/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "../../modules/ownvoice/voice.h"

/* No address, gate or RF controls cross this interface. A consumer can only
 * reserve the stream for a normal, local PTT checked separately by tx.c. */
enum { OV_IDLE, OV_LOAD, OV_READ, OV_READY, OV_TX, OV_INVALID, OV_FAULT, OV_PATH };
struct ov_display {
    struct voice_info rx;
    uint32_t hz, encoded, last_ms;
    int mode, state;
};
extern struct ov_display ov_status;
/* Decoded receive PCM only. Kept out of voice_config so a volume
 * adjustment cannot restart a codec or disturb a pending PTT. */
enum { OV_GAIN_STEPS=7, OV_GAIN_DEFAULT=2, OV_GAIN_DB=3 };
extern unsigned ov_gain_step;
/* Disjoint from DMR even when a mode is selected remotely. An unset
 * source or talkgroup disables TX and leaves the demodulator running. */
extern struct voice_config ov_direct[2];
extern volatile int ov_claim, ov_bad;
void ov_request(int mode,uint32_t hz,const struct voice_config *cfg,int share);
int ov_open(int mode,uint32_t hz,const struct voice_config *cfg);
int ov_match(int fm,uint32_t hz);
int ov_iq(const int32_t *iq,int n);
void ov_poll(void);
void ov_fault(void);
void ov_rx_lost(void);
int ov_apath(void);
void ov_flush(void);
int ov_seed_second(void);
int ov_rx_diag(char *out,int cap);
/* Internal resident diagnostics only. No module or saved-state ABI change. */
enum { OVT_IQ, OVT_PULL, OVT_PLAY, OVT_LOOP, OVT_N };
struct ov_timing {
    struct { uint32_t calls, peak, slow; } stage[OVT_N];
    uint32_t check, taken, last;
};
extern struct ov_timing ov_time;
void ov_time_add(int stage,uint32_t us);
void rx_voice_scope(void);

#if BI_USB_ONESHOT
int owner_debug_active(void);
int owner_mic_policy(void);
int owner_mic_ready(void);
int owner_mic_edge(void);
int owner_debug_set(int on);
void owner_debug_voice(int mode);
void owner_debug_power(int pct);
unsigned owner_usb_base(void);
enum usb_test_phase { UB_OFF, UB_WAIT, UB_OK, UB_READY, UB_RUN };
unsigned owner_usb_request(void);
int owner_usb_phase(void);
int owner_usb_confirm(uint32_t id);
void owner_usb_cancel(uint32_t id);
int owner_usb_home(void);
int owner_usb_match(unsigned dv,unsigned pct,unsigned mode,uint32_t hz);
int owner_local_match(unsigned dv,unsigned pct,unsigned mode,uint32_t hz);
unsigned owner_usb_mode(void);
unsigned owner_usb_pct(void);
void owner_usb_console(const char *args,char *reply,int cap);
#endif
