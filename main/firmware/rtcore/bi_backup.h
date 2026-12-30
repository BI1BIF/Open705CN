/* GPL-3.0-or-later. A read-only view of the active Open705 bank. */
#ifndef BI_BACKUP_H
#define BI_BACKUP_H
#include <stdint.h>
#include "fatfs/ff.h"

#define BI_BACKUP_TOTAL (2u * 0x5f0000u) /* write, then compare */

/* A read-only card-detect check. The caller must also compare sd_swaps. */
int bi_card_present(void);

/* After the package is closed and verified, lend one closed FIL and an
 * aligned buffer (at least 4096 bytes) exclusively until done or cancelled.
 * The caller owns power checks, SD exclusion, timeout and cancellation.
 * NULL means in progress. Only poll returning "backed" means success. */
const char *bi_backup_begin(char region, char slot, FIL *file, uint8_t *scratch, unsigned cap);
const char *bi_backup_poll(uint32_t *done);
void bi_backup_cancel(void);
#if defined(BI_FLOW_LAB) || defined(BI_LAN_REPLAY) || defined(BI_FIELD31)
const uint8_t *bi_backup_digest(void);
#endif
#endif
