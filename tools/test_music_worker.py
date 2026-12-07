#!/usr/bin/env python3
"""Real music-worker, decoder and backend regressions under ASAN/UBSAN.

The speaker is a deterministic two-buffer borrowed sink, not M5 DMA. The worker
is real and cooperative; immutable PCM, MP3 identity/decoding and the literal
production UI observation run unchanged. No audio-onset or factory-parity claim.
Linux uses system OpenSSL for SHA-256; macOS uses system CommonCrypto.
"""
from pathlib import Path
import argparse
import hashlib
import json
import platform
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
CASES = (
    'policy', 'tail', 'lead', 'early0', 'early1000', 'stop', 'award',
    'major-gain', 'big-gain', 'off-gain', 'hold-gain', 'audition-no-game',
    'audition-lead', 'healthy-hold', 'mute-resume', 'menu-resume',
    'eof-drain', 'long-stall', 'off-tail', 'stop-audition',
    'epoch-new-big', 'epoch-new-major', 'epoch-same', 'epoch-duplicate',
    'epoch-off', 'epoch-hold', 'epoch-stop', 'epoch-wrap',
    'muted-timeline', 'muted-entire-tail', 'muted-menu-resume',
    'muted-award-major', 'muted-award-big',
)


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def extract_function(source, signature):
    start = source.index(signature)
    brace = source.index('{', start)
    depth = 1
    end = brace + 1
    while depth:
        depth += (source[end] == '{') - (source[end] == '}')
        end += 1
    return source[start:end] + '\n'


def qualify(cases=CASES):
    src = ROOT / 'firmware/src'
    inputs = [src / name for name in (
        'audio_music.cpp', 'audio_music.h', 'audio.cpp', 'audio.h', 'ui.cpp',
        'hold_opening31.h', 'music_stream.cpp', 'music_stream.h',
        'completion_cache.h', 'award_cache.h', 'feature_music_timeline.h',
        'music_asset.h', 'music_seek_data.h', 'collected_music_seek.h',
        'award_music_seek.h', 'immutable_pcm_loop89.h', 'twin_music_bank39.h',
        'twin_music42.cpp', 'twin_music42.h', 'twin_music42_generated.inc',
        'mp3_fp_policy.h', 'third_party/dr_mp3.h',
    )]
    inputs += [ROOT / 'firmware/data/feature_music.mp3',
               ROOT / 'tests/music_worker.cpp',
               ROOT / 'tests/music_worker_platform/esp_heap_caps.h', Path(__file__)]
    inputs += [ROOT / 'browser/platform' / name for name in (
        'M5Unified.h', 'Arduino.h', 'SPIFFS.h', 'mbedtls/sha256.h')]
    pins = {str(p.relative_to(ROOT)): sha(p) for p in inputs}
    observation = extract_function((src / 'ui.cpp').read_text(),
                                   'hold_opening31::Observation holdOpeningAudio()')
    report = {'scope': __doc__, 'source_sha256': pins,
              'production_observation_sha256': hashlib.sha256(observation.encode()).hexdigest(),
              'results': []}
    with tempfile.TemporaryDirectory(prefix='phoenix-music-worker-') as temporary:
        out = Path(temporary)
        (out / 'production_hold_observation.inc').write_text(observation)
        common = ['c++', '-std=c++17', '-O1', '-g0', '-fsanitize=address,undefined',
                  '-fno-omit-frame-pointer', '-pthread', '-DARDUINO',
                  '-I', str(ROOT / 'tests/music_worker_platform'),
                  '-I', str(ROOT / 'browser/platform'), '-I', str(src), '-I', str(out)]
        objects = []
        for unit in ('music_stream', 'twin_music42', 'audio'):
            obj = out / (unit + '.o')
            compiled = subprocess.run(common + ['-c', str(src / (unit + '.cpp')),
                                                '-o', str(obj)], capture_output=True, text=True)
            assert compiled.returncode == 0, compiled.stderr
            objects.append(str(obj))
        binary = out / 'worker'
        command = common + [str(ROOT / 'tests/music_worker.cpp'), *objects,
                            *([] if platform.system() == 'Darwin' else ['-lcrypto']),
                            '-o', str(binary)]
        compiled = subprocess.run(command, capture_output=True, text=True)
        assert compiled.returncode == 0, compiled.stderr
        for case in cases:
            result = subprocess.run([str(binary), case], cwd=ROOT, capture_output=True,
                                    text=True, timeout=30)
            assert result.returncode == 0, (case, result.stderr)
            row = json.loads(result.stdout)
            assert row['case'] == case and row['pass'] is True, row
            report['results'].append(row)
            print(f'PASS {case}', flush=True)
        report['temporary_executable_sha256'] = sha(binary)
    assert pins == {str(p.relative_to(ROOT)): sha(p) for p in inputs}, 'Inputs changed during qualification'
    report.update(status=f'PASS_{len(cases)}_ACTUAL_WORKER_BACKEND_CASES',
                  source_unchanged_during_test=True, temporary_outputs_removed=True)
    return report


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--proof', type=Path)
    parser.add_argument('--case', choices=CASES)
    args = parser.parse_args()
    receipt = qualify((args.case,) if args.case else CASES)
    if args.proof:
        args.proof.write_text(json.dumps(receipt, indent=2) + '\n')
    print(receipt['status'])
