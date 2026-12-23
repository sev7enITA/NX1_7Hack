"""Enable ARM binaries in the dedicated nx1 Colima guest only, once per boot."""

import subprocess

if (
    subprocess.run(
        [
            "colima",
            "ssh",
            "--profile",
            "nx1",
            "--",
            "test",
            "-e",
            "/proc/sys/fs/binfmt_misc/nx1-arm",
        ]
    ).returncode
    == 0
):
    raise SystemExit(0)
spec = r":nx1-arm:M::\x7fELF\x01\x01\x01\x00\x00\x00\x00\x00\x00\x00\x00\x00\x02\x00\x28\x00:\xff\xff\xff\xff\xff\xff\xff\x00\xff\xff\xff\xff\xff\xff\xff\xff\xfe\xff\xff\xff:/usr/bin/qemu-arm-static:"
subprocess.run(
    [
        "colima",
        "ssh",
        "--profile",
        "nx1",
        "--",
        "sudo",
        "tee",
        "/proc/sys/fs/binfmt_misc/register",
    ],
    input=spec + "\n",
    text=True,
    check=True,
)
