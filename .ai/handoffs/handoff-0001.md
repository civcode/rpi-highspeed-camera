# Handoff 0001

## Tier
2

## Objective
Bring up the rev2 OV5647 POC module (movable readout window, centred by
default) on the Pi 5 and show on hardware that the window is centred by
default, moves with `--crop-offset`, and that frame timing matches rev1.

## Context
First rule: never overwrite boot images or the stock kernel module; only one
driver bound to the sensor; no userspace I²C writes to a kernel-owned sensor.

The Human User saw that the reduced-height modes read the top of the chip.
rev1 sets Y_ADDR_START = 0 for every hscam mode. Chat AI implemented (commit
of this handoff, branch `dev`):

- `kernel/ov5647/poc/window_offset.py` + `generate.py` (profile
  `ov5647-poc-128-64-32-rev2-window-offset-unvalidated`): subdev
  `set_selection(CROP)` for the four hscam modes. Window size fixed per mode
  (2560 x 4*height), `left/top` clamped and even, reset to centre on every
  format set, `-EBUSY` while streaming. Window registers written in software
  standby after the mode register list. Expected values: table in
  `kernel/ov5647/poc/README.md`, section "rev2".
- `kernel/ov5647/poc/manage-rev2.sh`: `stage` (over the installed rev1 hash
  `bc88ac19…`, keeps rev1 in `/var/lib/hscam-poc/ov5647-poc-rev1.ko`),
  `restage` (newer rev2 build), `restore` (back to rev1), `status`.
- Library: `SensorRequest::cropOffset` applied after libcamera configure,
  checked again after start; `sensorCropSizeMutable` capability (TRY probe);
  native-ROI strategy now needs it. `hscam-capture --crop-offset X,Y` (`center`
  per axis). The window in use is always recorded (`sensor-crop=` line, HSCAP).
- `apps/hscam-live`: Window X/Y fields (blank = centred), status shows window.

**Unverified code:** the kernel transform was compiled only against upstream
`rpi-6.18.y` `ov5647.c` on x86_64, not the pinned 6.18.50 source on arm64;
anchors in `window_offset.py` may need adjusting to the pinned source. The C++
was compiled against libcamera v0.7.2 from git with two local compatibility
edits in untouched lines (the Pi's packaged libcamera differs). Nothing has run
on hardware. Assumptions to confirm: libcamera does not set the sensor format
between configure and start; the register-to-crop mapping
(`left = X_START + 16`, `top = Y_START + 6`).

## Tasks
1. Sync, build userspace on the Pi (`-DCMAKE_BUILD_TYPE=Release
   -DHSCAM_REQUIRE_LIBCAMERA=ON`), run ctest, `kernel/ov5647/poc/test_profiles.py`,
   `test_benchmark.py` and `apps/hscam-live/test_hscam_live.py`.
2. `python3 kernel/ov5647/poc/generate.py`, build the module as in the POC
   README, `sudo bash kernel/ov5647/poc/manage-rev2.sh stage`, reboot, reconnect.
   Confirm `modinfo` profile, live srcversion, and `dmesg` clean for ov5647/rp1-cfe.
3. `build/hscam-inspect --json`: OV5647 shows `sensor_crop_settable: true`,
   `sensor_crop_size_mutable: false`; mode IDs unchanged (`9767e16d3bd1ba1d`,
   `8dc77e56ce364936`, `278ef754bfecebef`); `hscam-highspeed` strategy still
   `experimental_modes_advertised`.
4. Default window: for 640x128/64/32 (and one 640x240 capture) capture without
   `--crop-offset` at the tested rates (duration/exposure pairs from the POC
   README, ~600 frames). Expect `sensor-crop=` equal to the centred values,
   0 gaps/overruns, steady FPS close to rev1 (298.62 / 502.14 / 655.95).
5. Movement: 640x128 at 33333 µs / 25000 µs / gain 1, captures with
   `--crop-offset center,6`, default, `center,1438`, `16,center`, `48,center`;
   export one PNG each. Confirm the image content shifts between top, centre
   and bottom, and report which image direction increasing `y` moves (flips).
   If the scene has too little vertical structure to tell, say so.
6. Policy: `--crop-offset center,2000 --exact` fails with a clear error;
   without `--exact` it is clamped (top 1438) and reported as an adjustment.
7. Fix ordinary build and integration defects inside the scope below.

## Constraints
- May change: `kernel/ov5647/poc/{window_offset.py,generate.py,manage-rev2.sh,test_profiles.py,README.md}`,
  `src/libcamera_inventory.cpp`, `src/media/sensor_subdevice.cpp`,
  `tools/capture/main.cpp`, `apps/hscam-live/*`.
- Keep the semantics: window size fixed by mode, top-left in native
  coordinates, centred default, reset on every format set, no change while
  streaming. A design change is a tier escalation.
- Explicitly allowed this turn: building the rev2 module, `manage-rev2.sh
  stage|restage|restore`, and up to three reboots. Not allowed: boot files,
  `config.txt`, the stock module, the rev1 backup, `manage.sh` or
  `manage-module-override.sh`.
- If the camera does not come up after a reboot, run `manage-rev2.sh restore`,
  reboot, confirm rev1 works, and report.
- Run outputs (HSCAP, PNGs, logs) go to `out/handoff-0001/`.

## Completion Criteria
- rev2 module built from the generator, staged and running, or restored to rev1
  with the reason reported.
- Steps 3–6 done with their results, or each unrun step named.
- Host tests pass on the Pi.
- Any fixes committed; POC README "rev2" section updated with the measured results.

## Reporting
rev2 module SHA256 and srcversion; generator anchor changes, if any; default
`sensor-crop` per mode; FPS, gaps and overruns per mode next to rev1; the
movement result and direction of `y`; policy check results; paths in `out/`.
