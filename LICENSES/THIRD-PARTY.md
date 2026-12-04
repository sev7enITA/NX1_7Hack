# Third-party programs shipped in the 7Hack SD package

The SD package is an **aggregate** of separate programs. Each keeps its own licence.

| Program(s) in `7hack/bin` | Source | Licence | Source code |
|---|---|---|---|
| `keyscan`, `mod_gui`, `popup_ok`, `popup_entry`, `popup_timeout`, `focus_stack`, `focus_buttons`, `poker`, `onscreen_key`, `shutter_to_rec`, `mod_lapse` | [ottokiksmaler/nx500_nx1_modding](https://github.com/ottokiksmaler/nx500_nx1_modding) @ `485bbf4` | **GNU AGPL-3.0** (`AGPL-3.0.txt`) | in the package: `7hack/LICENSES/source/nx500_nx1_modding/`, and upstream at that commit |
| `busybox` | Debian `busybox-static` (armel) | GNU GPL-2.0 | https://busybox.net and https://sources.debian.org/src/busybox/ |
| `7h-ctl`, `7hack-wake`, all `7hack/*.sh` and menu files | 7Hack | GPLv3 (project licence; final choice open, see assessment 10.2) | this repository |

Earlier 7Hack files said the upstream helpers were GPLv3: that was wrong, the upstream `LICENSE` is AGPL-3.0
(corrected in 0.6.0, assessment 4.6). No Samsung file and no NX-KS2 file (no licence) is shipped.
