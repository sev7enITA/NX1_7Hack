# Contributing to NX1 7Hack
- One feature = one branch = one entry in ROADMAP.md, tagged with its wave.
- Every feature must run from the SD card (tier T0) before anything persistent.
- Native code: C99, `src/common/nx7.h`, < 8 MB RSS (Linux has ~27 MB free), no busy loops (battery!).
- DFMS (`nx_cs.adj`) arguments must stay under 20 characters.
- Document every new `st`/`prefman`/memory offset you rely on in `docs/re-notes/`, with fw version.
- Credit upstream work (nx500_nx1_modding, NX-KS, nx-on-wake, samsung-nx-hacks). GPLv3.
