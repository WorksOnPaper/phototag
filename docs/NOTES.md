# Notes

## How a photo gets its tags

1. `tagscan.c` waits until the camera has rested for 3 s, then takes the photos that came in, up to 100 at a time.
2. `cr2pic.c` finds the 160 x 120 thumbnail in the first 48 KB of the CR2, decodes it, and turns it upright.
3. `tagnet.c` runs the model from `ML/DATA/TAGMODEL.BIN`. A tag is set when its score passes its own threshold, 12 at the most.
4. The XMP is written beside the CR2: `dc:subject` with the tags. The log gets one line with the time of every stage.

## Which photos, and when

- A photo's turn comes by its file number. If its file isn't on the card yet (after a burst the camera goes on writing), the others are done meanwhile and it is looked for again, for 60 s after the last shot, or after it was first missed if shooting goes on. After that it is taken for a JPEG without a CR2, or a deleted photo, and passed over.
- At the start the last 20 numbers are looked at once more, if **Photo tags** is on. That gets the photos taken while the camera was starting (the module is ready some 6 s after the switch) and those that were waiting when it was switched off. They aren't shown on the screen. Photos taken while **Photo tags** was off are among them, if it was switched on again before the restart.
- With nothing to do, the card is only asked whether files are there: the model isn't loaded and the log isn't written.
- ML's menu keeps new photos waiting, so that no tags show up over it. The whole card goes on in the menu of the 5D Mark II. On the 6D Mark II that menu is open over Canon's playback (`GUIMODE_ML_MENU` is `GUIMODE_PLAY` there), where the module holds no memory: so **Start** closes the menu, and opened meanwhile it says "Paused". A test that leaves this out passes and proves nothing for that camera.
- While photos are worked on, the camera is kept from switching itself off. While the whole card waits for something else (playback, a half-pressed button), it isn't: switched off, the card is gone on with at the next start. That is also so after a freeze: to stop it for good, delete `ML/DATA/TAGALL` on a computer.

## Switching off

ML sets `ml_shutdown_requested` and calls the modules' deinit functions, and Canon waits for those. It does not wait for our task: on the 6D Mark II, switched off in the middle of the whole card, the last lines of the log were lost. So the log is written and closed in `phototag_deinit()`. The task only stops.

## Files on the card

| | |
|---|---|
| `ML/modules/phototag.mo` | the module |
| `ML/DATA/TAGMODEL.BIN` | model, tag names and thresholds. Another model needs no other module |
| `ML/DATA/TAGALL` | an empty file: every photo without an XMP is done at the next start. **Whole card** in the menu makes it, or you do, on a computer. It goes away when finished or stopped |
| `ML/LOGS/PHOTOTAG.LOG`, `.OLD` | the log |
| `ML/SETTINGS/phototag.en`, `phototag.cfg` | made by Magic Lantern: the module is on; its settings |

## The camera

- **Video playback.** Canon wants its shooting memory free before it plays a video. A module that holds some of it freezes the camera. So phototag gives everything back when playback opens; `tests/playback.c` checks that.
- **Popup.** On the 6D Mark II the module draws on the layer over Canon's menu and puts the old pixels back. On the 5D Mark II it uses `NotifyBox`, three lines and 98 characters, and "+N" for the rest.
- Loading the model takes about 0.1 s, so it isn't worth keeping it in memory.

## The model

- `TAGMODEL.BIN` has a checksum in its header, and the module refuses a file that doesn't match: a wrong bit in a model gives wrong tags without a sign. Everything else the file asks for is checked too (`tagnet_mem`), so a damaged one can't make the camera read beyond its memory.
- MobileNetV2 0.5 at 160 x 160, 8 bits per channel. At 224 x 224 it was twice as slow and no better on the 130 marked photos (see below) (average precision 0.848 against 0.875), so 224 was dropped.
- Trained on Open Images V7: labels made by people, plus soft answers of SigLIP 2 for the rest, then fine-tuned with the weights rounded to 8 bits.
- Model 2 learned 184 tags. Model 3 went on from it with 94 photos of one cat; that took the cat from 17 to 33 of 42 unseen photos.
- `model/report-160.csv` has the measured quality of all 184 tags. A tag was switched on if at least 75% of its uses were right and it found at least 10% of the cases, or by hand. A few were kept with 68% and 8%, because model 2 had them on.
- `model/thresholds.csv` is that, fitted to the 130 marked photos. **airplane** and **animal** were lowered again by hand: `evaluate.py --fit` wants them higher because of a handful of wrong ones, and for animal that lost 17 right tags for 3 wrong. Don't copy its output without looking at those two.
- 130 photos are few. Look at the figure for held-out photos before believing a gain.

## What the tests stand on

- `tests/sym/*.sym` are the symbols of Magic Lantern as it runs on the cameras, and the link test is only as good as they are. Both are the files of the same name in `ML/modules` on a card with a working Magic Lantern. Take them from the card again after a new build of Magic Lantern for the camera.
- `scripts/get-ml.sh` fetches the sources the module is compiled against. They needn't be the build on the camera, but what the module uses of them has to be the same there: the functions by name, and the layout of `struct card_info`, `struct menu_entry` and the settings.
- `tests/arm.sh` runs the model's ARM code under qemu-arm and compares every score with the PC's. `tests/run.sh` calls it.

## Versions

As in Magic Lantern, a module has no number that someone raises. Its version is the date and the commit of the last change in `modules/phototag`, for example `2026-12-30.04881f1`.

- It changes by itself with a commit to the module, and with nothing else: not with documents, tests, tools or a new build of the same code.
- `scripts/version.sh` works it out and `scripts/build.sh` puts it into the module. It is on the module's page in ML's **Modules** tab ("Last update"), and in the first line of the log at every start.
- `-dirty` at the end means the source had changes that weren't committed. Such a build is for the PC only: `scripts/package.sh` refuses it, so every file on a camera can be traced to its source.
- The archive is `phototag.<version>.zip`. A new model changes the name of the archive, and not the version of the module.
- Several fixes go to the camera together, as one build. Commits say why, with the area in front, as Magic Lantern asks: `phototag: don't show tags when there is no model`.

## Training in Colab

- `training/v2` makes the photos, labels, teacher's answers and model 2. `training/v3` goes on from that folder with one's own photos.
- Make a notebook: `python3 training/build_notebook.py v3`. In Drive, the folder `camera-tags` holds `v2` and `v3`; the photo archives go into `camera-tags/my_photos*`, and `labels.txt` (what is on them) into `my_photos_2`.
- A T4 is enough. Checkpoints are saved, so an interrupted run goes on.
- **Decode JPEGs on the processor.** torchvision's decoder on the graphics card corrupted memory, which showed up much later as `nan` in the 8-bit weights. The notebooks check that the calibration is finite.

### A new model into the repository

1. Take `model-160.json`, `model-160.npz` and `report-160.csv` from the results. Drop `ref_in` and `ref_out` from the npz: they are photos of other people.
2. Update `thresholds.csv`, run `eval/evaluate.py --fit` and decide on the thresholds.
3. `scripts/package.sh`, `tests/run.sh`.

## Marking photos

`tools/build_pages.py` makes two pages that work without a network and send nothing anywhere.

- `out/tag-check.html`: open a folder with CR2s and XMPs, mark each tag, save a zip. Unpack it into `data/private/marks`.
- `out/photo-pick.html`: picks varied photos out of a big folder, HEIC too, and saves them small.

## Lightroom

It reads the XMP when it imports the CR2, and the tags become keywords in the catalogue. For photos that are imported already, *Read Metadata from File* brings the tags in, but can undo edits that are only in the catalogue. Exported files carry keywords if *All Metadata* is chosen.
