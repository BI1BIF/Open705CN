#!/usr/bin/env bash
# Offline ARM objects only. Run from a clean public checkout, without a radio.
set -euo pipefail
cd "$(dirname "$0")/.."
for tool in make python3 arm-none-eabi-gcc arm-none-eabi-ar; do
    command -v "$tool" >/dev/null || { echo "Missing $tool" >&2; exit 1; }
done
out=build/cn-source
mkdir -p "$out"
# New path for each run: the upstream Makefile has generated headers and
# does not track every include. Never mix old objects with a new checkout.
work=$(mktemp -d "$out/objects.XXXXXXXX")
trap 'rm -rf -- "$work"' EXIT
# The CN sources share declarations under the J140 profile. These flags
# compile the relevant translation units only. Never link or sign a target.
make -C main/firmware -f ../../tools/cn-source.mk -j"${JOBS:-4}" \
    B="../../$work" TX_BUILD=1 EEP_WRITE_ENABLE=0 FW_VERSION=1.11.54 \
    BI_OWNER=1 BI_OWNER_BENCH=1 BI_USB_ONESHOT=1 BI_FIELD31=1 \
    BI_TRUST_RELEASE=1 BI_CHANNEL_BETA=1 cn-objects
arm-none-eabi-ar t "$work/libopen705cn.a" > "$work/objects.txt"
for member in atv625.o radio.o menu.o rx.o view.o owner_voice.o sdhi.o; do
    grep -Fxq "$member" "$work/objects.txt"
done
mkdir -p "$out/tf-card/OPEN705/WALL"
cp tf-card/OPEN705/WALL/SCOPE.BMP "$out/tf-card/OPEN705/WALL/"
mv "$work/libopen705cn.a" "$work/objects.txt" "$out/"
printf 'Compiled %s objects into %s/libopen705cn.a (not flashable).\n' "$(wc -l < "$out/objects.txt")" "$out"
