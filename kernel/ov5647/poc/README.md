# OV5647 reduced-height POC — 2026-10-29

Small, opt-in research experiment, separate from the original pinned module.
All three additional fixed sensor-output modes are now compiled, booted,
enumerated and benchmarked on edge (Pi 5, 6.18.50+rpt-rpi-2712).
**Physical ROI, row sampling and image fidelity are NOT yet validated.**

## Reconstruction, not arbitrary register scanning

Sources are pinned by commit and SHA256 in `sources.json`:
- OmniVision preliminary datasheet, timing registers (§6.4):
  https://cdn.sparkfun.com/datasheets/Dev/RaspberryPi/ov5647_full.pdf
- Hermann-SW/fork-raspiraw commit `18fac55136f98960ccd4dcfff95112134e5e45db`,
  `ov5647_modes.h`, `raspiraw.c`, tools/640x128, tools/640x64, tools/640x32.
- Audited packaged Linux stock source, SHA256
  `da354174e9a9aba57fb59bd72650c199a7ab5fc03b3e1cdc65557a35c571a75c`.

Legacy scripts select mode 7, height H, top 0, vertical increment **hex 0x17**.
`raspiraw.c` writes height to 0x380a/b and increment to 0x3815. Top 0 is
actually a no-op (`if (cfg.top > 0)`); source-window end remains 0x079f.
Legacy VTS is floor(1e9 / (21165 ns * requested FPS)).

| Output | Legacy target | Legacy VTS | POC VTS | Why different |
|---|---:|---:|---:|---|
| 640x128 | 349 | 135 | 152 | Linux VBLANK_MIN=24 retained |
| 640x64 | 659 | 71 | 88 | Linux VBLANK_MIN=24 retained |
| 640x32 | 749 | 63 | 64 | Conservative 32-line blanking |

POC keeps HTS=1852, PLL 0x3036=0x69, pixel rate 87.5 MHz, full-rate CSI
link, 0x3814=0x71, 0x3815=0x17, 0x370c=0x0f, 0x4837=0x17.
Linux orientation/common-init/control handling remains unchanged; this is
not wholesale copying of the legacy initialization sequence. No PLL sweep,
userspace I2C writes, or reduced minimum blanking is performed.

The new modes retain stock full-window crop *metadata* because inferring
an effective physical ROI from H*4 would be unproven. Therefore these are
reduced-height sensor-output experiments, NOT proven exact physical crops.
The existing 640x240 profile retains its original 0x3815=0x35/window settings.
All four stock register tables and mode order are preserved verbatim.

## rev2: movable readout window (2026-12-14, verified on hardware 2026-12-14)

rev1 programs Y_ADDR_START = 0 for every reduced-height mode, so the
readout window sits at the top edge of the array (legacy `--top 0`).
rev2 (`window_offset.py`, applied by `generate.py`) makes the window
position adjustable and **centres it by default**:

- V4L2 subdev `set_selection(V4L2_SEL_TGT_CROP)` on the four hscam modes
  (640x240/128/64/32). The rectangle is in native pixel-array coordinates
  (top-left = `left,top`, like an image ROI). The size is fixed by the mode:
  2560 x 4*height (4x subsampling). Only `left`/`top` move; both are clamped
  to the active array and rounded down to even values (Bayer order).
- Every format set (each libcamera configure) resets the window to the centre.
  Changing it while streaming returns `-EBUSY`. Stock modes keep their fixed crop.
- Registers: X start/end move together (2592-column window), Y start =
  `top - 6`; Y end stays 0x079f for 128/64/32 (legacy `--top` behaviour) and
  moves with a 992-row window for 640x240. Written in software standby.
- Nominal mapping `crop.left = X_START + 16`, `crop.top = Y_START + 6` comes
  from the stock VGA/full modes. Physical position still needs a structured target.

| Mode | Window size | Default (centred) left,top | Range left | Range top |
|---|---|---|---|---|
| 640x240 | 2560x960 | 32,498 | 16..48 | 6..970 |
| 640x128 | 2560x512 | 32,722 | 16..48 | 6..1438 |
| 640x64 | 2560x256 | 32,850 | 16..48 | 6..1694 |
| 640x32 | 2560x128 | 32,914 | 16..48 | 6..1822 |

Horizontal play is small (±16 px) because the 640-column output already
spans 2560 of the 2592 active columns.

Userspace: `hscam-capture --crop-offset X,Y` (either value may be `center`)
moves the window after libcamera configuration; the capture output and the
HSCAP manifest record the window actually used (`sensor-crop=`). `hscam-live`
has Window X/Y fields (blank = centred). The old `--crop X,Y,W,H` stays for
native-ROI sensors and is refused when the size is fixed by the mode.

Build and staging (rev1 stays preserved in `/var/lib/hscam-poc/`):

```sh
python3 kernel/ov5647/poc/generate.py   # -> kernel/work/ov5647-poc-rev2-module
make -C /lib/modules/$(uname -r)/build M="$PWD/kernel/work/ov5647-poc-rev2-module" modules
sudo bash kernel/ov5647/poc/manage-rev2.sh stage     # restage for a rebuilt rev2
sudo reboot
# rollback to rev1: sudo bash kernel/ov5647/poc/manage-rev2.sh restore; sudo reboot
```

Host check earlier: the rev2 transform applied to the upstream `rpi-6.18.y`
`ov5647.c` compiled without warnings (x86_64 build, not the pinned Pi
source). Two fixes were needed before it ran on the Pi:

- `window_offset.py` hooked `sensor->hscam_streaming` on a
  `__v4l2_ctrl_grab(sensor->vflip, ...)` line that does not exist in the
  pinned packaged `ov5647.c`; it now hooks `ov5647_s_stream` instead.
- Sensor-subdev discovery (`src/media/sensor_subdevice.cpp`): the rpi/pisp
  pipeline's libcamera `SystemDevices` property lists only the video capture
  nodes and omits the sensor subdev, so crop capabilities were never found.
  Discovery now falls back to scanning `/sys/class/video4linux` for
  `v4l-subdev*` nodes named after the camera model when `SystemDevices`
  yields no model match.

Hardware verification (Pi 5, kernel `6.18.50+rpt-rpi-2712`, 2026-12-14):

```sh
python3 kernel/ov5647/poc/generate.py &&
make -C /lib/modules/$(uname -r)/build M="$PWD/kernel/work/ov5647-poc-rev2-module" modules
# ov5647.ko built clean; srcversion 6988A7C04136322D60DB780
sudo bash kernel/ov5647/poc/manage-rev2.sh stage && sudo reboot
# after reboot: /sys/module/ov5647/srcversion == 6988A7C04136322D60DB780,
# no probe errors in dmesg; hscam-inspect: 5 official + 3 experimental modes,
# "sensor crop: position settable (size fixed by mode)", bounds 16,6+2592x1944

build/hscam-capture --mode 9767e16d3bd1ba1d --size 640x128 --raw \
  --representation uncompressed --frame-duration-us 3333 --exposure-us 3000 \
  --frames 300 --output build/hscam-rev2-default.hscap
# configured ... sensor-crop=32,722+2560x512 (default centred, also recorded
#   in the manifest), 299.16 FPS, 300 frames, 0 gaps/overruns

build/hscam-capture --mode 9767e16d3bd1ba1d --size 640x128 --raw \
  --representation uncompressed --frame-duration-us 3333 --exposure-us 3000 \
  --gain 1 --crop-offset 16,16 --frames 300 --output build/hscam-rev2-moved.hscap
# configured ... sensor-crop=16,16+2560x512, 298.85 FPS, 0 gaps/overruns

build/hscam-export image build/hscam-rev2-default.hscap --frame 0 --output f.png
# frames.bin holds 16-bit left-aligned RAW10; PNG export is an 8-bit preview
```

Policy checks on hardware: `--crop-offset 0,0` clamps to `16,6` (not
rejected); `1000,1000` clamps to `48,1000`; the maximum `48,1438` is
accepted; window size always stays `2560x512`; setting the selection with
`v4l2-ctl` while a capture is streaming fails with `Device or resource
busy` and leaves the configured window intact. Frame rate and payload
survive an offset change (300/300 frames saved in both captures).

Physical geometry is **not** yet proven: proving that offset X,Y selects
the intended array region needs a structured chart target; a uniform or
textureless scene cannot distinguish window positions. No `hscam-qualify
--check-window` gate exists yet; the window policy currently lives in the
kernel clamp/`-EBUSY` behaviour documented above.

## Bayer mosaic check (2026-12-14)

**Decision (Human User, 2026-12-14): rev3 sets `0x3815 = 0x35` for the
640x128/64/32 modes** (variant C below; profile
`ov5647-poc-128-64-32-rev3-bayer-0x35-unvalidated`). The 640x240 mode
already used `0x35`. The sampling switches stay for experiments.

A 640x128 snapshot from `hscam-live` shows a one-pixel green/magenta
checkerboard. Recovering the mosaic from that PNG (bilinear keeps each
pixel's own sample) gives:

- even columns ≈ 40, odd columns ≈ 50 in **every** row; rows do not alternate;
- re-rendering with all four Bayer orders leaves the pattern in place;
- `|p(y)-p(y+1)| / |p(y)-p(y+2)|` = 0.62 along rows, 1.88 along columns
  (a valid mosaic is well above 2 on both axes).

So the frame is not a 2x2 Bayer mosaic; no demosaic order can render it
cleanly. The converter is not the cause. Cause confirmed on hardware
(see the sampling results below): the sampling increment, not the
demosaicing, produces the checkerboard; the fix needs `0x3815 = 0x35` or
`0x3815 = 0x71`, not `0x17`. The legacy
mode 7 table itself used `0x3815 = 0x35` and `0x3821 = 0x03`. Row 0 of the
frame is also dark (mean ≈ 3).

Tools:

- `hscam-export stats` now prints per-phase means and the row/column
  alternation ratios with a verdict (`ok`, `weak`, `NO colour alternation`).
- `hscam-export mosaic CAPTURE --frame N --output f.png` writes the samples
  as grey levels without demosaicing.
- Driver switches (rev2 module, read at each stream start, no reboot):
  `/sys/module/ov5647/parameters/hscam_x_inc`, `hscam_y_inc`
  (`0` = table, or `0x17`/`0x71`/`0x35`/`0x53`) and `hscam_bin`
  (`-1` = table, bit 0 vertical, bit 1 horizontal binning). The active
  values are logged in `dmesg` at stream start.

Planned comparison (640x128, bright static scene, 33333/25000 µs, gain 1),
with `stats` and `mosaic` per variant, then timing at 300 FPS for the winner:

| Variant | y_inc | bin | Expectation |
|---|---|---|---|
| current | table (0x17) | table (V+H) | rows do not alternate |
| A | 0x17 | 0 (off) | rows alternate (rows 0,7,8,15…) |
| B | 0x71 | 0 | rows alternate, tight cells (rows 0,1,8,9…) |
| C | 0x35 | table | as legacy mode 7 |
| D | 0x71 | 2 (H only) | B with horizontal binning kept |

### Sampling results (run 2026-12-14, all variants measured)

Module under test: `kernel/work/ov5647-poc-rev2b-module` built with
`python3 kernel/ov5647/poc/generate.py --output kernel/work/ov5647-poc-rev2b-module`
and staged via `manage-rev2.sh restage` + reboot (1 of 3 allowed). srcversion
`C0F2B2F2B3155E03B56882A`, sha256
`d6b3313c14f06437e80855f852554b12340f6a53529572479857b8c306666863`. The
driver log confirmed the active parameters at every stream start, e.g.
`ov5647 10-0036: hscam sampling override mode=9767e16d3bd1ba1d x_inc=0x3814:0017 y_inc=0x3815:0071 bin=0x3820:02`.

Exposure calibration (640x128, 33333 us duration, gain 1): exposure 3000 us
chosen (p50=26, p95=555, near-white 2.1%); p99 stays pinned at 1023 by small
specular highlights on the chart at any exposure, so p95 was used as the
headroom metric.

30-frame captures (`--frame-duration-us 33333 --exposure-us 3000 --gain 1`,
stats/mosaic/image of frame 15 in `out/handoff-0002/sampling/<variant>/`):

| Variant | y_inc | bin | rows ratio | cols ratio | verdict | row0 mean / rest mean |
|---|---|---|---:|---:|---|---:|
| current | 0x17 | 0x20 V+H | 0.52 | 1.05 | rows NO, cols WEAK | 0.13 |
| A | 0x17 | 0x00 | 0.54 | 1.02 | rows NO, cols WEAK | 0.13 |
| B | 0x71 | 0x00 | 4.35 | 6.51 | ok / ok | 0.15 |
| C | 0x35 | 0x20 V+H | 4.36 | 6.75 | ok / ok | 0.14 |
| D | 0x71 | 0x02 H only | 4.36 | 6.77 | ok / ok | 0.14 |

Key findings:

- Expectation A is wrong: `y_inc=0x17` does **not** alternate rows even with
  binning off; the increment `0x17` itself is the problem.
- B, C and D all restore a valid alternating Bayer mosaic. C is exactly the
  legacy raspiraw mode-7 sampling (`0x3815=0x35` + table binning), confirming
  the historical setting.
- Row 0 stays dark (≈0.13-0.15 of the other rows' mean) in every variant,
  including valid-mosaic ones: an unrelated readout/register artifact, not a
  binning symptom.
- Timing with D vs the table default (same session): 640x128 600 f @3333/3000:
  299.949 vs 299.810 FPS; 640x64 500 f @2000/1693: 498.782 vs 498.844;
  640x32 650 f @1538/1227: 650.698 vs 650.656. 0 gaps/overruns both. Bayer
  stats at the test rates (D): 128 rows 4.34 / cols 6.74 ok; 64 4.16/6.00 ok;
  32 3.53/4.37 ok (the table default fails row alternation in all three).
- Physical geometry: quarter-resolution NCC matching of 640x128 crops against
  a 2592x1944 full-frame raw reference (both with D applied) places the
  `center,1000` crop at quarter-grid (x=5,y=249) and the default centred
  crop at (5,179), within one quarter-cell (4 sensor pixels) of the expected
  (4,248)/(4,179); the extreme `center,6`/`center,1438` windows were
  inconclusive only because the top/bottom bands of this bench scene carry no
  structure (std ≈1 ADU even at gain 16). The vertical mapping
  crop.top -> frame rows is confirmed to within 4 sensor rows.
- **Recommendation:** set `0x3815 = 0x35` for the three window modes (variant
  C = validated raspiraw mode-7 sampling; keep table binning 0x20). D
  (`0x3815=0x71`, binning 0x02) scores marginally higher alternation ratios
  and is a viable alternative, but C has historical precedent and leaves the
  proven binning untouched. Parameters were reset to `0 0 -1` after the runs.


## Results

RAW10 in left-aligned SGBRG16, 1280-byte stride, two application DMA buffers.
Payload was saved during all probes and final soaks, not discarded.

| Output | Requested final FPS | Steady measured FPS | Saved frames | Gaps/overruns |
|---|---:|---:|---:|---|
| 640x128 | 300 | 298.62 | 3000 | 0/0 |
| 640x64 | 500 | 502.14 | 5000 | 0/0 |
| 640x32 | 650 | 655.95 | 6500 | 0/0 |

Steady statistics exclude the first 0.5 s of requested frames; original
metadata/logs retain startup. Whole-run averages: 298.545, 501.732, 655.398.
Startup max intervals were 9–10 ms; steady maxima were 3.430, 2.037, 1.585 ms.
At 700 requested FPS, 640x32 had a 41.151-ms steady interval and was rejected.
No CSI/capture errors found in the bounded kernel-log review. Stock VGA
recovery captures succeeded after every profile. These are tested rates,
not exhaustive maximum searches or production qualification.

Images at high rates are near black (RAW p95=16–17 / 1023). Additional 30-FPS,
25-ms exposure / 8x gain images have p95=36/39/38 for 128/64/32;
240-row control p95=48, stock VGA control p95=107. Thus all current controls
are dim. Three adjacent sampled payload hashes differ in each soak, but
noise alone can do that: this does NOT prove independent scene sampling.
A well-lit chart and moving/timed target are still needed to validate ROI,
Bayer phase, aspect ratio and nonrepeating rows. No image-validity pass claimed.

## Files and reproduction

Implementation: `generate.py`, `benchmark.py`, `manage.sh`, two test files,
`fetch_sources.py`, `sources.json`, all in this directory. Manual exposure/gain
support in the generic qualifier is a separate change from this POC runner.

From repository root:

```sh
python3 kernel/ov5647/poc/fetch_sources.py
python3 kernel/ov5647/poc/test_profiles.py
python3 kernel/ov5647/poc/test_benchmark.py
# Requires the audited stock source at the original generator's default path.
# Refuses to overwrite an existing generated POC directory.
python3 kernel/ov5647/poc/generate.py
make -C /lib/modules/$(uname -r)/build M="$PWD/kernel/work/ov5647-poc-module" modules
# Deployment is guarded by exact kernel, previous/new hashes and vermagic.
sudo bash kernel/ov5647/poc/manage.sh stage
sudo reboot
# Reconnect, verify live srcversion + all mode IDs before running:
python3 kernel/ov5647/poc/benchmark.py --output qualification/work/NEW-UNUSED-DIR
```

Existing evidence, preserved (~1.9 GiB):
`qualification/work/ov5647-poc-128-64-32-20261029/`.
Includes per-frame metadata, HSCAP payload/index, raw PNGs, statistics,
JSON results, recovery logs, provenance and kernel log. Bright control PNGs:
`128-bright-25ms-g8.png`, `64-bright-25ms-g8.png`, `32-bright-25ms-g8.png`.

## Current deployment / rollback

POC loaded and selected on next boot. Module SHA256:
`bc88ac19568d23a54785206b5d0aa808e4198b3be24e7b4e797ce7437b35af93`.
Live srcversion `92DF7E5477531205179644B` agrees with built module.
Previous 640x240-only module preserved byte-for-byte at
`/var/lib/hscam-poc/ov5647-before-poc.ko`. Packaged stock module untouched.
Original single-mode staging/probe helpers deliberately reject this new hash.

To return to the previous 640x240 module:

```sh
sudo bash kernel/ov5647/poc/manage.sh restore
sudo reboot
```

After that, the original `manage-module-override.sh unstage` + reboot can
restore packaged stock. Never unload/reload the active sensor driver.

## Capture and lighting insights

Relighting the same scene changed the RAW distribution substantially. At
25 ms / 8x gain, the new 128/64/32-row captures had medians 204/173/154
and 16–25% near-white samples (RAW10 white=1023). They were over-amplified
for parts of that scene. At 1x gain, the subsequent medians were 27/24/23;
near-white samples fell to 4.87% / 0.05% / 0%. These are sequential captures,
not a calibrated gain-linearity experiment: lighting/scene may change.
This supports illumination/exposure as an important cause of the prior dark
frames, but does not independently validate the sensor sampling geometry.

Preserved local comparisons (not committed):
- `qualification/work/ov5647-poc-relit-20261029T184529Z/`: 25-ms / 8x gain
  at 30 FPS, plus short-exposure / 4x gain at 300/500/650 FPS.
- `qualification/work/ov5647-poc-gain1-20261029T184736Z/`: matching requested
  exposure settings at 1x gain. The 500/650-FPS images are still very dim;
  add light rather than extending exposure beyond the frame period.

Current mode IDs (verify with `build/hscam-inspect --json` on another build):

| Sensor output | Mode ID | Tested target FPS | Duration us | Exposure example us |
|---|---|---:|---:|---:|
| 640x128 | `9767e16d3bd1ba1d` | 300 | 3333 | 3000 |
| 640x64 | `8dc77e56ce364936` | 500 | 2000 | 1693 |
| 640x32 | `278ef754bfecebef` | 650 | 1538 | 1227 |

Frame rate is approximately 1e6 / frame duration. Keep exposure shorter
than the duration with margin; shorter exposures reduce motion blur but
need more illumination. Start gain at 1 or 2, then try 4 if needed. Gain
amplifies noise and may clip highlights. The driver quantizes requested
exposure/timing: always inspect the actual per-frame values.

```bash
cd ~/workspace/rpi-highspeed-camera
OUT="qualification/work/capture-$(date +%Y%m%d-%H%M%S-%N)"
build/hscam-capture \
  --mode 9767e16d3bd1ba1d \
  --raw --size 640x128 --representation uncompressed \
  --frame-duration-us 3333 --exposure-us 3000 --gain 1 \
  --frames 600 --output "$OUT.hscap"
build/hscam-export stats "$OUT.hscap" --frame 300
build/hscam-export image "$OUT.hscap" --frame 300 --output "$OUT.png"
```

For bright, low-speed geometry inspection use duration 33333 us, exposure
25000 us, gain 1. For the smaller outputs change **both** mode ID and size,
and use the matching duration/exposure pair above. `--frames` is a count,
not seconds; choose a valid export index smaller than the saved frame count.

HSCAP output directories cannot be overwritten (`--overwrite` does not exist).
Assign a fresh `OUT` each run; do not delete old evidence to reuse a filename.
The POC benchmark likewise refuses an existing output directory.

Data path: CSI/CFE DMA writes RAM buffers; hscam maps these DMA-BUFs and
writes leased frames to HSCAP `frames.bin` through buffered filesystem I/O.
It does not accumulate the entire series before saving. Linux page-cache RAM
can absorb short write bursts; a successful short recording is not proof of
sustained SSD throughput or power-loss durability. PNG reconstruction is
performed after capture, not inside the camera completion callback.

The generic manifest accepts `manual_controls.exposure_us` and
`manual_controls.analogue_gain` for both timing workers and visual evidence.
That is not automatic exposure tuning. Its current 4-ms manifest setting
cannot fit every shorter-period mode; use the POC runner's per-rate exposure
policy for this multi-mode campaign. Its warm-up exclusion is specific to
POC statistics, not a fix to the generic qualification worker.
