#!/bin/bash
# Põe o núcleo na câmera imitada já ligada, dentro de um Linux ARM completo emulado.
# Uso: ci/ram.sh RAIZ libzvu_ram_teste.so entrar
# O kernel é o da Debian (6.1), não o da câmera (3.0). O hardware não é o dela.
set -euo pipefail
R=$1; LIB=$2; ENTRAR=$3; FALHAS=0
T=$(mktemp -d); G=$T/disco
mkdir -p "$G/bin" "$G/raiz"
cp /tmp/arm/bin/busybox "$G/bin/busybox"
cp -a "$R/." "$G/raiz/"
Z=$G/raiz/tmp_bt/zvu
rm -f "$G/raiz/qemu" "$G"/raiz/*.so "$G"/raiz/usr/lib/lib{Obj,mpr,osal_uipc}.so "$G"/raiz/usr/lib/view*.so
mkdir -p "$Z" "$G/raiz/dev" "$G/raiz/proc"
mv "$G/raiz/setting/zvu/zvu_dupla.ko" "$G/raiz/setting/zvu/mistura.bin" "$Z/"
rm -rf "$G/raiz/setting" "$G"/raiz/usr/share "$G"/raiz/usr/lib/gconv "$G"/raiz/usr/lib/locale; mkdir -p "$G/raiz/setting"
cp "$LIB" "$Z/libzvu_ram.so"; cp "$ENTRAR" "$Z/entrar"
cat > "$G/init" <<'I'
#!/bin/busybox sh
B=/bin/busybox
ulimit -n 65536 # a foto imitada usa o descritor 0x7e60, acima do limite padrão de 1024
$B mkdir -p /proc; $B mount -t proc proc /proc; $B mount -t proc proc /raiz/proc
Z=/raiz/tmp_bt/zvu
entrar() { x=$($B chroot /raiz /tmp_bt/zvu/entrar $2); r=$?; echo "E$1 $(echo "$x" | $B tr '\n' ' ')rc=$r"; }
camera() { # número modo módulos ações
    $B rm -rf /raiz/tmp /raiz/usr/lib/libObj.so /raiz/usr/lib/libmpr.so /raiz/usr/lib/libosal_uipc.so /raiz/usr/lib/viewUnified2.so /raiz/dev/mem
    $B mkdir -p /raiz/tmp; : > /raiz/tmp/espera; printf "$3" > $Z/modulos
    ($B chroot /raiz /usr/bin/dupla/im.elf $2 ram > /saida 2>&1; echo "rc=$?" >> /saida) &
    n=0; until $B grep -q pronta /saida 2>/dev/null || [ $n -ge 200 ]; do $B usleep 100000; n=$((n + 1)); done
    for a in $4; do entrar $1 $a; done
    $B rm /raiz/tmp/espera; wait
    echo "S$1 $($B grep -v pronta /saida | $B tr '\n' ' ')"; $B rm /saida
}
echo; entrar 0 conferir
camera 1 normal 'dupla=1\n' "conferir ligar ligar"
camera 2 bytes 'dupla=1\n' ligar
camera 3 normal 'exposicao=1\ndupla=1\n' ligar
camera 4 v 'dupla=1\nvideo4k=1\n' ligar
$B mv /raiz/version.txt /raiz/v; echo 30110_05.2025031501 > /raiz/version.txt
camera 5 normal 'dupla=1\n' ligar
$B mv /raiz/v /raiz/version.txt
for i in 1 2 3 4 5 6 7 8 9 10; do camera 6 j 'dupla=1\n' ligar; done
echo "SETTING $($B find /raiz/setting -type f | $B wc -l)"
echo "PASTA $($B ls $Z | $B tr '\n' ' ')"
echo FIM; $B poweroff -f
I
chmod 755 "$G/init" "$Z/entrar"
(cd "$G" && find . | cpio -o -H newc --quiet) > "$T/disco.cpio"
timeout 400 qemu-system-arm -M virt,highmem=off -cpu cortex-a15 -smp 2 -m 1024 -nographic -no-reboot -nic none \
    -kernel /tmp/arm/boot/vmlinuz* -initrd "$T/disco.cpio" -append "console=ttyAMA0 quiet panic=-1 rdinit=/init" \
    < /dev/null 2>&1 | tr -d '\r' > "$T/tela" || true
igual() { if [ "$2" = "$3" ]; then echo "ok      $1"; else echo "FALHOU  $1: [$2], esperado [$3]"; FALHAS=$((FALHAS + 1)); fi; }
linhas() { grep "^$1 " "$T/tela" | sed "s/^$1 //; s/ *$//" || true; }
COMPLETA=$(cat "$R/esperado_completa"); SEM=$(cat "$R/esperado_sem"); K4=$(cat "$R/esperado_4k")
OK="PRONTO: nucleo na RAM; tirar a energia desfaz rc=0"
DIF="RECUSADO: bytes diferentes dos esperados, ou ja estava ligado rc=1"
igual "sem a câmera ligada" "$(linhas E0)" "RECUSADO: programa da camera nao encontrado rc=1"
igual "conferir, ligar, ligar de novo" "$(linhas E1)" "CONFERIDO: firmware, biblioteca e programa; nada foi alterado rc=0"$'\n'"$OK"$'\n'"$DIF"
igual "câmera segue viva e com tudo funcionando" "$(linhas S1)" "threads=3 $COMPLETA rc=7"
igual "bytes diferentes: recusa" "$(linhas E2)" "$DIF"
igual "bytes diferentes: câmera intacta" "$(linhas S2)" "threads=3 $SEM rc=7"
igual "menus de exposição: recusa" "$(linhas E3)" "RECUSADO: lista de modulos invalida ou vazia rc=1"
igual "menus de exposição: câmera intacta" "$(linhas S3)" "threads=3 $SEM rc=7"
igual "4K 4:2:2: entra" "$(linhas E4)" "$OK"
igual "4K 4:2:2: liga e volta" "$(linhas S4)" "threads=3 $K4 rc=7"
igual "firmware 2.02: recusa" "$(linhas E5)" "RECUSADO: firmware diferente do 2.03 rc=1"
igual "firmware 2.02: câmera intacta" "$(linhas S5)" "threads=3 $SEM rc=7"
igual "dez entradas seguidas" "$(linhas E6 | grep -cxF "$OK")/$(linhas S6 | grep -c '^threads=3 abas=7 .*rc=7$')" 10/10
igual "nada gravado em /setting" "$(linhas SETTING)" 0
igual "nenhum arquivo novo na pasta da RAM" "$(linhas PASTA)" "entrar libzvu_ram.so mistura.bin modulos zvu_dupla.ko"
[ "$FALHAS" -eq 0 ] && echo "ram: tudo certo" || { echo "ram: $FALHAS falha(s)"; tail -60 "$T/tela" | cut -c1-400; exit 1; }
