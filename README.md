# phototag

![A drawn camera from 2008 takes a photo of a lake and mountains. The photo is shrunk to 160 x 160 pixels, a neural network in the camera scores it, and the tags tree, sky, clouds, water, landscape, forest, hill, mountains and grass appear on the screen and in an XMP file beside the photo.](docs/phototag.gif)

A module for [Magic Lantern](https://github.com/reticulatedpines/magiclantern_simplified) that looks at each photo you take and writes what is in it beside the file, on the camera, with no phone and no network. Lightroom and other programs read the tags from the XMP sidecar on import.

After a shot of a street the card holds `IMG_1234.CR2` and `IMG_1234.XMP`, with keywords such as *sky, clouds, street, road, building, car*.

| | |
|---|---|
| Cameras | Canon 6D Mark II (firmware 1.1.1) and 5D Mark II (firmware 2.1.2). One file runs on both |
| Tags | 137, in English |
| Time for a photo | 2.3 s on a 5D Mark II from 2008 (average over 31 photos), 1.25 s on a 6D Mark II (435 photos) |
| How right it is | About 84% of the tags on photos it wasn't tuned on (130 photos marked by hand) |
| Model | MobileNetV2 0.5, 160 x 160, 49M multiplications, 8-bit integers, 0.96 MB |

It only reads the CR2, and never changes an XMP that is there already.

## Put it on a camera

You need a card with a working Magic Lantern for your camera and firmware. Unpack `phototag.<version>.zip` (from the releases, or built as below) into the root of the card, then switch the module on in ML's **Modules** tab and restart the camera.

In the **Shoot** tab, **Photo tags** switches it on and off. Inside it, **Whole card** does the photos that are there already, and **Show tags** chooses whether the tags appear on the screen after a shot.

**Tested so far:** on both cameras. The 6D Mark II has done hundreds of photos with it, the 5D Mark II a few dozen so far.

This is an experiment that runs on Magic Lantern, which itself comes with no warranty. Try it on a card you can afford to lose.

## Build it

On Linux or WSL:

    sudo apt install gcc make git python3-numpy python3-pil gcc-arm-none-eabi libnewlib-arm-none-eabi qemu-user
    scripts/get-ml.sh       # Magic Lantern's sources into ./ml
    tests/run.sh            # the module's code on the PC
    scripts/build.sh        # out/phototag.mo
    scripts/link-test.sh    # do both cameras' loaders take them?
    scripts/package.sh      # out/phototag.<version>.zip

On Windows with Docker Desktop, run the same scripts from Git Bash through `scripts/docker.sh`, for example `scripts/docker.sh tests/run.sh`. It makes the image with the tools the first time, and keeps `ml` in a Docker volume.

## What is where

| | |
|---|---|
| `modules/phototag` | the module: C, no floating point in the model |
| `model` | the trained model, its thresholds and names, and what turns them into `TAGMODEL.BIN` |
| `training` | the Colab notebooks it was trained with, on Open Images V7 |
| `eval` | how good it is on one's own photos, measured with the camera's own code |
| `tools` | pages for marking tags and picking photos |
| `tests` | tests on the PC, and the link test |

## Licences

The module, tests and scripts are under the GPL, version 2 or later, as Magic Lantern is (`COPYING`). `tests/linktest.c` comes from film-canon-film-simulator, GPL 2.0. `tools/photo-pick/libheif.js` is [libheif-js](https://github.com/catdad-experiments/libheif-js) 1.23.7, LGPL 3.0 (`COPYING.LESSER-3` and `COPYING-3` beside it). The model was trained on photos and labels of Open Images V7 (labels CC BY 4.0, photos listed there as CC BY 2.0) with SigLIP 2 (Apache 2.0) as the teacher, starting from timm's MobileNetV2 weights.
