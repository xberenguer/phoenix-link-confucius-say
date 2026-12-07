"""Use the pinned master-zero mixer via one PRE build middleware replacement.

Keep the original M5Unified library in dependency discovery. This is separate
from, and refuses composition with, the cancellable-I2S transport experiment.
"""
from pathlib import Path
import hashlib,importlib.util,json

def register(environment):
    if environment.GetProjectOption('custom_phoenix_audio_transport','original')!='original':
        raise ValueError('Do not combine master-zero and experimental audio transport')
    if environment.GetProjectOption('platform')!='espressif32@6.12.0'or environment.BoardConfig().get('build.mcu')!='esp32s3':
        raise ValueError('Master-zero mixer is scoped to the pinned ESP32-S3 platform')
    project=Path(environment.subst('$PROJECT_DIR')).resolve();build=Path(environment.subst('$BUILD_DIR')).resolve()
    script=project/'scripts/phoenix_master_zero_prepare.py';spec=importlib.util.spec_from_file_location('master_zero_prepare',script)
    module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module);selected={}
    def replace(env,node):
        source=Path(node.srcnode().get_abspath()).resolve()
        if source.name!='M5Unified.cpp'or source.parent.name!='src':raise ValueError('Unexpected SDK translation unit')
        result=module.prepare(source.parent,build,project/'scripts/phoenix_master_zero');selected[str(source)]=result
        report={'status':'MASTER_ZERO_SDK_NODE_SELECTED_NOT_DEVICE_QUALIFIED','variant':'master-zero-v1','original_source':str(source),'selected_source':str(result['source']),'SDK_binding_file':str(result['binding_file']),'recipe_sha256':result['binding']['recipe_sha256'],'hook_sha256':hashlib.sha256((project/'scripts/phoenix_master_zero_driver.py').read_bytes()).hexdigest(),'prepare_sha256':hashlib.sha256(script.read_bytes()).hexdigest()}
        (build/'phoenix-master-zero-selection.json').write_text(json.dumps(report,indent=2)+'\n');return env.File(str(result['source']))
    def verify_link(source,target,env):
        if len(selected)!=1:raise ValueError('Expected exactly one selected SDK translation unit')
        original,result=next(iter(selected.items()));module.prepare(Path(original).parent,build,project/'scripts/phoenix_master_zero')
    environment.AddBuildMiddleware(replace,'*/M5Unified/src/M5Unified.cpp')
    environment.AddPostAction('$BUILD_DIR/${PROGNAME}.elf',verify_link)

if 'Import'in globals():
    Import('env')
    register(env)
