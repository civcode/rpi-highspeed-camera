# Handoff 0002

## Tier
2

## Objective
Find a sensor sampling setting under which the 640x128/64/32 modes deliver a
valid Bayer mosaic, and check the physical position and y direction of the
movable readout window against a full-resolution reference frame. This is a
study turn: the result is a recommendation with measurements, not a new default.

## Context
First rule: never overwrite boot images or the stock kernel module; only one
driver bound to the sensor; no userspace I²C writes to a kernel-owned sensor.

A 640x128 preview shows a one-pixel green/magenta checkerboard. The recovered
mosaic alternates between columns but not between rows, so it is not a 2x2
Bayer pattern (analysis: `kernel/ov5647/poc/README.md`, "Bayer mosaic check").
Suspected cause: `0x3815 = 0x17` together with vertical binning kept from the
VGA table.

Merged into `dev` since report 0001 (host-compiled, not yet on hardware):
- `hscam-export stats` prints `bayer_phase_mean`, `bayer_alternation rows=…
  columns=…` and a `bayer_check` verdict (`ok` ≥ 2, `weak`, `NO colour
  alternation` < 1.2). `hscam-export mosaic` writes undemosaiced grey PNGs.
- rev2 driver switches in `/sys/module/ov5647/parameters/`: `hscam_x_inc`,
  `hscam_y_inc` (0 = table, or 0x17/0x71/0x35/0x53, write as decimal or hex
  accepted by the kernel, e.g. `0x71`), `hscam_bin` (-1 = table, bit 0
  vertical, bit 1 horizontal binning). Applied at each stream start, logged
  in `dmesg`. They need a rebuilt rev2 module (`manage-rev2.sh restage`).

The Human User sets up a static, well-lit scene with sharp edges and some
colour (for example a printed chart with text and coloured patches) before
starting this turn. If the scene is dark or textureless, report that and do
only the work that does not depend on it.

## Tasks
1. Build userspace, run ctest. Regenerate the module into a fresh directory
   (`generate.py --output kernel/work/ov5647-poc-rev2b-module`), build it,
   `sudo bash kernel/ov5647/poc/manage-rev2.sh restage
   kernel/work/ov5647-poc-rev2b-module/ov5647.ko`, reboot, confirm srcversion
   and that the three parameters exist with defaults `0 / 0 / -1`.
2. Exposure: 640x128, frame duration 33333 µs, gain 1; choose an exposure so
   `stats` p99 is below ~90 % of white. Use the same settings for all variants.
3. Variants on 640x128, 30 frames each, `stats`, `mosaic` and `image` for
   frame 15, outputs in `out/handoff-0002/sampling/<variant>/`:

   | Variant | hscam_y_inc | hscam_x_inc | hscam_bin |
   |---|---|---|---|
   | current | 0 | 0 | -1 |
   | A | 0x17 | 0 | 0 |
   | B | 0x71 | 0 | 0 |
   | C | 0x35 | 0 | -1 |
   | D | 0x71 | 0 | 2 |

   Reset the three parameters to `0 0 -1` after the last variant.
4. For the best variant (both alternation ratios `ok`, cleanest `image`
   preview): a timing capture at 300 FPS (3333/3000 µs, 600 frames), and
   one `stats` each on 640x64 and 640x32 at their tested rates. Compare
   with the default settings in the same session.
5. Geometry: capture one frame of the stock 2592x1944 mode (no crop offset)
   of the same scene, then 640x128 with the best variant at `--crop-offset
   center,6`, default, and `center,1438`. Locate each 640x128 frame in the
   full frame (4x reduced reference, normalised cross-correlation is enough)
   and report the found top-left in full-frame pixels next to the requested
   `crop.top`, and which image direction increasing `y` moves. Study code goes
   in `experiments/ov5647-window-geometry/` and is committed.
6. Note whether row 0 of the 640x128 frame is dark in each variant.

## Constraints
- Study turn: do not change mode tables, `generate.py` defaults or the
  library. Allowed changes: files under `experiments/ov5647-window-geometry/`, and fixes to
  `tools/export/main.cpp` or `src/raw/render.cpp` if the new stats/mosaic
  output is broken.
- Explicitly allowed this turn: building the module, `manage-rev2.sh
  restage|restore`, writing the three `hscam_*` module parameters with the
  values in task 3, and up to two reboots. Not allowed: other module
  parameters, boot files, `config.txt`, the stock module, the rev1 backup.
- Do not edit `.ai/STATUS.md` or `.ai/PROJECT.md`.

## Completion Criteria
- Task 3 table filled (phase means, both ratios, verdict, row-0 note) for
  all five variants, or the reason a variant could not run.
- A recommended sampling setting (or "none valid") with its timing result.
- Geometry result from task 5, or the reason it could not be determined.

## Reporting
The variant table; recommendation and timing next to default; geometry
offsets and y direction; srcversion and SHA256 of the restaged module;
paths in `out/handoff-0002/`.
