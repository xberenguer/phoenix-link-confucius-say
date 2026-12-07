#include <M5Unified.h>
#include "audio_music.h"
#include "music_stream.h"
#include "completion_cache.h"
#include "hold_opening31.h"
#ifdef __APPLE__
#include <CommonCrypto/CommonDigest.h>
#else
#include <openssl/sha.h>
#endif
#include <atomic>
#include <cassert>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

static std::atomic<uint32_t> testClock{0};
uint32_t millis(){return testClock.load();}uint32_t micros(){return millis()*1000;}
void delay(uint32_t n){testClock+=n;}
int browserSha256(const unsigned char*p,size_t n,unsigned char*out,int sha224){
#ifdef __APPLE__
 return sha224||!CC_SHA256(p,CC_LONG(n),out)?-1:0;
#else
 return sha224||!SHA256(p,n,out)?-1:0;
#endif
}
static bool denyCompletion=true;
static std::map<void*,size_t> allocations;
void* audioWorkerTestAlloc(size_t n){if(denyCompletion&&n==completion_cache::storageBytes)return nullptr;void*p=std::malloc(n);if(p)allocations[p]=n;return p;}
void audioWorkerTestFree(void*p){allocations.erase(p);std::free(p);}
struct Borrow {const int16_t* p;size_t n;uint32_t rate,hash;double start,end;};
struct Played {uint32_t at;size_t n;uint32_t hash;bool holdOpening;uint8_t gain,master;};
static uint8_t channelGain[8]{};
static std::deque<Borrow> testQueue;
static std::vector<Played> played;
static std::vector<int16_t> submitted;
static std::vector<int16_t> holdFirstPCM;
static size_t completedFrames=0,discardedFrames=0;
static unsigned stopCalls=0;static bool delayStop=false;static double releaseAt=0;
static uint32_t pcmHash(const int16_t*p,size_t n){uint32_t h=2166136261u;for(size_t i=0;i<n;++i){auto v=uint16_t(p[i]);h=(h^uint8_t(v))*16777619u;h=(h^uint8_t(v>>8))*16777619u;}return h;}
bool browserAudioAvailable(){return true;}
static uint8_t masterLevel=0;
void browserAudioMaster(uint8_t v,unsigned,bool){masterLevel=v;}void browserAudioGain(uint8_t c,uint8_t v){channelGain[c]=v;}
unsigned browserAudioQueued(unsigned c){if(c!=6)return 0;for(auto&b:testQueue)assert(pcmHash(b.p,b.n)==b.hash);if(releaseAt&&millis()>=releaseAt){for(auto&b:testQueue)discardedFrames+=b.n;testQueue.clear();releaseAt=0;}while(!testQueue.empty()&&testQueue.front().end<=millis()){completedFrames+=testQueue.front().n;testQueue.pop_front();}return testQueue.size();}
bool browserAudioPlay(const int16_t*p,size_t n,uint32_t r,bool stereo,uint32_t repeat,unsigned c,bool replace){
 assert(c==6&&!stereo&&repeat==1&&!replace&&p&&n&&r);if(browserAudioQueued(c)>=2)return false;
 const double start=testQueue.empty()?double(millis()):std::max(double(millis()),testQueue.back().end);
 testQueue.push_back({p,n,r,pcmHash(p,n),start,start+double(n)*1000/r});played.push_back({millis(),n,pcmHash(p,n),n==holdFirstPCM.size()&&!std::memcmp(p,holdFirstPCM.data(),n*sizeof(int16_t)),channelGain[c],masterLevel});submitted.insert(submitted.end(),p,p+n);return true;
}
void browserAudioStop(int c){if(c>=0&&c!=6)return;++stopCalls;if(delayStop&&!testQueue.empty()){if(!releaseAt)releaseAt=millis()+6;}else{for(auto&b:testQueue)discardedFrames+=b.n;testQueue.clear();releaseAt=0;}}
bool browserButtonPressed(unsigned){return false;}void browserPresent(const uint16_t*,int,int,uint8_t,uint8_t){}
static std::thread task;static std::mutex gate;static std::condition_variable changed;
static bool yielded=false,proceed=false,terminateTask=false;struct StopTest{};
void vTaskDelay(uint32_t){std::unique_lock<std::mutex>lock(gate);yielded=true;changed.notify_all();changed.wait(lock,[]{return proceed||terminateTask;});proceed=false;yielded=false;if(terminateTask)throw StopTest{};}
int xTaskCreatePinnedToCore(void(*fn)(void*),const char*,unsigned,void*arg,unsigned,void*,unsigned){task=std::thread([=]{try{fn(arg);}catch(StopTest&){}});return pdPASS;}
static void awaitYield(){std::unique_lock<std::mutex>lock(gate);assert(changed.wait_for(lock,std::chrono::seconds(10),[]{return yielded;}));}
static void step(unsigned ms=2){awaitYield();{std::unique_lock<std::mutex>lock(gate);testClock+=ms;yielded=false;proceed=true;}changed.notify_all();awaitYield();}
static void until(uint32_t end){while(millis()<end)step(std::min(2u,end-millis()));}

#ifndef AUDIO_MUSIC_SOURCE
#define AUDIO_MUSIC_SOURCE "audio_music.cpp"
#endif
#include AUDIO_MUSIC_SOURCE

static uint32_t gameHoldFrames(){
 return audioMusicGameHoldFramesQueued();
}
// The driver extracts this exact function from production ui.cpp, with its
// real backend branch enabled. No hand-copied observation or fabricated hint.
#include "production_hold_observation.inc"
static hold_opening31::Observation observation(){return holdOpeningAudio();}
static_assert(finiteDurationMs(FeatureMusicPart::Collected)==4671,"Collected source span");
static_assert(finiteDurationMs(FeatureMusicPart::MajorAward)==3246,"Major source span");
static_assert(finiteDurationMs(FeatureMusicPart::BigAward)==hold_opening31::maxFiniteTailMs,"Keep the bounded Hold policy in sync with its longest finite source");
static void policy(){
 using namespace hold_opening31;
 Observation a{true,true,false,0,0};State s;s.arm(1000,0);
 assert(s.blocked(3999,a)&&!s.blocked(4000,a));
 const uint32_t at=UINT32_MAX-1000;s.arm(at,UINT32_MAX);a.priorFiniteDurationMs=4671;
 assert(s.blocked(at,a)&&s.finiteWaitMs==4671);a.priorFiniteDurationMs=0;
 assert(s.blocked(at+7670,a)&&!s.blocked(at+7671,a));
 s.arm(0,0);a.priorFiniteDurationMs=4671;assert(s.blocked(0,a));
 a.priorFiniteDurationMs=3246;assert(s.blocked(1000,a)&&s.finiteWaitMs==4671);
 a.priorFiniteDurationMs=5248;assert(s.blocked(2000,a)&&s.finiteWaitMs==5248);
 for(unsigned i=0;i<100;++i)assert(s.blocked(8247,a));assert(!s.blocked(8248,a));
 s.arm(0,0);a.priorFiniteDurationMs=UINT32_MAX;assert(s.blocked(2999,a)&&!s.blocked(3000,a));
 s.arm(0,0);a={false,true,false,0,5248};assert(!s.blocked(0,a));
 s.arm(0,0);a={true,false,false,0,5248};assert(!s.blocked(0,a));
 s.arm(at,UINT32_MAX);a={true,true,true,0,5248};assert(s.blocked(at,a)&&s.stage==Stage::Lead);
 assert(s.blocked(at+999,a)&&!s.blocked(at+1000,a));
 s.arm(0,0);a={true,true,false,0,5248};assert(s.blocked(0,a));s.clear();assert(!s.finiteWaitMs);s.resume();assert(!s.finiteWaitMs&&s.stage==Stage::Resume);s.arm(0,0);assert(!s.finiteWaitMs);
 std::puts("{\"case\":\"policy\",\"pass\":true,\"state_bytes\":16,\"max_wait_ms\":8248,\"fixed_deadline_wrap_and_fail_open\":true}");
}
static void cleanup(){
 awaitYield();{std::lock_guard<std::mutex>lock(gate);terminateTask=true;}changed.notify_all();task.join();
 for(auto&b:testQueue)assert(pcmHash(b.p,b.n)==b.hash);testQueue.clear();::stream.close();
 for(auto& a:allocations)if(a.second==sizeof(MusicStream))static_cast<MusicStream*>(a.first)->close();
 for(auto&a:allocations)std::free(a.first);allocations.clear();
}
int main(int argc,char**argv){
 assert(argc==2);const std::string mode=argv[1];if(mode=="policy"){policy();return 0;}denyCompletion=mode!="healthy-hold";audioInit(false);audioSetVolume(26);audioSetMuted(false);awaitYield();assert(audioMusicDiagnostics().ready&&audioMusicDiagnostics().completionCacheReady==!denyCompletion);
 struct FirstSink:MusicSink{unsigned queued()const override{return 0;}bool play(const int16_t*p,size_t n,uint32_t)override{holdFirstPCM.assign(p,p+n);return true;}} firstSink;
 MusicStream reference;assert(reference.init(compressed,fileBytes)&&reference.setLoopRegion(feature_music::loopBeginFrame,feature_music::loopEndFrame)&&reference.pump(firstSink));reference.close();
 if(mode!="healthy-hold"&&mode!="audition-no-game"&&mode.find("epoch-")!=0&&mode.find("muted-award-")!=0){audioSetFeatureMusic(FeatureMusicPart::Collected);step(0);assert(audioMusicDiagnostics().part==FeatureMusicPart::Collected);assert(!played.front().holdOpening);}
 const unsigned sourceFrames=feature_music::collectedEndFrame-feature_music::collectedBeginFrame;
 uint32_t switchAt=0,holdAt=0,leadAt=0;unsigned framesAtSwitch=0,completedAtHold=0;bool earlyLead=false;
 if(mode.find("epoch-")==0){
  // The wrapper really coalesces these public commands while the worker is
  // parked on the audition's borrowed buffers. The wrap case sets only the
  // epoch boundary directly; no gameplay state or outcome is manufactured.
  if(mode=="epoch-wrap")requestWord.store((requestEpochMask-1)<<requestPartBits);
  audioSetFeatureMusic(FeatureMusicPart::BigAward,true);step(0);until(1000);
  assert(audioMusicDiagnostics().awardStarts==1&&audioMusicDiagnostics().finiteDraining);
  audioSetGameplayPaused(true);step(0);assert(audioTestFeatureMusic());audioUpdate(millis());until(1600);
  assert(audioMusicDiagnostics().part==FeatureMusicPart::Hold&&audioMusicDiagnostics().playing&&!gameHoldFrames());
  audioSetGameplayPaused(false);
  const bool same=mode=="epoch-same",stop=mode=="epoch-stop",off=mode=="epoch-off",hold=mode=="epoch-hold";
  const auto next=mode=="epoch-new-major"||off||hold?FeatureMusicPart::MajorAward:FeatureMusicPart::BigAward;
  if(!same)audioSetFeatureMusic(next,true);
  if(mode=="epoch-duplicate")audioSetFeatureMusic(next,true);
  if(stop)audioStop();else if(off||hold){audioSetFeatureMusic(off?FeatureMusicPart::Off:FeatureMusicPart::Hold);if(off)audioUpdate(millis());}
  until(2000);const unsigned expected=same||stop||off||hold?1:2;
  assert(audioMusicDiagnostics().awardStarts==expected);
  if(stop){const auto n=played.size();until(7000);assert(played.size()==n&&audioMusicDiagnostics().part==FeatureMusicPart::Off&&!audioMusicGameFiniteTailDurationMs());}
  else if(off||hold){
   until(7000);assert(audioMusicDiagnostics().awardStarts==1&&audioMusicDiagnostics().part==(off?FeatureMusicPart::Off:FeatureMusicPart::Hold));
   // The cancelled epoch was consumed. Ordinary later Hold/Off assertions
   // must not re-admit that Major or replay the old Big beginning.
   audioSetFeatureMusic(FeatureMusicPart::Hold);until(7500);assert(audioMusicDiagnostics().awardStarts==1&&audioMusicDiagnostics().part==FeatureMusicPart::Hold);
  }else{for(unsigned i=0;i<10;++i)audioSetFeatureMusic(same?FeatureMusicPart::BigAward:next);until(2200);assert(audioMusicDiagnostics().awardStarts==expected);}
 }else if(mode=="tail"||mode=="lead"||mode=="early0"||mode=="early1000"){
  until(mode=="early0"?0:mode=="early1000"?1000:mode=="lead"?4400:3950);switchAt=millis();framesAtSwitch=submitted.size();
  hold_opening31::State opening;if(mode=="early0")assert(!audioMusicGameFiniteTailDurationMs());opening.arm(millis(),gameHoldFrames());audioMusicRequest(FeatureMusicPart::Hold);
  while(millis()<6200){
   auto d=audioMusicDiagnostics();if(!holdAt&&d.part==FeatureMusicPart::Hold&&d.playing){holdAt=millis();completedAtHold=completedFrames;}
   const auto before=opening.stage;opening.blocked(millis(),observation());assert(opening.stage!=hold_opening31::Stage::Ready||holdAt);if(before!=hold_opening31::Stage::Lead&&opening.stage==hold_opening31::Stage::Lead){leadAt=millis();earlyLead=!holdAt;}
   if(holdAt&&opening.stage==hold_opening31::Stage::Ready)break;step();
  }
  assert(holdAt>=4670&&holdAt<4800&&!earlyLead&&leadAt>=holdAt&&completedAtHold==sourceFrames&&!discardedFrames);assert(pcmHash(submitted.data(),sourceFrames)==collected_music_seek::decodedFNV);assert(opening.stage==hold_opening31::Stage::Ready&&millis()-leadAt>=1000);
 }else if(mode=="stop"){
  until(1000);delayStop=true;const auto ticket=audioMusicStopFence();step();assert(!audioMusicStopFenceReady(ticket));until(1008);assert(audioMusicStopFenceReady(ticket));const auto n=played.size();until(5000);assert(played.size()==n&&audioMusicDiagnostics().part==FeatureMusicPart::Off&&!audioMusicGameFiniteTailDurationMs());
 }else if(mode=="major-gain"||mode=="big-gain"){
  until(1000);assert(audioMusicDiagnostics().finiteDraining);const auto part=mode=="major-gain"?FeatureMusicPart::MajorAward:FeatureMusicPart::BigAward;
  audioSetFeatureMusic(part,true);const auto start=played.size();until(1200);assert(played.size()>start&&played[start].gain==255);
  assert(audioMusicDiagnostics().part==part&&audioMusicDiagnostics().awardStarts==1);
 }else if(mode=="off-gain"||mode=="hold-gain"){
  until(1000);audioUpdate(millis());audioSetFeatureMusic(mode=="off-gain"?FeatureMusicPart::Off:FeatureMusicPart::Hold);
  const auto start=played.size();audioUpdate(millis());until(1200);assert(played.size()>start&&played[start].gain==180);
  assert(audioMusicDiagnostics().part==FeatureMusicPart::Collected);
 }else if(mode=="audition-no-game"){
  audioMusicBeginAudition(FeatureMusicPart::MajorAward);audioMusicRoute(FeatureMusicPart::MajorAward,false,true);until(1000);
  assert(audioMusicDiagnostics().part==FeatureMusicPart::MajorAward&&audioMusicDiagnostics().finiteDraining);
  assert(!audioMusicGameFiniteTailDurationMs()&&!audioMusicGameHoldFramesQueued());
  audioMusicRoute(FeatureMusicPart::Hold,false,false);until(1500);
  assert(audioMusicDiagnostics().part==FeatureMusicPart::Hold&&audioMusicGameHoldFramesQueued()>0&&!audioMusicGameFiniteTailDurationMs());
 }else if(mode=="award"){
  until(1000);audioMusicBeginAward(FeatureMusicPart::MajorAward);step();until(1200);assert(audioMusicDiagnostics().part==FeatureMusicPart::MajorAward&&audioMusicDiagnostics().awardStarts==1);audioMusicRequest(FeatureMusicPart::MajorAward);until(1400);assert(audioMusicDiagnostics().awardStarts==1);audioMusicBeginAward(FeatureMusicPart::MajorAward);until(1600);assert(audioMusicDiagnostics().awardStarts==2);
 }else if(mode=="healthy-hold"){
  until(3950);switchAt=millis();audioMusicRequest(FeatureMusicPart::Hold);step(0);assert(audioMusicDiagnostics().part==FeatureMusicPart::Hold&&audioMusicDiagnostics().playing);holdAt=millis();assert(holdAt==3950&&played.front().holdOpening);
 }else if(mode=="muted-timeline"||mode=="muted-entire-tail"){
  until(1000);const auto start=submitted.size();audioSetMuted(true);audioUpdate(millis());assert(masterLevel==0);
  until(3000);assert(submitted.size()>start+60000);for(const auto&e:played)if(e.at>=1000)assert(e.master==0);
  if(mode=="muted-entire-tail"){
   until(6000);assert(audioMusicDiagnostics().sourceFinished&&submitted.size()==sourceFrames);
   audioSetFeatureMusic(FeatureMusicPart::Hold);audioUpdate(millis());until(6300);
   assert(audioMusicDiagnostics().part==FeatureMusicPart::Hold&&gameHoldFrames()>0&&masterLevel==0);
   audioSetMuted(false);until(7000);assert(audioMusicDiagnostics().part==FeatureMusicPart::Hold);
  }else{
   audioSetMuted(false);assert(masterLevel==26);until(5000);
   assert(submitted.size()==sourceFrames&&completedFrames==sourceFrames&&!discardedFrames);
   assert(pcmHash(submitted.data(),sourceFrames)==collected_music_seek::decodedFNV);
  }
 }else if(mode=="muted-menu-resume"){
  until(1000);audioSetMuted(true);audioUpdate(millis());until(1500);const auto before=played.size();audioSetGameplayPaused(true);step();
  until(3000);assert(played.size()==before&&masterLevel==0);audioSetGameplayPaused(false);audioUpdate(millis());until(3600);
  assert(played.size()>before&&masterLevel==0);audioSetMuted(false);until(7000);
  assert(submitted.size()==sourceFrames&&completedFrames==sourceFrames&&!discardedFrames&&pcmHash(submitted.data(),sourceFrames)==collected_music_seek::decodedFNV);
 }else if(mode=="muted-award-major"||mode=="muted-award-big"){
  const auto part=mode=="muted-award-major"?FeatureMusicPart::MajorAward:FeatureMusicPart::BigAward;
  audioSetMuted(true);audioSetFeatureMusic(part,true);audioUpdate(millis());until(1000);
  assert(masterLevel==0&&audioMusicDiagnostics().awardStarts==1&&audioMusicDiagnostics().part==part&&!played.empty());
  for(const auto&e:played)assert(e.master==0);
  audioSetFeatureMusic(part,true);until(1300);assert(audioMusicDiagnostics().awardStarts==2&&masterLevel==0);
  audioSetMuted(false);until(1600);assert(masterLevel==26&&audioMusicDiagnostics().awardStarts==2&&audioMusicDiagnostics().part==part);
 }else if(mode=="mute-resume"||mode=="menu-resume"){
  until(1000);if(mode=="mute-resume")audioSetMuted(true);else audioSetGameplayPaused(true);step();const auto n=played.size();until(3000);if(mode=="mute-resume"){assert(played.size()>n&&masterLevel==0);}else assert(played.size()==n);if(mode=="mute-resume")audioSetMuted(false);else audioSetGameplayPaused(false);until(7000);assert(pcmHash(submitted.data(),submitted.size())==collected_music_seek::decodedFNV&&submitted.size()==sourceFrames&&completedFrames==sourceFrames&&!discardedFrames);
 }else if(mode=="eof-drain"){
  while(!audioMusicDiagnostics().sourceFinished)step();assert(!testQueue.empty());switchAt=millis();audioMusicRequest(FeatureMusicPart::Hold);while(millis()<6000){if(audioMusicDiagnostics().part==FeatureMusicPart::Hold&&audioMusicDiagnostics().playing){holdAt=millis();completedAtHold=completedFrames;break;}step();}
  assert(holdAt&&completedAtHold==sourceFrames&&!discardedFrames);
 }else if(mode=="long-stall"){
  until(1000);step(2000);until(9000);assert(submitted.size()==sourceFrames&&pcmHash(submitted.data(),submitted.size())==collected_music_seek::decodedFNV&&completedFrames==sourceFrames&&audioMusicDiagnostics().underruns>0);
 }else if(mode=="off-tail"){
  until(1000);audioMusicRequest(FeatureMusicPart::Off);until(6000);
  assert(submitted.size()==sourceFrames&&completedFrames==sourceFrames&&!discardedFrames&&pcmHash(submitted.data(),submitted.size())==collected_music_seek::decodedFNV);
  assert(audioMusicDiagnostics().part==FeatureMusicPart::Off&&!audioMusicDiagnostics().finiteDraining);
 }else if(mode=="stop-audition"){
  until(3950);audioMusicRoute(FeatureMusicPart::Hold,true,false);step(0);audioMusicBeginAudition(FeatureMusicPart::Hold);audioMusicRoute(FeatureMusicPart::Hold,false,true);until(4550);delayStop=true;const auto ticket=audioMusicStopFence();step();assert(!audioMusicStopFenceReady(ticket));until(4560);assert(audioMusicStopFenceReady(ticket));const auto n=played.size();audioMusicRoute(FeatureMusicPart::Off,false,false);until(8000);assert(played.size()==n&&audioMusicDiagnostics().part==FeatureMusicPart::Off&&!audioMusicDiagnostics().finiteDraining);
 }else if(mode=="audition-lead"){
  until(3950);hold_opening31::State opening;opening.arm(millis(),gameHoldFrames());
  audioMusicRoute(FeatureMusicPart::Hold,true,false);step(0);
  audioMusicBeginAudition(FeatureMusicPart::Hold);audioMusicRoute(FeatureMusicPart::Hold,false,true);until(4550);assert(audioMusicDiagnostics().part==FeatureMusicPart::Hold&&audioMusicDiagnostics().playing&&audioMusicGameFiniteTailDurationMs()==4671&&!gameHoldFrames());
  audioMusicRoute(FeatureMusicPart::Hold,false,false);opening.blocked(millis()-600,observation());earlyLead=opening.stage==hold_opening31::Stage::Lead;if(earlyLead)leadAt=millis();
  assert(!earlyLead);
  switchAt=millis();while(millis()<8000){for(const auto&e:played)if(!holdAt&&e.at>=switchAt&&e.holdOpening)holdAt=e.at;const auto before=opening.stage;opening.blocked(millis()-600,observation());if(before!=hold_opening31::Stage::Lead&&opening.stage==hold_opening31::Stage::Lead)leadAt=millis();if(holdAt&&opening.stage==hold_opening31::Stage::Ready)break;step();}
  assert(holdAt&&leadAt>=holdAt&&millis()-leadAt>=1000);
 }else assert(false);
 auto d=audioMusicDiagnostics();std::printf("{\"case\":\"%s\",\"candidate\":%s,\"pass\":true,\"switchAt\":%u,\"holdAt\":%u,\"leadAt\":%u,\"earlyLead\":%s,\"framesAtSwitch\":%u,\"sourceFrames\":%u,\"queuedFrames\":%u,\"gameHoldFrames\":%u,\"stopCalls\":%u,\"underruns\":%u,\"submittedFrames\":%zu,\"completedAtHold\":%u,\"completedFrames\":%zu,\"discardedFrames\":%zu,\"scope\":\"actual production worker+audio.cpp+MP3 decoder+UI observation; deterministic borrowed sink and cooperative threads, no DMA/acoustic timing\"}\n",mode.c_str(),
  "true",
  switchAt,holdAt,leadAt,earlyLead?"true":"false",framesAtSwitch,sourceFrames,d.queuedFrames,gameHoldFrames(),stopCalls,d.underruns,submitted.size(),completedAtHold,completedFrames,discardedFrames);cleanup();
}
