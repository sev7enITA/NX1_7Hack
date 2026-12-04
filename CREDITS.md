# Credits and study base

7Hack is an **independent, standalone** project. Apart from the helpers listed at the end (AGPL-3.0, shipped as
separate programs with their source), it ships none of the files listed below. We studied them to
understand the Samsung NX1 and to decide what to build, then wrote our own implementation.

| Project | Author(s) | What we learned from it | Licence |
|---|---|---|---|
| [nx500_nx1_modding](https://github.com/ottokiksmaler/nx500_nx1_modding) | Otto Kiksmaler, Georg Lukas, community | `st`/DFMS/prefman control, keyscan, `mod_gui`, focus tools, telnet, PTP, the `st` msg-queue protocol | **AGPL-3.0** |
| NX-KS / NX-KS2 2.88 ([reconstruction](https://github.com/ge0rg/nx-ks-mod)) | KinoSeed; revival by Georg Lukas | Feature set and UX of the most complete NX1 mod: bitrate, resolution swap, ramping, wake-lapse, profiles, focus pull, stealth recording | none stated (all rights reserved), so **nothing reused** |
| nx-patch, nx-on-wake | Vasile Dumitrescu | Bitrate slots in `libmmutil_movie`, hibernation-based persistence | GPLv3 |
| [samsung-nx-hacks](https://github.com/ge0rg/samsung-nx-hacks) | Georg Lukas | SLP firmware container | GPLv3 |
| [nx500-dnloader](https://github.com/WApaperplane/nx500-dnloader) | WApaperplane | boot0 anatomy, UART, recovery branch | see repo |
| nx-remote-controller-mod | mewlips | Web remote concept | see repo |

The SD package ships these helpers from nx500_nx1_modding @ `485bbf4` as separate programs, under their own
licence **AGPL-3.0**, with their source in the package (`LICENSES/THIRD-PARTY.md`): keyscan, mod_gui, popup_ok,
popup_entry, popup_timeout, focus_stack, focus_buttons, poker. (Before 0.6.0 this file wrongly said GPLv3.)
