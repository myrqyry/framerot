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
            env = {**os.environ, "MODULE": "framerot", "PUBLIC_NAME": "framerot",
                   "MINIMUM_TESTS": "18", "TARGET": "linux-x86_64",
                   "OBS_VERSION": "32.2.0", "RUNNER_TEMP": str(root),
                   "OBS_CI_ENGINE_ROOT": str(engine)}
            # Stub git only: no network or build even when the old adapter is invoked.
            commands = root / "commands"
            commands.mkdir()
            git = commands / "git"
            git.write_text("#!/bin/sh\nprintf '%s\\n' \"$*\" >> \"$RUNNER_TEMP/git.log\"\nexit 42\n")
            git.chmod(0o755)
            env["PATH"] = str(commands) + ":" + env["PATH"]
            result = subprocess.run(["bash", str(ROOT / ".github/scripts/ci-verify.sh")],
                                    env=env, capture_output=True, text=True)
            self.assertNotEqual(result.returncode, 0)
            self.assertFalse((root / "obs-ci-engine").exists())
            self.assertIn("Missing verified shared engine", result.stderr)
            self.assertFalse((root / "git.log").exists())

if __name__ == "__main__":
    unittest.main()
