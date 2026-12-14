# Report 0001 — handoff 0001 (Tier 2): rev2 movable readout window on hardware

**Date:** 2026-12-14. **Branch:** `dev`. **Base commit:** `8f79c24`.
**Iteration:** 1. **Outcome:** rev2 built, staged, running; all policy
checks pass; two fixes were required (see 2 and 3).

## 1. Rev2 module

- Built from `generate.py` against the pinned packaged source on the Pi
  (kernel `6.18.50+rpt-rpi-2712`), zero warnings/errors.
- `ov5647.ko` SHA256 `5c777e653c983f2a6bda9b0997c642eb5bcf5b0fb17a82703bd99364b3ac3276`,
  srcversion `6988A7C04136322D60DB780` (rev1 is `92DF7E5477531205179644B`).
- `manage-rev2.sh stage` + 1 reboot (1 of 3 allowed). After reboot
  `/sys/module/ov5647/srcversion` matches rev2, no probe errors, 5 official
  + 3 experimental modes enumerated. rev1 backup preserved.

## 2. Generator anchor fix

`window_offset.py` failed against the pinned `ov5647.c`: the
`__v4l2_ctrl_grab(sensor->vflip, enable)` anchor (present in the upstream
tree used for the earlier host-only compile) does not exist in the packaged
source. The streaming-state hook now inserts `sensor->hscam_streaming =
enable;` in `ov5647_s_stream`. All other anchors matched unchanged.

## 3. Userspace discovery fix (required for any crop use)

The rpi/pisp pipeline's libcamera `SystemDevices` property lists 11 device
nodes (81:3-6, 81:17-23) and omits the ov5647 subdev node (81:27), so
`SensorSubdevice::discover` found nothing and capture refused
`--crop-offset` with "camera does not expose a movable sensor readout
window". `src/media/sensor_subdevice.cpp` now falls back to scanning
`/sys/class/video4linux` for `v4l-subdev*` nodes named after the camera
model when `SystemDevices` yields no model match. `hscam-inspect` then
reports "sensor crop: position settable (size fixed by mode)", bounds
`16,6+2592x1944`.

## 4. Default window per mode (300-650 frame captures, 0 gaps/overruns)

| Mode | Default `sensor-crop` (recorded in stdout **and** manifest) | FPS (rev1 for comparison) |
|---|---|---|
| 640x240 | 32,498+2560x960 | 29.8553 (rev1 29.8551) |
| 640x128 | 32,722+2560x512 | 299.16 default / 298.85 moved (rev1 298.62) |
| 640x64  | 32,850+2560x256  | 498.81 (rev1 502.14) |
| 640x32  | 32,914+2560x128  | 650.74 (rev1 655.95) |

All defaults equal the design table (centred within bounds `16,6+2592x1944`).
Frame payload survives offsets: all captures saved every frame
(`frames.bin`, 16-bit left-aligned RAW10 validated by direct payload
inspection; PNG export is an 8-bit preview render).

## 5. Movement

`--crop-offset 16,16` on 640x128: applied window read back as
`16,16+2560x512` (driver selection, capture line and manifest agree);
300 frames at 298.85 FPS, 0 gaps/overruns. The window moved 16 columns
left and 706 rows **up** relative to the default (`top - 6` register
mapping). A frame-level proof of absolute position is not possible with
the current unlit, textureless bench scene: 16-bit frame statistics of
default vs moved frames are statistically similar (mean ~823 vs ~824 of
65535; scene content cannot be registered). Direction/geometry proof
requires a structured chart (next iteration), as the handoff anticipated.

## 6. Policy checks (mode 9767e16d3bd1ba1d)

- `--crop-offset 0,0` -> clamped to `16,6` (accepted, recorded as
  `adjusted sensor.crop_offset`).
- `1000,1000` -> clamped to `48,1000`.
- `48,1438` (maximum) -> accepted unchanged.
- Size always stays `2560x512`.
- `center,2000 --exact` -> `hscam-capture: sensor adjusted the requested
  crop offset`, exit 1.
- `center,2000` (no `--exact`) -> applied `32,1438+2560x512`, reported
  `adjusted sensor.crop_offset: 32,2000 -> 32,1438`.
- Mid-stream `v4l2-ctl --set-subdev-selection` on the sensor subdev fails
  with `Device or resource busy` and leaves the configured window intact.

## 7. Host tests

- `ctest`: 4/4 passed. `test_profiles.py`: 2/2. `test_benchmark.py`: 5/5
  (640x128 10 s: 299.09 FPS). `test_hscam_live.py`: 11 tests incl. the new
  off-window request/manifest test (added per handoff).
- Handoff items that do not exist in this repo: `test_reconstruction.py`,
  `tests/kernel/test_ov5647_modes.py`, `scripts/host-e2e-qualification.sh`,
  `hscam-qualify --check-window`. No window policy gate exists in
  qualification yet; policy currently lives in kernel clamp/`-EBUSY`
  behaviour plus POC README. Left as-is per the handoff fallback rule.
- Every capture reports `requests_cancelled=2` during startup in both rev1
  and rev2 era runs; no effect on saved frames.

## 8. Outputs

`out/handoff-0001/` (local archive, gitignored): `hscam-rev2-default.hscap`
(300), `hscam-rev2-moved.hscap` (300), `rev2-640x240-default.hscap` (32),
`rev2-640x64-default.hscap` (500), `rev2-640x32-default.hscap` (650),
`hscam-rev2-{default,moved}-png/` (100 previews each),
`hscam-rev2-raw16-png/` (16-bit PNGs reconstructed from `frames.bin`).

## 9. Next iteration candidates

1. Structured-chart geometry test to prove the physical window position and
   y direction (the only remaining open rev2 question).
2. Expose `sensor.crop_offset` in qualification manifests / a
   `hscam-qualify` window case.
3. 640x240 mode remains the slow candidate (29.86 FPS); its register set is
   unchanged from rev1.
