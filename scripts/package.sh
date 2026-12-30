#!/bin/sh
# out/phototag.mo and the model -> out/card and out/phototag.<version>.zip, to be unpacked into the root of the card
# Only of what is committed: every file on a camera can be traced back to its source
set -e
cd "$(dirname "$0")/.."
v=$(sh scripts/version.sh modules/phototag); all=$(sh scripts/version.sh modules/phototag model)
case $all in *-dirty|unknown) echo "$all: commit modules/phototag and model first"; exit 1;; esac
grep -qaF "phototag $v," out/phototag.mo || { echo "out/phototag.mo isn't $v: run scripts/build.sh"; exit 1; }
python3 model/make_model.py out/TAGMODEL.BIN
mkdir -p out/card/ML/modules out/card/ML/DATA
cp out/phototag.mo out/card/ML/modules/; cp out/TAGMODEL.BIN out/card/ML/DATA/
python3 - "out/phototag.$all.zip" <<'P'
import sys, zipfile
with zipfile.ZipFile(sys.argv[1], 'w', zipfile.ZIP_DEFLATED) as z:
    for f in ('ML/modules/phototag.mo', 'ML/DATA/TAGMODEL.BIN'): z.write('out/card/' + f, f)
P
ls -l "out/phototag.$all.zip"
