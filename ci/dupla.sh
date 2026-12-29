#!/bin/bash
# Testa o motor de dupla exposição contra hardware falso. Não gera nada para a câmera.
set -euo pipefail
cd "$(dirname "$0")/.."
T=$(mktemp -d)
export ASAN_OPTIONS=detect_leaks=0:allocator_may_return_null=1

montar() { # nome [comando sed que repõe um defeito]
    mkdir -p "$T/$1/nucleo" "$T/$1/testes"
    cp -r nucleo/dupla "$T/$1/nucleo/"; cp -r testes/dupla "$T/$1/testes/"
    if [ $# -gt 1 ]; then
        sed -i "$2" "$T/$1/nucleo/dupla/motor.c"
        ! cmp -s nucleo/dupla/motor.c "$T/$1/nucleo/dupla/motor.c" || { echo "$1: defeito não foi reposto"; exit 1; }
    fi
    gcc -m32 -std=gnu11 -O1 -g -Wall -Wextra -Werror -Wno-int-to-pointer-cast \
        -fsanitize=address,undefined -fno-sanitize-recover=all -fno-builtin-malloc \
        -DZVU_SIM -I"$T/$1/testes/dupla" "$T/$1/testes/dupla/sim.c" -o "$T/$1/sim"
}
montar certo
# Contraprova: com cada defeito do original de volta, o teste tem de reprovar.
montar estouro 's/if (g_sz_lv >= 6u \* LV_RING_STRIDE &&/if (/'
montar memoria 's/return !g_w_pend && !g_rc_pend && !g_sa_preso && !g_lv_sa_busy;/return 1;/'
montar miniatura '/a prévia e a miniatura também ficam/{n;s/goto cleanup_dmm;/(void)0;/}'
montar congela 's/#define LV_MAX_PARADO 30u/#define LV_MAX_PARADO 0xfffffff0u/'

for m in estouro memoria miniatura congela; do
    setarch -R "$T/$m/sim" > "$T/$m/log" 2>&1 & 
done
RC=0
setarch -R "$T/certo/sim" 2>&1 | tail -80 || RC=1
wait
for m in estouro memoria miniatura congela; do
    if grep -q '^dupla: .* 0 falha' "$T/$m/log" || ! grep -q '^dupla: ' "$T/$m/log"; then
        echo "FALHOU  contraprova: $m não foi detectado"; tail -5 "$T/$m/log"; RC=1
    else
        echo "ok      contraprova: $m, $(tail -1 "$T/$m/log")"
    fi
done
exit $RC
