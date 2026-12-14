# Handoff 0003

## Tier
2

## Objective
Build rev3 of the OV5647 POC module from the committed source, stage it, and
confirm on the Pi that all four reduced-height modes now deliver a valid
Bayer mosaic by default, at the tested frame rates.

## Context
First rule: never overwrite boot images or the stock kernel module; only one
driver bound to the sensor; no userspace I²C writes to a kernel-owned sensor.

Report 0002 found `0x3815 = 0x17` breaks the mosaic. The Human User chose
`0x3815 = 0x35` (variant C) as the default. `generate.py` now produces profile
`ov5647-poc-128-64-32-rev3-bayer-0x35-unvalidated`; `manage-rev2.sh` accepts
rev2 and rev3 profiles. Host-compiled only.

The rev2b module from turn 0002 may not match committed source: the POC README
quotes a driver log line (`hscam sampling override mode=… x_inc=0x3814:0017 …`)
that the committed `window_offset.py` does not produce. rev3 must be built from
a clean checkout so module and repository agree.

## Tasks
1. Sync; confirm `git status` is clean before generating (state it in the
   report). Build userspace, run ctest and `kernel/ov5647/poc/test_profiles.py`.
2. `generate.py --output kernel/work/ov5647-poc-rev3-module`, build, `sudo bash
   kernel/ov5647/poc/manage-rev2.sh restage kernel/work/ov5647-poc-rev3-module/ov5647.ko`,
   reboot, confirm profile, srcversion and parameter defaults `0 0 -1`.
3. Set `hscam_y_inc` to `0x35` for one 5-frame 640x128 capture, copy the
   resulting `dmesg` line verbatim into the report, then reset it to `0`.
4. With all parameters at their defaults: 640x128 (3333/3000 µs, 600 frames),
   640x64 (2000/1693, 500), 640x32 (1538/1227, 650), 640x240 (5865/5000, 600).
   For each: FPS, gaps/overruns, and `hscam-export stats` of a middle frame
   (alternation ratios, verdict, row-0 note). Save one `image` and one `mosaic`
   PNG per mode. Use a lit scene with some structure if one is set up.
5. If the geometry study code from turn 0002 still exists on the Pi, commit it
   under `experiments/ov5647-window-geometry/`; otherwise say so.

## Constraints
- Do not change source code except to fix a build defect in
  `kernel/ov5647/poc/{generate.py,window_offset.py,manage-rev2.sh}`; report
  any such change. Docs: only the POC README results.
- Allowed this turn: building the module, `manage-rev2.sh restage|restore`, the
  parameter write in task 3, up to two reboots. If the camera does not come up,
  `manage-rev2.sh restore`, reboot, report.
- Do not edit `.ai/STATUS.md` or `.ai/PROJECT.md`.
- Outputs to `out/handoff-0003/`.

## Completion Criteria
- rev3 running, built from a clean tree, or restored with the reason.
- Task 4 results for all four modes.

## Reporting
srcversion and SHA256; clean-tree confirmation; the verbatim `dmesg` line;
the per-mode table (FPS, gaps/overruns, ratios, verdict, row 0); paths in `out/`.
