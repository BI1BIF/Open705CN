#!/usr/bin/env bash
# Offline transport sanity check. No radio, RF source or FPGA board required.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
cd "$here/rtl"
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
verilator --cc --exe --build -j 4 -Wno-fatal --Mdir "$tmp/obj" --top-module sim -I. \
    -CFLAGS '-std=c++17 -UNDEBUG' "$here/sim.sv" ic705_core.v atv_luma.v scope_ddc.v \
    nco.v cic_dec.v cic_var.v wide_rx.v fir_dec.v ddc.v fm_disc.v wfm_rx.v "$here/sim.cpp"
dd if=/dev/zero of="$tmp/in.adc" bs=2688 count=273 status=none
for color in 0 1; do
    for sid in 1 2 3 4; do
        echo "color=$color sound=$sid"
        "$tmp/obj/Vsim" "$tmp/in.adc" "$tmp/out" 7 61 25436000 "$color" "$sid" 0
        test "$(wc -c <"$tmp/out")" -eq 3840
        test "$(wc -c <"$tmp/out.level")" -eq 240
    done
done
