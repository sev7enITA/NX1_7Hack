"""Run from the ARM lab against a complete SD archive and its packaged BusyBox."""

import os
from pathlib import Path
import resource
import signal
import subprocess
import sys
import tempfile
from zipfile import ZipFile


with ZipFile(sys.argv[1]) as archive, tempfile.TemporaryDirectory() as work:
    root = Path(work)
    device, sd = root / "device with spaces", root / "test SD"
    scripts, bin_dir = device / "scripts", device / "bin"
    logs = sd / "7hack/logs"
    for folder in (scripts, bin_dir, logs):
        folder.mkdir(parents=True)
    for name in ("env.sh", "save_logs.sh"):
        (scripts / name).write_bytes(archive.read("7hack/payload/scripts/" + name))
    busybox = bin_dir / "busybox"
    busybox.write_bytes(archive.read("7hack/bin/busybox"))
    busybox.chmod(0o755)
    env = dict(os.environ, SEVENH_SD=str(sd), SEVENH_D=str(device), SEVENH_QUIET="1")
    command = ["qemu-arm-static", str(busybox), "sh", str(scripts / "save_logs.sh")]
    trace = logs / "power-b4.tsv"
    source_bytes = b"current trace\n" * 1000
    trace.write_bytes(source_bytes)
    (logs / "power-b4.tsv.1").write_text("rotated trace\n")
    (logs / "touch-s3.log").write_text("touch trace\n")

    def limit_file_size():
        # Force the packaged cp to fail after writing part of the trace.
        signal.signal(signal.SIGXFSZ, signal.SIG_IGN)
        resource.setrlimit(resource.RLIMIT_FSIZE, (4096, 4096))

    def capture(fail_copy=False):
        parent = sd / "7hack-logs"
        before = set(parent.glob("*"))
        result = subprocess.run(
            command, env=env, capture_output=True, text=True, timeout=30,
            preexec_fn=limit_file_size if fail_copy else None
        )
        bundle, = set(parent.glob("*")) - before
        assert not (bundle / ".copying").exists()
        return result, bundle, (bundle / "export-status.tsv").read_text().splitlines()

    result, good, report = capture()
    assert result.returncode == 0, result.stderr
    assert (good / trace.name).read_bytes() == trace.read_bytes()
    assert "copied\tpower-b4.tsv" in report and (good / "processes.txt").stat().st_size
    print("PASS complete export and copied entries")

    result, bad, report = capture(fail_copy=True)
    assert result.returncode == 1, result.stderr
    assert "Log export incomplete: power-b4.tsv" in result.stderr
    assert "failed\tpower-b4.tsv" in report
    assert not (bad / trace.name).exists()
    assert (bad / "power-b4.tsv.1").read_text() == "rotated trace\n"
    assert (bad / "touch-s3.log").read_text() == "touch trace\n"
    assert trace.read_bytes() == source_bytes
    assert (good / trace.name).read_bytes() == trace.read_bytes()
    print("PASS failed power-b4.tsv copy reports error, discards partial bytes and preserves other logs")

    trace.unlink()
    result, absent, report = capture()
    assert result.returncode == 0, result.stderr
    assert "missing\tpower-b4.tsv" in report and "copied\tpower-b4.tsv.1" in report
    assert not (absent / trace.name).exists()
    assert len({good, bad, absent}) == 3
    print("PASS optional absent trace and unique export directories")
