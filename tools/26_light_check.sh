#!/bin/bash
# Local, offline mock tests of idle.c, adc_irq, api_ambient, h_backlight and sub_backlight.
set -eu
cd "$(dirname "$0")/.."
dst=$(mktemp -d)
trap 'rm -f "$dst/26_light_wire.inc" "$dst/test"; rmdir "$dst"' EXIT
python3 - "$dst/26_light_wire.inc" <<'PY'
from pathlib import Path
import sys
rt=Path('main/firmware/rtcore/rtcore.c').read_text()
tx=Path('main/drivers/subcpu.c').read_text()
cw=Path('main/firmware/rtcore/cw.c').read_text()
allow=tx[tx.index('const uint8_t sub_stock_thresholds'):tx.index('static int wait_flag(')]
sensor=cw[cw.index('#define ADC '):cw.index('#define STBCR3 ')] + cw[cw.index('static int adc_irq(int ch) '):cw.index('void cw_irq(')]
Path(sys.argv[1]).write_text("""struct cmd { const uint8_t *p; };
#include "sub_diag.h"
#define SUB_OK 0
int sub_fw_open=0;
int hmi_sub_ok=1;
uint8_t tx_bl_level=60;
int sub_link_dead(void);
int sub_tx(const uint8_t *,int);
""" +allow+tx[tx.index("int sub_backlight("):tx.index("static int mode(", tx.index('int sub_backlight('))]+'#if BI_OWNER\n'+rt[rt.index('int idle_bl_level=60;'):rt.index('static int h_led')]+sensor)
PY
gcc -fno-builtin -g -O2 -fsanitize=undefined -fno-sanitize-recover=all -Werror=implicit-function-declaration -DBI_OWNER=1 -I"$dst" -Imain/firmware/{app,api,dg,fdv} -Imain/common -Imain/drivers tools/26_light_check.c -o "$dst/test"
"$dst/test"
