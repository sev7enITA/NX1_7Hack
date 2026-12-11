"""Exercise the desktop report with synthetic SD copies and actual JPEG decoding."""

import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path


TOOL = Path(__file__).resolve().parents[1] / "tools" / "review-session.py"
CAMERA_DCIM = "/opt/storage/sdcard/DCIM"


@unittest.skipUnless(shutil.which("ffmpeg"), "ffmpeg unavailable")
class SessionReportTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.jpeg = subprocess.check_output([
            "ffmpeg", "-nostdin", "-v", "error", "-f", "lavfi", "-i", "testsrc2=size=128x80",
            "-frames:v", "1", "-c:v", "mjpeg", "-threads", "1", "-f", "image2pipe", "pipe:1",
        ])

    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.directory = Path(temporary.name)
        self.sd = self.directory / "SD copy"
        self.logs = self.sd / "7hack" / "logs"
        self.output = self.directory / "report.html"
        self.logs.mkdir(parents=True)
        for folder in ("100PHOTO", "1017HACK"):
            (self.sd / "DCIM" / folder).mkdir(parents=True)

    def run_report(self, *args, output=None):
        return subprocess.run(
            [sys.executable, str(TOOL), str(self.sd), "--output", str(output or self.output), *args],
            capture_output=True, text=True, check=False,
        )

    def report(self, trace="", *args):
        (self.logs / "trace.log").write_text(trace)
        result = self.run_report(*args)
        self.assertEqual(result.returncode, 0, result.stderr)
        return self.output.read_text()

    def test_partial_superres_with_known_sources_and_readable_output(self):
        source_paths = [f"100PHOTO/SAM_{number:04}.JPG" for number in range(1, 4)]
        output_path = "1017HACK/SR560001.JPG"
        files = [self.sd / "DCIM" / path for path in [*source_paths, output_path]]
        for file in files:
            file.write_bytes(self.jpeg)
        source_log = "".join(f"superres_sh_input={CAMERA_DCIM}/{path}\n" for path in source_paths)
        report = self.report(
            '[1483000000 ms=8250] exit=0 cmd="/opt/usr/7hack/scripts"/superres.sh merge 1.4 4\n'
            f"{source_log}superres_sh_ok scale=1.4 frames=3 out={CAMERA_DCIM}/{output_path} dim=128x80 mb=1\n"
        )
        self.assertIn("Fusione parziale</span>", report)
        self.assertIn("4 frame richiesti · 3 frame usati", report)
        self.assertEqual(report.count("data:image/jpeg;base64,"), 4)
        self.assertTrue(all(file.read_bytes() == self.jpeg for file in files))

    def test_legacy_lut_before_after_and_preview_excluded(self):
        source_path = "100PHOTO/Test & prova.JPG"
        output_path = "1017HACK/LUT_0001.JPG"
        for path in (source_path, output_path):
            (self.sd / "DCIM" / path).write_bytes(self.jpeg)
        report = self.report(
            "[1483000000 ms=100] exit=0 cmd=/opt/usr/7hack/scripts/lut_develop.sh preview\n"
            "lut_preview_ok lut=builtin:portra in=ignored\n"
            "[1483000001 ms=2000] exit=0 cmd=/bin/sh /opt/usr/7hack/scripts/lut_develop.sh develop\n"
            f"lut_develop_ok lut=builtin:portra in={CAMERA_DCIM}/{source_path} out={CAMERA_DCIM}/{output_path} kb=4\n"
        )
        self.assertIn("1 operazione nel log", report)
        self.assertIn("Sviluppo LUT · builtin:portra", report)
        self.assertIn("Test &amp; prova.JPG", report)
        self.assertIn("Output JPEG leggibile</span>", report)
        self.assertEqual(report.count("data:image/jpeg;base64,"), 2)

    def test_no_output_and_documented_output_missing_or_corrupt(self):
        corrupt = self.sd / "DCIM" / "1017HACK" / "LUT_0002.JPG"
        corrupt.write_bytes(self.jpeg[:-2])
        invalid = self.sd / "DCIM" / "1017HACK" / "LUT_0003.JPG"
        invalid.write_bytes(b"\xff\xd8invalid JPEG data\xff\xd9")
        report = self.report(
            "[1483000000 ms=100] exit=0 cmd=superres.sh 1.4 4\n"
            "superres_sh_stage=trigger\n"
            "[1483000001 ms=100] exit=1 cmd=superres.sh 1.4 4\n"
            "superres_sh_stage=capture\n"
            "[1483000002 ms=200] exit=0 cmd=lut_develop.sh foo\n"
            f"lut_develop_ok lut=builtin:foo in={CAMERA_DCIM}/100PHOTO/SAM_0001.JPG out={CAMERA_DCIM}/1017HACK/LUT_0001.JPG\n"
            "[1483000003 ms=200] exit=0 cmd=lut_develop.sh foo\n"
            f"lut_develop_ok lut=builtin:foo in={CAMERA_DCIM}/100PHOTO/SAM_0001.JPG out={CAMERA_DCIM}/1017HACK/LUT_0002.JPG\n"
            "[1483000004 ms=200] exit=0 cmd=lut_develop.sh foo\n"
            f"lut_develop_ok lut=builtin:foo in={CAMERA_DCIM}/100PHOTO/SAM_0001.JPG out={CAMERA_DCIM}/1017HACK/LUT_0003.JPG\n"
        )
        for status in ("Output non documentato dal log", "Attesa del trigger interrotta",
                       "Acquisizione dei JPEG", "JPEG assente dalla copia SD", "Terminatore JPEG mancante",
                       "JPEG non decodificabile"):
            self.assertIn(status, report)
        self.assertNotIn("data:image/jpeg;base64,", report)

    def test_old_log_has_unknown_sources_and_orphan_stays_unassociated(self):
        exported = self.directory / "Exported logs"
        exported.mkdir()
        (exported / "trace.log").write_text(
            "[1483000000 ms=100] exit=0 cmd=superres.sh merge 1.4 2\n"
            f"superres_sh_ok scale=1.4 frames=2 out={CAMERA_DCIM}/1017HACK/SR560001.JPG dim=? mb=?\n"
        )
        for name in ("SR560001.JPG", "LUT_0001.JPG"):
            (self.sd / "DCIM" / "1017HACK" / name).write_bytes(self.jpeg)
        report = self.report("", "--logs", str(exported))
        self.assertIn("I file sorgente non sono identificati nel log", report)
        self.assertIn("JPEG senza traccia associata", report)
        self.assertEqual(report.count("data:image/jpeg;base64,"), 2)

    def test_copy_and_external_file_protection(self):
        outside = self.directory / "external.jpg"
        outside.write_bytes(self.jpeg)
        (self.sd / "DCIM" / "1017HACK" / "LUT_0001.JPG").symlink_to(outside)
        blocked_output = self.sd / "report.html"
        self.assertNotEqual(self.run_report(output=blocked_output).returncode, 0)
        self.assertFalse(blocked_output.exists())
        report = self.report()
        self.assertIn("Percorso fuori dalla copia SD", report)
        self.assertNotIn("data:image/jpeg;base64,", report)
        self.assertNotEqual(self.run_report().returncode, 0)
        self.assertEqual(self.output.read_text(), report)


if __name__ == "__main__":
    unittest.main()
