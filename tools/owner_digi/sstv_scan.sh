#!/bin/bash
set -eu
src=$(realpath "$(dirname "$0")/../..")
cd "$src"
mkdir -p evidence/digi
gcc -std=gnu11 -O3 -Wall -Wextra -Imain/firmware/dg -Imain/digi/include tools/owner_digi/sstv_scan.c main/firmware/dg/{dgx_img,dgx_sstv}.c -lm -o evidence/digi/scan
cd evidence/digi
./scan
