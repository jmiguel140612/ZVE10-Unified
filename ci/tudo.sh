#!/bin/bash
# Etapa 1 completa, dentro do contêiner. Uso: ci/tudo.sh PASTA_DE_SAIDA
set -euo pipefail
S=$1
mkdir -p "$S"
echo "== verificador"; python3 -m unittest discover -s testes -t . 2>&1 | tail -4
echo "== logica do nucleo"
gcc -std=gnu11 -Wall -Wextra -Werror -fsanitize=undefined,address nucleo/decisao.c nucleo/teste_decisao.c -o /tmp/teste
/tmp/teste
echo "== compilacao"; ci/construir.sh /tmp/a; cp -r . /tmp/copia; /tmp/copia/ci/construir.sh /tmp/b
cmp /tmp/a/libzvu.so /tmp/b/libzvu.so && echo "duas compilacoes identicas"
echo "== estrutura"; arm-linux-gnueabi-readelf -rW /tmp/a/*.o | grep -E 'R_ARM_(GOT|ABS32)|File:' | grep -B1 R_ARM || true; python3 -m zvu_check binario /tmp/a/libzvu.so
arm-linux-gnueabi-readelf -hlWd --dyn-syms /tmp/a/libzvu.so
echo "== modulo de dupla exposicao"; bash ci/modulo.sh /tmp/k1; bash ci/modulo.sh /tmp/k2; cmp /tmp/k1/zvu_dupla.ko /tmp/k2/zvu_dupla.ko
ZVU_TESTE=1 ci/construir.sh /tmp/t
echo "== carga com glibc 2.11"; ci/carregar.sh /tmp/a/libzvu.so /tmp/t/libzvu.so /tmp/k1/zvu_dupla.ko
cp /tmp/a/libzvu.so "$S/"
(cd "$S" && sha256sum libzvu.so && wc -c libzvu.so)
