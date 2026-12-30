/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
#define VOICE_ABI 1u
enum voice_mode { VOFF, VDMR, VYSF, VDS, VP25, VNX };
struct voice_info {
    uint32_t active, kind, source, target, code, format, frames, failed, memory, dropped;
    char call[12];
};
struct voice_config {
    uint32_t id,group;
    union {
        struct { uint8_t color,slot,dgid,filter; };
        struct { uint16_t access,profile; }; /* P25 NAC or NXDN RAN, explicit profile */
    };
    char call[12],dest[12];
};
_Static_assert(sizeof(struct voice_config)==36,"voice ABI 1");
static inline int direct_valid(int mode,const struct voice_config *q)
{
    if (!q || q->profile!=mode || !q->id || !q->group || q->group>=65535u) return 0;
    if (mode==VNX) return q->id<65535u && q->access<64u;
    if (mode==VP25) return q->id<0xfffffcu && q->access<=4095u && q->access!=0xf7e && q->access!=0xf7f;
    return 0;
}
struct voice_api {
    unsigned abi;
    int (*start)(int mode);
    void (*receive)(const int16_t *disc48, int n);
    int (*voice9)(const uint8_t *bytes);
    int (*pull)(int16_t *pcm, int n);
    void (*read)(struct voice_info *v);
    int (*encode)(const int16_t *pcm160, uint8_t *b9);
    void (*iq)(const int32_t *iq12, int pairs);
    int (*tx_start)(const struct voice_config *config);
    int (*tx_frame)(const int16_t *pcm160);
    int (*samples)(int16_t *hz, int max);
    int (*finish)(void);
    void (*policy)(const struct voice_config *config);
};
