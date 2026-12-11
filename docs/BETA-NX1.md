# 7Hack 1.5.2-beta.2 camera test

Private test package for Samsung NX1 with Samsung firmware 1.41. Use the same ZIP for the startup, shooting and post-capture tests. The SD contains [Italian setup and test steps](../sdcard/PROVA-NX1.txt) and [recovery steps](../sdcard/RESTORE.txt).

- A normal cold boot requests a single three-second version banner on the rear LCD after the input watcher starts. There are no boot LED commands. The banner skips the EVF. Recovery and startup failures still have their own diagnostics.
- The beta menu leaves the rear-LCD video overlay, Live LUT and automatic post-capture LUT worker out of the shooting session. Half-press and full press close the 7Hack menu and photo viewer. The stock camera still receives the shutter input.
- Select a look, take a standard Samsung JPEG or RAW+JPEG, and wait for the SD write. **Preview Latest JPEG** opens a reduced before/after comparison. It closes on MENU, shutter half-press or after 20 seconds. **Develop Latest JPEG Copy** applies the look to the latest standard JPEG at its stored pixel dimensions and saves a separate file. Export uses a temporary file followed by rename on success. Use **Browse LUT Copies** to view the result.
- **Stop Active Job** cancels a registered job or reports that cancellation could not be confirmed. Bulb and AE Bracket release shutter keys they held. For a first field test, start with plain shooting and the JPEG Look workflow.
- On the camera, verify the timing against the Samsung logo, whether the SD light returns to idle, the stock menu and playback after a shot, the preview controls, and the exported copy. Record whether Samsung or 7Hack menus respond if the freeze recurs.

SD removal or the **7hack-off** marker disables the next cold boot. **7hack-restore** restores supported preferences whose original values are still present in the journal. Ordinary disablement keeps p14 files.
