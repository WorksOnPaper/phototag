#!/bin/sh
# Magic Lantern's sources, the version this module was built against, into ./ml (not kept in git)
set -e
cd "$(dirname "$0")/.."
C=ed3e7c0dfacfdeaf3349dee73edf9e3621217462
[ -d ml/.git ] || git clone --filter=blob:none https://github.com/reticulatedpines/magiclantern_simplified ml
git -C ml checkout -q $C
echo "ml is at $C"
