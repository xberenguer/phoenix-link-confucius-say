"""Prepare the exact cancellable M5 speaker variant without editing a dependency.

Offline, standard-library only. The complete original SDK source tree, license,
unified delta and helper are pinned. Unknown or changed input fails before any
staging write. This module does not register PlatformIO hooks or open a device.
"""
from pathlib import Path
import hashlib,json,os,re,shutil,tempfile

def digest(data):return hashlib.sha256(data).hexdigest()
def file_digest(path):return digest(Path(path).read_bytes())
def source_files(root):
    result={}
    for p in sorted(Path(root).rglob('*')):
        if p.is_symlink():raise ValueError('Symlink inside SDK source tree: '+str(p))
        if p.is_file():result[p.relative_to(root).as_posix()]=p.read_bytes()
    return result

def apply_delta(original,patch):
    """Apply one exact unified delta, with no fuzz, offsets or shell patch tool."""
    lines=original.decode('utf-8').splitlines(keepends=True)
    delta=patch.decode('utf-8').splitlines(keepends=True)
    if len(delta)<3 or not delta[0].startswith('--- ')or not delta[1].startswith('+++ '):
        raise ValueError('Not one unified source delta')
    output=[];cursor=0;i=2;hunks=0
    while i<len(delta):
        match=re.fullmatch(r'@@ -(\d+)(?:,(\d+))? \+(\d+)(?:,(\d+))? @@[^\n]*\n?',delta[i])
        if not match:raise ValueError('Invalid hunk header')
        old_at=int(match[1])-1;old_count=int(match[2]or 1)
        new_at=int(match[3])-1;new_count=int(match[4]or 1)
        if old_at<cursor or old_at>len(lines):raise ValueError('Out-of-order hunk')
        output.extend(lines[cursor:old_at]);cursor=old_at
        if len(output)!=new_at:raise ValueError('New hunk position differs')
        old_used=new_used=0;i+=1
        while i<len(delta)and not delta[i].startswith('@@ '):
            entry=delta[i]
            if not entry or entry[0]not in ' +-':raise ValueError('Unsupported delta line')
            kind,payload=entry[0],entry[1:]
            if kind in ' -':
                if cursor>=len(lines)or lines[cursor]!=payload:raise ValueError('Source hunk context differs')
                cursor+=1;old_used+=1
            if kind in ' +':output.append(payload);new_used+=1
            i+=1
        if (old_used,new_used)!=(old_count,new_count):raise ValueError('Hunk line counts differ')
        hunks+=1
    if not hunks:raise ValueError('No source hunks')
    output.extend(lines[cursor:]);return ''.join(output).encode('utf-8')

def _check_stage(root,expected,license_hash,binding):
    actual=source_files(root/'src')
    # SCons may put the one compiled object/dependency file beside this source.
    generated={n for n in actual if n.endswith(('.o','.d'))}
    if set(actual)-generated!=set(expected):raise ValueError('Unexpected staged source inventory')
    if any(digest(actual[n])!=h for n,h in expected.items()):raise ValueError('Staged SDK source changed')
    if file_digest(root/'LICENSE')!=license_hash:raise ValueError('Staged SDK license changed')
    if json.loads((root/'binding.json').read_text())!=binding:raise ValueError('Staged SDK binding changed')

def prepare(original_source,build_directory,recipe_directory):
    original=Path(original_source).resolve();build=Path(build_directory).resolve()
    recipe=Path(recipe_directory).resolve()
    if build==original or build.is_relative_to(original)or original.is_relative_to(build):
        raise ValueError('SDK input and staging must be separate trees')
    lock_bytes=(recipe/'source-lock.json').read_bytes();lock=json.loads(lock_bytes)
    if lock['schema']!=1 or lock['transport']!='cancellable-v1':raise ValueError('Unsupported driver recipe')
    raw=source_files(original)
    if {n:digest(data)for n,data in raw.items()}!=lock['source_pins']:
        raise ValueError('Original pinned SDK source changed')
    license_bytes=(original.parent/'LICENSE').read_bytes()
    if digest(license_bytes)!=lock['license_sha256']:raise ValueError('Original SDK license changed')
    patch=(recipe/'speaker.patch').read_bytes();helper=(recipe/'phoenix_cancellable_i2s.h').read_bytes()
    if digest(patch)!=lock['patch_sha256']or digest(helper)!=lock['helper_sha256']:
        raise ValueError('Driver delta/helper changed')
    for name in [*raw,lock['changed_file'],lock['helper_file']]:
        if Path(name).is_absolute()or '..'in Path(name).parts:raise ValueError('Unsafe recipe source path')
    patched=apply_delta(raw[lock['changed_file']],patch)
    if digest(patched)!=lock['patched_file_sha256']:raise ValueError('Patched SDK identity differs')
    effective=dict(raw);effective[lock['changed_file']]=patched;effective[lock['helper_file']]=helper
    expected={n:digest(data)for n,data in effective.items()}
    tag=digest(lock_bytes)
    binding={'schema':1,'transport':'cancellable-v1','variant':tag,
             'upstream_commit':lock['upstream_commit'],'recipe_sha256':tag,
             'patch_sha256':lock['patch_sha256'],'helper_sha256':lock['helper_sha256'],
             'original_source_pins':lock['source_pins'],'effective_source_pins':expected,
             'license_sha256':lock['license_sha256'],
             'scope':lock['scope']}
    root=build/'phoenix-audio-driver'/tag/'M5Unified'
    if not root.exists():
        build.mkdir(parents=True,exist_ok=True);root.parent.mkdir(parents=True,exist_ok=True)
        with tempfile.TemporaryDirectory(prefix='phoenix-i2s-prepare-',dir=build)as temp:
            stage=Path(temp)/'M5Unified';stage.mkdir()
            for name,data in effective.items():
                p=stage/'src'/name;p.parent.mkdir(parents=True,exist_ok=True);p.write_bytes(data)
            (stage/'LICENSE').write_bytes(license_bytes)
            (stage/'binding.json').write_text(json.dumps(binding,indent=2)+'\n')
            _check_stage(stage,expected,lock['license_sha256'],binding)
            if root.exists():_check_stage(root,expected,lock['license_sha256'],binding)
            else:os.rename(stage,root)
    _check_stage(root,expected,lock['license_sha256'],binding)
    if {n:digest(data)for n,data in source_files(original).items()}!=lock['source_pins']:
        raise ValueError('Original SDK changed during preparation')
    return {'root':root,'source':root/'src/M5Unified.cpp','binding':binding,'binding_file':root/'binding.json'}
