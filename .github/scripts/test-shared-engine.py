import os
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]


class SharedEngine(unittest.TestCase):
    def test_invalid_supplied_engine_fails_before_build(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            engine = root / "wrong-engine"
            engine.mkdir()
            # Forbid network Git even if a future adapter accidentally fetches.
            env = {**os.environ, "MODULE": "framerot", "PUBLIC_NAME": "framerot",
                   "MINIMUM_TESTS": "18", "TARGET": "linux-x86_64",
                   "OBS_VERSION": "32.2.0", "RUNNER_TEMP": str(root),
                   "OBS_CI_ENGINE_ROOT": str(engine), "GIT_ALLOW_PROTOCOL": "file"}
            command = ["bash", str(ROOT / ".github/scripts/ci-verify.sh")]
            result = subprocess.run(command, env=env, capture_output=True, text=True)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("Missing verified shared engine", result.stderr)
            self.assertFalse((root / "obs-ci-engine").exists())
            # A real Git checkout at the wrong revision must also fail.
            subprocess.run(["git", "init", "-q", str(engine)], check=True)
            subprocess.run(["git", "-C", str(engine), "-c", "user.name=Fixture",
                            "-c", "user.email=fixture@example.invalid", "commit",
                            "--allow-empty", "-qm", "Unrelated engine revision"], check=True)
            result = subprocess.run(command, env=env, capture_output=True, text=True)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("Shared engine revision mismatch", result.stderr)
            self.assertFalse((root / "obs-ci-engine").exists())


if __name__ == "__main__":
    unittest.main()
