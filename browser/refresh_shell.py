"""Update browser UI assets while preserving the verified release's compiled game."""
from pathlib import Path
import argparse, hashlib, json, re, shutil

D = Path(__file__).resolve().parent
H = lambda p: hashlib.sha256(p.read_bytes()).hexdigest()
canonical = lambda value: json.dumps(value, sort_keys=True, separators=(',', ':')).encode()
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--bundle', type=Path, required=True)
args = parser.parse_args()
bundle = args.bundle.resolve()
binding = json.loads((D / 'SOURCE_BINDING.json').read_text())
provenance = json.loads((bundle / 'PROVENANCE.json').read_text())
manifest = json.loads((bundle / 'BUNDLE_MANIFEST.json').read_text())
assert binding['engineeringAccepted'] and provenance['acceptedSource']
assert all(provenance[k] == binding[k] == manifest[k] for k in ['version', 'runtime'])
assert provenance['mathFamily'] == binding['mathFamily']
source = D.parent / 'firmware/src'
assert provenance['sourcePins'] == binding['sourcePins'] == {
    p.relative_to(source).as_posix(): H(p) for p in source.rglob('*') if p.is_file()
}
assets = D.parent / 'firmware/data'
assert provenance['assets'] == binding['assets'] == {
    p.name: {'bytes': p.stat().st_size, 'sha256': H(p)} for p in assets.iterdir() if p.is_file()
}
assert all(p.is_file() and not p.is_symlink() for p in bundle.iterdir())
assert manifest['artifacts'] == {
    p.name: {'bytes': p.stat().st_size, 'sha256': H(p)}
    for p in bundle.iterdir() if p.name != 'BUNDLE_MANIFEST.json'
}, 'Existing release bundle changed'
for name, digest in provenance['browserAdapterPins'].items():
    if name in ['bridge.cpp', 'SOURCE_BINDING.json'] or name.startswith('platform/'):
        assert H(D / name) == digest, 'Compiled adapter input changed: ' + name
core = {n: H(bundle / n) for n in ['phoenix.js', 'phoenix.wasm', 'phoenix.data', 'control-config.js', 'source-config.js']}
for p in (D / 'site').iterdir():
    assert p.is_file() and not p.is_symlink()
    shutil.copyfile(p, bundle / p.name)
adapter_files = [D / n for n in ['build.py', 'verify_bundle.py', 'refresh_shell.py', 'SOURCE_BINDING.json', 'bridge.cpp']]
adapter_files += sorted((D / 'platform').rglob('*.h')) + sorted((D / 'site').iterdir())
pins = {p.relative_to(D).as_posix(): H(p) for p in adapter_files}
provenance.update(browserAdapterPins=pins, browserAdapterSHA256=hashlib.sha256(canonical(pins)).hexdigest())
provenance['shellUpdate'] = {'compiledGameUnchanged': core, 'meaning': 'Browser shell update only; exact verified release Wasm, data and compiled bridge retained.'}
(bundle / 'PROVENANCE.json').write_text(json.dumps(provenance, indent=2) + '\n')
worker = (bundle / 'sw.js').read_text()
worker, count = re.subn(r'const CACHE = PREFIX \+ [^\n]+;', 'const CACHE = PREFIX + __CACHE_ID__;', worker)
assert count == 1
files = ['./'] + ['./' + p.name for p in sorted(bundle.iterdir()) if p.name != 'sw.js']
worker, count = re.subn(r'const FILES = [^\n]+;', 'const FILES = ' + json.dumps(files) + ';', worker)
assert count == 1
cache = hashlib.sha256(worker.encode() + b''.join(
    p.name.encode() + bytes.fromhex(H(p)) for p in sorted(bundle.iterdir())
    if p.name not in ['sw.js', 'BUNDLE_MANIFEST.json']
)).hexdigest()[:20]
(bundle / 'sw.js').write_text(worker.replace('__CACHE_ID__', json.dumps(cache)))
manifest['artifacts'] = {p.name: {'bytes': p.stat().st_size, 'sha256': H(p)} for p in sorted(bundle.iterdir()) if p.name != 'BUNDLE_MANIFEST.json'}
(bundle / 'BUNDLE_MANIFEST.json').write_text(json.dumps(manifest, indent=2) + '\n')
assert all(H(bundle / n) == digest for n, digest in core.items())
print(json.dumps({'status': 'PASS_SHELL_REFRESH_COMPILED_GAME_UNCHANGED', 'core': core}))
