#ifndef BOOT31_JOURNAL_H
#define BOOT31_JOURNAL_H
#include <stdint.h>
typedef struct {
    uint32_t seq,stage,epoch,slot;
    uint8_t reqhash[32],old[32],next[32],token[16];
    uint32_t crc;
} Root;
_Static_assert(sizeof(Root)==132,"Boot31 journal");
#define B31_PAIR 0x18003fc0u /* 16 bytes tag then 32 bytes worker SHA256 */
#define B31_TAG "O705JR01J140ABI1"
#define B31_SECTOR(seq) (0xbf1000u+(((seq)&1u)<<12))
#define B31_XIP(off) ((const uint8_t *)(uintptr_t)(0x18000000u+(off)))
int boot31_read(Root *out); /* -1 invalid/unpaired, 0 pristine, 1 valid */
int boot31_grant(const Root *auth); /* 1 durable, 0 failed */
int boot31_prove(const Root *trial); /* 1 durable, 0 failed */
int boot31_persist(const Root *root, int proof); /* private NOR backend */
#endif
