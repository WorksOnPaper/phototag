#!/bin/sh
# Runs phototag's own code on a PC, with Magic Lantern's functions stood in for by tests/mock. Needs gcc, python3 with numpy and Pillow
set -e
cd "$(dirname "$0")/.."
trap '[ $? = 0 ] || echo "FAILED: stopped before the end, see out/tests"' EXIT
o=out/tests; rm -rf $o; mkdir -p $o
python3 model/make_model.py $o/TAGMODEL.BIN
m=modules/phototag
C="gcc -g -O1 -Wall -Wextra -Wno-unused-function -Wno-unused-parameter -Wno-unused-variable -Wno-sign-compare -Wno-format-truncation -fsanitize=address,undefined -fno-sanitize-recover=undefined -include assert.h -include stdlib.h -I$m -Itests/mock"
for t in whole_card playback idle lines popup no_memory shooting; do
    $C -o $o/$t tests/$t.c $m/tagnet.c $m/cr2pic.c $m/xmp.c -lm &
done
for t in damaged_photo damaged_model; do
    $C -fno-sanitize=signed-integer-overflow -o $o/$t tests/$t.c $m/tagnet.c $m/cr2pic.c &
done
# running a model with wrong numbers in it overflows sums, which is harmless; the checks of a model must not
$C -DONLY_CHECKS -o $o/model_checks tests/damaged_model.c $m/tagnet.c
wait
for t in whole_card playback idle lines popup no_memory shooting damaged_photo damaged_model model_checks; do [ -x $o/$t ] || { echo "FAILED: $t doesn't compile"; exit 1; }; done
card() { d=$(mktemp -d $o/card.XXXX); mkdir -p $d/DCIM/100CANON $d/ML/DATA $d/ML/LOGS; python3 tests/make_cr2.py $d/DCIM/100CANON; cp $o/TAGMODEL.BIN $d/ML/DATA/; : > $d/ML/DATA/TAGALL; echo $d; }
no() { echo "FAILED: $*"; exit 1; }
d=$(card); SD=$d ./$o/whole_card > $o/whole_card.txt
[ $(ls $d/DCIM/100CANON/*.XMP | wc -l) = 4 ] || no "4 sidecars wanted, none for the broken file"
[ ! -e $d/ML/DATA/TAGALL ] || no "TAGALL is still there"
grep -q "IMG_6845.*(blank)" $d/ML/LOGS/PHOTOTAG.LOG || no "the dark picture isn't blank"
grep -q "IMG_6684.*sky.*hill" $d/ML/LOGS/PHOTOTAG.LOG || no "no sky and hill in the picture of hills"
grep -q "times: 4 in" $d/ML/LOGS/PHOTOTAG.LOG || no "no sums in the log"
echo "whole card: ok"; grep IMG_ $d/ML/LOGS/PHOTOTAG.LOG
# an XMP that is there already may hold Lightroom's edits: never touched, by the whole card or after a new photo
for way in card new; do
    d=$(card); xmp=$d/DCIM/100CANON/IMG_6684.XMP; echo "my edits" > $xmp
    if [ $way = card ]; then SD=$d ./$o/whole_card > $o/edits.txt
    else rm $d/ML/DATA/TAGALL; SD=$d ./$o/no_memory list 0 > $o/edits.txt; fi
    [ "$(cat $xmp)" = "my edits" ] || no "$way: an XMP that was there has been changed"
    [ -e $d/DCIM/100CANON/IMG_6685.XMP ] || no "$way: the photo after it was left out"
done
echo "edits: ok"

# shooting, with a made-up clock. Dark photos are blank, so the model isn't run and hundreds take a moment
many() { d=$(mktemp -d); mkdir -p $d/DCIM/100CANON $d/ML/DATA $d/ML/LOGS; cp $o/TAGMODEL.BIN $d/ML/DATA/; [ -z "$1" ] || python3 tests/make_cr2.py $d/DCIM/100CANON "$@"; echo $d; }
xmps() { ls $1/DCIM/100CANON | grep -c XMP || true; }
shoot() { SD=$d ./$o/shooting "$@" > $o/shooting.txt; grep -q "^end: awake 0" $o/shooting.txt || no "$1: the camera is kept awake afterwards"; }
d=$(many dark 5001 5130); shoot burst 5000 130 2000 10000 900000 0 1
[ $(xmps $d) = 130 ] || no "130 photos, one every 2 s: $(xmps $d) got tags"
grep -q "at work 1" $o/shooting.txt || no "the camera may switch itself off in the middle of a burst"; rm -r $d
d=$(many dark 5001 5001); shoot early 5000 1 0 2000 120000 0 1
[ $(xmps $d) = 1 ] || no "a photo taken while the camera starts got no tags"; rm -r $d
d=$(many dark 5001 5001); mv $d/DCIM/100CANON/IMG_5001.CR2 $d/DCIM/100CANON/IMG_5001.TMP; shoot late 5000 1 0 10000 300000 0 1
[ $(xmps $d) = 1 ] || no "a photo that the camera wrote late got no tags"; rm -r $d
# switched off in the middle of the whole card, and the task gets no more time: every sidecar is in the log
d=$(many dark 5001 5120); : > $d/ML/DATA/TAGALL; shoot cut 5120 0 0 0 9000 0 1; n=$(xmps $d); l=$d/ML/LOGS/PHOTOTAG.LOG
[ $n -gt 0 ] && [ $n -lt 120 ] && [ "$(grep -c " IMG_" $l)" = $n ] && grep -q "to be continued: $n done" $l && [ -e $d/ML/DATA/TAGALL ] || no "switched off in the whole card: $n sidecars, and in the log $(grep -c " IMG_" $l)"; rm -r $d
# a deleted photo keeps no other one waiting: seconds after the last shot, and well before it is given up itself
d=$(many dark 5001 5010); rm $d/DCIM/100CANON/IMG_5001.CR2; shoot gap 5000 10 5000 10000 62000 0 1
[ $(xmps $d) = 9 ] || no "the first photo is missing, and $(xmps $d) of the 9 others got tags"; rm -r $d
d=$(many dark 5001 5020); rm $d/DCIM/100CANON/IMG_5001.CR2; shoot gap 5000 20 30000 10000 585000 0 1
[ $(xmps $d) = 19 ] || no "the first photo was deleted, and $(xmps $d) of the 19 others got tags"; rm -r $d
# nor does it hold up more than a list of them, when shooting never pauses for a minute
d=$(many dark 5001 5160); rm $d/DCIM/100CANON/IMG_5001.CR2; shoot gaps 5000 160 5000 10000 815000 0 1
[ $(xmps $d) = 159 ] || no "one of 160 photos was deleted, and $(xmps $d) of the others got tags"; rm -r $d
d=$(many dark 5001 5001); shoot off 5000 2 100 10000 30000 0 1
[ $(xmps $d) = 1 ] && grep -q IMG_5001 $d/ML/LOGS/PHOTOTAG.LOG || no "switched off while waiting for a photo: the log is lost"; rm -r $d
d=$(many dark 5001 5001); shoot halfoff 5000 2 100 10000 30000 0 1
[ $(xmps $d) = 1 ] && grep -q IMG_5001 $d/ML/LOGS/PHOTOTAG.LOG || no "switched off with the button half pressed: the log is lost"; rm -r $d
d=$(many); shoot gone 5000 3 1000 10000 300000 0 1
[ -z "$(find $d/ML/LOGS $d/DCIM -type f)" ] || no "JPEG only, and yet something was written"; rm -r $d
d=$(many dark 4995 5000); shoot back 5000 0 0 0 60000 0 1
[ $(xmps $d) = 6 ] || no "photos left when the camera was switched off: $(xmps $d) of 6 done at the next start"; rm -r $d
d=$(many hills 4999 5000); shoot back 5000 0 0 0 60000 0 1
[ $(xmps $d) = 2 ] && ! grep -q "screen" $o/shooting.txt || no "old photos done at the start are shown on the screen"; rm -r $d
d=$(many dark 4995 5000); shoot off 5000 0 0 0 60000 0 0
[ $(xmps $d) = 0 ] || no "Photo tags is off, and yet old photos got tags"; rm -r $d
d=$(many dark 5001 5120); : > $d/ML/DATA/TAGALL; shoot menu 5120 0 0 0 3600000 1 1
[ $(xmps $d) = 120 ] || no "the whole card with ML's menu open: $(xmps $d) of 120"; rm -r $d
# the 6D Mark II: its menu is playback too, so nothing goes on in it. Started there, the menu is closed
d=$(many dark 5001 5120); shoot set 5120 0 0 0 100000 10000 1
[ $(xmps $d) = 120 ] && [ ! -e $d/ML/DATA/TAGALL ] || no "the whole card started from the menu: $(xmps $d) of 120"; rm -r $d
# opened meanwhile, it holds the work up, and SET there stops it for good; also before it has begun
d=$(many dark 5001 5120); : > $d/ML/DATA/TAGALL; shoot play 5120 0 0 0 100000 10000 1; n=$(xmps $d)
[ $n -gt 0 ] && [ $n -lt 120 ] && [ -e $d/ML/DATA/TAGALL ] || no "the menu opened meanwhile: $n of 120, none wanted while it is open"; rm -r $d
for at in 1 10000; do
    d=$(many dark 5001 5120); : > $d/ML/DATA/TAGALL; shoot set 5120 0 0 0 100000 $at 1; n=$(xmps $d)
    [ $(xmps $d) -lt 120 ] && [ ! -e $d/ML/DATA/TAGALL ] && grep -q "whole card: stopped" $d/ML/LOGS/PHOTOTAG.LOG || no "SET doesn't stop the whole card, menu opened at $at"; rm -r $d
done
d=$(many hills 5001 5002); shoot half 5000 2 100 10000 200000 0 1
[ $(xmps $d) = 2 ] || no "half pressed: $(xmps $d) of 2 done after it was let go"
[ "$(grep -c "screen" $o/shooting.txt)" = 1 ] && grep -q "screen. 5002" $o/shooting.txt || no "half pressed: tags on the screen at the wrong time"; rm -r $d
echo "shooting: ok"

# playback opens in the middle of the first photo, and of the second one
for ask in 30 115; do
    d=$(card); t="playback at $ask"; SD=$d ./$o/playback $ask > $o/playback.txt
    grep "^opened" $o/playback.txt | grep -qv "holds 0$" || no "$t: opened when nothing was going on, so this tests nothing"
    grep -q "^playing" $o/playback.txt || no "$t: never looked at while playing"
    grep "^playing" $o/playback.txt | grep -v "holds 0$" && no "$t: memory held while Canon plays"
    grep -q "^end: 4 done, holds 0$" $o/playback.txt || no "$t: not all done afterwards"
done
echo "playback: ok"
d=$(card); rm $d/ML/DATA/TAGALL; SD=$d ./$o/idle > /dev/null; [ -z "$(ls $d/ML/LOGS)" ] || no "idle, and yet something was written"; echo "idle: ok"
./$o/lines | grep -E "WIDE|COUNT" && no "a line of tags doesn't fit"; echo "lines: ok"
./$o/popup | grep -E "DIFFERENT|LEFT" && no "Canon's screen isn't put back"; echo "popup: ok"

# files from a card can be damaged: no step beyond the memory, whatever is in them
d=$(card); ./$o/damaged_photo $d/DCIM/100CANON/IMG_6684.CR2 6000 > $o/damaged.txt || no "a damaged photo, see $o/damaged.txt"
./$o/model_checks $o/TAGMODEL.BIN 400 > $o/checks.txt 2>&1 || no "the checks of a model: $(grep -m1 -E "error|GB" $o/checks.txt)"
./$o/damaged_model $o/TAGMODEL.BIN 400 >> $o/damaged.txt 2>&1 || no "a damaged model: $(tail -1 $o/damaged.txt)"
d=$(card); printf '\1' | dd of=$d/ML/DATA/TAGMODEL.BIN bs=1 seek=300000 conv=notrunc 2> /dev/null; SD=$d ./$o/whole_card > $o/bad_model.txt
[ $(ls $d/DCIM/100CANON | grep -c XMP) = 0 ] || no "a damaged model, and yet tags were written"
grep -q "screen.*can't be used" $o/bad_model.txt || no "a damaged model: not told on the screen"
echo "damaged files: ok"; cat $o/damaged.txt

# tags in another language: as they are in the sidecar, in English in the log
python3 -c "import json; print(json.dumps({t: t.upper() + ' \u00fc\u00f1' for t in json.load(open('model/model-160.json'))['tags']}))" > $o/names.json
d=$(card); python3 model/make_model.py $d/ML/DATA/TAGMODEL.BIN $o/names.json > /dev/null; SD=$d ./$o/whole_card > /dev/null
grep -q "<rdf:li>SKY üñ</rdf:li>" $d/DCIM/100CANON/IMG_6684.XMP || no "another language: not in the sidecar"
grep -q "IMG_6684.*sky" $d/ML/LOGS/PHOTOTAG.LOG || no "another language: no English in the log"
python3 model/relabel.py $d/ML/DATA/TAGMODEL.BIN | sed 's/$/ and some more/' > $o/names.txt
python3 model/relabel.py $d/ML/DATA/TAGMODEL.BIN $o/names.txt $o/LONG.BIN; cp $o/LONG.BIN $d/ML/DATA/TAGMODEL.BIN
rm $d/DCIM/100CANON/*.XMP; : > $d/ML/DATA/TAGALL; SD=$d ./$o/whole_card > /dev/null
grep -q "<rdf:li>SKY üñ and some more</rdf:li>" $d/DCIM/100CANON/IMG_6684.XMP || no "relabel.py: the module doesn't take its file"
echo "names: ok"

# new photos and no model: no tags on the screen. The memory is filled with 1s, as on the camera it isn't empty either
d=$(card); rm $d/ML/DATA/TAGALL $d/ML/DATA/TAGMODEL.BIN
SD=$d ASAN_OPTIONS=malloc_fill_byte=1:max_malloc_fill_size=100000000 ./$o/whole_card > $o/no_model.txt 2>&1 || no "no model: crashed, see $o/no_model.txt"
grep -qE "\[(screen|message)\]" $o/no_model.txt && no "no model, and yet tags on the screen"
echo "no model: ok"

# short of memory for a while, shorter and longer than the module tries quickly
for kind in list io model picture; do for seconds in 25 120; do
    d=$(card); rm $d/ML/DATA/TAGALL; log=$d/ML/LOGS/PHOTOTAG.LOG
    SD=$d ./$o/no_memory $kind $seconds > $o/no_memory.txt
    for i in 6684 6685; do [ -e $d/DCIM/100CANON/IMG_$i.XMP ] || no "no memory for $kind, $seconds s: IMG_$i was left out"; done
    [ $(grep -c "not enough memory" $log) = 1 ] || no "no memory for $kind, $seconds s: not told once in the log"
done; done
# never any memory: the whole card is given up, and goes on at the next start
for kind in io model picture; do
    d=$(card); SD=$d ./$o/no_memory $kind 9999 > $o/no_memory.txt
    grep -q "the whole card: not enough memory" $d/ML/LOGS/PHOTOTAG.LOG || no "no memory for $kind: the whole card wasn't given up"
    [ -e $d/ML/DATA/TAGALL ] || no "no memory for $kind: TAGALL is gone"
    grep -q "screen.*not enough memory" $o/no_memory.txt || no "no memory for $kind: not told on the screen"
done
echo "no memory: ok"
if command -v qemu-arm > /dev/null && command -v arm-none-eabi-gcc > /dev/null; then sh tests/arm.sh
else echo "ARM as the PC: NOT RUN, no qemu-arm or arm-none-eabi-gcc here"; fi
echo "all well"
