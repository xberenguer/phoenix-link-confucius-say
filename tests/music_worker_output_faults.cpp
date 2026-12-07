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
static bool refuseIdleOutput=false, refuseAllNonFull=false, freezeDrain=false; static unsigned idleRefusals=0;
static unsigned stopCalls=0;static bool delayStop=false;static double releaseAt=0;
static uint32_t pcmHash(const int16_t*p,size_t n){uint32_t h=2166136261u;for(size_t i=0;i<n;++i){auto v=uint16_t(p[i]);h=(h^uint8_t(v))*16777619u;h=(h^uint8_t(v>>8))*16777619u;}return h;}
bool browserAudioAvailable(){return true;}
static uint8_t masterLevel=0;
void browserAudioMaster(uint8_t v,unsigned,bool){masterLevel=v;}void browserAudioGain(uint8_t c,uint8_t v){channelGain[c]=v;}
unsigned browserAudioQueued(unsigned c){if(c!=6)return 0;for(auto&b:testQueue)assert(pcmHash(b.p,b.n)==b.hash);if(releaseAt&&millis()>=releaseAt){for(auto&b:testQueue)discardedFrames+=b.n;testQueue.clear();releaseAt=0;}while(!freezeDrain&&!testQueue.empty()&&testQueue.front().end<=millis()){completedFrames+=testQueue.front().n;testQueue.pop_front();}return testQueue.size();}
bool browserAudioPlay(const int16_t*p,size_t n,uint32_t r,bool stereo,uint32_t repeat,unsigned c,bool replace){
 assert(c==6&&!stereo&&repeat==1&&!replace&&p&&n&&r);if(browserAudioQueued(c)>=2)return false; if(refuseAllNonFull || (refuseIdleOutput && browserAudioQueued(c)==0)){++idleRefusals;return false;}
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
static void advance(uint32_t duration){for(uint32_t passed=0;passed<duration;){const auto n=std::min(2u,duration-passed);step(n);passed+=n;}}
static uint32_t abandoned(){return audioMusicDiagnostics().abandonedFiniteTails;}
static void request(FeatureMusicPart p,bool event=false){audioSetFeatureMusic(p,event);audioUpdate(millis());step(0);}
static void waitPart(FeatureMusicPart p,uint32_t limit=1000){for(uint32_t n=0;audioMusicDiagnostics().part!=p && n<limit;n+=2)step();assert(audioMusicDiagnostics().part==p);}
static void waitPlaying(FeatureMusicPart p,uint32_t limit=1000){for(uint32_t n=0;n<limit;n+=2){const auto d=audioMusicDiagnostics();if(d.part==p&&d.playing)return;step();}assert(false&&"Requested source failed to play");}
static void assertPrefix(){assert(submitted.size()>=205977);assert(pcmHash(submitted.data(),205977)==collected_music_seek::decodedFNV);}
int main(int argc,char**argv){
 assert(argc==2);const std::string mode=argv[1];
 denyCompletion=true;audioInit(false);audioSetVolume(26);audioSetMuted(false);awaitYield();assert(audioMusicDiagnostics().ready&&!audioMusicDiagnostics().completionCacheReady&&audioMusicDiagnostics().awardCacheReady);
 struct FirstSink:MusicSink{unsigned queued()const override{return 0;}bool play(const int16_t*p,size_t n,uint32_t)override{holdFirstPCM.assign(p,p+n);return true;}} firstSink;
 MusicStream reference;assert(reference.init(compressed,fileBytes)&&reference.setLoopRegion(feature_music::loopBeginFrame,feature_music::loopEndFrame)&&reference.pump(firstSink));reference.close();
 const uint32_t began=millis();uint32_t resumedAt=0,abandonedAt=0;size_t borrowedProtected=0;
 if(mode=="collected-hold"||mode=="major-twin"||mode=="collected-off"){
  const bool award=mode=="major-twin";const auto first=award?FeatureMusicPart::MajorAward:FeatureMusicPart::Collected;
  const auto next=award?FeatureMusicPart::TwinFree:mode=="collected-off"?FeatureMusicPart::Off:FeatureMusicPart::Hold;
  refuseIdleOutput=true;request(first,award);advance(1000);request(next);
  advance(1998);assert(abandoned()==0&&audioMusicDiagnostics().part==first&&submitted.empty());
  advance(4);assert(abandoned()==1&&!audioMusicDiagnostics().finiteDraining&&!audioMusicDiagnostics().sourceFinished);abandonedAt=millis();
  advance(1000);assert(abandoned()==1&&submitted.empty());refuseIdleOutput=false;
  if(next==FeatureMusicPart::Off){advance(1000);assert(audioMusicDiagnostics().part==next&&submitted.empty());}
  else{waitPlaying(next);resumedAt=millis();assert(resumedAt-abandonedAt<1100&&abandoned()==1);assert(!played.empty());if(next==FeatureMusicPart::Hold)assert(played.front().holdOpening);}
 }else if(mode=="short-250ms"){
  refuseIdleOutput=true;request(FeatureMusicPart::Collected);advance(250);refuseIdleOutput=false;advance(750);request(FeatureMusicPart::Hold);advance(6000);
  assert(!abandoned()&&!discardedFrames&&completedFrames>=205977);assertPrefix();assert(audioMusicDiagnostics().part==FeatureMusicPart::Hold);
 }else if(mode=="same-scope-late-recovery"){
  refuseIdleOutput=true;request(FeatureMusicPart::Collected);advance(10000);assert(!abandoned()&&audioMusicDiagnostics().part==FeatureMusicPart::Collected&&submitted.empty());
  refuseIdleOutput=false;advance(6000);assert(!abandoned()&&!discardedFrames&&completedFrames==205977&&submitted.size()==205977);assertPrefix();
 }else if(mode=="menu-parks-failure"){
  refuseIdleOutput=true;request(FeatureMusicPart::Collected);advance(1000);audioSetGameplayPaused(true);audioUpdate(millis());step(0);advance(10000);
  assert(!abandoned());audioSetGameplayPaused(false);request(FeatureMusicPart::Hold);resumedAt=millis();advance(1000);assert(!abandoned()&&audioMusicDiagnostics().part==FeatureMusicPart::Collected);
  advance(1100);assert(abandoned()==1);abandonedAt=millis();refuseIdleOutput=false;waitPlaying(FeatureMusicPart::Hold);assert(played.front().holdOpening);
 }else if(mode=="audition-parks-game-failure"){
  refuseIdleOutput=true;request(FeatureMusicPart::Collected);advance(1000);audioSetGameplayPaused(true);audioUpdate(millis());step(0);
  refuseIdleOutput=false;assert(audioTestFeatureMusic());audioUpdate(millis());advance(6000);
  assert(!abandoned()&&audioMusicDiagnostics().part==FeatureMusicPart::Hold&&!gameHoldFrames());
  refuseAllNonFull=true;audioSetGameplayPaused(false);request(FeatureMusicPart::Hold);waitPart(FeatureMusicPart::Collected,1000);resumedAt=millis();
  advance(1000);assert(!abandoned()&&audioMusicDiagnostics().part==FeatureMusicPart::Collected);
  advance(1100);assert(abandoned()==1);abandonedAt=millis();refuseAllNonFull=false;waitPlaying(FeatureMusicPart::Hold);assert(gameHoldFrames());
 }else if(mode=="separate-audition-clock"){
  refuseIdleOutput=true;request(FeatureMusicPart::Collected);advance(1000);audioSetGameplayPaused(true);audioUpdate(millis());step(0);
  audioMusicBeginAudition(FeatureMusicPart::MajorAward);audioMusicRoute(FeatureMusicPart::MajorAward,false,true);step(0);advance(1000);
  audioMusicBeginAudition(FeatureMusicPart::Hold);audioMusicRoute(FeatureMusicPart::Hold,false,true);step(0);advance(2100);
  // Explicitly replacing a preview cancels it; that is not failure expiry.
  // The parked GAME still has only its original1000ms failure budget used.
  assert(abandoned()==0);audioSetGameplayPaused(false);request(FeatureMusicPart::Hold);waitPart(FeatureMusicPart::Collected);resumedAt=millis();advance(1000);assert(abandoned()==0);advance(1100);assert(abandoned()==1);
 }else if(mode=="failure-clock-wrap"){
  request(FeatureMusicPart::Collected);assert(!submitted.empty());refuseIdleOutput=true;testClock.store(UINT32_MAX-1500u);request(FeatureMusicPart::Hold);resumedAt=millis();
  advance(2998);assert(!abandoned()&&audioMusicDiagnostics().part==FeatureMusicPart::Collected);advance(4);assert(abandoned()==1&&!audioMusicDiagnostics().sourceFinished);abandonedAt=millis();
  refuseIdleOutput=false;waitPlaying(FeatureMusicPart::Hold);assert(uint32_t(abandonedAt-resumedAt)>=3000u);
 }else if(mode=="busy-borrowed-buffer"){
  request(FeatureMusicPart::MajorAward,true);advance(4);assert(testQueue.size()==2);borrowedProtected=testQueue.size();freezeDrain=true;refuseAllNonFull=true;request(FeatureMusicPart::TwinFree);advance(10000);
  assert(!abandoned()&&audioMusicDiagnostics().part==FeatureMusicPart::MajorAward&&testQueue.size()==2&&!discardedFrames);
  freezeDrain=false;step(0);resumedAt=millis();advance(2998);assert(!abandoned());advance(4);assert(abandoned()==1);refuseAllNonFull=false;waitPlaying(FeatureMusicPart::TwinFree);assert(!discardedFrames);
 }else if(mode=="mid-source-partial-tail"){
  request(FeatureMusicPart::Collected);advance(1000);assert(!submitted.empty()&&submitted.size()<205977);refuseAllNonFull=true;request(FeatureMusicPart::Hold);advance(400);
  assert(testQueue.empty()&&!abandoned()&&completedFrames==submitted.size());const auto prefix=submitted.size();advance(3000);assert(abandoned()==1&&submitted.size()==prefix);refuseAllNonFull=false;waitPlaying(FeatureMusicPart::Hold);assert(!discardedFrames&&played.back().holdOpening);
 }else if(mode=="new-award-clears-clock"){
  refuseIdleOutput=true;request(FeatureMusicPart::Collected);advance(2500);request(FeatureMusicPart::MajorAward,true);waitPart(FeatureMusicPart::MajorAward);resumedAt=millis();advance(1000);request(FeatureMusicPart::TwinFree);advance(1000);
  assert(!abandoned()&&audioMusicDiagnostics().part==FeatureMusicPart::MajorAward);advance(1100);assert(abandoned()==1);refuseIdleOutput=false;waitPlaying(FeatureMusicPart::TwinFree);
 }else if(mode=="explicit-stop-clears-clock"){
  refuseIdleOutput=true;request(FeatureMusicPart::Collected);advance(2500);audioStop();step(0);assert(!abandoned());request(FeatureMusicPart::MajorAward,true);waitPart(FeatureMusicPart::MajorAward);resumedAt=millis();advance(1000);request(FeatureMusicPart::Hold);advance(1000);
  assert(!abandoned()&&audioMusicDiagnostics().part==FeatureMusicPart::MajorAward);advance(1100);assert(abandoned()==1);refuseIdleOutput=false;waitPlaying(FeatureMusicPart::Hold);
 }else if(mode=="muted-healthy-timeline"){
  request(FeatureMusicPart::Collected);advance(1000);audioSetMuted(true);audioUpdate(millis());request(FeatureMusicPart::Hold);advance(6000);assert(!abandoned()&&!discardedFrames&&masterLevel==0&&audioMusicDiagnostics().part==FeatureMusicPart::Hold&&gameHoldFrames());assertPrefix();
 }else if(mode=="muted-failed-tail"){
  refuseIdleOutput=true;request(FeatureMusicPart::Collected);advance(1000);audioSetMuted(true);request(FeatureMusicPart::Hold);advance(2100);assert(abandoned()==1&&masterLevel==0);refuseIdleOutput=false;waitPlaying(FeatureMusicPart::Hold);assert(played.front().holdOpening&&played.front().master==0);
 }else assert(false&&"Unknown fault case");
 const auto d=audioMusicDiagnostics();std::printf("{\"case\":\"%s\",\"pass\":true,\"abandoned_finite_tails\":%u,\"idle_refusals\":%u,\"worker_retries\":%u,\"submitted_frames\":%zu,\"completed_frames\":%zu,\"discarded_frames\":%zu,\"resumed_at_ms\":%u,\"abandoned_at_ms\":%u,\"borrowed_buffers_protected\":%zu,\"elapsed_ms\":%u,\"part\":%u,\"scope\":\"Actual production worker and backend, deterministic borrowed sink; no acoustic/DMA claim\"}\n",mode.c_str(),d.abandonedFiniteTails,idleRefusals,d.retries,submitted.size(),completedFrames,discardedFrames,resumedAt,abandonedAt,borrowedProtected,uint32_t(millis()-began),unsigned(d.part));cleanup();
}
