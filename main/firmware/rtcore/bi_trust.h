/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef BI_TRUST_H
#define BI_TRUST_H
#include "bi_ota.h"

/* One main-loop owner at a time. Keep feed, manifest and the private 8-byte
 * aligned scratch buffer stable and untouched until completion or cancel.
 * At least 8192 bytes are required. Pass the same pointers on every poll.
 * Returns -1 while pending, 0 on failure and exactly 1 on success. */
int bi_trust_step(const struct bi_ota_feed *feed, const struct bi_manifest *manifest,
                  void *scratch, unsigned bytes);
void bi_trust_cancel(void);
#endif
