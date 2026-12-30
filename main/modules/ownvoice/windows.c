/* SPDX-License-Identifier: GPL-3.0-or-later
 * Cold encoder initialization used to perform more than 50k trigonometric
 * evaluations on the I/O loop. Same coefficients, no extended watchdog. */
#include <stdint.h>
#include <string.h>
#include "mbe_speech_analysis.h"
static const uint32_t preset[]={
#include "windows.inc"
};
_Static_assert(sizeof(preset)==sizeof(struct mbe_analysis_tables),"regenerate windows.inc");
void owner_analysis_init(struct mbe_analysis_tables *tables)
{
    if (tables) memcpy(tables,preset,sizeof preset);
}
