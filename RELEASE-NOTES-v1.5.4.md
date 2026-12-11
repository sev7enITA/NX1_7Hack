# Samsung NX1 · 7Hack v1.5.4 GM

7Hack 1.5.4 GM is the final release for the Samsung NX1 with official firmware 1.41. It includes the SD archive and a signed update for an existing 7Hack 1.5.3 installation configured with the matching trust key.

- **Offline session review on the Mac.** Review Super-Res and LUT jobs from copied SD logs and JPEGs. Reports show source and output thumbnails, partial merges and missing or unreadable JPEGs.
- **Capture and processing.** Web Studio checks that a remotely requested shot creates a stable JPEG or SRW. Stack operations preserve spaces in JPEG paths. Super-Res records its inputs, while Super-Res and LUT traces record the last phase reached. Popup subprocesses release their copy of the job lock so another operation can start.
- **OTA upgrade.** The RSA-3072 signature uses the 1.5.3 trust configuration and sequence 15. The OTA companion includes the updater, public key and [upgrade guide](https://github.com/sev7enITA/NX1_7Hack/blob/v1.5.4/docs/OTA-1.5.4.md).

The 1.5.3 ARM verifier accepted this signed package in emulation. The test activated and confirmed 1.5.4, rolled back to 1.5.3 and rejected reuse of sequence 15. The focused camera workflow tests passed in emulation. The legacy suites reproduce the earlier navigation, Film Mode and startup fixture failures. On a physical Samsung NX1 running firmware 1.41, the signed OTA from 7Hack 1.5.3 booted 1.5.4 GM in trial mode. We checked 7Hack menu navigation, used the physical shutter, reviewed the photo in camera playback and decoded the new 6480 × 3648 JPEG from the SD card before confirming the update. The camera reported the OTA as confirmed. Web Studio remote capture remains to be verified on hardware.

Read the [release site](https://fabriziodegni.com/NX1/), [recovery instructions](https://github.com/sev7enITA/NX1_7Hack/blob/v1.5.4/RESTORE.md) and [full changelog](https://github.com/sev7enITA/NX1_7Hack/blob/v1.5.4/CHANGELOG.md).
