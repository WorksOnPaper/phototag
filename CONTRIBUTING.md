# Working on phototag

Read `README.md` for the overview and `docs/NOTES.md` for what was learned the hard way, before changing the module, the model or the training.

## Commands

    scripts/get-ml.sh          once: Magic Lantern at the right commit into ./ml
    tests/run.sh               PC tests with address and undefined behaviour checks, and the ARM code under qemu
    scripts/build.sh           out/phototag.mo
    scripts/link-test.sh       links it as the camera does, for both cameras
    scripts/package.sh         out/phototag.<version>.zip, for the card
    eval/evaluate.py [--fit]   needs your own marked photos in data/private
    training/dry-run.sh        both notebooks on made-up data

On Windows, put `sh scripts/docker.sh` before each, with Docker Desktop running. The dry run needs torch, which isn't in that image.

Before a file goes to a camera: tests, build, link test, package. How versions work is in `docs/NOTES.md`.

## Rules for the module

- One `.mo` for both cameras. `rgb_vram_info` is a weak symbol that `scripts/build.sh` has to keep global; the unwind tables have to be stripped.
- A module that fails to link or takes too much memory at the start hangs the camera. Never skip the link test.
- `FIO_ReadFile` only into memory from `fio_malloc`.
- Take no big memory while Canon plays photos or video, and give way at once to the shutter button.
- Memory can be short for a while. A photo then waits; it is never skipped.
- Only read the CR2. Never touch an XMP that is there already: Lightroom keeps edits in the same file.
- The model runs on integers only. `modules/phototag/tagnet.c` must give the same numbers on the PC and on the camera; `tests/arm.sh` checks that.
- Files from the card may be damaged, the model too. Whatever is in them, nothing is read or written beyond our memory; `tests/damaged_*.c` try that.
- A photo is never left without tags for good because of when it was taken. `tests/shooting.c` plays bursts, a slow card and a camera that is switched off.

## Style

Everything is in English. New code follows Magic Lantern's `doc/CODING_STYLE`: four spaces, braces on their own lines, lines of 80 characters, `lower_case_with_underscores`, one statement to a line. Comments say why, above all where the camera's behaviour is the reason.

`.clang-format` does the layout. Run it before a commit:

    sh scripts/docker.sh -c 'clang-format-18 -i modules/phototag/*.[ch] tests/*.h tests/[!l]*.c tests/lines.c'

Commit messages say why too, with the area in front, as Magic Lantern's `CONTRIBUTING.md` asks.
