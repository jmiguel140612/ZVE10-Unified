#!/bin/bash
# Testa o motor de dupla exposição contra hardware falso. Não gera nada para a câmera.
set -euo pipefail
cd "$(dirname "$0")/.."
T=$(mktemp -d)
gcc -m32 -std=gnu11 -O1 -g -Wall -Wextra -Werror -Wno-int-to-pointer-cast \
    -fsanitize=address,undefined -fno-sanitize-recover=all -fno-builtin-malloc \
    -DZVU_SIM -Itestes/dupla testes/dupla/sim.c -o "$T/sim"
ASAN_OPTIONS=detect_leaks=0:allocator_may_return_null=1 setarch -R "$T/sim" 2>&1 | tee "$T/log" | tail -80
grep -q '^dupla: .* 0 falha' "$T/log"
