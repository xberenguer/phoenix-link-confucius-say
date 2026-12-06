// Export the actual static registrations for audio QA. No device is accessed.
// c++ -std=c++17 -O2 -Ifirmware/src tools/export_audio_bank.cpp \
//   firmware/src/audio_cues.cpp firmware/src/twin_music42.cpp -o /tmp/audio-bank
// /tmp/audio-bank OUTPUT_DIRECTORY
#include "audio.h"
#include "audio_cues.h"
#include "twin_music42.h"
#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
namespace {
constexpr const char* names[]={"SpinClick","ReelSpin","ReelStop","Button","Win","PhoenixLand","FeatureStart","FeatureEnd","FeatureAnticipation","CountUp","MeterTrigger","FreeStart","HoldStart","BigWin","FreeEnd","CoinRain","PhoenixFollow","CollectedComplete","PhoenixThird","CashIn","WisdomThreeStart","VolumePreview","Selection"};
static_assert(sizeof(names)/sizeof(*names)==unsigned(AudioCue::Count));
struct Info {size_t frames=0;uint32_t rate=0,fnv=0;};
std::array<Info,unsigned(AudioCue::Count)> info{};
std::filesystem::path output;
void u16(std::ostream& f,uint16_t n){f.put(char(n&255));f.put(char(n>>8));}
void u32(std::ostream& f,uint32_t n){u16(f,uint16_t(n));u16(f,uint16_t(n>>16));}
uint32_t emit(const char* name,const int16_t* samples,size_t frames,uint32_t rate){
 if(!samples||!frames||!rate||frames>(UINT32_MAX-36)/2)throw std::runtime_error("Invalid PCM bounds");
 const auto path=output/(std::string(name)+".wav");
 if(std::filesystem::exists(path))throw std::runtime_error("Refusing to replace an existing export");
 std::ofstream f(path,std::ios::binary);if(!f)throw std::runtime_error("Cannot create WAV");
 f.write("RIFF",4);u32(f,uint32_t(36+frames*2));f.write("WAVEfmt ",8);u32(f,16);u16(f,1);u16(f,1);u32(f,rate);u32(f,rate*2);u16(f,2);u16(f,16);f.write("data",4);u32(f,uint32_t(frames*2));
 uint32_t hash=2166136261u;
 for(size_t i=0;i<frames;++i){const uint16_t n=uint16_t(samples[i]);u16(f,n);hash=(hash^(n&255))*16777619u;hash=(hash^(n>>8))*16777619u;}
 f.close();if(!f)throw std::runtime_error("Incomplete WAV");return hash;
}
}
bool audioRegister(AudioCue cue,const int16_t* samples,size_t frames,uint32_t rate){
 const unsigned id=unsigned(cue);if(id>=info.size()||info[id].frames)return false;
 info[id]={frames,rate,emit(names[id],samples,frames,rate)};return true;
}
int main(int argc,char** argv){
 try{
  if(argc!=2){std::cerr<<"Usage: audio-bank OUTPUT_DIRECTORY\n";return 2;}
  output=argv[1];std::filesystem::create_directories(output);
  const auto count=audioRegisterReferenceCues();size_t observed=0;
  std::cout<<"{\"scope\":\"Actual static PCM registrations; no acoustic-identity claim. CollectedComplete is decoded at runtime, not exported here.\",\"cues\":[";
  for(unsigned i=0;i<info.size();++i){const auto& v=info[i];observed+=v.frames!=0;if(i)std::cout<<',';std::cout<<"{\"id\":"<<i<<",\"cue\":\""<<names[i]<<"\",\"registered_static\":"<<(v.frames?"true":"false")<<",\"frames\":"<<v.frames<<",\"rate\":"<<v.rate<<",\"fnv1a32\":"<<v.fnv<<'}';}
  if(count!=observed)throw std::runtime_error("Registration count mismatch");
  const uint32_t fnv=emit("TwinFree",twin_music42::samples,twin_music42::frames,twin_music42::sampleRate);
  if(fnv!=twin_music42::pcmFNV1a)throw std::runtime_error("Twin PCM checksum mismatch");
  std::cout<<"],\"static_registered_count\":"<<count<<",\"TwinFree\":{\"frames\":"<<twin_music42::frames<<",\"rate\":"<<twin_music42::sampleRate<<",\"fnv1a32\":"<<fnv<<"}}\n";
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
