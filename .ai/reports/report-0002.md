# Report 0002 — handoff 0002 (Tier 2): Bayer mosaic sampling fix for the window modes

**Date:** 2026-12-14. **Branch:** `dev`. **Base commit:** `9358ce3`.
**Iteration:** 1. **Outcome:** mosaic defect root-caused and fixed via the
rev2 driver switches; `0x3815=0x35` (or `0x3815=0x71`) recommended; timing
unchanged; vertical crop geometry confirmed.

## 1. Module (rev2b)

- `generate.py --output kernel/work/ov5647-poc-rev2b-module` against the
  pinned 6.18.50 source on the Pi; clean build (ctest 4/4, 0 warnings).
- srcversion `C0F2B2F2B3155E03B56882A`, SHA256
  `d6b3313c14f06437e80855f852554b12340f6a53529572479857b8c306666863`.
- `manage-rev2.sh restage` + 1 reboot (1 of 3 allowed). Loaded module
  srcversion verified; parameters present with defaults `0 0 -1`.
- Driver log recorded the active parameters at each stream start
  (`hscam sampling override mode=… x_inc=… y_inc=… bin=…`).

## 2. Exposure calibration

640x128, frame duration 33333 us, gain 1. Exposure 3000 us chosen:
p50=26, p95=555, near-white 2.1%. p99 is pinned at 1023 at every exposure
(2000-20000 us tried) by small specular highlights on the chart, so p95
serves as the headroom metric; the chosen setting keeps p95 well under 90%
of white.

## 3. Variant matrix (30-frame samples, frame 15: stats + mosaic + image)

| Variant | y_inc | bin | rows ratio | cols ratio | verdict | row0/rest mean |
|---|---|---|---:|---:|---|---:|
| current | 0x17 | 0x20 V+H | 0.52 | 1.05 | rows NO, cols WEAK | 0.13 |
| A | 0x17 | 0x00 | 0.54 | 1.02 | rows NO, cols WEAK | 0.13 |
| B | 0x71 | 0x00 | 4.35 | 6.51 | ok / ok | 0.15 |
| C | 0x35 | 0x20 V+H | 4.36 | 6.75 | ok / ok | 0.14 |
| D (best) | 0x71 | 0x02 H only | 4.36 | 6.77 | ok / ok | 0.14 |

- The planned expectation for A is disproved: `y_inc=0x17` fails even with
  all binning off; the increment itself is wrong.
- B/C/D all valid; **C is exactly the legacy raspiraw mode-7 sampling**
  (`0x3815=0x35` + table binning), confirming historical corroboration.
- Row 0 is dark (≈0.13-0.15 of the rest) in every variant — an unrelated
  artifact to note, unaffected by binning/increment.

## 4. Best variant (D) timing comparison vs table default, same session

| Mode | D (113,0,2) | default (0,0,-1) | gaps/overruns |
|---|---|---|---|
| 640x128 @3333/3000, 600 f | 299.949 FPS | 299.810 FPS | 0/0 both |
| 640x64 @2000/1693, 500 f | 498.782 FPS | 498.844 FPS | 0/0 both |
| 640x32 @1538/1227, 650 f | 650.698 FPS | 650.656 FPS | 0/0 both |

Bayer stats at test rates with D: 128 rows 4.34/cols 6.74 ok; 64 4.16/6.00
ok; 32 3.53/4.37 ok (default fails rows in all three). `requests_cancelled=2`
at startup is unchanged in both configs. Parameters reset to `0 0 -1` after
the runs.

## 5. Physical geometry (with D applied)

Quarter-resolution NCC matching of 640x128 crops against a 2592x1944
full-frame raw reference:

- `--crop-offset center,1000` (window 32,1000): NCC 0.818 peak at
  quarter-grid (5,249), expected (4,248).
- default centred (32,722): peak (5,179), expected (4,179); global peak is
  the expected position.
- `center,6` / `center,1438`: inconclusive on this bench — the top/bottom
  bands of the scene are structureless (std ≈1 ADU even at gain 16, so no
  identifiable features); not a geometry failure, a scene limitation. A
  chart filling the full FOV would close these two cases.
- Result: the vertical mapping crop.top → frame rows is confirmed within one
  quarter-cell (4 sensor rows of 1944); x confirmed within ±4 px (only 9
  possible quarter positions exist since the window is nearly full width).

## 6. Recommendation

Replace the three window modes' table value `0x3815 = 0x17` with
`0x3815 = 0x35` (variant C = validated raspiraw mode-7 sampling, binning
left at 0x20). `0x3815 = 0x71` with `bin=0x02` (D) gives marginally better
alternation ratios and is a viable alternative. This is a recommendation
only; the table in `generate.py` is unchanged, and the runtime switches
already deliver both settings without rebuilds.

## 7. Tests

ctest 4/4. `test_profiles.py` 2/2 (rev2b transform reconstruction against
the pinned source). `test_hscam_live.py` 11 tests via the example venv.
(`test_benchmark.py` unchanged from handoff 0001 state.)

## 8. Outputs (out/handoff-0002/, gitignored)

- `sampling/{current,A,B,C,D}/cap.hscap` (30 f) + `stats.txt` +
  `mosaic15.png` + `image15.png`
- `timing/{default,D}-{128,64,32}/cap.hscap` (600/500/650 f)
- `geometry/{full,center6,center1438,default,top400,top1000}.hscap`
  (3 f each, various exposures/gains)

## 9. Next iteration candidates

1. Apply the recommended `0x3815=0x35` to the generate.py mode table and
   re-stage (with human approval), retiring the runtime switch as a daily tool.
2. Full-FOV chart to close `center,6`/`center,1438` geometry cases and the
   x-offset ±1 quarter-cell question.
3. Investigate the persistent dark row 0 (register-side; independent of the
   sampling fix).
