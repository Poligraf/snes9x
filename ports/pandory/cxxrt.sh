#!/bin/sh
# Builds a static libstdc++ 13 against the Pandory toolchain's glibc.
# usage: cxxrt.sh <pandorydx-toolchain> <gcc-13.3 source tree> <output dir>
set -e
SDK=$(cd "$1" && pwd); GCCSRC=$(cd "$2" && pwd); mkdir -p "$3"; OUT=$(cd "$3" && pwd)
SR=$SDK/existing_toolchain_gcc_6.3.1_linaro/arm-linux-gnueabihf/libc
GX=$(dirname "$(arm-linux-gnueabihf-gcc -print-file-name=include)")
ARCH="-mcpu=cortex-a7 -mfpu=neon-vfpv4 -mfloat-abi=hard"
B=$OUT/build; rm -rf "$B"; mkdir -p "$B/bin" "$B/gthr"
cp "$GCCSRC/libgcc/gthr.h" "$B/gthr/gthr.h"; cp "$GCCSRC/libgcc/gthr-posix.h" "$B/gthr/gthr-default.h"
FLAGS="--sysroot=$SR -nostdinc $ARCH -isystem $B/gthr -isystem $GX/include -isystem $GX/include-fixed -isystem $SR/usr/include -B$SR/usr/lib/ -L$SR/usr/lib -L$SR/lib"
printf '#!/bin/sh\nexec arm-linux-gnueabihf-gcc %s "$@"\n' "$FLAGS" > "$B/bin/cc"
printf '#!/bin/sh\nexec arm-linux-gnueabihf-g++ -nostdinc++ %s "$@"\n' "$FLAGS" > "$B/bin/cxx"
chmod 755 "$B/bin/cc" "$B/bin/cxx"
mkdir -p "$B/obj"; cd "$B/obj"
CC="$B/bin/cc" CXX="$B/bin/cxx" CFLAGS="-O2" CXXFLAGS="-O2" "$GCCSRC/libstdc++-v3/configure" \
  --host=arm-linux-gnueabihf --build=x86_64-pc-linux-gnu --prefix="$OUT" --disable-shared --enable-static --disable-multilib \
  --disable-libstdcxx-pch --disable-libstdcxx-dual-abi --with-default-libstdcxx-abi=new --disable-nls
make -j2
make install
H=$(find "$OUT/include" -name c++config.h | head -1)
grep -q '#define _GLIBCXX_HAS_GTHREADS 1' "$H" || { echo "ERROR: thread support is off"; exit 1; }
