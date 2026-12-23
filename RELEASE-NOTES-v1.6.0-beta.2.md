## Experimental SD build for Samsung NX1 firmware 1.41

[Try the touch menu](https://fabriziodegni.com/NX1/menu-beta2.html) · [Test instructions in Italian](https://github.com/sev7enITA/NX1_7Hack/blob/v1.6.0-beta.2/sdcard/PROVA-NX1.txt) · [Recovery](https://github.com/sev7enITA/NX1_7Hack/blob/v1.6.0-beta.2/RESTORE.md) · [Stable 1.5.4 GM](https://github.com/sev7enITA/NX1_7Hack/releases/tag/v1.5.4)

**Physical NX1 testing is pending.** Shutdown, the blinking AF lamp and the display going dark during use remain open hardware questions. Read the [risk notice](https://github.com/sev7enITA/NX1_7Hack/blob/v1.6.0-beta.2/sdcard/AVVERTENZE.txt) before use. This build can cause boot issues, damage or data loss. Use a spare SD card. This is an SD release only.

### Explore before installing

- Browse six categories and 23 groups. Tap a row to inspect its command in the preview. On the camera, tapping a row runs it. Use Guide to see the selected field guide.
- Explore **Mods** (11 entries), **Video** (18 entries), **JPEG Preset**, **JPEG Look**, **JPEG Export** and both **Camera Status** pages. Status readings in the preview are examples. About credits Fabrizio Degni.
- The standalone HTML preview includes 228 ARM renders. The separate screens ZIP contains PNG files and an index. Only the ZIP ending in **-sdcard.zip** belongs on the camera.

[![Touch menu, power diagnostics, video, JPEG and Camera Status with sample data](https://raw.githubusercontent.com/sev7enITA/NX1_7Hack/v1.6.0-beta.2/website/assets/beta2-menu.png)](https://fabriziodegni.com/NX1/menu-beta2.html)

### First checks

1. Compare a normal card with the test SD using the same lens and display settings. With the camera fully off, disconnect USB and extract the SD package to the root of the test card. Follow PROVA-NX1.txt. Confirm 1.6.0-beta.2 in About after a cold boot.
2. Check shutdown at idle, then after a completed photo. Stop if shutdown hangs. Never remove the battery or SD during writes. Save a report under Mods → Power & Diagnostics. Pause 7Hack Until Cold Boot can isolate the HUD and key watcher while idle.
3. Check LCD → EVF → LCD. Shoot JPEG or RAW+JPEG. Choose a preset under Look & Color → JPEG Preset, then preview or develop a separate copy in JPEG Look. Check Last JPEG Result, the original and the copy in DCIM/1017HACK.
4. Leave network services and Lab preferences off during the first checks. A successful preference readback does not establish recording duration or compatibility. Restore any changed settings before removing 7Hack.

### Test coverage

The ARM menu and launcher ran 104 workflow checks covering all 98 actions with simulated camera inputs. Six expected refusals covered absent prerequisites. Separate checks exercised cancellation, blocked display queries, JPEG decoding, full-resolution synthetic 6480 × 4320 inputs and 140 installer checks. The injected KEY_POWER event is not evidence that the physical switch produces it. Actual panel response, file integrity on a real SD, optics, power and recording still need hardware testing. The separate historic film.roll counter test remains unresolved outside this menu.

Report firmware, lens, SD, file format, exact menu path, expected result and observed behaviour. Review logs for personal information before sharing.

SD ZIP SHA-256 `e163b2048ca41285c96d6288b113f60126207749a13349d7cb58e81d2dc7c089`
