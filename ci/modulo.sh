#!/bin/bash
# Compila o módulo de kernel da dupla exposição e confere a estrutura. Uso: ci/modulo.sh SAIDA
# O kernel da câmera só aceita poucos tipos de ligação; qualquer outro é recusado aqui.
set -euo pipefail
S=$1; P=arm-linux-gnueabi
cd "$(dirname "$0")/../nucleo/dupla"
mkdir -p "$S"
for f in motor modulo; do
    $P-gcc-12 -std=gnu11 -march=armv7-a -marm -mfloat-abi=soft -mword-relocations -mno-unaligned-access \
        -Os -ffreestanding -fno-builtin -fno-pic -fno-common -fno-stack-protector \
        -fno-tree-loop-distribute-patterns -fno-unwind-tables -fno-asynchronous-unwind-tables \
        -Wall -Wextra -Werror -Wframe-larger-than=1024 -c $f.c -o "$S/$f.o"
done
$P-as -march=armv7-a -o "$S/meta.o" meta.S
$P-ld -r -o "$S/zvu_dupla.ko" "$S/motor.o" "$S/modulo.o" "$S/meta.o"
rm "$S"/*.o
K=$S/zvu_dupla.ko
$P-readelf -rW "$K" | awk '$3 ~ /^R_ARM/ {print $3}' | sort | uniq -c
RUINS=$($P-readelf -rW "$K" | awk '$3 ~ /^R_ARM/ && $3 !~ /^R_ARM_(ABS32|CALL|JUMP24)$/ {print $3}' | sort -u)
[ -z "$RUINS" ] || { echo "ligação não aceita: $RUINS"; exit 1; }
FALTAM=$($P-nm -u "$K" | awk '{print $2}' | sort | tr '\n' ' ')
echo "vem do kernel: $FALTAM"
[ "$FALTAM" = "__aeabi_uidiv kallsyms_lookup_name " ] || { echo "dependência inesperada"; exit 1; }
[ "$($P-readelf -SW "$K" | grep -o 'this_module.*' | grep -oE '00013c')" = 00013c ] || { echo "struct module errada"; exit 1; }
if $P-objdump -d "$K" | grep -E '\b(v(ldr|str|mov|push|pop)|fld|fst)'; then echo "usa ponto flutuante"; exit 1; fi
# Fecho que o núcleo confere antes de carregar, contra cópia cortada ou corrompida.
python3 - "$K" <<'FIM'
import pathlib, sys, zlib
p = pathlib.Path(sys.argv[1]); d = p.read_bytes()
p.write_bytes(d + b"ZVU1" + zlib.crc32(d).to_bytes(4, "little"))
FIM
wc -c "$K"
