#!/usr/bin/env python3
"""Exact source-pixel/prefix checks and native startup-cache failure tests.

Temporary headers exercise the real cache implementation; no production source,
runtime preference, renderer or outcome is modified. Temporary builds are removed.
"""

import re
import subprocess
import tempfile
import unittest
from pathlib import Path
import zlib

import extend_major_material as material


class MaterialTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.bank = material.BANK.read_text()
        cls.title = material.TITLE.read_text()
        cls.raw, cls.packed = material.decode_bank(cls.bank)

    def test_prefix_and_all_filled_pixels(self):
        self.assertEqual(len(self.raw), 778224)
        self.assertEqual(material.digest(self.raw[:699120]), material.LEGACY_SHA256)
        self.assertEqual(self.raw[699120:730224], material.filled_pixels(self.title))
        self.assertEqual(len(self.raw[699120:730224]), 192 * 54 * 3)
        self.assertEqual(material.scalar(self.bank, "fillOffset"), 699120)
        self.assertEqual(material.scalar(self.bank, "wordOffset"), 327956)

    def test_legacy_transform_does_not_change_old_material(self):
        prefix = self.raw[:material.LEGACY_BYTES]
        legacy = material.header(prefix, zlib.compress(prefix, 9))
        generated = material.extend(legacy, self.title)
        self.assertEqual(material.decode_bank(generated)[0], self.raw[:730224])

    def test_second_generation_is_byte_identical(self):
        self.assertEqual(material.extend(self.bank, self.title), self.bank)

    def test_changed_legacy_even_with_updated_checksum_is_rejected(self):
        changed = bytes([self.raw[0] ^ 1]) + self.raw[1:]
        with self.assertRaisesRegex(ValueError, "Legacy decoded prefix"):
            material.extend(material.header(changed, zlib.compress(changed, 9)), self.title)

    def test_changed_tail_even_with_updated_checksum_is_rejected(self):
        changed = self.raw[:730223] + bytes([self.raw[730223] ^ 1]) + self.raw[730224:]
        with self.assertRaisesRegex(ValueError, "appended fill"):
            material.extend(material.header(changed, zlib.compress(changed, 9)), self.title)

    def test_source_pixel_change_is_rejected(self):
        changed = re.sub(r"(filledRgb\[\]\s*=\s*\{\s*)0,", r"\g<1>1,", self.title, count=1)
        self.assertNotEqual(changed, self.title)
        with self.assertRaisesRegex(ValueError, "pixels changed"):
            material.extend(self.bank, changed)

    def test_truncated_or_trailing_stream_is_rejected(self):
        for packed in (self.packed[:-4], self.packed + b"\0"):
            with self.subTest(bytes=len(packed)):
                with self.assertRaises((ValueError, zlib.error)):
                    material.decode_bank(material.header(self.raw, packed))

    def test_changed_word_offset_is_rejected(self):
        changed = self.bank.replace("wordOffset=327956", "wordOffset=327957")
        with self.assertRaisesRegex(ValueError, "word offset"):
            material.decode_bank(changed)

    def test_native_valid_and_failed_startup_caches(self):
        implementation = (material.ROOT / "firmware/src/major_material153.h").read_text()
        valid = r'''
#include <cassert>
#include "major_material153.h"
#include "source_major153.h"
int main(){
 assert(!major_material153::bytes()&&!major_material153::filled());
 assert(major_material153::init());
 const auto* base=major_material153::bytes();const auto* fill=major_material153::filled();
 assert(fill==base+699120);
 assert(fill+192*54*3==major_material153::grandHollow());
 assert(major_material153::grandFilled()==base+749424);
 assert(major_material153::grandAlpha()==base+768624);
 assert(major_material153::grandAlpha()+192*50==base+major_material153_data::decodedBytes);
 for(unsigned i=0;i<192*54;++i){
  assert(uint16_t(fill[i*3]|unsigned(fill[i*3+1])<<8)==source_major153::filledRgb[i]);
  assert(fill[i*3+2]==source_major153::filledAlpha[i]);
 }
 assert(major_material153::init()&&major_material153::bytes()==base);
 assert(major_material153::decodedHash==major_material153_data::decodedFNV);
 std::free(major_material153::cache);
}
'''
        failed = r'''
#include <cassert>
#include <cstdlib>
#ifdef FAIL_ALLOCATION
namespace std {inline void* fixtureFailAlloc(std::size_t){return nullptr;}}
#define malloc fixtureFailAlloc
#endif
#include "major_material153.h"
#undef malloc
int main(){
 assert(!major_material153::init());
 assert(major_material153::checked);
 assert(!major_material153::bytes()&&!major_material153::filled());
 assert(!major_material153::grandHollow()&&!major_material153::grandFilled()&&!major_material153::grandAlpha());
 assert(!major_material153::init());
}
'''
        corrupt = bytes([self.raw[0] ^ 1]) + self.raw[1:]
        variants = [
            ("valid", self.bank, valid, []),
            ("allocation-failure", self.bank, failed, ["-DFAIL_ALLOCATION"]),
            ("truncated", material.header(self.raw, self.packed[:-7]), failed, []),
            ("trailing", material.header(self.raw, self.packed + b"\0"), failed, []),
            ("checksum", material.header(self.raw, zlib.compress(corrupt, 9)), failed, []),
            ("short-output", material.header(self.raw, zlib.compress(self.raw[:-1], 9)), failed, []),
            ("long-output", material.header(self.raw, zlib.compress(self.raw + b"\0", 9)), failed, []),
        ]
        with tempfile.TemporaryDirectory(prefix="phoenix-major-material-") as temporary:
            path = Path(temporary)
            (path / "major_material153.h").write_text(implementation)
            (path / "source_major153.h").write_text(self.title)
            for name, bank, program, flags in variants:
                with self.subTest(native=name):
                    (path / "major_material153_data.h").write_text(bank)
                    (path / "test.cpp").write_text(program)
                    subprocess.run(
                        ["c++", "-std=c++17", "-O1", "-fsanitize=address,undefined",
                         "-fno-omit-frame-pointer", *flags, "test.cpp", "-lz", "-o", "test"],
                        cwd=path, check=True, capture_output=True, text=True,
                    )
                    subprocess.run([str(path / "test")], cwd=path, check=True)
            (path / "major_material153_data.h").write_text(
                self.bank.replace("fillOffset=699120", "fillOffset=699121")
            )
            (path / "test.cpp").write_text(valid)
            bad_bounds = subprocess.run(
                ["c++", "-std=c++17", "-c", "test.cpp"],
                cwd=path, capture_output=True, text=True,
            )
            self.assertNotEqual(bad_bounds.returncode, 0)
            self.assertIn("Filled title must end at the checked Grand bank tail", bad_bounds.stderr)


if __name__ == "__main__":
    unittest.main(verbosity=2)
