#!/bin/sh
# The model has to give the same numbers on the camera as on the PC. Builds the module's own code for ARM, with its assembly,
# runs it under qemu-arm, and compares every score. Needs arm-none-eabi-gcc with newlib, and qemu-arm
set -e
cd "$(dirname "$0")/.."
m=$PWD/modules/phototag; r=$PWD; o=out/tests/arm; rm -rf $o; mkdir -p $o
python3 model/make_model.py $o/ALL.BIN all > /dev/null
python3 - $o <<'P'
import sys, numpy as np
sys.path.insert(0, 'tests'); from make_cr2 import picture
from PIL import Image
o = sys.argv[1]; r = np.random.default_rng(3); lines = []
pictures = (r.integers(0, 256, (160, 160, 3)), np.full((160, 160, 3), 255), np.zeros((160, 160, 3)),
            r.integers(0, 256, (8, 8, 3)).repeat(20, 0).repeat(20, 1), r.integers(100, 140, (160, 160, 3)))
for i, a in enumerate(pictures): np.asarray(a, np.uint8).tofile(f'{o}/p{i}.raw'); lines.append(f'0 p{i}.raw\n')
for i, (kind, turn) in enumerate((('hills', 1), ('hills', 6), ('grey', 8), ('grey', 3))):       # thumbnails, turned every way
    t = Image.new('RGB', (160, 120)); t.paste(picture(kind).resize((160, 107)), (0, 6)); t.save(f'{o}/t{i}.jpg', quality=90, subsampling=1)
    lines.append(f'{turn} t{i}.jpg\n')
open(o + '/list.txt', 'w').write(''.join(lines))
P
cd $o                                               # names without a path: semihosting splits the line at spaces
gcc -O2 -I$m -o run_pc $r/eval/run.c $m/tagnet.c $m/cr2pic.c
arm-none-eabi-gcc -march=armv5te -marm -mtune=arm946e-s -O2 -I$m -o run_arm $r/eval/run.c $m/tagnet.c $m/cr2pic.c --specs=rdimon.specs -lc -lrdimon 2> arm.log || { tail arm.log; exit 1; }
arm-none-eabi-objdump -d run_arm | grep -q smlabb || { echo "FAILED: the ARM build has no assembly in it"; exit 1; }
./run_pc ALL.BIN pc.out list.txt
qemu-arm -cpu arm926 ./run_arm ALL.BIN arm.out list.txt
[ $(wc -c < pc.out) = $((9 * 184 * 4)) ] || { echo "FAILED: not 9 pictures x 184 scores"; exit 1; }
cmp pc.out arm.out || { echo "FAILED: the ARM code gives other scores than the PC"; exit 1; }
echo "ARM as the PC: ok"
