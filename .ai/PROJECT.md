# Project rules — rpi-highspeed-camera

> **FIRST RULE (hardware safety):** Never overwrite boot images or the stock
> kernel module. Only one driver may be bound to the sensor at a time. No
> userspace I²C writes to a sensor owned by the kernel.

Further safety rules:

- Staging or unstaging the experimental OV5647 module override, rebooting the
  Pi, and editing `/boot/firmware/config.txt` happen only when the handoff
  explicitly allows them, and always with the stock rollback intact
  (`kernel/ov5647/poc/manage.sh`, `kernel/ov5647/manage-module-override.sh`).
- No brute-force register scanning, PLL sweeps or reduced minimum blanking
  beyond what a handoff names (see `CONTRIBUTING.md`, kernel rules).

## Project

Experimental high-FPS sensor readout for Raspberry Pi cameras: a C++20
capture/qualification library (`libhscam`, tools in `tools/`), opt-in V4L2
sensor-driver extensions in C (`kernel/`), and a Tkinter batch preview
(`apps/hscam-live/`). Goals: `docs/project-goals.md`; active plan:
`docs/experimental-high-fps-roadmap.md`. Coding, capture-path, HSCAP and
qualification rules: `CONTRIBUTING.md`.

## Stage and hardware test budget

- **Stage:** integration (experimental OV5647 POC, roadmap H6).
- **Default hardware test budget:** 15 minutes per agent turn.

## Hardware and environment

- Raspberry Pi 5, kernel `6.18.50+rpt-rpi-2712`, libcamera 0.7.2.
- Camera: OV5647. Drivers to watch in the abnormal-state check: `ov5647`
  (stock or the experimental override), `rp1-cfe` (CSI-2 receiver), the I²C
  bus the sensor sits on, and storage (SD/NVMe).
- The Coding Agent runs on another host and works on the Pi through a remote
  extension. Builds, captures and hardware runs execute **on the Pi**.

## Working directory and storage

- **One working directory (on the Pi):** `/home/chris/workspace/rpi-highspeed-camera`.
- **Run outputs:** `out/` in that directory (git-ignored): `out/handoff-NNNN/`
  per turn, `out/shared/` for reused inputs. Pass explicit `--output` paths
  under `out/` to `hscam-capture`, `hscam-qualify` and POC scripts.
  `qualification/work/` and `kernel/work/` are pre-existing tool locations;
  new agent run outputs go to `out/`.
- **Large-input location:** none yet. When the Human User creates one, its
  path is recorded here.
- **Data manifest:** `.ai/DATA.md`.
- Build trees (`build/`) are disposable.

## Other constraints

- No GitHub Actions unless the Human User asks.
- Host-safe tests: `cmake -S . -B build -DHSCAM_BUILD_TOOLS=OFF -DHSCAM_BUILD_TESTS=ON`
  then `ctest`. On the Pi: `-DCMAKE_BUILD_TYPE=Release -DHSCAM_REQUIRE_LIBCAMERA=ON`.
- Collaboration follows the Human User's AI rapid-prototyping workflow v1.6
  (handoffs in `.ai/handoffs/`, reports in `.ai/reports/`).
