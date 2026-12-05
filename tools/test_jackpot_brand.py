#!/usr/bin/env python3
"""Approved-wordmark pixels, reproducible bank and native cache failure tests.

ASAN/UBSAN fixtures compile the actual cache header. ESP allocation fixtures
check the PSRAM flags/cleanup through a host shim, not the physical ROM decoder.
Temporary source copies and builds are removed after the tests.
"""

import re
import subprocess
import tempfile
import unittest
from pathlib import Path
import zlib

import generate_jackpot_brand as brand


class BrandTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.bank = brand.BANK.read_text()
        cls.raw, cls.packed = brand.decode_bank(cls.bank)

    def test_every_approved_pixel_and_source_regeneration(self):
        self.assertEqual(len(self.raw), 21504)
        self.assertEqual(brand.native_pixels(brand.source_crop()), self.raw)
        self.assertEqual(brand.sha256(self.raw), brand.NATIVE_SHA256)
        self.assertEqual(brand.checksum(self.raw), 1215780221)

    def test_bank_and_regeneration_are_byte_identical(self):
        self.assertEqual(len(self.packed), 14181)
        self.assertEqual(brand.sha256(self.packed), brand.PACKED_SHA256)
        self.assertEqual(brand.header(self.raw, self.packed), self.bank)

    def test_no_blue_matte_in_active_native_pixels(self):
        count = 224 * 32
        for i, alpha in enumerate(self.raw[count * 2:]):
            if alpha:
                color = self.raw[i * 2] | self.raw[i * 2 + 1] << 8
                r, g, b = (color >> 11) * 255 // 31, ((color >> 5) & 63) * 255 // 63, (color & 31) * 255 // 31
                self.assertLessEqual(b, r)
                self.assertLessEqual(b, g * 1.2)

    def test_truncated_trailing_and_wrong_decoded_lengths(self):
        for packed in [self.packed[:-7], self.packed + b"\0", zlib.compress(self.raw[:-1]), zlib.compress(self.raw + b"\0")]:
            with self.subTest(bytes=len(packed)):
                with self.assertRaises((ValueError, zlib.error)):
                    brand.decode_bank(brand.header(self.raw, packed))

    def test_valid_zlib_with_wrong_pixels_is_rejected(self):
        changed = bytes([self.raw[0] ^ 1]) + self.raw[1:]
        with self.assertRaisesRegex(ValueError, "checksum|pixel"):
            brand.decode_bank(brand.header(self.raw, zlib.compress(changed)))

    def test_changed_dimensions_are_rejected(self):
        with self.assertRaisesRegex(ValueError, "dimensions"):
            brand.decode_bank(self.bank.replace("width=224", "width=225"))

    def test_nonliteral_byte_array_is_rejected(self):
        changed = re.sub(r"(compressed\[\]\s*=\s*\{\s*)\d+,", r"\g<1>1+2,", self.bank, count=1)
        with self.assertRaisesRegex(ValueError, "Nonliteral"):
            brand.decode_bank(changed)

    def test_actual_native_cache_and_failure_paths(self):
        implementation = (brand.ROOT / "firmware/src/jackpot_brand207.h").read_text()
        valid = r'''
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
namespace fixture {inline unsigned allocations=0,frees=0;}
namespace std {
inline void* brandAlloc(std::size_t n){++fixture::allocations;return ::malloc(n);}
inline void brandFree(void* p){++fixture::frees;::free(p);}
}
#define malloc brandAlloc
#define free brandFree
#include "jackpot_brand207.h"
#undef malloc
#undef free
int main(int argc,char**argv){
 assert(argc==2);assert(!jackpot_brand207::ready()&&!jackpot_brand207::decodedHash);
 const auto* view=&jackpot_brand207::image();assert(view->w==224&&view->h==32&&!view->rgb&&!view->alpha);
 assert(jackpot_brand207::init());assert(jackpot_brand207::ready());
 assert(view==&jackpot_brand207::image());assert(jackpot_brand207::decodedHash==1215780221u);
 unsigned char expected[21504];auto* input=std::fopen(argv[1],"rb");assert(input);assert(std::fread(expected,1,sizeof(expected),input)==sizeof(expected));std::fclose(input);
 assert(std::memcmp(expected,jackpot_brand207::cache,sizeof(expected))==0);
 assert(view->alpha==jackpot_brand207::cache+14336);
 assert(view->alpha+224*32==jackpot_brand207::cache+21504);
 for(unsigned i=0;i<224*32;++i){assert(view->rgb[i]==uint16_t(expected[i*2]|unsigned(expected[i*2+1])<<8));assert(view->alpha[i]==expected[14336+i]);}
 for(unsigned i=0;i<1000;++i){assert(jackpot_brand207::init());assert(jackpot_brand207::image().rgb==view->rgb);}
 assert(fixture::allocations==1&&fixture::frees==0);
 std::free(jackpot_brand207::cache);
}
'''
        failed = r'''
#include <cassert>
#include <cstdlib>
namespace fixture {inline unsigned allocations=0,frees=0;}
namespace std {
inline void* brandAlloc(std::size_t n){++fixture::allocations;
#ifdef FAIL_ALLOCATION
 return nullptr;
#else
 return ::malloc(n);
#endif
}
inline void brandFree(void* p){++fixture::frees;::free(p);}
}
#define malloc brandAlloc
#define free brandFree
#include "jackpot_brand207.h"
#undef malloc
#undef free
int main(){
 assert(!jackpot_brand207::init());assert(jackpot_brand207::checked);
 assert(!jackpot_brand207::ready()&&!jackpot_brand207::decodedHash);
 const auto& im=jackpot_brand207::image();assert(im.w==224&&im.h==32&&!im.rgb&&!im.alpha);
 assert(!jackpot_brand207::init());assert(fixture::allocations==1);
#ifdef FAIL_ALLOCATION
 assert(fixture::frees==0);
#else
 assert(fixture::frees==1);
#endif
}
'''
        corrupt = bytes([self.raw[0] ^ 1]) + self.raw[1:]
        variants = [
            ("valid-all-pixels-idempotent", self.bank, valid, []),
            ("output-allocation-failure", self.bank, failed, ["-DFAIL_ALLOCATION"]),
            ("truncated", brand.header(self.raw, self.packed[:-7]), failed, []),
            ("trailing", brand.header(self.raw, self.packed + b"\0"), failed, []),
            ("checksum", brand.header(self.raw, zlib.compress(corrupt)), failed, []),
            ("short-output", brand.header(self.raw, zlib.compress(self.raw[:-1])), failed, []),
            ("oversized-output", brand.header(self.raw, zlib.compress(self.raw + b"\0")), failed, []),
        ]
        with tempfile.TemporaryDirectory(prefix="phoenix-brand207-") as temporary:
            directory = Path(temporary)
            (directory / "jackpot_brand207.h").write_text(implementation)
            (directory / "expected.bin").write_bytes(self.raw)
            for name, bank, program, flags in variants:
                with self.subTest(native=name):
                    (directory / "jackpot_brand207_data.h").write_text(bank)
                    self.compile_and_run(directory, program, flags)
            (directory / "jackpot_brand207_data.h").write_text(self.bank.replace("width=224", "width=225"))
            (directory / "test.cpp").write_text(valid)
            invalid = subprocess.run(
                ["c++", "-std=c++17", "-I", str(brand.ROOT / "firmware/src"), "-c", "test.cpp"],
                cwd=directory, capture_output=True, text=True,
            )
            self.assertNotEqual(invalid.returncode, 0)
            self.assertIn("Native wordmark must have complete RGB565 and alpha planes", invalid.stderr)
            self.esp_allocation_paths(directory)

    @staticmethod
    def compile_and_run(directory, program, flags):
        (directory / "test.cpp").write_text(program)
        subprocess.run(
            ["c++", "-std=c++17", "-O1", "-fsanitize=address,undefined", "-fno-omit-frame-pointer",
             "-I", str(brand.ROOT / "firmware/src"), *flags, "test.cpp", "-lz", "-o", "test"],
            cwd=directory, check=True, capture_output=True, text=True,
        )
        subprocess.run([str(directory / "test"), str(directory / "expected.bin")], check=True)

    def esp_allocation_paths(self, directory):
        # Exercise actual ESP branch ownership/flags; shim only the ROM codec.
        (directory / "esp32s3/rom").mkdir(parents=True)
        (directory / "esp_heap_caps.h").write_text(r'''
#pragma once
#include <cassert>
#include <cstdlib>
constexpr unsigned MALLOC_CAP_SPIRAM=1,MALLOC_CAP_8BIT=2;
namespace espfixture {inline unsigned calls=0,frees=0,failAt=0;}
inline void* heap_caps_malloc(size_t n,unsigned flags){assert(flags==3);++espfixture::calls;if(espfixture::calls==espfixture::failAt)return nullptr;return std::malloc(n);}
inline void heap_caps_free(void* p){++espfixture::frees;std::free(p);}
''')
        (directory / "esp32s3/rom/miniz.h").write_text(r'''
#pragma once
#include <zlib.h>
struct tinfl_decompressor {unsigned ready;};
constexpr unsigned TINFL_FLAG_PARSE_ZLIB_HEADER=1,TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF=2;
constexpr int TINFL_STATUS_DONE=0;
inline void tinfl_init(tinfl_decompressor* p){p->ready=1;}
inline int tinfl_decompress(tinfl_decompressor* p,const unsigned char* src,size_t* in,unsigned char* begin,unsigned char* dst,size_t* out,unsigned flags){assert(p->ready&&begin==dst&&flags==3);uLong input=*in;uLongf output=*out;int result=uncompress2(dst,&output,src,&input);*in=input;*out=output;return result==Z_OK?0:-1;}
''')
        program = r'''
#include <cassert>
#include <cstring>
#include "jackpot_brand207.h"
int main(){
#ifdef FAIL_CONTEXT
 espfixture::failAt=2;
 assert(!jackpot_brand207::init());assert(espfixture::calls==2&&espfixture::frees==1);
 assert(!jackpot_brand207::ready()&&!jackpot_brand207::image().rgb&&!jackpot_brand207::decodedHash);
 assert(!jackpot_brand207::init());assert(espfixture::calls==2);
#else
 assert(jackpot_brand207::init());assert(espfixture::calls==2&&espfixture::frees==1);
 assert(jackpot_brand207::decodedHash==1215780221u&&jackpot_brand207::ready());
 assert(jackpot_brand207::init());assert(espfixture::calls==2);
 heap_caps_free(jackpot_brand207::cache);
#endif
}
'''
        (directory / "jackpot_brand207_data.h").write_text(self.bank)
        for flags in [[], ["-DFAIL_CONTEXT"]]:
            with self.subTest(esp_allocation_flags=flags):
                self.compile_and_run(directory, program, ["-DESP32S3", "-I", str(directory), *flags])


if __name__ == "__main__":
    unittest.main(verbosity=2)
