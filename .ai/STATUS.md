# Status

**Turn:** Coding Agent, handoff 0002 (Tier 2) complete; see
`.ai/reports/report-0002.md`.

**Milestone:** roadmap H6/H7 — OV5647 reduced-height modes. The Bayer
mosaic defect of the window modes is root-caused and fixed on hardware:
table `0x3815=0x17` is wrong; `0x3815=0x35` (legacy raspiraw mode 7) or
`0x3815=0x71` (with horizontal binning) give valid mosaics at unchanged
FPS, and the vertical crop geometry is confirmed.

**Last known-good state:** `dev` tip after the report-0002 commit for
userspace; loaded driver is rev2b (srcversion `C0F2B2F2B3155E03B56882A`,
SHA256 `d6b3313c14f06437e80855f852554b12340f6a53529572479857b8c306666863`)
with parameters reset to `0 0 -1`; rev1 backup in `/var/lib/hscam-poc/`
remains restorable via `manage-rev2.sh restore`.

**Open decisions:** whether to bake `0x3815=0x35` into the generate.py mode
table (human call; report-0002 recommends it).

**Next step:** bake the corrected sampling into the table and re-stage;
full-FOV chart pass for the two inconclusive extreme-crop geometry cases;
look into the dark row 0.
