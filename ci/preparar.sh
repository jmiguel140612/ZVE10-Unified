#!/bin/sh
# Instala ferramentas de versão fixa, de uma data congelada do arquivo da Debian.
set -eu
DATA=20261218T000000Z
rm -f /etc/apt/sources.list /etc/apt/sources.list.d/*
cat > /etc/apt/sources.list <<L
deb http://snapshot.debian.org/archive/debian/$DATA bookworm main
deb http://snapshot.debian.org/archive/debian/$DATA bookworm-updates main
deb http://snapshot.debian.org/archive/debian-security/$DATA bookworm-security main
L
dpkg --add-architecture armhf
apt-get -o Acquire::Check-Valid-Until=false -o Acquire::Retries=5 update -q
apt-get -o Acquire::Retries=5 install -yq --no-install-recommends \
    gcc-12-arm-linux-gnueabi=12.2.0-14cross1 binutils-arm-linux-gnueabi=2.40-2 \
    gcc libc6-dev python3 git e2fsprogs dosfstools mtools cpio qemu-system-arm qemu-user-static curl ca-certificates > /tmp/apt.log 2>&1 \
    || { tail -40 /tmp/apt.log; exit 1; }
# Kernel e busybox ARM, só para emular um Linux inteiro em ci/ram.sh.
mkdir -p /tmp/arm && cd /tmp/arm
KERNEL=$(apt-cache depends linux-image-armmp:armhf | sed -n 's/.*Depends: \(linux-image-[0-9][^ :]*\).*/\1/p' | head -1)
apt-get -o Acquire::Retries=5 download -q "$KERNEL:armhf" busybox-static:armhf >> /tmp/apt.log 2>&1 || { tail -20 /tmp/apt.log; exit 1; }
for d in *.deb; do dpkg-deb --fsys-tarfile "$d" | tar -x --wildcards './boot/vmlinuz*' './bin/busybox' 2> /dev/null || true; done
ls -l boot/vmlinuz* bin/busybox
