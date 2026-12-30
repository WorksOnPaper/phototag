#!/bin/sh
# Links out/*.mo as the camera's loader does, with Magic Lantern's own TCC under qemu-arm, for both cameras.
# Do it before every release: a module that the loader can't take hangs the camera at the start.
# Needs qemu-arm (apt install qemu-user) and newlib (libnewlib-arm-none-eabi)
set -e
cd "$(dirname "$0")/.."
ml=${ML:-ml}; o=$ml/platform/5D2.212/build/tcc/libtccx.o
[ -f "$o" ] || make -C "$ml/platform/5D2.212" build/tcc/libtccx.o > out/tcc.log 2>&1 || true
[ -f "$o" ] || { tail -5 out/tcc.log; exit 1; }
mkdir -p out/link
arm-none-eabi-gcc -march=armv5te -O1 -I"$ml/tcc" -o out/link/linktest tests/linktest.c "$o" --specs=rdimon.specs -lc -lrdimon -lm 2> out/link.log || { tail out/link.log; exit 1; }
for m in out/*.mo; do for s in tests/sym/*.sym; do
    cp "$m" out/link/; cp "$s" out/link/camera.sym      # names without a path: semihosting splits the line at spaces
    echo "$(basename "$m") on $(basename "$s" .sym):"
    (cd out/link && qemu-arm -cpu arm926 ./linktest "$(basename "$m")" camera.sym)
done; done
