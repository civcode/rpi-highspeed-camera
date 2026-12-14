# Changelog

This project has not published its first stable release yet.

## 0.1.0-dev — unreleased

### Experimental high-FPS recharter (dev)

- Replaced the active stock-mode-first goal with kernel sensor-readout
  experimentation and C++20 classification/evaluation.
- Added public high-FPS strategy classification for six official sensor
  families, without claiming reference FPS as hardware-validated.
- Added read-only `hscam-highspeed` inventory, host tests, an experimental
  readout-only OV5647 qualification manifest and exact-mode matching.
- Added kernel driver integration, conflict/rollback architecture, and
  milestone-based experimental development plan.
- Added a separate, checksum-pinned OV5647 multi-mode POC with legacy-derived
  640×128/64/32 register profiles, preserved stock modes, guarded deployment
  and byte-for-byte backup of the previous experimental override.
- Recorded approximately ten-second saved-RAW runs at 298.62/502.14/655.95
  steady FPS respectively, without reported sequence gaps or queue overruns;
  rejected a 700-FPS 32-row run with a 41-ms interval. Physical ROI/image
  fidelity and absolute maximum FPS remain unqualified.
- Added the POC benchmark, provenance, reconstruction/timing tests and
  exposure/gain comparison instructions. Qualification manifests can now
  carry manual exposure/gain consistently into workers and visual samples.
- **Pending:** physical readout geometry/image verification, longer/repeated
  boundary testing, generic qualification startup handling, and other sensors.

### Capture core

- Added a C++20 `libhscam` API for camera discovery, configuration and
  capture.
- Added runtime libcamera camera/mode discovery.
- Added generic Linux V4L2 subdevice crop capability discovery and
  TRY/ACTIVE negotiation.
- Added exact-vs-adjusted configuration reporting.
- Added persistent request/buffer ownership with move-only `FrameLease`.
- Added sensor timestamps, sequence-gap and queue-overrun statistics.
- Kept high-cost processing out of the request-completion path.
- Added the processed/no-secondary-raw capture path needed to reproduce
  sensor-crop high-FPS experiments without relying on shell tools.

### Capture format and visual verification

- Added self-describing HSCAP v1 bundles.
- Added interrupted-capture recovery.
- Added exact per-frame timestamp/exposure/gain metadata reading.
- Added RAW8/10/12/16 unpacking and Bayer/mono/YUV preview reconstruction.
- Added dependency-free PNG preview output.
- Added optional DNG export through libtiff.
- Added slow-motion video export through a local FFmpeg executable.
- Added timestamp-derived real-time video-rate export.

### Qualification

- Added a version-controlled official-camera campaign manifest.
- Added resumable isolated test execution with hard timeouts.
- Added environment/source provenance and Raspberry Pi throttling checks.
- Added sensor-crop geometry discovery and alignment probing.
- Added width/height/position characterization.
- Added maximum-stable-FPS search with longer boundary validation.
- Added known-good camera recovery checks after failed experimental cases.
- Added JSON, CSV and Markdown reports.
- Added post-qualification visual sample capture.
- Added guarded promotion of valid clean-revision runs into
  `qualification/results/`.
- Added strict resume-plan identity so stale cases from another campaign or
  revision cannot be reused accidentally.
- Added mode-specific sensor-crop snapshots and full TRY-crop probe logs.
- Added per-frame timing JSONL evidence for qualification probes.
- Added a single-frame interval stability limit in addition to measured FPS
  and sequence-gap checks.
- Added deterministic plan provenance and publication-time evidence
  verification for case results, timing traces and visual artifacts.
- Added an official six-sensor dataset audit that accepts only valid promoted
  results or explicit blocked records with reasons.
- Reused the campaign's libcamera context for post-run visual sampling.

### Build and packaging

- Added host-safe unit tests.
- Added qualification promotion tests for provenance, visual evidence,
  recovery failure and pass-case timing evidence.
- Expanded raw reconstruction tests with padded stride, all Bayer orders,
  crop-phase handling, exact bilinear fixtures, monochrome and truncation
  checks.
- Added an installable CMake package exporting `hscam::hscam` and
  `hscam::raw`.
- Added optional command-line tool builds.

### Documentation

- Added high-FPS capture-method research.
- Added generic camera/crop qualification design.
- Added C++ core implementation design.
- Added raw visualization/export design.
- Added HSCAP v1 and qualification-results v1 format contracts.
- Added the v0.1 implementation roadmap and release-status document.

- Verified POC rev2 (movable, centred-by-default OV5647 readout window) on
  the Pi: clean module build against the pinned source, stage/reboot,
  default 300-frame capture at 299.16 FPS recording `sensor-crop=32,722+2560x512`
  and moved capture at `16,16` recording the applied window, clamp policy
  confirmed (`0,0`->`16,6`, out-of-range clamps, mid-stream writes rejected
  with `EBUSY`).
- Fixed sensor-subdev discovery on rpi/pisp: `SystemDevices` omits the
  sensor subdev, so discovery now falls back to a sysfs model-name scan.
- Fixed the POC `window_offset.py` streaming-state hook anchor for the
  pinned packaged `ov5647.c` (hooks `ov5647_s_stream` now).

- Diagnosed and fixed the checkerboard Bayer output of the reduced-height
  modes on hardware: table `0x3815=0x17` does not alternate rows (even with
  binning off); `0x3815=0x35` + table binning (legacy raspiraw mode 7) or
  `0x3815=0x71` with horizontal binning produce valid Bayer mosaics
  (rows/cols alternation 4.3-4.4 / 6.5-6.8) with unchanged FPS at 300/500/650
  and confirmed vertical crop geometry against a full-frame raw reference.
  Row 0 remains dark in all variants.

### Remaining before final 0.1.0

- Build and validate the Pi-specific backend on the canonical Raspberry Pi OS
  environment.
- Run and promote the official campaign for OV5647, IMX219, IMX708, IMX477,
  IMX296 and IMX500.
- Select and add the project software license.
- Review the resulting reference dataset and then deliberately change the
  development version/tag to final `0.1.0`.
