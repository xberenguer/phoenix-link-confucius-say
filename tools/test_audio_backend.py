#!/usr/bin/env python3
"""Source-bound entry-window, protected-cue and completion handoff checks.

The real audio.cpp and registered PCM run under ASAN/UBSAN with a deterministic
borrowed-buffer sink. The music-route/fence adapter is controlled, not the real
worker or M5 DMA. These checks do not establish acoustic onset or source parity.
Temporary executables are removed automatically.
"""
from pathlib import Path
import json
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
CASES = (
    "volume", "landings", "raw-pause-tail-compatibility",
    "paused-cash-priority", "raw-mute-cancellation", "landing-toggle",
    "fifo-long-stall", "raw-audition-cancellation", "completion-resume",
    "hold-audition-parks-game-completion", "entry-pause", "entry-mute",
    "entry-zero", "entry-audition", "entry-hold-audition",
    "entry-twin-audition", "entry-jingle-audition", "entry-initial-muted",
    "entry-deferred-anchor", "entry-stop-cancel", "entry-cue-cancel",
    "completion-stop-cancel", "entry-tail-retry", "entry-stop-fence-borrow",
    "entry-long-stall-wrap",
    "entry-deferred-busy", "entry-helper-ownership", "entry-zero-not-busy",
    "completion-direct-audition", "entry-not-ready",
    "entry-permanent-rejection", "entry-tail-permanent-rejection",
    "entry-recovered-after-mute", "entry-recovered-after-zero",
)


class AudioBackendTests(unittest.TestCase):
    def test_actual_audio_routing_and_borrowed_source_windows(self):
        with tempfile.TemporaryDirectory(prefix="phoenix-audio-backend-") as temporary:
            binary = Path(temporary) / "backend"
            command = [
                "c++", "-std=c++17", "-O1", "-g0",
                "-fsanitize=address,undefined", "-fno-omit-frame-pointer",
                "-I", str(ROOT / "browser/platform"),
                "-I", str(ROOT / "firmware/src"),
                str(ROOT / "firmware/src/audio_cues.cpp"),
                str(ROOT / "tests/audio_backend.cpp"), "-o", str(binary),
            ]
            compiled = subprocess.run(command, capture_output=True, text=True)
            self.assertEqual(compiled.returncode, 0, compiled.stderr)
            for case in CASES:
                with self.subTest(case=case):
                    result = subprocess.run([str(binary), case], capture_output=True, text=True)
                    self.assertEqual(result.returncode, 0, result.stderr)
                    report = json.loads(result.stdout)
                    self.assertEqual(report["case"], case)
                    self.assertIs(report["pass"], True)


if __name__ == "__main__":
    unittest.main(verbosity=2)
