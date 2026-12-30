#!/bin/sh
# Compila o núcleo. Uso: ci/construir.sh PASTA_DE_SAIDA
# Com ZVU_RAM=1, compila a versão só na RAM e o carregador dela.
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
compilar() { # fonte objeto [opções]
    fonte=$1; objeto=$2; shift 2
    $CC -std=gnu11 -march=armv7-a -marm -mfloat-abi=soft -Os -ffreestanding \
        -fno-builtin -fno-stack-protector -fno-tree-loop-distribute-patterns \
        -fno-unwind-tables -fno-asynchronous-unwind-tables -fvisibility=hidden \
        -Wall -Wextra -Werror "$@" -c "$fonte" -o "$SAIDA/$objeto"
}
FONTES="decisao.c inicio.c mod_exposicao.c mod_dupla.c mod_menu.c mod_trava.c mod_tela.c mod_temp.c mod_ajustes.c mod_video.c sistema.S desvios.S"
NOME=libzvu.so ENTRADA="-init zvu_inicio"
if [ -n "${ZVU_RAM:-}" ]; then
    FONTES=$(echo "$FONTES" | sed 's/mod_exposicao.c //')
    NOME=libzvu_ram.so ENTRADA="-e zvu_ram_porta"
fi
OBJETOS=
for f in $FONTES; do
    # O original define funções que o adaptador não usa.
    case $f in mod_*) EXTRA="-Wno-unused-function -Wno-attributes" ;; *) EXTRA= ;; esac
    compilar "$f" "$f.o" -fPIC $EXTRA ${ZVU_TESTE:+-DZVU_TESTE} ${ZVU_RAM:+-DZVU_RAM}
    OBJETOS="$OBJETOS $SAIDA/$f.o"
done
# Sem libc e sem libgcc. Opções explícitas para não herdar padrões da distribuição (#59).
arm-linux-gnueabi-ld -shared -Bsymbolic --no-undefined $ENTRADA \
    -soname $NOME --hash-style=both --build-id=none \
    -z lazy -z norelro -z noexecstack -z max-page-size=0x1000 -z common-page-size=0x1000 \
    -o "$SAIDA/$NOME" $OBJETOS
arm-linux-gnueabi-strip --strip-unneeded "$SAIDA/$NOME"
if [ -n "${ZVU_RAM:-}" ]; then
    compilar ../ram/entrar.c entrar.c.o -fno-pic
    compilar sistema.S chamadas.o
    arm-linux-gnueabi-ld -static --build-id=none -z noexecstack -o "$SAIDA/entrar" \
        "$SAIDA/entrar.c.o" "$SAIDA/decisao.c.o" "$SAIDA/chamadas.o"
    arm-linux-gnueabi-strip "$SAIDA/entrar"
fi
