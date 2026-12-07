"""Stage the exact digital master-zero mixer fence without editing the SDK."""
from pathlib import Path
import hashlib,importlib.util,json,os,tempfile

# Reuse the already qualified strict unified-delta parser, not shell patch/fuzz.
parser_file=Path(__file__).resolve().with_name('phoenix_i2s_prepare.py')
spec=importlib.util.spec_from_file_location('master_zero_exact_delta',parser_file)
parser=importlib.util.module_from_spec(spec);spec.loader.exec_module(parser)
digest=parser.digest;source_files=parser.source_files

def _verify(root,expected,license_hash,binding):
    actual=source_files(root/'src');generated={n for n in actual if n.endswith(('.o','.d'))}
    if set(actual)-generated!=set(expected):raise ValueError('Unexpected staged SDK source inventory')
    if any(digest(actual[n])!=h for n,h in expected.items()):raise ValueError('Staged SDK source changed')
    if digest((root/'LICENSE').read_bytes())!=license_hash:raise ValueError('Staged SDK license changed')
    if json.loads((root/'binding.json').read_text())!=binding:raise ValueError('Staged SDK binding changed')

def prepare(original_source,build_directory,recipe_directory):
    original=Path(original_source).resolve();build=Path(build_directory).resolve();recipe=Path(recipe_directory).resolve()
    if build==original or build.is_relative_to(original)or original.is_relative_to(build):
        raise ValueError('SDK input and staging must be separate trees')
    lock_bytes=(recipe/'source-lock.json').read_bytes();lock=json.loads(lock_bytes)
    if lock['schema']!=1 or lock['variant']!='master-zero-v1':raise ValueError('Unsupported master-zero recipe')
    raw=source_files(original)
    if {n:digest(b)for n,b in raw.items()}!=lock['source_pins']:raise ValueError('Original pinned SDK source changed')
    license_bytes=(original.parent/'LICENSE').read_bytes()
    if digest(license_bytes)!=lock['license_sha256']:raise ValueError('Original SDK license changed')
    patch=(recipe/'speaker.patch').read_bytes()
    if digest(patch)!=lock['patch_sha256']:raise ValueError('Master-zero delta changed')
    for name in [*raw,lock['changed_file']]:
        if Path(name).is_absolute()or '..'in Path(name).parts:raise ValueError('Unsafe recipe source path')
    if lock['changed_file']!='utility/Speaker_Class.inl':raise ValueError('Unexpected mixer source')
    patched=parser.apply_delta(raw[lock['changed_file']],patch)
    if digest(patched)!=lock['patched_file_sha256']:raise ValueError('Patched SDK identity differs')
    effective=dict(raw);effective[lock['changed_file']]=patched
    expected={n:digest(b)for n,b in effective.items()};tag=digest(lock_bytes)
    binding={'schema':1,'variant':'master-zero-v1','recipe_sha256':tag,'upstream_commit':lock['upstream_commit'],'patch_sha256':lock['patch_sha256'],'license_sha256':lock['license_sha256'],'original_source_pins':lock['source_pins'],'effective_source_pins':expected,'scope':lock['scope']}
    root=build/'phoenix-master-zero'/tag/'M5Unified'
    if not root.exists():
        build.mkdir(parents=True,exist_ok=True);root.parent.mkdir(parents=True,exist_ok=True)
        with tempfile.TemporaryDirectory(prefix='phoenix-master-zero-',dir=build)as temp:
            stage=Path(temp)/'M5Unified';stage.mkdir()
            for name,data in effective.items():
                p=stage/'src'/name;p.parent.mkdir(parents=True,exist_ok=True);p.write_bytes(data)
            (stage/'LICENSE').write_bytes(license_bytes);(stage/'binding.json').write_text(json.dumps(binding,indent=2)+'\n')
            _verify(stage,expected,lock['license_sha256'],binding)
            if root.exists():_verify(root,expected,lock['license_sha256'],binding)
            else:os.rename(stage,root)
    _verify(root,expected,lock['license_sha256'],binding)
    if {n:digest(b)for n,b in source_files(original).items()}!=lock['source_pins']:raise ValueError('Original SDK changed during staging')
    return {'root':root,'source':root/'src/M5Unified.cpp','binding':binding,'binding_file':root/'binding.json'}
