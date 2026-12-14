# Status

**Turn:** Coding Agent, handoff 0001 (Tier 2) complete; see
`.ai/reports/report-0001.md`.

**Milestone:** roadmap H6/H7 — OV5647 reduced-height modes with a movable,
centred-by-default readout window (rev2 POC module). **H6 rev2 is verified
on hardware** (2026-12-14): module staged, default + moved captures, clamp
and busy policy confirmed; physical geometry on a chart target remains open.

**Last known-good state:** `dev` tip after report-0001 commit for userspace;
rev2 POC module (srcversion `6988A7C04136322D60DB780`, SHA256
`5c777e653c983f2a6bda9b0997c642eb5bcf5b0fb17a82703bd99364b3ac3276`) is the
loaded driver; rev1 backup in `/var/lib/hscam-poc/` (`bc88ac19…`) remains
restorable via `manage-rev2.sh restore`.

**Open decisions:** none.

**Next step:** structured-chart geometry test of the window position and y
direction; then consider a qualification window case (`--crop-offset`).
