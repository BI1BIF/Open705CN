#!/usr/bin/env python3
"""Emit the application-only SDHI translation unit to stdout.

Input is *only* sq6emm/open705 v0.12's unmodified main/bootloader/core/sdhi.c.
The bootloader compiles its original source. The application build separately
runs this tool in the build tree and compiles its output with SDHI_FAST=1.
"""
from hashlib import sha256
from pathlib import Path
import argparse
import sys

UPSTREAM = 'a1abceed1f734902d2fe0d2e5a3b7ff01b0a06b6371303b1fbc9cd0e682efe1c'

GUARD = """
#if !SDHI_FAST
#error "Application-only SDHI wrapper"
#endif
extern int sd_mounted;
/* Do not acknowledge either edge here. rtcore/sd.c owns removal, card
 * generation and re-mount. During the initial mount, soft reset itself
 * latches INSERTED. The first sd_card_poll() consumes that initial edge.
 * A low CD or a REMOVED edge always invalidates a ready transfer, even
 * after a rapid remove + insert with the level already high again. */
static int bi_media_changed(void)
{
    if (!sd_ready) return 0;
    uint16_t info = SD_INFO1;
    return !(info & I1_CD) || (info & I1_REM) || (sd_mounted && (info & I1_INS));
}

"""


def transform(raw):
    if sha256(raw).hexdigest() != UPSTREAM:
        raise ValueError('Unrecognized SDHI input. Review upstream changes before applying the application guard.')
    text = raw.decode('utf-8')

    def change(old, new):
        nonlocal text
        if text.count(old) != 1:
            raise ValueError('SDHI source context mismatch: '+repr(old))
        text = text.replace(old, new, 1)

    change('static int wait_info1(', GUARD + 'static int wait_info1(')
    change('        if (SD_INFO2 & I2_ERR) return -1;',
           '        if (bi_media_changed()) return -27;\n        if (SD_INFO2 & I2_ERR) return -1;')
    change('        uint16_t s = SD_INFO2;',
           '        uint16_t s = SD_INFO2;\n        if (bi_media_changed()) return -27;')
    change('    while (!(SD_INFO2 & I2_SCLKDIVEN)) if (!cap--) return -3;',
           '''    while (!(SD_INFO2 & I2_SCLKDIVEN)) {
        if (bi_media_changed()) return -27;
        if (!cap--) return -3;
    }
    if (bi_media_changed()) return -27;''')
    change('    if (r) { clear_err(); SD_INFO1 = (uint16_t)~I1_RESP; }',
           '    if (r && !bi_media_changed()) { clear_err(); SD_INFO1 = (uint16_t)~I1_RESP; }')
    change('        if (cmd(0x000D, rca << 16, 100) == 0',
           '        if (bi_media_changed()) return -27;\n        if (cmd(0x000D, rca << 16, 100) == 0')
    change('static void recover(void)\n{',
           'static void recover(void)\n{\n    if (bi_media_changed()) return;')
    change('        SD_STOP = 1; wait_info1(I1_ACC, 1000);',
           '        SD_STOP = 1; wait_info1(I1_ACC, 1000);\n        if (bi_media_changed()) return;')
    change('        int r = xfer(lba, buf, n, wr);',
           '''        if (bi_media_changed()) return fail(27);
        int r = xfer(lba, buf, n, wr);
        if (bi_media_changed()) return fail(27);''')
    change('            recover();\n            r = xfer(lba, buf, n, wr);',
           '''            recover();
            if (bi_media_changed()) return fail(27);
            r = xfer(lba, buf, n, wr);''')
    change('            if (r) { recover(); return r; }',
           '''            if (bi_media_changed()) return fail(27);
            if (r) { recover(); return r; }''')
    return '/* Generated application TU by tools/bi_sdhi.py from SHA-256 '+UPSTREAM+' */\n'+text


if __name__ == '__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source',type=Path,nargs='?',
                        default=Path(__file__).resolve().parents[1]/'main/bootloader/core/sdhi.c')
    try:
        sys.stdout.buffer.write(transform(parser.parse_args().source.read_bytes()).encode('utf-8'))
    except (OSError, ValueError) as error:
        parser.error(str(error))
