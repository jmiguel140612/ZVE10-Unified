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
mkdir -p "$R/usr/bin" "$R/tmp" "$R/proc"
# O módulo de menu acha as bibliotecas por /proc/self/maps.
mount -t proc proc "$R/proc"
trap 'umount "$R/proc"' EXIT
dpkg-deb -x "$T/libc6.deb" "$R"
cp "$(command -v qemu-arm-static)" "$R/qemu"
cp "$SO" "$R/libzvu.so"

programa() { # fonte destino
    $CC -march=armv7-a -marm -mfloat-abi=soft -O1 -fno-pie -no-pie -fno-builtin \
        -fno-stack-protector -nostdlib -o "$2" "$1" \
        "$R/lib/libc.so.6" "$R/lib/ld-linux.so.3" -Wl,--dynamic-linker=/lib/ld-linux.so.3
}
programa "$AQUI/im_teste.c" "$R/usr/bin/im.elf"
mkdir -p "$R/usr/bin/menu" "$R/usr/lib"
programa "$AQUI/im_menu.c" "$R/usr/bin/menu/im.elf"
cp "$R/usr/bin/im.elf" "$R/usr/bin/outro.elf"
# Controle: precisa de um símbolo que não existe. O carregador tem de recusar.
echo 'extern int zvu_nao_existe; int *p = &zvu_nao_existe;' > "$T/ruim.c"
$CC -march=armv7-a -mfloat-abi=soft -fPIC -shared -nostdlib -o "$R/ruim.so" "$T/ruim.c"

E=$R/setting/zvu/estado
limpar() { rm -rf "$R/setting" "$R/tmp"; mkdir -p "$R/setting/zvu" "$R/tmp"; printf '%s\n' "$FW" > "$R/version.txt"; printf '0-\n' > "$E"; }
rodar() { # biblioteca programa segundos
    set +e
    SAIDA=$(chroot "$R" /qemu -cpu cortex-a9 ${1:+-E "LD_PRELOAD=$1"} "/usr/bin/$2" "$3" 2>&1); RC=$?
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

# Formato exato que o instalador grava: a primeira biblioteca não existe na câmera.
limpar; cp "$SO" "$R/setting/zvu/libzvu.so"
rodar /usr/tool/libmcheckb.so:/setting/zvu/libzvu.so im.elf 0
SAIDA=$(tail -n1 <<< "$SAIDA"); caso "lista do instalador" 1A
rodar $'/usr/tool/libmcheckb.so:/setting/zvu/libzvu.so\n' im.elf 0
SAIDA=$(tail -n1 <<< "$SAIDA"); caso "lista com quebra de linha no fim: não carrega, mas liga" 1A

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

# Módulo de exposição, com o menu imitado por im_menu.c.
ORIGINAL="paginas=11 exposicao=5 pele=1 arvore=1 awb=0 iso=34 nr=40 v4=0 conv=51/4d menu=0 ajuste=5a"
menu() { # nome modulos modo esperado [biblioteca]
    limpar; [ -z "$2" ] || printf "$2" > "$R/setting/zvu/modulos"
    local antes; antes=$(arquivos)
    rodar "${5-/libzvu.so}" menu/im.elf "$3"
    igual "menu, $1" "$SAIDA/$RC" "montou=1 $4/7"
    if [ "$SAIDA/$RC" != "montou=1 $4/7" ] && [ -z "${DIAG-}" ]; then
        DIAG=1 # uma vez basta: chamadas ao kernel feitas durante a falha
        printf '0-\n' > "$E"
        chroot "$R" /qemu -strace -cpu cortex-a9 -E LD_PRELOAD=/libzvu.so /usr/bin/menu/im.elf "$3" 2>&1 \
            | grep -v 'nanosleep' | head -120 | cut -c1-200 | sed 's/^/diag /' || true
    fi
    igual "menu, $1: nenhum arquivo novo" "$(arquivos)" "$antes"
}
menu "sem biblioteca" "" normal "$ORIGINAL" ""
menu "sem módulos" "" normal "$ORIGINAL"
menu "lista de módulos inválida" 'exposicao=1\nwifi_5g=1\n' normal "$ORIGINAL"
menu "exposição" 'exposicao=1\n' normal "paginas=12 exposicao=6 pele=1 arvore=1 awb=0 iso=34 nr=40 v4=0 conv=51/4d menu=1 ajuste=5a"
menu "trava de branco" 'trava_awb=1\n' normal "paginas=11 exposicao=5 pele=2 arvore=1 awb=1 iso=34 nr=40 v4=0 conv=51/4d menu=1 ajuste=5a"
menu "redução de ruído" 'mfnr=1\n' normal "paginas=11 exposicao=5 pele=1 arvore=1 awb=0 iso=30 nr=22 v4=1 conv=4d/51 menu=0 ajuste=5a"
TODOS='exposicao=1\ntrava_awb=1\nmfnr=1\n'
menu "todos" "$TODOS" normal "paginas=12 exposicao=6 pele=2 arvore=1 awb=1 iso=30 nr=22 v4=1 conv=4d/51 menu=1 ajuste=5a"
menu "firmware com bytes diferentes no menu: recua" 'exposicao=1\n' menu "$ORIGINAL"
menu "firmware com bytes diferentes na montagem: não age" 'exposicao=1\n' init "$ORIGINAL"
limpar; printf "$TODOS" > "$R/setting/zvu/modulos"; printf '3A\n' > "$E"
rodar /libzvu.so menu/im.elf normal; igual "menu, modo seguro desliga os módulos" "$SAIDA/$RC" "montou=1 $ORIGINAL/7"
limpar; printf "$TODOS" > "$R/setting/zvu/modulos"; rodar /libzvu.so im.elf 0; caso "módulos ligados, bibliotecas ausentes" 1A

[ "$FALHAS" -eq 0 ] && echo "carga: tudo certo" || { echo "carga: $FALHAS falha(s)"; exit 1; }
