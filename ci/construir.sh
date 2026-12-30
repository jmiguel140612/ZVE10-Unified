#!/bin/sh
# Compila o núcleo. Uso: ci/construir.sh PASTA_DE_SAIDA
set -eu
SAIDA=$1
RAIZ=$(cd "$(dirname "$0")/.." && pwd)
CC=arm-linux-gnueabi-gcc-12
export LC_ALL=C SOURCE_DATE_EPOCH=0
[ "$($CC -dumpfullversion)" = 12.2.0 ] || { echo "compilador errado"; exit 1; }
arm-linux-gnueabi-ld --version | grep -q ' 2\.40$' || { echo "ligador errado"; exit 1; }
mkdir -p "$SAIDA"
SAIDA=$(cd "$SAIDA" && pwd)
cd "$RAIZ/nucleo"
for f in decisao.c inicio.c mod_exposicao.c mod_dupla.c mod_menu.c mod_trava.c mod_tela.c mod_temp.c mod_ajustes.c mod_video.c sistema.S desvios.S; do
    # O original define funções que o adaptador não usa.
    case $f in mod_*) EXTRA="-Wno-unused-function -Wno-attributes" ;; *) EXTRA= ;; esac
    $CC -std=gnu11 -march=armv7-a -marm -mfloat-abi=soft -Os -fPIC -ffreestanding \
        -fno-builtin -fno-stack-protector -fno-tree-loop-distribute-patterns \
        -fno-unwind-tables -fno-asynchronous-unwind-tables -fvisibility=hidden \
        -Wall -Wextra -Werror $EXTRA ${ZVU_TESTE:+-DZVU_TESTE} -c "$f" -o "$SAIDA/$f.o"
done
# Sem libc e sem libgcc. Opções explícitas para não herdar padrões da distribuição (#59).
arm-linux-gnueabi-ld -shared -Bsymbolic --no-undefined -init zvu_inicio \
    -soname libzvu.so --hash-style=both --build-id=none \
    -z lazy -z norelro -z noexecstack -z max-page-size=0x1000 -z common-page-size=0x1000 \
    -o "$SAIDA/libzvu.so" "$SAIDA/decisao.c.o" "$SAIDA/inicio.c.o" "$SAIDA/mod_exposicao.c.o" \
    "$SAIDA/mod_dupla.c.o" "$SAIDA/mod_menu.c.o" "$SAIDA/mod_trava.c.o" "$SAIDA/mod_tela.c.o" "$SAIDA/mod_temp.c.o" "$SAIDA/mod_ajustes.c.o" "$SAIDA/mod_video.c.o" "$SAIDA/sistema.S.o" "$SAIDA/desvios.S.o"
arm-linux-gnueabi-strip --strip-unneeded "$SAIDA/libzvu.so"
