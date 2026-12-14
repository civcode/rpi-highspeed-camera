# Status

**Turn:** Coding Agent, handoff 0003 (Tier 2) open.

**Milestone:** OV5647 reduced-height modes with valid Bayer mosaic (rev3:
`0x3815 = 0x35`, decided by the Human User 2026-12-14) and movable,
centred-by-default readout window.

**Last known-good state:** `4ad7cf2` (dev) on hardware: rev2 module
(SHA256 `5c777e65…`) — window works, mosaic invalid. Report 0002 showed
`0x35` valid with unchanged timing via runtime switches (loaded module rev2b,
SHA256 `d6b3313c…`, source state uncertain). rev3 is host-compiled only.
rev1 backup in `/var/lib/hscam-poc/` (`bc88ac19…`).

**Known issues:** row 0 of the reduced-height frames is dark (~0.14x);
geometry of the extreme window positions unproven (needs a full-FOV chart);
geometry study code from turn 0002 not committed.

**Open decisions:** none.

**Next step:** read report 0003; then dark row 0 and black level / white
balance / gamma in the preview renderer.
