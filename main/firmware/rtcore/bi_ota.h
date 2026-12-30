/* GPL-3.0-or-later. IC-705 bridge ABI 1. Download-only application feed.
 * No on-device configuration for a feed, trusted key, host or destination.
 * The link-time provider must verify Ed25519 using an embedded public key.
 * Absent that provider this component cannot initiate network or card I/O.
 * A transport certificate alone never authorizes an application. */
#ifndef BI_OTA_H
#define BI_OTA_H
#include <stdint.h>
struct bi_ota_feed {
    const char *repo; /* owner/repo on github.com, *our* application releases */
    int (*verify)(const void *message, uint32_t length, const uint8_t signature[64]); /* exactly 1 on success */
};
const struct bi_ota_feed *bi_ota_source(void) __attribute__((weak));

/* Signed, little-endian wire format. Ship the compressed bytes and the module
 * directory+data contiguously, without any destination addresses or extra
 * sections. The descriptor is the Boot 0.1.0 tools/open705_bridge/lite.inc
 * contract. The two blobs' lengths and SHA-256 digests are covered by sig.
 * This revision deliberately does not support arbitrary data/RADE blobs. */
struct bi_cache {
    uint8_t magic[8], region, slot, abi, encoding;
    uint32_t load, entry, raw, packed, tail, items;
    char tag[16], build[16];
    uint8_t stream_sha[32], ram_sha[32], tail_sha[32];
    uint8_t reserved[88];
    uint32_t crc;
};
/* Signed magic O705UP01 = stable, O705BT01 = opt-in Beta.
 * Cache and the Boot ABI are deliberately identical for both channels. */
struct bi_manifest {
    uint8_t magic[8], kind, layout, mod_abi, mod_minor;
    uint32_t min_boot;
    struct bi_cache cache;
    char modules[12][12];
    uint8_t sig[64];
};
_Static_assert(sizeof(struct bi_cache) == 256, "Boot descriptor");
_Static_assert(sizeof(struct bi_manifest) == 480, "application envelope");
#endif
