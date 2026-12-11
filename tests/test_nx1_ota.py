"""Host-side guards for the signed 7Hack OTA catalogue."""
import importlib.util
from pathlib import Path
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch
import zipfile


source = Path(__file__).resolve().parents[1] / "tools/nx1-ota.py"
spec = importlib.util.spec_from_file_location("nx1_ota", source)
ota = importlib.util.module_from_spec(spec)
spec.loader.exec_module(ota)


class CatalogueTests(unittest.TestCase):
    def manifest(self, *, firmware="1.41", expires="2099-01-01", sequence="8"):
        return (
            f"NX1-7HACK-OTA 1\nmodel=NX1\nfirmware={firmware}\nversion=1.5.2-beta.8\n"
            f"sequence={sequence}\nbytes=512\nsha256={'a' * 64}\nexpires={expires}\n"
        ).encode()

    def test_strict_manifest(self):
        self.assertEqual(ota.parse_manifest(self.manifest())[:3], ("1.5.2-beta.8", 8, 512))
        for manifest in (self.manifest(firmware="1.40"), self.manifest(expires="2000-01-01"),
                         self.manifest(sequence="08"), self.manifest() + b"extra=1\n"):
            with self.subTest(manifest=manifest), self.assertRaises(ValueError):
                ota.parse_manifest(manifest)

    def test_payload_excludes_bootstrap_and_trust_keys(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            archive = root / "sd.zip"
            with zipfile.ZipFile(archive, "w") as sd:
                for filename in ("7hack/VERSION", "7hack/payload/init", "7hack/bin/7h-keys",
                                 "7hack/bin/busybox", "7hack/bin/dropbearmulti",
                                 "7hack/payload/scripts/ota.sh", "7hack/bin/7h-ota-verify",
                                 "7hack/payload/ota/trusted.pem", "7hack/start.sh", "info.tg"):
                    sd.writestr(filename, "1.5.2-beta.8\n" if filename == "7hack/VERSION" else "data")
            payload = root / "payload.tar"
            self.assertEqual(ota.write_payload(archive, payload), "1.5.2-beta.8")
            with ota.tarfile.open(payload) as tar:
                self.assertEqual(set(tar.getnames()), {
                    "VERSION", "init", "bin/7h-keys", "bin/7h-ota-verify", "scripts/ota.sh",
                    "bin/busybox", "bin/dropbearmulti",
                })

    def test_ssh_uses_keepalives_and_bounded_command_duration(self):
        args = SimpleNamespace(host="camera.local", port=2222, known_hosts=None, identity="/tmp/key")
        with patch.object(ota.subprocess, "run") as run:
            ota.camera_command(args, "receive", b"frame")
            command = run.call_args.args[0]
            self.assertIn("StrictHostKeyChecking=yes", command)
            self.assertIn("ServerAliveInterval=5", command)
            self.assertIn("ServerAliveCountMax=3", command)
            self.assertEqual(run.call_args.kwargs, {"input": b"frame", "check": True, "timeout": 180})
            run.side_effect = ota.subprocess.TimeoutExpired(command, 30)
            with self.assertRaisesRegex(ValueError, "check OTA status before retrying"):
                ota.camera_command(args, "confirm")
            self.assertEqual(run.call_args.kwargs["timeout"], 30)

    def test_disconnect_during_reboot_requires_fresh_status(self):
        args = SimpleNamespace(host="camera.local", port=2222, known_hosts=None, identity="/tmp/key")
        with patch.object(ota.subprocess, "run") as run:
            run.side_effect = ota.subprocess.CalledProcessError(255, ["ssh"])
            with self.assertRaisesRegex(ValueError, "check OTA status before retrying"):
                ota.camera_command(args, "reboot")
            with self.assertRaises(ota.subprocess.CalledProcessError):
                ota.camera_command(args, "status")


if __name__ == "__main__":
    unittest.main()
