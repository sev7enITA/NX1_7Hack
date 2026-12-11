# 7Hack 1.5.3 camera test

Release package (`SEQUENCE=13`) for Samsung NX1 with Samsung firmware 1.41. Start with the `1.5.3` SD package (or OTA upgrade from `1.5.2-beta.11`) for startup, shooting, post-capture and OTA confirmation checks. Use the signed `sequence=14` (`1.5.3-ota.14`) test candidate to exercise [OTA reboot, on-camera confirmation and rollback](OTA-NX1.md) from a fresh `1.5.3` SD bootstrap. The SD contains [Italian setup and test steps](../sdcard/PROVA-NX1.txt) and [recovery steps](../sdcard/RESTORE.txt).

- A normal cold boot requests a single three-second fullscreen logo and version on the rear LCD after the input watcher starts. There are no boot LED commands. The splash skips the EVF. Recovery and startup failures still have their own diagnostics.
- The beta menu leaves the rear-LCD video overlay, Live LUT and automatic post-capture LUT worker out of the shooting session. Half-press and full press close the 7Hack menu and photo viewer. The stock camera still receives the shutter input.
- Select a look, take a standard Samsung JPEG or RAW+JPEG, and wait for the SD write. **Preview Latest JPEG** opens a reduced before/after comparison. It closes on MENU, shutter half-press or after 20 seconds. **Develop Latest JPEG Copy** applies the look to the latest standard JPEG at its stored pixel dimensions and saves a separate file. Export uses a temporary file followed by rename on success. Use **Browse LUT Copies** to view the result.
- **Stop Active Job** cancels a registered job or reports that cancellation could not be confirmed. Bulb and AE Bracket release shutter keys they held. For a first field test, start with plain shooting and the JPEG Look workflow.
- On the camera, verify the timing against the Samsung logo, whether the SD light returns to idle, the stock menu and playback after a shot, the preview controls, and the exported copy. Record whether Samsung or 7Hack menus respond if the freeze recurs.

SD removal or the **7hack-off** marker disables the next cold boot. **7hack-restore** restores supported preferences whose original values are still present in the journal. Ordinary disablement keeps p14 files.


## LED and live shooting diagnosis

Boot a clean SD without the 7Hack trigger as a control. On the beta SD, the optional empty root marker `7hack-splash-only` leaves factory mode and shows the graphic without launching the input watcher or installing the payload. Remove the marker and cold boot to return to the usual test. Each boot reads the exported Linux LED state if available. Compare the rear status lamp and the front AF-assist lamp separately. The camera may control one or both outside the Linux LED interface.

Samsung **Picture Wizard** is a native recording style. With Smart Filter off, compare **Standard** and **Classic** in the shooting display and in a JPEG. Use **Log Samsung Look** once for each sample. It logs the current Picture Wizard selection, Smart Filter state and AF-assist preference, through read-only queries. The general-purpose box of project .cube presets operates on captured JPEGs. A file import path for custom .cube into the stock live processing pipeline remains unverified.


## Remote management

The standard SD package includes the key-only SSH service. A private installation opts in through the SD marker and its own public key file. The **System > Remote** group starts and stops SSH, the browser app and the legacy manual Telnet service. Web Studio listens on camera loopback through the authenticated SSH tunnel. Status, gallery listing and the live JPEG preview were observed on a private NX1. The updated shutter waits for a new JPEG or SRW on the SD card before it reports success. ARM emulation covers a simulated save and a request that produces no file. The physical SD write with the updated shutter remains pending.

The [SD remote-access guide](../sdcard/SSH-NX1.txt) covers activation, the terminal and browser entry points, and the isolated-network Telnet fallback.
