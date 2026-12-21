# Samsung NX1 · 7Hack 1.6.0 Beta 1

Public SD-card prerelease for **Samsung NX1 with official Samsung firmware 1.41**. The stable release is [7Hack 1.5.4 GM](https://github.com/sev7enITA/NX1_7Hack/releases/tag/v1.5.4).

## What changed

- **Panorama.** Centered XPan 65:24 and 21:9 guides on the rear LCD and in Web Studio. Export writes a separate JPEG in `DCIM/1017HACK`, with actual dimensions and normalized orientation. The original JPEG and SRW are preserved.
- **Single-shot confirmation.** Web Studio waits for a new JPEG, SRW or matching pair, as selected. It can recover the result after a connection loss. The SD gallery refreshes automatically and identifies completed pairs.
- **SD diagnostics and session review.** Write throughput and burst drain are separate measurements. The offline report includes capture results, panorama exports and SD diagnostics.

## Verification and installation

ARM emulation covered 48 panorama combinations, playback, write failure, cancellation and OTA confirmation and rollback with a test key. Browser testing used a simulated camera. On-body validation of the beta is pending, including remote capture, panorama framing, persistence and tests across two SD cards.

Distribution for Beta 1 is through the **SD archive**. Review the [test and recovery guide in Italian](https://github.com/sev7enITA/NX1_7Hack/blob/v1.6.0-beta.1/docs/BETA-1.6.0-IT.md) and back up your SD card before installing. The assets include the SD archive, an evidence appendix with synthetic JPEGs and session examples, and SHA-256 checksums.

[Changelog](https://github.com/sev7enITA/NX1_7Hack/blob/main/CHANGELOG.md) · [Wiki](https://github.com/sev7enITA/NX1_7Hack/wiki) · [Official project site](https://fabriziodegni.com/NX1/)
