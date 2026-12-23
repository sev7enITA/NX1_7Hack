# NX1 1.41 • local Beta 2 rehearsal

Use an isolated Colima profile on Apple Silicon. Docker Desktop remains independent.
An extracted NX1 1.41 sysroot and firmware image are required. The wrapper mounts
them read-only from ../SamsungNX1-7Hack/build or NX1_REFERENCE. Only the project
directory is writable in the container. Use the existing verified Dropbear cache
from the Beta 1 build, including the license. The -o option skips rebuilding that
helper. Do not run these tests directly on a workstation or camera.

```sh
colima start --profile nx1 --cpu 4 --memory 3 --disk 9 --vm-type vz --mount-type virtiofs --mount "$PWD/..:w" --activate=false
docker --context colima-nx1 build -t 7hack-nx1:b2 - < toolchain/Dockerfile
python3 toolchain/nx1-register-arm.py
toolchain/nx1-lab.sh vendor/bin/busybox echo 'ARM OK'
toolchain/nx1-lab.sh make -o build/ssh/dropbear-2026.95/dropbearmulti SYSROOT=/camera-root -j4 sdcard build/menu-dispatch
toolchain/nx1-lab.sh python3 tests/menu_workflows.py
toolchain/nx1-lab.sh python3 tests/power_jpeg.py
toolchain/nx1-lab.sh python3 tests/jpeg_fullres.py
toolchain/nx1-lab.sh sh tests/test_camera_beta.sh
toolchain/nx1-lab.sh sh tests/test_verified_capture.sh
toolchain/nx1-lab.sh sh tests/installer/run.sh
toolchain/nx1-lab.sh python3 -m pytest -q tests/test_panorama.py tests/test_nx1_ota.py tests/test_nx1_ota_recovery.py tests/test_slpfw.py
python3 tests/test_review_session.py
```

The last command needs FFmpeg on the host. ARM registration is confined to the nx1
guest and may need repeating after a VM restart. The wrapper disables networking.
Each invocation has its own /tmp. Do not run concurrent tests against the same
build directory. Rebuilding replaces the staged SD ZIP and may change its timestamp.

The workflow test opens the packaged ZIP and checks tap versus drag in the supplied
ARM menu. An isolated ARM driver then calls the same activation and launcher code
without the EFL exit. The camera utilities, keys, dialogs, SD and live frames are
fixtures. Shell jobs use the lab shell, while installer coverage also uses the camera
shell. HUD runs in dry mode. The test checks trace entries, return codes, expected
refusals, rendered files, original hashes, and output playback. See build/workflows.json.
The full-resolution run reads the corresponding staged executable and LUT files.

The older test_cutting_edge.sh suite is separate. Its historic film.roll counter
expectation fails against the current Quick View script. It is not a pass.
For actual camera validation, follow sdcard/PROVA-NX1.txt and RESTORE.txt.
