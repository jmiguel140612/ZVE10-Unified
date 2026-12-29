#!/bin/bash
# Carrega o binário com a glibc 2.11.3 ARM (a câmera usa 2.11.2), em emulação.
# Uso: ci/carregar.sh libzvu.so. Roda como root em contêiner descartável.
# Não reproduz o kernel nem o hardware da câmera.
set -euo pipefail
SO=$(readlink -f "$1")
AQUI=$(cd "$(dirname "$0")" && pwd)
T=$(mktemp -d)
R=$T/raiz
FW=30110_06.2026060501
CC=arm-linux-gnueabi-gcc-12
FALHAS=0

curl -fsSL --retry 5 -o "$T/libc6.deb" \
    https://archive.debian.org/debian/pool/main/e/eglibc/libc6_2.11.3-4_armel.deb
echo "4c564d8c9a84e3e4a1043d1a6e0077bf9c8f0f96eeb2883248c42bc03aa6e90e  $T/libc6.deb" | sha256sum -c -
mkdir -p "$R/usr/bin" "$R/tmp"
dpkg-deb -x "$T/libc6.deb" "$R"
cp "$(command -v qemu-arm-static)" "$R/qemu"
cp "$SO" "$R/libzvu.so"

$CC -march=armv7-a -marm -mfloat-abi=soft -O1 -fno-pie -no-pie -fno-builtin \
    -fno-stack-protector -nostdlib -o "$R/usr/bin/im.elf" "$AQUI/im_teste.c" \
    "$R/lib/libc.so.6" "$R/lib/ld-linux.so.3" -Wl,--dynamic-linker=/lib/ld-linux.so.3
cp "$R/usr/bin/im.elf" "$R/usr/bin/outro.elf"
# Controle: precisa de um símbolo que não existe. O carregador tem de recusar.
echo 'extern int zvu_nao_existe; int *p = &zvu_nao_existe;' > "$T/ruim.c"
$CC -march=armv7-a -mfloat-abi=soft -fPIC -shared -nostdlib -o "$R/ruim.so" "$T/ruim.c"

limpar() { rm -rf "$R/setting" "$R/tmp"; mkdir -p "$R/setting/zvu" "$R/tmp"; printf '%s\n' "$FW" > "$R/version.txt"; }
rodar() { # biblioteca programa segundos
    set +e
    SAIDA=$(chroot "$R" /qemu -cpu cortex-a9 ${1:+-E LD_PRELOAD=$1} "/usr/bin/$2" "$3" 2>&1); RC=$?
    set -e
}
igual() { # nome obtido esperado
    if [ "$2" = "$3" ]; then echo "ok      $1"; else echo "FALHOU  $1: [$2], esperado [$3]"; FALHAS=$((FALHAS + 1)); fi
}
contador() { cat "$R/setting/zvu/tentativas" 2>/dev/null || echo nada; }
diario() { tail -n1 "$R/tmp/zvu.log" 2>/dev/null || echo nada; }

limpar; rodar "" im.elf 0
igual "sem biblioteca" "$SAIDA/$RC" "vivo/7"
rodar /ruim.so im.elf 0
igual "controle: biblioteca ruim derruba o programa" "$([ "$RC" -ne 7 ] && echo sim)" sim

for i in 1 2 3; do
    rodar /libzvu.so im.elf 0
    igual "partida $i: programa intacto" "$SAIDA/$RC" "vivo/7"
    igual "partida $i: contador" "$(contador)" "$i"
    igual "partida $i: registro" "$(diario)" "zvu: nucleo ativo"
done
rodar /libzvu.so im.elf 0
igual "partida 4: programa intacto" "$SAIDA/$RC" "vivo/7"
igual "partida 4: modo seguro" "$(contador)/$(diario)" "3/zvu: modo seguro apos falhas seguidas"

limpar; rodar /libzvu.so outro.elf 0
igual "outro processo: nada feito" "$SAIDA/$RC/$(contador)/$(diario)" "vivo/7/nada/nada"
limpar; echo 30110_05.2025031501 > "$R/version.txt"; rodar /libzvu.so im.elf 0
igual "firmware 2.02: inativo" "$SAIDA/$RC/$(contador)" "vivo/7/nada"
limpar; rm "$R/version.txt"; rodar /libzvu.so im.elf 0
igual "sem version.txt: inativo" "$SAIDA/$RC/$(contador)" "vivo/7/nada"
limpar; touch "$R/setting/zvu/DESLIGADO"; rodar /libzvu.so im.elf 0
igual "DESLIGADO: inativo" "$SAIDA/$RC/$(contador)/$(diario)" "vivo/7/nada/zvu: desligado pelo usuario"
limpar; : > "$R/setting/zvu/tentativas"; rodar /libzvu.so im.elf 0
igual "contador vazio: inativo" "$SAIDA/$RC/$(diario)" "vivo/7/zvu: contador invalido, inativo"
limpar; rm -r "$R/setting/zvu"; rodar /libzvu.so im.elf 0
igual "sem pasta: inativo" "$SAIDA/$RC/$(diario)" "vivo/7/zvu: sem contador gravavel, inativo"

limpar; echo 2 > "$R/setting/zvu/tentativas"; rodar /libzvu.so im.elf 65
igual "65 s no ar: programa intacto" "$SAIDA/$RC" "vivo/7"
igual "65 s no ar: contador zerado" "$(contador)/$(diario)" "0/zvu: partida saudavel"

[ "$FALHAS" -eq 0 ] && echo "carga: tudo certo" || { echo "carga: $FALHAS falha(s)"; exit 1; }
