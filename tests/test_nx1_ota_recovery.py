"""Exercise the camera's shell state machine on temporary directories."""
from hashlib import sha256
import io
import os
from pathlib import Path
import shutil
import signal
import subprocess
import tarfile
import tempfile
import unittest


SCRIPT = Path(__file__).resolve().parents[1] / "sdcard/7hack/payload/scripts/ota.sh"


class RecoveryTests(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)
        self.active = self.root / "7hack"
        self.store = self.root / "7hack-ota"
        self.previous = self.root / "7hack.ota-prev"
        self.new = self.root / "7hack.ota-new"
        self.retired = self.root / "7hack.ota-retired"
        self.failed = self.root / "7hack.ota-failed"
        self.lock = self.root / "lock"
        self.bootstrap = self.root / "bootstrap"
        self.store.mkdir()
        (self.bootstrap / "bin").mkdir(parents=True)
        (self.bootstrap / "ota").mkdir()
        (self.bootstrap / "ota/SEQUENCE").write_text("9\n")
        (self.bootstrap / "ota/trusted.pem").write_text("fixture\n")
        self.executable(self.bootstrap / "bin/7h-ota-verify", "#!/bin/sh\nexit 0\n")
        self.executable(self.bootstrap / "bin/busybox", """#!/bin/sh
applet=$1
shift
if [ "$applet" = sha256sum ] && ! command -v sha256sum >/dev/null; then
    exec shasum -a 256 "$@"
fi
exec "$applet" "$@"
""")
        (self.root / "version.info").write_text("1.41\nNX1\n")
        mocks = self.root / "commands"
        mocks.mkdir()
        self.executable(mocks / "sync", "#!/bin/sh\nexit 0\n")
        self.executable(mocks / "mv", """#!/bin/sh
if [ "$1" = "$CUT_SOURCE" ] && [ "$2" = "$CUT_DESTINATION" ]; then
    if [ "$CUT_WHEN" = after ]; then "$REAL_MV" "$@" || exit 1; fi
    kill -KILL "$PPID"
    exit 1
fi
exec "$REAL_MV" "$@"
""")
        self.env = dict(
            os.environ,
            PATH=f"{mocks}{os.pathsep}{os.environ['PATH']}",
            REAL_MV=shutil.which("mv"),
            SEVENH_D=str(self.active),
            SEVENH_OTA_BOOTSTRAP=str(self.bootstrap),
            SEVENH_OTA_LOCK=str(self.lock),
            SEVENH_VERSION_INFO=str(self.root / "version.info"),
        )

    @staticmethod
    def executable(path, text):
        path.write_text(text)
        path.chmod(0o755)

    def slot(self, path, sequence, trial=False):
        (path / "ota").mkdir(parents=True)
        (path / "ota/SEQUENCE").write_text(f"{sequence}\n")
        (path / "VERSION").write_text(f"1.5.2-beta.{sequence}\n")
        (path / ".complete").touch()
        self.executable(path / "init", "#!/bin/sh\nexit 0\n")
        if trial:
            (path / ".ota-trial").write_text(f"{sequence}\n")

    def pending(self, sequence):
        folder = self.store / "pending"
        folder.mkdir()
        archive = folder / "payload.tar"
        version = f"1.5.2-beta.{sequence}"
        members = ("VERSION", "init", "bin/7h-keys", "bin/7h-ota-verify",
                   "bin/busybox", "bin/dropbearmulti", "scripts/ota.sh")
        with tarfile.open(archive, "w", format=tarfile.USTAR_FORMAT) as tar:
            for name in members:
                entry = tarfile.TarInfo(name)
                entry.mode = 0o644 if name == "VERSION" else 0o755
                data = f"{version}\n".encode() if name == "VERSION" else b"#!/bin/sh\n"
                entry.size = len(data)
                tar.addfile(entry, io.BytesIO(data))
        data = archive.read_bytes()
        (folder / "manifest").write_text(
            f"NX1-7HACK-OTA 1\nmodel=NX1\nfirmware=1.41\nversion={version}\n"
            f"sequence={sequence}\nbytes={len(data)}\nsha256={sha256(data).hexdigest()}\nexpires=2099-01-01\n"
        )
        (folder / "signature").touch()
        return folder

    def camera(self, action, **environment):
        return subprocess.run(
            ["/bin/sh", str(SCRIPT), action], env=self.env | environment,
            capture_output=True, text=True, timeout=15,
        )

    def cut(self, source, destination, when):
        output = self.camera("boot", CUT_SOURCE=str(source), CUT_DESTINATION=str(destination), CUT_WHEN=when)
        self.assertEqual(output.returncode, -signal.SIGKILL, output.stderr)
        self.lock.rmdir()  # A cold boot clears the lock in /tmp.

    def boot(self):
        output = self.camera("boot")
        self.assertEqual(output.returncode, 0, output.stderr)
        return output.stdout

    def assert_active(self, sequence):
        self.assertEqual((self.active / "VERSION").read_text().strip(), f"1.5.2-beta.{sequence}")

    def test_interruption_after_retiring_old_backup(self):
        self.slot(self.active, 10)
        self.slot(self.previous, 9)
        self.pending(11)
        self.cut(self.previous, self.retired, "after")
        self.assert_active(10)
        self.assertFalse((self.store / "highwater").exists())
        self.assertIn("OTA_TRIAL", self.boot())
        self.assert_active(11)
        self.assertEqual((self.previous / "VERSION").read_text().strip(), "1.5.2-beta.10")

    def test_interruption_before_candidate_move_retries_same_release(self):
        self.slot(self.active, 9)
        package = self.pending(10)
        self.cut(self.new, self.active, "before")
        self.assertFalse(self.active.exists())
        self.assertTrue(package.exists())
        self.assertFalse((self.store / "highwater").exists())
        self.assertIn("OTA_TRIAL", self.boot())
        self.assert_active(10)
        self.assertEqual((self.store / "highwater").read_text().strip(), "10")
        self.assertFalse(package.exists())

    def test_interruption_after_candidate_move_rolls_back_and_records_sequence(self):
        self.slot(self.active, 9)
        self.pending(10)
        self.cut(self.new, self.active, "after")
        self.assert_active(10)
        self.assertFalse((self.store / "highwater").exists())
        self.assertIn("OTA_ROLLED_BACK", self.boot())
        self.assert_active(9)
        self.assertEqual((self.store / "highwater").read_text().strip(), "10")
        self.pending(10)
        rejected = self.camera("boot")
        self.assertNotEqual(rejected.returncode, 0)
        self.assertIn("Release sequence was already used", rejected.stderr)
        self.assert_active(9)
        self.assertFalse((self.store / "pending").exists())

    def test_interruption_between_rollback_moves_restores_previous(self):
        self.slot(self.active, 10, trial=True)
        self.slot(self.previous, 9)
        self.pending(11)
        self.cut(self.previous, self.active, "before")
        self.assertFalse(self.active.exists())
        self.assertTrue((self.store / "rollback").exists())
        self.assertIn("OTA_ROLLED_BACK", self.boot())
        self.assert_active(9)
        self.assertTrue(self.failed.exists())
        self.assertFalse((self.store / "rollback").exists())
        self.assertFalse((self.store / "pending").exists())

    def test_interruption_after_restore_clears_rollback_intent(self):
        self.slot(self.active, 10, trial=True)
        self.slot(self.previous, 9)
        self.cut(self.previous, self.active, "after")
        self.assert_active(9)
        self.assertTrue((self.store / "rollback").exists())
        self.assertIn("OTA_ROLLED_BACK", self.boot())
        self.assertFalse((self.store / "rollback").exists())
        self.pending(11)
        self.assertIn("OTA_TRIAL", self.boot())
        self.assert_active(11)

    def test_legacy_rollback_marker_does_not_leave_ota_blocked(self):
        self.slot(self.active, 9)
        (self.store / "rollback").touch()
        self.pending(10)
        self.assertIn("OTA_ROLLED_BACK", self.boot())
        self.assertFalse((self.store / "rollback").exists())
        self.assertFalse((self.store / "pending").exists())
        self.pending(10)
        self.assertIn("OTA_TRIAL", self.boot())

    def test_incomplete_rollback_slot_does_not_displace_active(self):
        self.slot(self.active, 10)
        self.previous.mkdir()
        output = self.camera("rollback")
        self.assertNotEqual(output.returncode, 0)
        self.assertFalse((self.store / "rollback").exists())
        self.assert_active(10)

    def test_menu_ota_controls_confirm_status_and_rollback(self):
        self.slot(self.active, 13, trial=True)
        self.slot(self.previous, 12)
        scripts_dir = self.active / "scripts"
        bin_dir = self.active / "bin"
        scripts_dir.mkdir(parents=True, exist_ok=True)
        bin_dir.mkdir(parents=True, exist_ok=True)
        toast_log = self.root / "toast.log"
        (scripts_dir / "env.sh").write_text(
            f'msg() {{ printf "%s|%s\\n" "$1" "$2" >> "{toast_log}"; }}\n'
        )
        status_out = self.camera("menu-status")
        self.assertEqual(status_out.returncode, 0, status_out.stderr)
        self.assertIn("stage=trial", status_out.stdout)
        healthy = Path("/tmp/7h-ota-healthy")
        created_healthy = not healthy.exists()
        if created_healthy:
            healthy.touch()
        try:
            confirm_out = self.camera("menu-confirm")
        finally:
            if created_healthy:
                healthy.unlink(missing_ok=True)
        self.assertEqual(confirm_out.returncode, 0, confirm_out.stderr)
        self.assertIn("OTA_CONFIRMED", confirm_out.stdout)
        self.assertTrue((self.active / ".ota-active").exists())
        rb_out = self.camera("menu-rollback")
        self.assertEqual(rb_out.returncode, 0, rb_out.stderr)
        self.assertTrue((self.store / "rollback").exists())
        toasts = toast_log.read_text()
        self.assertIn("OTA: trial", toasts)
        self.assertIn("OTA confirmed:", toasts)
        self.assertIn("OTA rollback armed", toasts)


if __name__ == "__main__":
    unittest.main()
