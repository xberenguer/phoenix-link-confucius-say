#!/usr/bin/env python3
"""Stateless money/timing properties plus real UI/audio presentation regressions.

All inputs live in this repository. Builds are serial, in an automatically
removed temporary directory. Synthetic committed presentations are not naturally
won events; the sink and music worker/fence are adapters, not speaker/DMA tests.
"""
from pathlib import Path
import argparse
import hashlib
import json
import os
import platform
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / "firmware/src"
MODES = (
    "single", "triple", "triple-exact", "triple-credits", "triple-prior", "triple-nested", "triple-stale", "triple-blue", "triple-skip-before", "triple-auto-stop", "triple-menu1", "triple-menu2", "triple-menu3", "triple-audition", "triple-late", "triple-lategap", "triple-mute", "triple-reject", "multiple", "grand", "grand-pure", "ordinary", "double-stale",
    "double-exact", "double-credits", "double-prior", "double-nested", "double-blue",
    "double-skip-before", "double-auto-stop", "double-menu1", "double-menu2",
    "double-audition", "double-late", "double-lategap", "double-mute", "double-reject",
)
FREE_MODES = (
    "initial-normal", "initial-expand", "initial-menu", "initial-skip",
    "retrigger-normal", "retrigger-menu", "retrigger-mute", "retrigger-zero",
    "retrigger-reject", "legacy-delayed", "legacy-meter",
)
LANDING_MODES = ("landing-reject", "landing-menu")
PROTECTED_MODES = ("protected-reject", "protected-menu")
UNITS = (
    "phoenix_random", "entry_art", "collect_art", "fire_field", "counter_hud",
    "generated_assets", "phoenix_art", "phoenix_effects", "clean_coins", "coin_sampler",
    "winged_phoenix", "award_art", "pdf_assets", "phoenix_numerals", "audio", "audio_cues",
    "music_stream", "twin_music42",
)


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def pins():
    paths = [*SRC.rglob("*"), ROOT / "tests/double_major.cpp",
             ROOT / "tests/major_presentation.cpp", ROOT / "tests/triple_major.cpp", ROOT / "tests/fixtures/major_panel_187.inc",
             Path(__file__)]
    return {str(p.relative_to(ROOT)): sha(p) for p in paths if p.is_file()}


def function(text, signature):
    begin = text.index(signature)
    brace = text.index("{", begin)
    depth = 0
    for i in range(brace, len(text)):
        depth += (text[i] == "{") - (text[i] == "}")
        if not depth:
            return text[begin:i + 1] + "\n"
    raise AssertionError(signature)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--proof", type=Path, help="optional compact receipt, no PCM/frame dump")
    args = parser.parse_args()
    before = pins()
    started = time.monotonic()
    env = dict(os.environ, PLATFORMIO_RUN_JOBS="1")
    commands = []

    def run(command, **kwargs):
        commands.append([str(part) for part in command])
        return subprocess.run(command, cwd=ROOT, env=env, check=True, **kwargs)

    with tempfile.TemporaryDirectory(prefix="phoenix-major-presentation-") as temporary:
        build = Path(temporary)
        includes = ["-I", str(ROOT / "browser/platform"), "-I", str(SRC)]
        common = ["c++", "-std=c++17", "-O2", "-g0", "-DARDUINO", *includes]
        objects = {}
        # One serial native object set; no work-folder cache or dependency is required.
        for name in UNITS:
            obj = build / (name + ".o")
            run([*common, "-c", str(SRC / (name + ".cpp")), "-o", str(obj)])
            objects[name] = obj
        crypto = []
        for name in ("aes", "ctr_drbg", "platform_util"):
            obj = build / (name + ".o")
            run(["cc", "-O2", "-g0", "-I", str(SRC), "-I", str(SRC / "phoenix_crypto124"), "-c",
                 str(SRC / "phoenix_crypto124/library" / (name + ".c")), "-o", str(obj)])
            crypto.append(obj)
        ui = (SRC / "ui.cpp").read_text()
        clock = function(ui, "uint32_t uiGameMillis()") + function(ui, "void syncMenuPause141()")
        (build / "clock_excerpt.hpp").write_text("// Exact current production logical clocks.\n" + clock)
        pure = build / "pure"
        # Plan/inline Engine queries and harness are sanitized; shared objects are plain.
        run(["c++", "-std=c++17", "-O1", "-g0", "-DUI_HOST_TEST",
             "-fsanitize=address,undefined", "-fno-omit-frame-pointer", *includes,
             "-I", str(build), str(ROOT / "tests/double_major.cpp"),
             str(objects["phoenix_random"]), *map(str, crypto), "-o", str(pure)])
        pure_result = json.loads(run([str(pure)], capture_output=True, text=True).stdout)
        assert pure_result["eligible_money_fixtures"] == 234
        assert pure_result["legacy_fallback_fixtures"] == 26
        triple = build / "triple"
        run(["c++", "-std=c++17", "-O1", "-g0", "-fsanitize=address,undefined",
             "-fno-omit-frame-pointer", *includes, str(ROOT / "tests/triple_major.cpp"),
             "-o", str(triple)])
        triple_result = json.loads(run([str(triple)], capture_output=True, text=True).stdout)
        assert triple_result["money_fixtures"] == 78
        exe = build / "ui"
        link = ["-lz"] + ([] if platform.system() == "Darwin" else ["-lcrypto"])
        run([*common, str(ROOT / "tests/major_presentation.cpp"),
             *map(str, objects.values()), *map(str, crypto), *link, "-o", str(exe)])
        landing_exe = build / "landing-ui"
        run([*common, "-DTEST_REAL_LANDINGS", str(ROOT / "tests/major_presentation.cpp"),
             *map(str, objects.values()), *map(str, crypto), *link, "-o", str(landing_exe)])
        rows = []
        for mode in LANDING_MODES:
            for clock_mode in ("normal", "wrap"):
                out = build / (mode + "-" + clock_mode)
                run([str(landing_exe), str(out), mode, clock_mode], capture_output=True, text=True)
                result = json.loads((out / "proof.json").read_text())
                assert result["pass"] and result["Engine_RNG_entropy_unchanged"]
                rows.append(result)
                print(mode, clock_mode, "PASS", flush=True)
        for mode in PROTECTED_MODES:
            for clock_mode in ("normal", "wrap"):
                out = build / (mode + "-" + clock_mode)
                run([str(exe), str(out), mode, clock_mode], capture_output=True, text=True)
                result = json.loads((out / "proof.json").read_text())
                assert result["pass"] and result["Engine_RNG_entropy_unchanged"]
                rows.append(result)
                print(mode, clock_mode, "PASS", flush=True)
        for mode in MODES:
            for clock_mode in ("normal", "wrap"):
                out = build / (mode + "-" + clock_mode)
                run([str(exe), str(out), mode, clock_mode], capture_output=True, text=True)
                result = json.loads((out / "proof.json").read_text())
                assert result["pass"] and result["Engine_RNG_entropy_unchanged"]
                rows.append(result)
                print(mode, clock_mode, "PASS", flush=True)
        for mode in FREE_MODES:
            out = build / mode
            run([str(exe), str(out), mode, "normal"], capture_output=True, text=True)
            result = json.loads((out / "proof.json").read_text())
            assert result["pass"] and result["Engine_RNG_entropy_unchanged"]
            rows.append(result)
            print(mode, "PASS", flush=True)
        for wrap in (False, True):
            a = next(r for r in rows if r["mode"] == "double-exact" and r["wrap"] == wrap)
            b = next(r for r in rows if r["mode"] == "double-credits" and r["wrap"] == wrap)
            assert a["pictures"] == b["pictures"], "money tags must paint identical values"
        assert before == pins(), "source changed during qualification"
        receipt = {
            "status": "PASS_REPOSITORY_MAJOR_PRESENTATION", "compiler_jobs": 1,
            "wall_seconds": time.monotonic() - started, "source_unchanged": True,
            "source_sha256": before, "pure_plan": pure_result, "triple_plan": triple_result, "ui_cases": len(rows),
            "results": rows, "commands": commands,
            "clock_excerpt_sha256": sha(build / "clock_excerpt.hpp"),
            "executables_before_cleanup": {name: {"sha256": sha(path), "bytes": path.stat().st_size}
                                           for name, path in (("pure", pure), ("ui", exe), ("landing-ui", landing_exe))},
            "scope": "Actual UI/backend/registered PCM and synthetic committed presentations. "
                     "Frozen .187 direct-panel pixels compared in-process on legacy paths; "
                     "qualified tagged values match full frames. Plain native objects, sanitized "
                     "pure-plan harness. Controlled clock, borrowed sink and music/fence stubs; "
                     "no music-worker, DMA, acoustic, device or naturally-won claim.",
        }
        if args.proof:
            args.proof.parent.mkdir(parents=True, exist_ok=True)
            args.proof.write_text(json.dumps(receipt, indent=2) + "\n")
        print("PASS: 234 double money fixtures, 26 fallbacks,", len(rows), "actual UI cases")


if __name__ == "__main__":
    try:
        main()
    except subprocess.CalledProcessError as error:
        if error.stdout:
            print(error.stdout)
        if error.stderr:
            print(error.stderr)
        raise
