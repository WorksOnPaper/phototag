#!/bin/sh
# Runs all the cells of both notebooks on a PC with made-up photos and a stand-in teacher: 10 minutes or so, no GPU, no downloads.
# It shows that the code holds together before it costs any units. Needs torch, timm, transformers, pandas
set -e
cd "$(dirname "$0")/.."; r=$PWD; mkdir -p out/dry; cd out/dry; cp "$r/model/tags.txt" .
[ -d srv ] || python3 "$r/training/fake.py"
export TAGS_ROOT=ct TAGS_CSV=file://$PWD/srv/ TAGS_IMG=file://$PWD/srv/ TAGS_BOX=file://$PWD/srv/box.csv PRETRAINED=0 QAT_EPOCHS=1 BATCH=32 SIZES=160
for v in v2 v3; do
    python3 "$r/training/build_notebook.py" $v
    cat "$r/training/stub.py" "$r/training/$v/run_all.py" > run-$v.py
    EPOCHS=${EPOCHS:-2} python3 run-$v.py > $v.log 2>&1 || { tail -30 $v.log; exit 1; }
    echo "$v: ok"; tail -3 $v.log | cut -c1-300
done
