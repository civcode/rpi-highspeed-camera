# Status

**Turn:** Coding Agent, handoff 0002 (Tier 2 study) open.

**Milestone:** OV5647 reduced-height modes: valid Bayer mosaic and verified
readout-window geometry (rev2 POC module).

**Last known-good state:** `4ad7cf2` (dev) on hardware: rev2 module
(SHA256 `5c777e65…`, srcversion `6988A7C04136322D60DB780`) — centred default
window and `--crop-offset` work, timing as rev1 (report 0001). rev1 backup in
`/var/lib/hscam-poc/` (`bc88ac19…`), restorable via `manage-rev2.sh restore`.
The Bayer check and sampling switches merged after it are host-compiled only.

**Known issues:** 128/64/32 frames are not a valid Bayer mosaic (rows do not
alternate); row 0 dark. 640x240 at 170.6 FPS needs `--frame-duration-us`
(report 0001 measured it at the default 30 FPS).

**Open decisions:** after report 0002, which sampling setting becomes the
mode-table default (Human User).

**Next step:** read report 0002; set the chosen sampling in `generate.py`.
