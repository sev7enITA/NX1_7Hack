# Going back to the stock Samsung firmware

7Hack does **not** include, store or download any Samsung firmware. To return your NX1 to its factory
software, use the official Samsung firmware file, obtained by you, and the camera's own *Firmware Update*
function. This guide explains how.

> The NX1 firmware update is the same procedure Samsung documented for owners. The update installs
> the complete system (rootfs, kernels, settings partition, hibernation image). Photos on the SD card are
> not touched, but **back up your card first** anyway.

## 1. Before you start
- Battery **fully charged**. Don't use a weak or third-party battery for the update.
- An SD card with at least 500 MB free. A spare card is ideal.
- A computer to copy one file to the card.

## 2. Disable SD autostart

The v1.5.1 menu item **Uninstall Info** only shows guidance. With the camera switched off, remove the 7Hack SD card, or place an empty `7hack-off` at its root. Remove and refit the battery while the camera is off, then start with the SD trigger disabled. This keeps 7Hack from starting at the next cold boot.

The inactive copy in `/opt/usr/7hack` and any previously changed Samsung preferences may persist. For a camera used only in the default `MODE=start` flow, use SD disablement first. The firmware procedure below is for a deliberate stock restore, such as recovery from an earlier rootfs-writing mod. It is not part of routine v1.5.1 disablement. No separate cleanup package is shipped with v1.5.1.

## 3. Get the official firmware and check it
1. Download the Samsung **NX1 firmware 1.41** package (`NX1_FW_v1.41.zip`) from Samsung support or
   an archive you trust.
2. Unzip it. It contains `NX1.bin` and a description text file.
3. **Verify the checksums** before using the file:

   | File | SHA-256 |
   |---|---|
   | `NX1_FW_v1.41.zip` | `ac9e2afff2840d1022c581595a37ba092255d890a84d3a781696871741d7a7a9` |
   | `NX1.bin` | `a88454a2e69556c2d65c89bebeb7a90eb3366671d3b2edd1abd2cd34e83e1929` |

   - macOS / Linux: `shasum -a 256 NX1.bin`
   - Windows (PowerShell): `Get-FileHash NX1.bin -Algorithm SHA256`

   **If the checksum doesn't match, don't use the file.**

## 4. Install it
1. Copy `NX1.bin` to the **root** of the SD card, not inside a folder.
2. Put the card in the camera and switch it on.
3. Go to **MENU → Settings → Device Information → Firmware Update** and confirm (the menu wording can
   vary slightly by language).
4. **Don't switch off or remove the battery** until the update finishes and the camera restarts.
5. Delete `NX1.bin` from the card afterwards.

> 7Hack always keeps the camera's firmware version at **1.41**, so the camera accepts the official 1.41 file.
> The camera refuses files with a lower version than the installed one.

## 5. Check the result
- **MENU → Settings → Device Information** shows firmware **1.41**.
- Double-clicking EV no longer opens the 7Hack menu.
- If you used the 7Hack installer, your backup folder `/7hack-backup/` on the SD card is still yours: keep it
  somewhere safe. It holds your camera's factory calibration data.

## If something goes wrong
- **The camera doesn't offer the update:** check that the file is called `NX1.bin`, is in the card root, and passes
  the checksum. Try a freshly formatted card.
- **The camera doesn't start after the update:** remove the battery for 30 s and try again. If it still
  doesn't boot, contact the 7Hack community (see README) before trying anything else.
