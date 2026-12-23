#!/bin/sh
# Toolchain do xsdk com fontes do Ubuntu 24.04 (quando ftp.gnu.org nao e acessivel). uso: toolchain.sh <pasta xsdk>
set -e
sudo apt-get install -y build-essential bison flex texinfo libgmp-dev libmpfr-dev libmpc-dev cmake ninja-build \
  binutils-source gcc-14-source newlib-source python3-pil
W=$HOME/xsdk-gcc-work; mkdir -p "$W/src"
cp /usr/src/binutils/binutils-2.42.tar.xz /usr/src/gcc-14/gcc-14.2.0.tar.xz /usr/src/newlib/newlib-4.4.0.20231231.tar.xz "$W/src/"
cd "$1/tools/toolchain"
sed -e 's/^BINUTILS=.*/BINUTILS=binutils-2.42/' -e 's/^GCC=.*/GCC=gcc-14.2.0/' -e 's/^NEWLIB=.*/NEWLIB=newlib-4.4.0.20231231/' \
  -e 's/^\tfetch$//' -e '/^\tfor source in/,/^\tdone$/d' build.sh > build-distro.sh
WORK="$W" sh -c 'exec bash build-distro.sh'
