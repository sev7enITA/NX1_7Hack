# 07: Questions for the partner teams

Each question states why it matters and what decision it unblocks. Priority: **P0** blocks the next
milestone, **P1** blocks a wave, **P2** nice to know.

## Legal / licensing
1. **P0** Can we publish a ready-made `nx1-7hack.bin`? It would contain Samsung's proprietary binaries
   (kernel blobs, RTOS `rom.bin`, `di-camera-app`). The alternative is a *build-it-yourself* model: we ship only
   our files plus a tool that patches the user's own stock firmware.
   *Unblocks: Form B distribution model.*
2. **P0** NX-KS2 2.88 has **no licence file** (verified in the ge0rg/nx-ks-mod reconstruction), so all rights are
   reserved by default. Our plan is to reuse no NX-KS2 file, reimplement each feature from our own spec, and credit
   it as the study base in `CREDITS.md`. Is that sufficient? Should we contact KinoSeed and Georg Lukas (revival
   maintainer) anyway, out of courtesy or for collaboration?
3. **P1** Naming and trademarks: is "Samsung NX1 7Hack" OK, or should we use "7Hack for NX1" to avoid implying
   Samsung endorsement?
4. **P1** Self-signed C2PA (Content Credentials): any legal or reputational risk in shipping a self-signed
   provenance feature (cf. Nikon's revocation case, 2025)?

## Hardware / electronics
5. **P0** Can you provide or source **1–2 donor NX1 bodies** (working board, cosmetic damage OK) for flash testing?
   Form B is impossible to validate safely without them.
6. **P0** On a donor, can you solder **UART** (PL011, 115200 8N1; `agetty ttyAMA0` is active) and locate the NX1
   **boot0 recovery GPIO combo**? On the NX500 it is MOBILE+AEL+full shutter+flip-up screen; the NX1 has no
   flip-up screen, so its combo differs.
7. **P1** Can you dump the NX1 `boot0` (eMMC boot partition) from a donor for static analysis?
8. **P1** RTC backup cell: the reference body loses the clock on every battery pull. Is the cell replaceable?
   Software workaround planned: time sync from the phone.
9. **P2** USB: is the NX1 USB 3.0 controller usable in gadget mode for UVC (webcam)? The kernel 3.5 config is needed.

## Photo / video professionals (product)
10. **P0** From the NX-KS2 vs 7Hack matrix (`06-nxks2-vs-7hack.md`), which 5 features would you use **every day**?
11. **P1** Video bitrates: stock Pro 4K is ~80 Mbps. NX-KS2 defaults to 160 (4K Pro) / 180 (HD Pro), and users
    hit "card too slow" above ~160–220 Mbps. Which ceiling do you want, given the
    card write speed (UHS-I U3) and the risk of dropped frames? Do you need an "ALL-I-like" high-bitrate preset?
12. **P1** Which Log or flat profile do you grade from today (S-Log3, V-Log, …), so we can tune a "Gamma DR+" preset and LUT pack?
13. **P1** Do you want key combos (EV+X, as NX-KS2 does), a touch menu, or both? Is double-click EV acceptable as
    the global entry?
14. **P2** Recipes: which film looks or recipes should ship in the box (Fuji-like, Kodak-like, B/W)?

## UX / design
15. **P1** Design language for a 720×480 touchscreen and EVF overlay: can you provide a style guide
    (font size, contrast, colour coding) consistent across menus, popups and OSD?
16. **P1** How should we communicate "factory mode" side effects (green dots, 30 s boot delay) during install?

## QA / test
17. **P0** Test matrix: firmware 1.41 only? Do you also own NX1 bodies on 1.40 or older (allow-list)?
18. **P1** Which SD cards (brand, size, UHS class, exFAT/FAT32) should we certify, including cards ≥ 256 GB like the reference one?
19. **P1** Battery and thermal tests for long 4K recordings with no time limit (the original limit protected the sensor/SoC).

## Security
20. **P1** 7Hack exposes telnet/FTP/HTTP over Wi-Fi. What is the minimum acceptable: password-protected,
    AP-only, off by default?
21. **P2** Should the installer backups (calibration partitions) be encrypted or checksummed only?
