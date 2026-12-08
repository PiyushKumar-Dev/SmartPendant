#!/bin/bash
# Size report for a SmartPendant build folder, computed from section addresses.
#
# Why not just `arm-none-eabi-size`: its Berkeley "bss" column also counts the
# 512 byte ._user_heap_stack reserve (interrupt stack) and its "data" column
# counts .init_array/.fini_array, which live in flash. The RAM figure that
# matters (CLAUDE.md "RAM is full") is what is left between the end of that
# reserve and the end of RAM.
#
# Usage (inside WSL): tools/sp_size.sh <build-dir-name>     e.g. build-release
set -u
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
ELF="$ROOT/$1/SmartPendant.elf"
RAM_START=$((0x20000000)); RAM_END=$((0x20020000)); FLASH_LEN=524288
[ -f "$ELF" ] || { echo "no $ELF"; exit 1; }
arm-none-eabi-size --format=berkeley "$ELF" | sed "s#$ROOT/##"
sec() { arm-none-eabi-size -A -d "$ELF" | awk -v s="$1" '$1==s{print $2, $3}'; }
read -r data_sz data_addr < <(sec .data)
read -r bss_sz bss_addr < <(sec .bss)
read -r uhs_sz uhs_addr < <(sec ._user_heap_stack)
read -r text data < <(arm-none-eabi-size --format=berkeley "$ELF" | awk 'NR==2{print $1, $2}')
static_end=$((bss_addr + bss_sz))
reserve_end=$((uhs_addr + uhs_sz))
heap=$(arm-none-eabi-nm -S -t d "$ELF" | awk '$4=="ucHeap"{print $2+0}')
echo ".data=$data_sz  .bss=$bss_sz  ._user_heap_stack(reserve)=$uhs_sz  ucHeap(FreeRTOS heap, inside .bss)=${heap:-?}"
echo "FLASH used (text+data) = $((text + data)) of $FLASH_LEN ($((FLASH_LEN - text - data)) free)"
echo "RAM static (.data+.bss) = $((static_end - RAM_START)) of $((RAM_END - RAM_START)); free above the 512 B stack reserve = $((RAM_END - reserve_end)) bytes"
