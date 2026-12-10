# 7Hack 1.5.2-beta.1 camera test

Private test package for a Samsung NX1 on Samsung firmware 1.41. The same ZIP intended for the field test should be used for cold boot, basic shooting, Stop Active Job and disablement. The SD contains [Italian setup and test steps](../sdcard/PROVA-NX1.txt) and [recovery steps](../sdcard/RESTORE.txt).

## Scope

- Start checks the model and firmware before replacing the p14 payload, reports a failed input watcher and keeps an earlier payload for recovery. A failed watcher arms the next-boot SD kill switch.
- Stop Active Job targets a job that successfully registered itself. Bulb and AE Bracket release any shutter keys they held. The AE bracket trigger uses the operator's selected Samsung drive mode. Confirmation means the job reported completion of cleanup. Verify the resulting state on the camera.
- JPEG export stages the output by the final file and renames it after encoding succeeds. Interrupted exports leave the source images available.
- The beta menu covers file viewing, LCD overlays, JPEG development and selected shooting and processing tools. It keeps advanced auto-focus stacks, automatic recipes, video patches and network services outside the field-test menu.
- SD removal or `7hack-off` disables the next cold boot. `7hack-restore` requests restoration of supported preferences whose original values are still present in the journal. Ordinary disablement keeps p14 files.

## Evidence to collect

Record firmware, lens and SD card, and keep the startup and action logs. Try the SD browser, histogram, LUT export, and merge of existing JPEGs first. Test Stop during arming, countdown, actual Bulb exposure and encoding. After Stop, verify that the displayed state agrees with the behavior of the camera. A normal Samsung shot and playback should still work.

For changes on a body that also runs NX-KS2, explicitly record its state before and after the test. The beta input watcher replaces the camera session’s legacy keyscan process if it starts. Disable the beta and cold boot to return to the previous boot configuration.
