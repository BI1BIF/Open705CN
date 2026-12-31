#!/bin/bash
# Invoked only inside an isolated disposable checkout. No root access needed.
set -euo pipefail
test ! -e .git
test ! -e build
test "$(arm-none-eabi-gcc -dumpfullversion)" = 12.2.1
mkdir -p build/fonts_fw build/fw_owner
cp tools/j140/assets/cn.inc main/firmware/app/bi_font.inc
cp tools/j140/assets/ui_fonts.h build/fonts_fw/
python3 tools/owner_tx_dsp.py --write
python3 tools/bi_trust_config.py --public tools/owner_11122_public.pem --output build/fw_owner/bi_trust_config.h
make -s -C main/firmware -j4 B=../../build/fw_owner BUILD_ID=17b8b934d252 FW_VERSION=20261226v03 \
  EEP_WRITE_ENABLE=0 TX_BUILD=1 BI_OWNER_BENCH=1 BI_USB_ONESHOT=1 BI_CHANNEL_BETA=1 \
  BI_TRUST_RELEASE=1 BI_OWNER=1 BI_FIELD31=1 BI_LAN_OWNER=1
# The boot sources have a separate board support profile. Apply after the app.
cp -r research/boot/recovery r31
cp research/boot/core/rounds.S .
ln -s main/firmware/rtcore rtcore
cp -r main/bootloader/core upstream
cp -r research/boot/{core,start} main/bootloader/
cp -r research/boot/probes main/
cp build/fw_owner/bi_trust_config.h owner.h
python3 tools/icom_format.py hdr build/icom_hdr.bin JA
make -s -C main/bootloader/start
trust=BI_TRUST_RELEASE
arm-none-eabi-gcc -Os -mcpu=cortex-a9 -marm -mfloat-abi=soft -mno-unaligned-access -ffreestanding -nostdlib -fno-builtin -ffunction-sections -fdata-sections -fstack-usage -Irtcore -Irtcore/bi_trust_vendor/src -Iupstream/include -Iupstream -Imain/probes/common -D"$trust"=1 -include owner.h -Wl,--gc-sections,-Ttext=0x20200000,-e,run31 r31/worker.c r31/journal.c r31/driver.c rtcore/bi_trust.c r31/sha38.c rounds.S upstream/util.c -o worker.elf -lgcc
arm-none-eabi-objcopy -O binary worker.elf BIRESC.BIN
arm-none-eabi-nm worker.elf > worker.sym
arm-none-eabi-size worker.elf
make -s -C main/bootloader/core -j6 BUILD_ID=BridgeLab
