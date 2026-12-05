#pragma once
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include "generated_assets.h"
#include "jackpot_brand207_data.h"
#ifdef ESP32S3
#include <esp_heap_caps.h>
#include <esp32s3/rom/miniz.h>
#else
#include <zlib.h>
#endif

// Phoenix Link wordmark: Aristocrat Gaming official US promotional artwork.
// Source: https://www.aristocratgaming.com/us/games/media_10dbb882628f3caf9f6b4abd5b543f70e9151c391.avif?width=2000&format=avif&optimize=medium
// Original lettering only; no cabinet image or invented type. Exact crop,
// isolation, source hashes and regeneration are in tools/sources/*brand207*.
namespace jackpot_brand207 {
constexpr unsigned width=224,height=32,decodedBytes=21504;
constexpr unsigned colorBytes=width*height*2;
static_assert(jackpot_brand207_data::width==width&&jackpot_brand207_data::height==height&&
 jackpot_brand207_data::decodedBytes==decodedBytes&&colorBytes+width*height==decodedBytes,
 "Native wordmark must have complete RGB565 and alpha planes");
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ != __ORDER_LITTLE_ENDIAN__
#error Native wordmark RGB565 view requires a little-endian target
#endif
inline uint8_t* cache=nullptr;
inline bool checked=false;
inline uint32_t decodedHash=0;
inline pa::Image nativeImage={width,height,nullptr,nullptr};
inline bool ready(){return cache!=nullptr;}
inline const pa::Image& image(){return nativeImage;}
inline uint32_t checksum(const uint8_t* data,size_t count){
 uint32_t h=2166136261u;while(count--)h=(h^*data++)*16777619u;return h;
}
// A single startup/first-open attempt. Rendering never allocates or decodes.
inline bool init(){
 if(checked)return ready();
 checked=true;
#ifdef ESP32S3
 auto* output=static_cast<uint8_t*>(heap_caps_malloc(decodedBytes,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
#else
 auto* output=static_cast<uint8_t*>(std::malloc(decodedBytes));
#endif
 if(!output)return false;
 bool valid=false;
#ifdef ESP32S3
 auto* context=static_cast<tinfl_decompressor*>(heap_caps_malloc(sizeof(tinfl_decompressor),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
 if(!context){heap_caps_free(output);return false;}
 tinfl_init(context);
 size_t inputBytes=sizeof(jackpot_brand207_data::compressed),outputBytes=decodedBytes;
 const auto result=tinfl_decompress(context,jackpot_brand207_data::compressed,&inputBytes,output,output,&outputBytes,TINFL_FLAG_PARSE_ZLIB_HEADER|TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF);
 valid=result==TINFL_STATUS_DONE&&inputBytes==sizeof(jackpot_brand207_data::compressed)&&outputBytes==decodedBytes;
 heap_caps_free(context);
#else
 uLongf outputBytes=decodedBytes;uLong inputBytes=sizeof(jackpot_brand207_data::compressed);
 valid=uncompress2(output,&outputBytes,jackpot_brand207_data::compressed,&inputBytes)==Z_OK&&
       outputBytes==decodedBytes&&inputBytes==sizeof(jackpot_brand207_data::compressed);
#endif
 const uint32_t hash=valid?checksum(output,decodedBytes):0;
 if(!valid||hash!=jackpot_brand207_data::decodedFNV){
#ifdef ESP32S3
  heap_caps_free(output);
#else
  std::free(output);
#endif
  return false;
 }
 cache=output;decodedHash=hash;
 nativeImage.rgb=reinterpret_cast<const uint16_t*>(cache);
 nativeImage.alpha=cache+colorBytes;
 return true;
}
}
