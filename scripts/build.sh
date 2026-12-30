#!/bin/sh
# Builds phototag.mo into ./out. One file runs on every camera.
# Needs arm-none-eabi-gcc and binutils, make, python3; and ./ml, see get-ml.sh (or ML=/path/to/sources)
set -e
cd "$(dirname "$0")/.."
ml=${ML:-ml}
[ -f "$ml/modules/Makefile" ] || { echo "no Magic Lantern sources in $ml: run scripts/get-ml.sh"; exit 1; }
mkdir -p out
for m in ${*:-phototag}; do
    mkdir -p "$ml/modules/$m"
    cp modules/$m/* "$ml/modules/$m/"
    # Magic Lantern shows "Last update" on the module's page. Its own script for that is switched off since it moved to git
    v=$(sh scripts/version.sh modules/$m)
    printf '\n:Last update: %s\n' "$v" >> "$ml/modules/$m/README.rst"
    export PHOTOTAG_VERSION="$v"
    echo "$m $v"
    make -B -C "$ml/modules/$m" > out/$m.log 2>&1 || { tail -20 out/$m.log; exit 1; }
    grep -E "(warning|error):" out/$m.log || true
    # rgb_vram_info exists on DIGIC 7 and later only. The module carries a weak stand-in for it, which has to stay
    # visible for the camera's loader to replace; the unwind tables have to go, as that loader can't read them.
    arm-none-eabi-objcopy --wildcard --keep-global-symbol='__module_*' --keep-global-symbol=rgb_vram_info \
        --remove-section='.ARM.exidx*' --remove-section='.rel.ARM.exidx*' \
        --remove-section='.ARM.extab*' --remove-section='.rel.ARM.extab*' "$ml/modules/$m/build/$m.mo" out/$m.mo
done
ls -l out/*.mo
