# test_makefile.py | cmake/ucrt64/test_makefile.py | rev 1.10.0
"""Offline checks of the MSYS2 dependency recipes using GNU Make."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[2]


class MakefileTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory(prefix="pdf4qt make ")
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        shutil.copyfile(ROOT / "Makefile.msys2", self.root / "Makefile.msys2")

    def make(self, *args):
        result = subprocess.run(["make", "--no-print-directory", "-f", "Makefile.msys2", *args],
                                cwd=self.root, text=True, capture_output=True)
        self.assertNotIn("awk:", result.stderr)
        return result

    def test_simd_default_and_override(self):
        for args, enabled in (((), "ON"), (("SIMD=OFF",), "OFF")):
            with self.subTest(enabled=enabled):
                result = self.make("-n", "-o", "check-source", "-o", "check", "configure", *args)
                self.assertEqual(result.returncode, 0, result.stderr)
                self.assertIn(f"-DPDF4QT_ENABLE_SIMD={enabled}", result.stdout)
                self.assertIn("-DPDF4QT_READER_ONLY=ON", result.stdout)
                for feature in ("OCR", "SCANNER", "SPEECH", "MCP"):
                    self.assertIn(f"-DPDF4QT_ENABLE_{feature}=OFF", result.stdout)

    def test_jit_default_and_override(self):
        for args, disabled in (((), "OFF"), (("JIT=OFF",), "ON"), (("JIT=ON",), "OFF")):
            with self.subTest(args=args):
                result = self.make("-n", "-o", "check", "-o", "check-source", "configure", *args)
                self.assertEqual(result.returncode, 0, result.stderr)
                self.assertIn(f"-DBLEND2D_NO_JIT={disabled}", result.stdout)
                self.assertIn("-DCMAKE_C_FLAGS_RELEASE:STRING=", result.stdout)
                self.assertIn("-O3 -fomit-frame-pointer", result.stdout)
                self.assertIn("-DQT_NO_PRIVATE_MODULE_WARNING:BOOL=ON", result.stdout)

    def test_no_dependency_bootstrap(self):
        for target in ("app", "deploy", "deps", "test"):
            result = self.make("-n", "-o", "check-source", "-o", "check", target)
            self.assertEqual(result.returncode, 0, result.stderr)
            for token in ("curl ", "github.com", "prepare-blend2d", "prepare-asmjit", "blend2d_DIR", "ASMJIT_DIR"):
                self.assertNotIn(token, result.stdout)
            self.assertEqual(result.stdout.count(' -S . -B '), int(target != "deps"))

    def test_complete_tree(self):
        subprocess.run(["make", "-f", "Makefile.msys2", "check-source"], cwd=ROOT, check=True)

    def test_incomplete_source_tree(self):
        (self.root / "CMakeLists.txt").touch()
        # A partial ZIP must fail before installing packages or checking the compiler.
        for target in ("check-source", "deps", "configure"):
            with self.subTest(target=target):
                result = self.make(target, "PACMAN=./missing-pacman", "CC=./missing-gcc")
                self.assertNotEqual(result.returncode, 0)
                self.assertIn("Incomplete PDF4QT source tree", result.stdout + result.stderr)


if __name__ == "__main__":
    unittest.main()
