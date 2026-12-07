#!/usr/bin/env python3
"""Actual music frontend/worker/decoder replay and output-failure regressions.

Default: 18 cached/streamed audition cases, eight targeted failure/borrow cases,
and 15 idle-output cases. --include-ordinary also reuses the existing 33 cases.
The sink checks borrowed PCM and deferred release; this is not physical DMA or
speaker/acoustic qualification. Inputs and reference PCM come from this checkout.
"""
from pathlib import Path
import argparse
import ast
import hashlib
import json
import os
import platform
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]
AUDITIONS = tuple(f'{cache}-{event}' for cache in ('cached', 'streamed') for event in (
    'repeat-eof', 'repeat-playing', 'switch-hold', 'parked-game', 'game-epoch',
    'stop-both', 'fence-both', 'cancel-game-epoch', 'explicit-route'))
EDGES = tuple(f'{cache}-{event}' for cache in ('cached', 'streamed') for event in (
    'unallocated-off', 'stale-failure', 'configure-failure', 'late-borrow-release'))
FAULTS = ('collected-hold', 'major-twin', 'collected-off', 'short-250ms',
          'same-scope-late-recovery', 'menu-parks-failure', 'audition-parks-game-failure',
          'separate-audition-clock', 'failure-clock-wrap', 'busy-borrowed-buffer',
          'mid-source-partial-tail', 'new-award-clears-clock', 'explicit-stop-clears-clock',
          'muted-healthy-timeline', 'muted-failed-tail')
FIXTURES = {'auditions': 'music_worker_audition.cpp',
            'edges': 'music_worker_audition_edges.cpp',
            'faults': 'music_worker_output_faults.cpp'}


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def ordinary_cases():
    tree = ast.parse((ROOT / 'tools/test_music_worker.py').read_text())
    return next(ast.literal_eval(node.value) for node in tree.body
                if isinstance(node, ast.Assign) and any(
                    isinstance(target, ast.Name) and target.id == 'CASES'
                    for target in node.targets))


def extract_observation(source):
    signature = 'hold_opening31::Observation holdOpeningAudio()'
    start = source.index(signature)
    brace = source.index('{', start)
    end, depth = brace + 1, 1
    while depth:
        depth += (source[end] == '{') - (source[end] == '}')
        end += 1
    return source[start:end] + '\n'


def ordinary_main():
    source = (ROOT / 'tests/music_worker.cpp').read_text()
    source = source[source.index('int main('):].replace('int main(', 'static int ordinaryMain(', 1)
    # The public fixture already declares intentional audition entries explicitly.
    # Never insert a production API change or migrate it silently in this runner.
    for part in ('MajorAward', 'Hold'):
        call = f'audioMusicRoute(FeatureMusicPart::{part},false,true);'
        explicit = f'audioMusicBeginAudition(FeatureMusicPart::{part});' + call
        assert source.count(call) == source.count(explicit), 'Migrate public audition entries first'
    end = source.rfind('}')
    return source[:end] + ' return 0;\n' + source[end:]


def qualify(suites, include_ordinary=False, selected_case=None):
    src = ROOT / 'firmware/src'
    cases = {'auditions': AUDITIONS, 'edges': EDGES, 'faults': FAULTS}
    if include_ordinary:
        cases['auditions'] += tuple('ordinary-' + value for value in ordinary_cases())
    if selected_case:
        assert sum(selected_case in cases[s] for s in suites) == 1, 'Select a valid, unambiguous case'
        suites = [s for s in suites if selected_case in cases[s]]
        cases = {s: (selected_case,) for s in suites}
    inputs = [p for tree in (src, ROOT / 'browser/platform', ROOT / 'tests/music_worker_platform')
              for p in tree.rglob('*') if p.is_file()]
    inputs += [ROOT / 'firmware/data/feature_music.mp3', ROOT / 'tests/music_worker.cpp',
               ROOT / 'tools/test_music_worker.py', Path(__file__)]
    inputs += [ROOT / 'tests' / FIXTURES[s] for s in suites]
    pins = {p.relative_to(ROOT).as_posix(): sha(p) for p in inputs}
    observation = extract_observation((src / 'ui.cpp').read_text())
    report = {'status': 'PENDING', 'scope': __doc__, 'source_sha256': pins,
              'production_observation_sha256': hashlib.sha256(observation.encode()).hexdigest(),
              'results': [], 'speaker_or_acoustic_qualification': False}
    started = time.monotonic()
    with tempfile.TemporaryDirectory(prefix='phoenix-music-recovery-') as temporary:
        out = Path(temporary)
        (out / 'production_hold_observation.inc').write_text(observation)
        (out / 'ordinary_main.inc').write_text(ordinary_main())
        common = ['c++', '-std=c++17', '-O1', '-g0', '-fsanitize=address,undefined',
                  '-fno-omit-frame-pointer', '-pthread', '-DARDUINO',
                  '-I', str(ROOT / 'tests/music_worker_platform'),
                  '-I', str(ROOT / 'browser/platform'), '-I', str(src), '-I', str(out)]
        objects = []
        for unit in ('music_stream', 'twin_music42', 'audio'):
            obj = out / (unit + '.o')
            result = subprocess.run(common + ['-c', str(src / (unit + '.cpp')), '-o', str(obj)],
                                    capture_output=True, text=True, timeout=90)
            if result.returncode:
                raise RuntimeError('Production compile failed: ' + result.stderr)
            objects.append(str(obj))
        binary_hashes = {}
        for suite in suites:
            binary = out / suite
            command = common + [str(ROOT / 'tests' / FIXTURES[suite]), *objects,
                                *([] if platform.system() == 'Darwin' else ['-lcrypto']),
                                '-o', str(binary)]
            result = subprocess.run(command, capture_output=True, text=True, timeout=90)
            if result.returncode:
                raise RuntimeError('Fixture compile failed: ' + result.stderr)
            binary_hashes[suite] = sha(binary)
            for case in cases[suite]:
                result = subprocess.run([str(binary), case], cwd=ROOT, capture_output=True,
                                        text=True, timeout=30,
                                        env=dict(os.environ, ASAN_OPTIONS='detect_leaks=0',
                                                 UBSAN_OPTIONS='halt_on_error=1:print_stacktrace=1'))
                try:
                    detail = json.loads(result.stdout)
                except json.JSONDecodeError:
                    detail = None
                expected_case = case.removeprefix('ordinary-') if case.startswith('ordinary-') else case
                passed = (result.returncode == 0 and isinstance(detail, dict)
                          and detail.get('pass') is True and detail.get('case') == expected_case)
                report['results'].append({'suite': suite, 'case': case, 'passed': passed,
                                          'exit_code': result.returncode, 'detail': detail,
                                          'stderr': result.stderr[-4000:]})
                print(('PASS ' if passed else 'FAIL ') + suite + '/' + case, flush=True)
        report['temporary_executable_sha256'] = binary_hashes
    assert pins == {p.relative_to(ROOT).as_posix(): sha(p) for p in inputs}, 'Source changed during test'
    passed = sum(row['passed'] for row in report['results'])
    report.update(status='PASS' if passed == len(report['results']) else 'FAIL',
                  passed=passed, case_count=len(report['results']), seconds=time.monotonic() - started,
                  source_unchanged_during_test=True, temporary_outputs_removed=True)
    return report


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--suite', choices=('all', *FIXTURES), default='all')
    parser.add_argument('--include-ordinary', action='store_true')
    parser.add_argument('--case')
    parser.add_argument('--proof', type=Path)
    args = parser.parse_args()
    report = qualify(list(FIXTURES) if args.suite == 'all' else [args.suite],
                     args.include_ordinary, args.case)
    if args.proof:
        args.proof.write_text(json.dumps(report, indent=2) + '\n')
    print(f"{report['status']} {report['passed']}/{report['case_count']} music recovery cases")
    raise SystemExit(0 if report['status'] == 'PASS' else 1)
