#!/usr/bin/env python3
"""Build a separately identified speaker transport experiment, never upload it.

The normal firmware configuration is unchanged. Copy a complete firmware input
snapshot into a new output directory, add the opt-in PRE hook in that copy only,
and use the original dependency graph. No SDK file is edited in place.
"""
import argparse
import configparser
import hashlib
import json
import os
from pathlib import Path
import shutil
import signal
import subprocess
import time

ROOT = Path(__file__).resolve().parents[1]
ENVIRONMENT = 'env:m5stack-sticks3'
TREES = ('src', 'data', 'include', 'scripts')


def sha(data):
    return hashlib.sha256(data).hexdigest()


def inputs(project):
    result = {}
    paths = [project / 'platformio.ini', *project.glob('*.csv')]
    for name in TREES:
        tree = project / name
        if tree.is_symlink():
            raise ValueError('Firmware input directories must not be symlinks')
        if tree.exists():
            paths.extend(tree.rglob('*'))
    for path in sorted(paths):
        if '__pycache__' in path.parts:
            continue
        if path.is_symlink():
            raise ValueError('Firmware inputs must not contain symlinks: ' + str(path))
        if path.is_file():
            result[path.relative_to(project).as_posix()] = path.read_bytes()
    if 'platformio.ini' not in result or not any(n.startswith('src/') for n in result):
        raise ValueError('Expected a complete Phoenix firmware project')
    return result


def pins(files):
    return {name: sha(data) for name, data in files.items()}


def stage(project, output, variant):
    project = Path(project).resolve()
    output = Path(output).resolve()
    if variant not in ('original', 'cancellable-v1'):
        raise ValueError('Unknown audio transport')
    if output == project or output.is_relative_to(project) or project.is_relative_to(output):
        raise ValueError('Input and output must be separate trees')
    if output.exists():
        raise ValueError('Output already exists; use a new directory')
    raw = inputs(project)
    config = configparser.ConfigParser(interpolation=None, strict=True)
    config.read_string(raw['platformio.ini'].decode())
    if config.get(ENVIRONMENT, 'platform') != 'espressif32@6.12.0':
        raise ValueError('Expected pinned ESP32-S3 platform')
    scripts = config.get(ENVIRONMENT, 'extra_scripts').split()
    if variant == 'cancellable-v1' and 'pre:scripts/phoenix_master_zero_driver.py' in scripts:
        raise ValueError('Master-zero and cancellable transport composition is unqualified; use a retained original-driver firmware project')
    if 'pre:scripts/source_paths.py' not in scripts or any('phoenix_i2s_driver' in s for s in scripts):
        raise ValueError('Expected the unmodified normal Phoenix build configuration')
    scripts.append('pre:scripts/phoenix_i2s_driver.py')
    config.set(ENVIRONMENT, 'extra_scripts', '\n' + '\n'.join(scripts))
    config.set(ENVIRONMENT, 'custom_phoenix_audio_transport', variant)
    recipe = ROOT / 'firmware/scripts'
    support = [recipe / 'phoenix_i2s_driver.py', recipe / 'phoenix_i2s_prepare.py',
               *(recipe / 'phoenix_i2s').iterdir()]
    injected = {p.relative_to(recipe).as_posix(): p.read_bytes() for p in support if p.is_file()}
    required = {'phoenix_i2s_driver.py', 'phoenix_i2s_prepare.py',
                'phoenix_i2s/source-lock.json', 'phoenix_i2s/speaker.patch',
                'phoenix_i2s/phoenix_cancellable_i2s.h'}
    if set(injected) != required:
        raise ValueError('Unexpected driver recipe inventory')
    destination = output / 'project'
    destination.mkdir(parents=True)
    for name, data in raw.items():
        path = destination / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
    for name, data in injected.items():
        path = destination / 'scripts' / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
    with (destination / 'platformio.ini').open('w') as handle:
        config.write(handle)
    if pins(inputs(project)) != pins(raw):
        raise ValueError('Firmware inputs changed during staging')
    report = {'schema': 1, 'status': 'PREPARED_NOT_DEVICE_QUALIFIED', 'variant': variant,
              'input_project': str(project), 'staged_project': str(destination),
              'input_pins': pins(raw), 'driver_support_pins': pins(injected),
              'staged_pins': pins(inputs(destination)),
              'recipe_sha256': sha(injected['phoenix_i2s/source-lock.json']),
              'builder_sha256': sha(Path(__file__).read_bytes()),
              'device_access': False, 'publication': False}
    return destination, report


def write_report(output, report):
    (output / 'audio-transport-build.json').write_text(json.dumps(report, indent=2) + '\n')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--variant', required=True, choices=('original', 'cancellable-v1'))
    parser.add_argument('--output', required=True, type=Path, help='new directory outside the input project')
    parser.add_argument('--firmware-project', type=Path, default=ROOT / 'firmware')
    parser.add_argument('--pio', default='pio', help='PlatformIO executable; no upload target is exposed')
    parser.add_argument('--prepare-only', action='store_true')
    args = parser.parse_args()
    output = args.output.resolve()
    project, report = stage(args.firmware_project, output, args.variant)
    write_report(output, report)
    if args.prepare_only:
        print('Prepared ' + str(project) + '; no build or device access')
        return
    pio = shutil.which(args.pio)
    if not pio:
        raise ValueError('PlatformIO executable not found; inspect the prepared receipt')
    if shutil.disk_usage(output).free < 3 * 1024**3:
        raise ValueError('Build needs at least 3 GiB free')
    command = [pio, 'run', '-d', str(project), '-e', 'm5stack-sticks3', '-j', '1']
    env = dict(os.environ, SOURCE_DATE_EPOCH='0', PLATFORMIO_RUN_JOBS='1')
    report.update(status='BUILDING_NOT_DEVICE_QUALIFIED', command=command)
    write_report(output, report)
    started = time.monotonic()
    with (output / 'build.log').open('w') as log:
        job = subprocess.Popen(command, stdout=log, stderr=subprocess.STDOUT, env=env,
                               start_new_session=True)
        try:
            while job.poll() is None:
                if shutil.disk_usage(output).free < 1536 * 1024**2:
                    raise RuntimeError('Stopped owned compiler below 1.5 GiB free')
                time.sleep(2)
        except BaseException:
            if job.poll() is None:
                os.killpg(job.pid, signal.SIGTERM)
                try:
                    job.wait(timeout=10)
                except subprocess.TimeoutExpired:
                    os.killpg(job.pid, signal.SIGKILL)
                    job.wait()
            report['status'] = 'INTERRUPTED_NOT_DEVICE_QUALIFIED'
            write_report(output, report)
            raise
    report.update(returncode=job.returncode, seconds=time.monotonic() - started)
    if pins(inputs(args.firmware_project.resolve())) != report['input_pins']:
        report['status'] = 'INPUT_DRIFT_REJECTED'
        write_report(output, report)
        raise ValueError('Original firmware inputs changed during build')
    if pins(inputs(project)) != report['staged_pins']:
        report['status'] = 'STAGED_INPUT_DRIFT_REJECTED'
        write_report(output, report)
        raise ValueError('Staged source or configuration changed during build')
    if job.returncode:
        report['status'] = 'BUILD_FAILED_NOT_DEVICE_QUALIFIED'
        write_report(output, report)
        raise RuntimeError('Build failed; inspect ' + str(output / 'build.log'))
    build = project / '.pio/build/m5stack-sticks3'
    report['artifacts'] = {n: {'bytes': (build / n).stat().st_size,
                              'sha256': sha((build / n).read_bytes())}
                           for n in ('firmware.bin', 'firmware.elf', 'firmware.map')}
    selection = build / 'phoenix-audio-driver-selection.json'
    if args.variant == 'cancellable-v1':
        driver = json.loads(selection.read_text())
        if driver['variant'] != report['recipe_sha256'] or driver['transport'] != args.variant:
            raise ValueError('Linked driver identity differs from the requested recipe')
        report['driver_selection'] = driver
    elif selection.exists():
        raise ValueError('Original build unexpectedly selected a patched driver')
    report['status'] = 'LINKED_NOT_DEVICE_QUALIFIED'
    write_report(output, report)
    print('Built ' + args.variant + ': ' + str(build / 'firmware.bin'))
    print('Experimental output only; no upload or publication was performed.')


if __name__ == '__main__':
    main()
