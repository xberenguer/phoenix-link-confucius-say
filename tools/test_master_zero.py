"""Boundary and middleware checks before compiling the private master-zero SDK."""
from pathlib import Path
import argparse,hashlib,importlib.util,json,shutil,tempfile,unittest
P=Path(__file__).resolve().parents[1];W=P;D=P/'firmware/scripts';SDK=P/'firmware/.pio/libdeps/m5stack-sticks3/M5Unified'
sha=lambda p:hashlib.sha256(p.read_bytes()).hexdigest()
def module(name,path):
 spec=importlib.util.spec_from_file_location(name,path);m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m);return m
m=module('zero_prepare',D/'phoenix_master_zero_prepare.py');hook=module('zero_driver',D/'phoenix_master_zero_driver.py')
class Recipe(unittest.TestCase):
 def setUp(self):
  self.tmp=tempfile.TemporaryDirectory(prefix='phoenix-zero-boundary-');self.root=Path(self.tmp.name);self.sdk=self.root/'SDK';self.recipe=self.root/'recipe';self.build=self.root/'build'
  shutil.copytree(SDK/'src',self.sdk/'src');shutil.copy2(SDK/'LICENSE',self.sdk/'LICENSE');shutil.copytree(D/'phoenix_master_zero',self.recipe)
  self.original={n:m.digest(b)for n,b in m.source_files(self.sdk/'src').items()}
 def tearDown(self):self.tmp.cleanup()
 def prep(self):return m.prepare(self.sdk/'src',self.build,self.recipe)
 def test_exact_single_file_delta_and_original_unchanged(self):
  result=self.prep();b=result['binding'];self.assertEqual(len(b['original_source_pins']),83);self.assertEqual(len(b['effective_source_pins']),83)
  self.assertEqual([n for n in b['original_source_pins']if b['original_source_pins'][n]!=b['effective_source_pins'][n]],['utility/Speaker_Class.inl'])
  self.assertEqual(self.original,{n:m.digest(v)for n,v in m.source_files(self.sdk/'src').items()});self.assertEqual(sha(result['root']/'LICENSE'),sha(self.sdk/'LICENSE'))
 def test_idempotent_reuse_does_not_write(self):
  r=self.prep();p=r['root']/'src/utility/Speaker_Class.inl';before=(p.stat().st_ino,p.stat().st_mtime_ns,sha(p));self.prep();self.assertEqual(before,(p.stat().st_ino,p.stat().st_mtime_ns,sha(p)))
 def test_original_mutation_rejected(self):
  p=self.sdk/'src/utility/Speaker_Class.inl';p.write_bytes(p.read_bytes()+b'\n')
  with self.assertRaisesRegex(ValueError,'Original pinned SDK'):self.prep()
  self.assertFalse(self.build.exists())
 def test_original_unknown_file_rejected(self):
  (self.sdk/'src/unknown.h').write_text('unknown')
  with self.assertRaisesRegex(ValueError,'Original pinned SDK'):self.prep()
  self.assertFalse(self.build.exists())
 def test_original_symlink_rejected(self):
  (self.sdk/'src/linked.h').symlink_to(self.sdk/'src/M5Unified.h')
  with self.assertRaisesRegex(ValueError,'Symlink'):self.prep()
  self.assertFalse(self.build.exists())
 def test_license_mutation_rejected(self):
  p=self.sdk/'LICENSE';p.write_bytes(p.read_bytes()+b'\n')
  with self.assertRaisesRegex(ValueError,'Original SDK license'):self.prep()
  self.assertFalse(self.build.exists())
 def test_patch_mutation_rejected(self):
  p=self.recipe/'speaker.patch';p.write_bytes(p.read_bytes()+b'\n')
  with self.assertRaisesRegex(ValueError,'delta changed'):self.prep()
  self.assertFalse(self.build.exists())
 def test_unsafe_destination_rejected(self):
  p=self.recipe/'source-lock.json';j=json.loads(p.read_text());j['changed_file']='../Speaker_Class.inl';p.write_text(json.dumps(j))
  with self.assertRaisesRegex(ValueError,'Unsafe'):self.prep()
  self.assertFalse(self.build.exists())
 def test_stage_source_mutation_not_repaired(self):
  r=self.prep();p=r['root']/'src/utility/Speaker_Class.inl';bad=p.read_bytes()+b'\n';p.write_bytes(bad)
  with self.assertRaisesRegex(ValueError,'Staged SDK source changed'):self.prep()
  self.assertEqual(p.read_bytes(),bad)
 def test_stage_unknown_header_rejected(self):
  r=self.prep();(r['root']/'src/extra.hpp').write_text('unknown')
  with self.assertRaisesRegex(ValueError,'inventory'):self.prep()
 def test_generated_object_not_a_source_dependency(self):
  r=self.prep();(r['root']/'src/M5Unified.cpp.o').write_bytes(b'compiler output');self.assertEqual(self.prep()['binding'],r['binding'])
 def test_stage_binding_mutation_rejected(self):
  r=self.prep();(r['root']/'binding.json').write_text('{}')
  with self.assertRaisesRegex(ValueError,'binding changed'):self.prep()
 def test_overlap_cannot_replace_original(self):
  for path in [self.sdk/'src',self.sdk/'src/build',self.sdk]:
   with self.assertRaisesRegex(ValueError,'separate trees'):m.prepare(self.sdk/'src',path,self.recipe)

class Env:
 def __init__(self,project,build,transport='original',platform='espressif32@6.12.0',mcu='esp32s3'):self.project=project;self.build=build;self.transport=transport;self.platform=platform;self.mcu=mcu;self.calls=[]
 def GetProjectOption(self,n,default=None):return {'custom_phoenix_audio_transport':self.transport,'platform':self.platform}.get(n,default)
 def BoardConfig(self):return {'build.mcu':self.mcu}
 def subst(self,s):return str({'$PROJECT_DIR':self.project,'$BUILD_DIR':self.build}[s])
 def AddBuildMiddleware(self,fn,pattern):self.middleware=fn;self.calls.append(('middleware',pattern))
 def AddPostAction(self,target,fn):self.post=fn;self.calls.append(('post',target))
 def File(self,p):return str(p)
class Node:
 def __init__(self,path):self.path=path
 def srcnode(self):return self
 def get_abspath(self):return str(self.path)
class Middleware(unittest.TestCase):
 def setUp(self):
  self.tmp=tempfile.TemporaryDirectory(prefix='phoenix-zero-hook-');self.root=Path(self.tmp.name);self.project=self.root/'project';shutil.copytree(D,self.project/'scripts');self.build=self.root/'build'
 def tearDown(self):self.tmp.cleanup()
 def test_exact_node_and_post_link_binding(self):
  e=Env(self.project,self.build);hook.register(e);self.assertEqual(e.calls,[('middleware','*/M5Unified/src/M5Unified.cpp'),('post','$BUILD_DIR/${PROGNAME}.elf')])
  with self.assertRaisesRegex(ValueError,'exactly one'):e.post(None,None,e)
  selected=Path(e.middleware(e,Node(SDK/'src/M5Unified.cpp')));self.assertNotEqual(selected,SDK/'src/M5Unified.cpp');self.assertEqual(selected.name,'M5Unified.cpp');e.post(None,None,e)
  j=json.loads((self.build/'phoenix-master-zero-selection.json').read_text());self.assertEqual(j['selected_source'],str(selected));self.assertEqual(j['variant'],'master-zero-v1')
 def test_cancellable_experiment_refused(self):
  e=Env(self.project,self.build,transport='cancellable-v1')
  with self.assertRaisesRegex(ValueError,'combine'):hook.register(e)
  self.assertFalse(e.calls)
 def test_unreviewed_platform_or_board_refused(self):
  for kw in [{'platform':'espressif32@latest'},{'mcu':'esp32'}]:
   e=Env(self.project,self.build,**kw)
   with self.assertRaisesRegex(ValueError,'pinned ESP32-S3'):hook.register(e)
 def test_unexpected_compilation_unit_refused(self):
  e=Env(self.project,self.build);hook.register(e)
  with self.assertRaisesRegex(ValueError,'Unexpected SDK'):e.middleware(e,Node(SDK/'src/unrelated.cpp'))

if __name__=='__main__':
 parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('--sdk',type=Path,default=SDK);parser.add_argument('--json',type=Path);args=parser.parse_args();SDK=args.sdk.resolve()
 suite=unittest.defaultTestLoader.loadTestsFromModule(__import__(__name__));result=unittest.TextTestRunner(verbosity=2).run(suite);assert result.wasSuccessful()
 inputs=[Path(__file__),*[p for p in D.rglob('*')if p.is_file()and '__pycache__'not in p.parts]]
 report={'status':'PASS_MASTER_ZERO_PREPARATION_AND_MIDDLEWARE_BOUNDARIES','cases':result.testsRun,'inputs':{str(p.relative_to(W)):sha(p)for p in inputs},'real_target_compilation_proven':False,'canonical_source_changed':False,'device_access':False}
 if args.json:args.json.write_text(json.dumps(report,indent=2)+'\n')
 print(json.dumps({'status':report['status'],'cases':report['cases']}),flush=True)
