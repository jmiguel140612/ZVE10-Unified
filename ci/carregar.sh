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

E=$R/setting/zvu/estado
limpar() { rm -rf "$R/setting" "$R/tmp"; mkdir -p "$R/setting/zvu" "$R/tmp"; printf '%s\n' "$FW" > "$R/version.txt"; printf '0-\n' > "$E"; }
rodar() { # biblioteca programa segundos
    set +e
    SAIDA=$(chroot "$R" /qemu -cpu cortex-a9 ${1:+-E LD_PRELOAD=$1} "/usr/bin/$2" "$3" 2>&1); RC=$?
    set -e
}
igual() { # nome obtido esperado
    if [ "$2" = "$3" ]; then echo "ok      $1"; else echo "FALHOU  $1: [$2], esperado [$3]"; FALHAS=$((FALHAS + 1)); fi
}
estado() { cat "$E" 2>/dev/null || echo nada; }
arquivos() { (cd "$R" && find setting tmp -type f -printf '%p:%s ' | sort); }
caso() { # nome estado_esperado
    igual "$1: programa intacto" "$SAIDA/$RC" "vivo/7"
    igual "$1: estado" "$(estado)" "$2"
}

limpar; rodar "" im.elf 0
igual "sem biblioteca" "$SAIDA/$RC" "vivo/7"
rodar /ruim.so im.elf 0
igual "controle: biblioteca ruim derruba o programa" "$([ "$RC" -ne 7 ] && echo sim)" sim

for i in 1 2 3; do rodar /libzvu.so im.elf 0; caso "partida $i" "${i}A"; done
rodar /libzvu.so im.elf 0; caso "partida 4, modo seguro" 3A
igual "nenhum arquivo criado ou aumentado" "$(arquivos)" "setting/zvu/estado:3 "

limpar; rodar /libzvu.so outro.elf 0; caso "outro processo" 0-
limpar; echo 30110_05.2025031501 > "$R/version.txt"; rodar /libzvu.so im.elf 0; caso "firmware 2.02" 0-
limpar; rm "$R/version.txt"; rodar /libzvu.so im.elf 0; caso "sem version.txt" 0-
limpar; touch "$R/setting/zvu/DESLIGADO"; rodar /libzvu.so im.elf 0; caso "DESLIGADO" 0-
limpar; echo lixo > "$E"; rodar /libzvu.so im.elf 0; caso "estado corrompido" lixo
limpar; rm "$E"; rodar /libzvu.so im.elf 0; caso "sem arquivo de estado" nada
igual "sem arquivo de estado: nada criado" "$(arquivos)" ""
limpar; rm -r "$R/setting/zvu"; rodar /libzvu.so im.elf 0; caso "sem pasta" nada
limpar; echo segredo > "$R/setting/alvo"; rm "$E"; ln -s ../alvo "$E"; rodar /libzvu.so im.elf 0
igual "atalho no lugar do estado: alvo intacto" "$(cat "$R/setting/alvo")" segredo

limpar; rodar /libzvu.so im.elf 10; caso "desligada aos 10 s" 1A
limpar; printf '2A\n' > "$E"; rodar /libzvu.so im.elf 25; caso "25 s no ar" 0S
igual "25 s no ar: nada além do estado" "$(arquivos)" "setting/zvu/estado:3 "
for i in $(seq 20); do rodar /libzvu.so im.elf 0; [ "$SAIDA/$RC" = vivo/7 ] || igual "repetição $i" "$SAIDA/$RC" vivo/7; done
igual "20 partidas seguidas: parou em 3" "$(estado)" 3A

[ "$FALHAS" -eq 0 ] && echo "carga: tudo certo" || { echo "carga: $FALHAS falha(s)"; exit 1; }
