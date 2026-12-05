#!/usr/bin/env python3
"""Canonical lossless append/reject tests; no simulation or timing changes."""
import unittest
import zlib
import subprocess
import tempfile
from pathlib import Path
from unittest import mock

import append_grand_material as grand
import extend_major_material as major


class GrandMaterialTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.bank = major.BANK.read_text()
        cls.raw, cls.packed = grand.decode_bank(cls.bank)
        cls.hollow, cls.filled = grand.inputs()

    def test_exact_base_and_both_native_inputs(self):
        self.assertEqual(major.digest(self.raw[:grand.BASE_BYTES]), grand.BASE_SHA)
        self.assertEqual(major.digest(self.raw), grand.RAW_SHA)
        self.assertEqual(self.raw[grand.BASE_BYTES:], grand.canonical_tail(self.hollow, self.filled))
        self.assertEqual(grand.HOLLOW_OFFSET % 2, 0)
        self.assertEqual(grand.FILLED_OFFSET % 2, 0)
        self.assertEqual(len(self.packed), 467571)
        self.assertEqual(major.digest(self.packed), grand.PACKED_SHA)

    def test_already_complete_is_byte_identical(self):
        self.assertEqual(grand.extend(self.bank, self.hollow, self.filled), self.bank)

    def test_regenerate_from_canonical184_is_byte_identical(self):
        base = self.raw[:grand.BASE_BYTES]
        legacy = major.header(base, zlib.compress(base, 9))
        self.assertEqual(grand.extend(legacy, self.hollow, self.filled), self.bank)

    def test_reject_unknown_tail_or_changed_prefix(self):
        for raw in (self.raw + b"\0", self.raw[:-1], bytes([self.raw[0] ^ 1]) + self.raw[1:],
                    self.raw[:-1] + bytes([self.raw[-1] ^ 1])):
            with self.subTest(length=len(raw)):
                with self.assertRaises(ValueError):
                    grand.extend(grand.header(raw, zlib.compress(raw, 9)), self.hollow, self.filled)

    def test_reject_bad_stream(self):
        for packed in (self.packed[:-1], self.packed + b"\0", zlib.compress(self.raw + b"\0", 9)):
            with self.assertRaises((ValueError, zlib.error)):
                grand.decode_bank(grand.header(self.raw, packed))

    def test_input_and_alpha_are_pinned(self):
        for hollow, filled in ((self.hollow[:-1], self.filled),
                               (self.hollow, self.filled[:-1]),
                               (self.hollow, self.filled[:-1] + bytes([self.filled[-1] ^ 1]))):
            with self.assertRaises(ValueError):
                grand.canonical_tail(hollow, filled)
        # Exercise the explicit shared-alpha check independently of hash pins.
        changed = bytearray(self.filled)
        changed[2] ^= 1
        changed = bytes(changed)
        with mock.patch.object(grand, "INPUT_SHA", (major.digest(self.hollow), major.digest(changed))):
            with self.assertRaisesRegex(ValueError, "identical alpha"):
                grand.canonical_tail(self.hollow, changed)

    def test_layout_metadata_is_pinned(self):
        for name in ("grandHollowOffset", "grandFilledOffset", "grandAlphaOffset"):
            old = major.scalar(self.bank, name)
            with self.assertRaisesRegex(ValueError, "plane layout"):
                grand.decode_bank(self.bank.replace(f"{name}={old}", f"{name}={old + 1}"))

    def test_native_all_reveal_times_have_one_shared_coverage(self):
        program = r'''
#include <cassert>
#include <cstdint>
#include "authored_grand185.h"
int main(){
 unsigned calls=0;authored_grand185::title(11000,[&](int,int,uint16_t,unsigned){++calls;});assert(!calls);
 assert(major_material153::init());const auto* h=major_material153::grandHollow();
 const auto* f=major_material153::grandFilled();const auto* a=major_material153::grandAlpha();
 assert(!(reinterpret_cast<uintptr_t>(h)&1)&&!(reinterpret_cast<uintptr_t>(f)&1));
 const auto hash=major_material153::checksum(major_material153::bytes(),major_material153_data::decodedBytes);
 unsigned nonzero=0;for(unsigned i=0;i<192*50;++i)nonzero+=a[i]!=0;
 for(uint32_t t=9999;t<=11401;++t){
  unsigned seen=0,last=0,mix=t<=10000?0:t>=11400?255:(t-10000)*255/1400;
  authored_grand185::title(t,[&](int x,int y,uint16_t c,unsigned alpha){
   assert(x>=24&&x<216&&y>=16&&y<66);const unsigned at=(y-16)*192+x-24;
   assert((!seen||at>last)&&alpha==a[at]&&alpha);last=at;++seen;
   const uint16_t hc=uint16_t(h[at*2]|unsigned(h[at*2+1])<<8),fc=uint16_t(f[at*2]|unsigned(f[at*2+1])<<8);
   const unsigned r=(((fc>>11)&31)*mix+((hc>>11)&31)*(255-mix)+127)/255;
   const unsigned g=(((fc>>5)&63)*mix+((hc>>5)&63)*(255-mix)+127)/255;
   const unsigned b=((fc&31)*mix+(hc&31)*(255-mix)+127)/255;
   assert(c==uint16_t(r<<11|g<<5|b));
  });assert(seen==nonzero);
 }
 assert(hash==major_material153::checksum(major_material153::bytes(),major_material153_data::decodedBytes));
 std::free(major_material153::cache);
}
'''
        with tempfile.TemporaryDirectory(prefix="phoenix-grand-title-") as directory:
            path = Path(directory)
            source = path / "title.cpp"
            source.write_text(program)
            command = ["c++", "-std=c++17", "-O1", "-fsanitize=address,undefined",
                       "-fno-omit-frame-pointer", "-I", str(major.ROOT / "firmware/src"),
                       str(source), "-lz", "-o", str(path / "title")]
            subprocess.run(command, check=True, capture_output=True, text=True)
            subprocess.run([str(path / "title")], check=True)


if __name__ == "__main__":
    unittest.main(verbosity=2)
