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
apt-get -o Acquire::Check-Valid-Until=false -o Acquire::Retries=5 update -q
apt-get -o Acquire::Retries=5 install -yq --no-install-recommends \
    gcc-12-arm-linux-gnueabi=12.2.0-14cross1 binutils-arm-linux-gnueabi=2.40-2 \
    gcc libc6-dev python3 git e2fsprogs dosfstools mtools qemu-user-static curl ca-certificates > /tmp/apt.log 2>&1 \
    || { tail -40 /tmp/apt.log; exit 1; }
