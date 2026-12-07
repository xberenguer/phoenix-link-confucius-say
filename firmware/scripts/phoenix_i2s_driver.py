"""Opt-in PlatformIO source replacement; the normal191 SDK remains untouched.

Uses the supported PRE build middleware to replace only M5Unified.cpp. The
original library stays in dependency discovery, preserving SPI/Wire/I2C graph.
https://docs.platformio.org/en/latest/scripting/middlewares.html
"""
from pathlib import Path
import hashlib,importlib.util,json,re

def register(environment):
    choice=environment.GetProjectOption('custom_phoenix_audio_transport','original')
    if choice=='original':return
    if choice!='cancellable-v1':raise ValueError('Unknown Phoenix audio transport variant')
    if environment.GetProjectOption('platform')!='espressif32@6.12.0':
        raise ValueError('Cancellable transport requires the pinned espressif32 platform')
    if environment.BoardConfig().get('build.mcu')!='esp32s3':
        raise ValueError('Cancellable transport is scoped to ESP32-S3')
    framework=Path(environment.PioPlatform().get_package_dir('framework-arduinoespressif32'))
    version=framework/'tools/sdk/esp32s3/include/esp_common/include/esp_idf_version.h'
    text=version.read_text()
    found=tuple(int(re.search(r'#define\s+ESP_IDF_VERSION_'+n+r'\s+(\d+)',text)[1])for n in ['MAJOR','MINOR','PATCH'])
    if found!=(4,4,7):raise ValueError('Cancellable transport requires the reviewed IDF4.4.7 driver')
    project=Path(environment.subst('$PROJECT_DIR')).resolve()
    build=Path(environment.subst('$BUILD_DIR')).resolve()
    script=project/'scripts/phoenix_i2s_prepare.py'
    spec=importlib.util.spec_from_file_location('phoenix_i2s_prepare',script)
    module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module)
    selected={}
    def replace(env,node):
        source=Path(node.srcnode().get_abspath()).resolve()
        if source.name!='M5Unified.cpp'or source.parent.name!='src':raise ValueError('Unexpected SDK build node')
        result=module.prepare(source.parent,build,project/'scripts/phoenix_i2s')
        selected[str(source)]=result
        report={'status':'CANCELLABLE_SDK_NODE_SELECTED_NOT_DEVICE_QUALIFIED','transport':choice,
                'original_source':str(source),'selected_source':str(result['source']),
                'variant':result['binding']['variant'],'SDK_binding_file':str(result['binding_file']),
                'IDF_version':list(found),'IDF_version_header_sha256':hashlib.sha256(version.read_bytes()).hexdigest(),
                'hook_sha256':hashlib.sha256((project/'scripts/phoenix_i2s_driver.py').read_bytes()).hexdigest(),
                'prepare_sha256':hashlib.sha256(script.read_bytes()).hexdigest()}
        (build/'phoenix-audio-driver-selection.json').write_text(json.dumps(report,indent=2)+'\n')
        return env.File(str(result['source']))
    def verify_link(source,target,env):
        if len(selected)!=1:raise ValueError('Expected exactly one selected SDK translation unit')
        original,result=next(iter(selected.items()))
        module.prepare(Path(original).parent,build,project/'scripts/phoenix_i2s')
    environment.AddBuildMiddleware(replace,'*/M5Unified/src/M5Unified.cpp')
    environment.AddPostAction('$BUILD_DIR/${PROGNAME}.elf',verify_link)

if 'Import'in globals():
    Import('env')
    register(env)
