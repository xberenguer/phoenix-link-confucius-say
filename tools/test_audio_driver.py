"""Offline behavioral checks of the source-pinned SDK preparation boundary."""
from pathlib import Path
import argparse,hashlib,importlib.util,json,shutil,tempfile,unittest
ROOT=Path(__file__).resolve().parents[1]
RECIPE=ROOT/'firmware/scripts/phoenix_i2s'
SDK=ROOT/'firmware/.pio/libdeps/m5stack-sticks3/M5Unified'
spec=importlib.util.spec_from_file_location('prepare',ROOT/'firmware/scripts/phoenix_i2s_prepare.py')
m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m)
sha=lambda p:hashlib.sha256(p.read_bytes()).hexdigest()

class PreparationChecks(unittest.TestCase):
 def setUp(self):
  self.temp=tempfile.TemporaryDirectory(prefix='phoenix-sdk-boundary-')
  self.root=Path(self.temp.name);self.sdk=self.root/'SDK';self.recipe=self.root/'recipe'
  shutil.copytree(SDK/'src',self.sdk/'src');shutil.copy2(SDK/'LICENSE',self.sdk/'LICENSE')
  shutil.copytree(RECIPE,self.recipe)
  self.before={n:hashlib.sha256(b).hexdigest()for n,b in m.source_files(self.sdk/'src').items()}
  self.build=self.root/'build'
 def tearDown(self):
  self.assertEqual(self.before,{n:hashlib.sha256(b).hexdigest()for n,b in m.source_files(self.sdk/'src').items()})
  self.temp.cleanup()
 def prep(self):return m.prepare(self.sdk/'src',self.build,self.recipe)
 def test_complete_exact_delta(self):
  r=self.prep();lock=json.loads((self.recipe/'source-lock.json').read_text())
  self.assertEqual(sha(r['root']/'src/utility/Speaker_Class.inl'),lock['patched_file_sha256'])
  self.assertEqual(sha(r['root']/'src/utility/phoenix_cancellable_i2s.h'),lock['helper_sha256'])
  self.assertEqual(len(r['binding']['original_source_pins']),83)
  self.assertEqual(len(r['binding']['effective_source_pins']),84)
  changed=[n for n,h in r['binding']['original_source_pins'].items()if r['binding']['effective_source_pins'][n]!=h]
  self.assertEqual(changed,['utility/Speaker_Class.inl'])
 def test_reuse_does_not_rewrite_sources(self):
  r=self.prep();stats={p.relative_to(r['root']).as_posix():(p.stat().st_ino,p.stat().st_mtime_ns)for p in r['root'].rglob('*')if p.is_file()}
  s=self.prep();self.assertEqual(r['root'],s['root'])
  self.assertEqual(stats,{p.relative_to(s['root']).as_posix():(p.stat().st_ino,p.stat().st_mtime_ns)for p in s['root'].rglob('*')if p.is_file()})
 def test_unknown_original_input_fails_before_staging(self):
  p=self.sdk/'src/utility/Speaker_Class.inl';original=p.read_bytes();p.write_bytes(original+b'\n')
  with self.assertRaisesRegex(ValueError,'Original pinned SDK'):self.prep()
  self.assertFalse(self.build.exists());p.write_bytes(original)
 def test_unknown_original_file_fails_before_staging(self):
  p=self.sdk/'src/unknown.hpp';p.write_text('unexpected')
  with self.assertRaisesRegex(ValueError,'Original pinned SDK'):self.prep()
  self.assertFalse(self.build.exists());p.unlink()
 def test_changed_helper_fails_before_staging(self):
  p=self.recipe/'phoenix_cancellable_i2s.h';p.write_bytes(p.read_bytes()+b'\n')
  with self.assertRaisesRegex(ValueError,'delta/helper'):self.prep()
  self.assertFalse(self.build.exists())
 def test_changed_patch_fails_before_staging(self):
  p=self.recipe/'speaker.patch';p.write_bytes(p.read_bytes()+b'\n')
  with self.assertRaisesRegex(ValueError,'delta/helper'):self.prep()
  self.assertFalse(self.build.exists())
 def test_modified_staged_source_is_not_silently_repaired(self):
  r=self.prep();p=r['root']/'src/utility/Speaker_Class.inl';data=p.read_bytes()+b'\n';p.write_bytes(data)
  with self.assertRaisesRegex(ValueError,'Staged SDK source changed'):self.prep()
  self.assertEqual(p.read_bytes(),data)
 def test_unknown_staged_header_rejected(self):
  r=self.prep();p=r['root']/'src/unexpected.hpp';p.write_text('extra')
  with self.assertRaisesRegex(ValueError,'Unexpected staged source'):self.prep()
 def test_compiler_object_is_not_a_new_source_dependency(self):
  r=self.prep();(r['root']/'src/M5Unified.cpp.o').write_bytes(b'owned generated object')
  self.assertEqual(self.prep()['binding'],r['binding'])
 def test_staging_cannot_replace_input(self):
  for dest in [self.sdk/'src',self.sdk/'src/build',self.sdk]:
   with self.assertRaisesRegex(ValueError,'separate trees'):m.prepare(self.sdk/'src',dest,self.recipe)
 def test_malformed_hunk_fails_exactly(self):
  original=(self.sdk/'src/utility/Speaker_Class.inl').read_bytes();patch=(self.recipe/'speaker.patch').read_bytes()
  for bad in [patch.replace(b'@@ -39,6',b'@@ -39,7',1),patch.replace(b'#include <math.h>',b'#include <not-original.h>',1),b'garbage']:
   with self.assertRaises(ValueError):m.apply_delta(original,bad)
 def test_original_license_is_part_of_admission(self):
  p=self.sdk/'LICENSE';original=p.read_bytes();p.write_bytes(original+b'\n')
  with self.assertRaisesRegex(ValueError,'Original SDK license'):self.prep()
  self.assertFalse(self.build.exists());p.write_bytes(original)

spec2=importlib.util.spec_from_file_location('build_transport',ROOT/'tools/build_audio_transport.py')
builder=importlib.util.module_from_spec(spec2);spec2.loader.exec_module(builder)

class BuildStagingChecks(unittest.TestCase):
 def setUp(self):
  self.temp=tempfile.TemporaryDirectory(prefix='phoenix-build-staging-')
  self.root=Path(self.temp.name);self.project=self.root/'firmware';self.project.mkdir()
  (self.project/'src').mkdir();(self.project/'src/main.cpp').write_text('original app')
  (self.project/'platformio.ini').write_text('[env:m5stack-sticks3]\nplatform = espressif32@6.12.0\nextra_scripts =\n  pre:scripts/source_paths.py\n  post:scripts/merge_firmware.py\nbuild_flags = -DVALUE=1\nlib_deps = pinned#commit\n')
  self.raw=builder.inputs(self.project);self.output=self.root/'output'
 def tearDown(self):self.temp.cleanup()
 def test_normal_config_unchanged_and_control_option_explicit(self):
  target,receipt=builder.stage(self.project,self.output,'original')
  self.assertEqual(builder.inputs(self.project),self.raw)
  text=(target/'platformio.ini').read_text()
  self.assertIn('custom_phoenix_audio_transport = original',text)
  self.assertIn('pinned#commit',text)
  self.assertEqual(receipt['input_pins'],builder.pins(self.raw))
  self.assertEqual(receipt['staged_pins'],builder.pins(builder.inputs(target)))
 def test_optin_changes_no_app_bytes_and_preserves_hooks(self):
  target,receipt=builder.stage(self.project,self.output,'cancellable-v1')
  self.assertEqual((target/'src/main.cpp').read_bytes(),self.raw['src/main.cpp'])
  text=(target/'platformio.ini').read_text()
  self.assertIn('pre:scripts/source_paths.py',text)
  self.assertIn('post:scripts/merge_firmware.py',text)
  self.assertIn('custom_phoenix_audio_transport = cancellable-v1',text)
  self.assertEqual(len(receipt['driver_support_pins']),5)
 def test_unqualified_master_zero_composition_refused_before_staging(self):
  p=self.project/'platformio.ini';p.write_text(p.read_text().replace('  pre:scripts/source_paths.py\n','  pre:scripts/source_paths.py\n  pre:scripts/phoenix_master_zero_driver.py\n'))
  with self.assertRaisesRegex(ValueError,'composition is unqualified'):builder.stage(self.project,self.output,'cancellable-v1')
  self.assertFalse(self.output.exists())
 def test_existing_output_is_never_replaced(self):
  self.output.mkdir();f=self.output/'meaningful.bin';f.write_bytes(b'keep')
  with self.assertRaisesRegex(ValueError,'already exists'):builder.stage(self.project,self.output,'original')
  self.assertEqual(f.read_bytes(),b'keep')
 def test_output_cannot_overlap_original(self):
  for output in [self.project,self.project/'build',self.root]:
   with self.assertRaisesRegex(ValueError,'separate trees'):builder.stage(self.project,output,'original')
  self.assertEqual(builder.inputs(self.project),self.raw)
 def test_unknown_platform_rejected_without_output(self):
  f=self.project/'platformio.ini';f.write_text(f.read_text().replace('6.12.0','99.0.0'))
  with self.assertRaisesRegex(ValueError,'pinned'):builder.stage(self.project,self.output,'original')
  self.assertFalse(self.output.exists())
 def test_symlinked_input_rejected_without_output(self):
  (self.project/'src/outside.h').symlink_to(self.project/'src/main.cpp')
  with self.assertRaisesRegex(ValueError,'symlinks'):builder.stage(self.project,self.output,'original')
  self.assertFalse(self.output.exists())

if __name__=='__main__':
 parser=argparse.ArgumentParser(description=__doc__)
 parser.add_argument('--sdk',type=Path,default=SDK,help='original M5Unified directory with src and LICENSE')
 parser.add_argument('--json',type=Path,help='optional verification receipt')
 args=parser.parse_args();SDK=args.sdk.resolve()
 suite=unittest.TestSuite(unittest.defaultTestLoader.loadTestsFromTestCase(c)for c in [PreparationChecks,BuildStagingChecks])
 result=unittest.TextTestRunner(verbosity=2).run(suite)
 report={'status':'PASS_OFFLINE_DRIVER_BUILD_BOUNDARY'if result.wasSuccessful()else'FAIL_OFFLINE_DRIVER_BUILD_BOUNDARY','cases':result.testsRun,
         'failures':len(result.failures),'errors':len(result.errors),'source_sha256':sha(Path(__file__)),
         'helper_sha256':sha(ROOT/'firmware/scripts/phoenix_i2s_prepare.py'),
         'SDK_original_after_sha256':sha(SDK/'src/utility/Speaker_Class.inl'),
         'device_access':False,'temporary_fixture_directories_removed':True}
 if args.json:args.json.write_text(json.dumps(report,indent=2)+'\n')
 raise SystemExit(0 if result.wasSuccessful()else 1)
