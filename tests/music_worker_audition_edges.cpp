#include <M5Unified.h>
#include "audio_music.h"
#include "music_stream.h"
#include "completion_cache.h"
#include "award_cache.h"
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
static bool denyCompletion=true,denyAward=false;static unsigned awardCacheAllocationFailures=0;
static std::map<void*,size_t> allocations;
void* audioWorkerTestAlloc(size_t n){if(denyAward&&n==award_cache::storageBytes){++awardCacheAllocationFailures;return nullptr;}if(denyCompletion&&n==completion_cache::storageBytes)return nullptr;void*p=std::malloc(n);if(p)allocations[p]=n;return p;}
void audioWorkerTestFree(void*p){allocations.erase(p);std::free(p);}
struct Borrow {const int16_t* p;size_t n;uint32_t rate,hash;double start,end;};
struct Played {uint32_t at;size_t n;uint32_t hash;bool holdOpening;uint8_t gain,master;FeatureMusicPart part;bool audition;size_t offset;};
static uint8_t channelGain[8]{};
static std::deque<Borrow> testQueue;
static std::vector<Played> played;
static std::vector<int16_t> submitted;
static std::vector<int16_t> holdFirstPCM;
static size_t completedFrames=0,discardedFrames=0;
static unsigned deferredReleaseMs=6;static unsigned stopCalls=0;static bool delayStop=false;static double releaseAt=0;
static uint32_t pcmHash(const int16_t*p,size_t n){uint32_t h=2166136261u;for(size_t i=0;i<n;++i){auto v=uint16_t(p[i]);h=(h^uint8_t(v))*16777619u;h=(h^uint8_t(v>>8))*16777619u;}return h;}
bool browserAudioAvailable(){return true;}
static uint8_t masterLevel=0;
void browserAudioMaster(uint8_t v,unsigned,bool){masterLevel=v;}void browserAudioGain(uint8_t c,uint8_t v){channelGain[c]=v;}
unsigned browserAudioQueued(unsigned c){if(c!=6)return 0;for(auto&b:testQueue)assert(pcmHash(b.p,b.n)==b.hash);if(releaseAt&&millis()>=releaseAt){for(auto&b:testQueue)discardedFrames+=b.n;testQueue.clear();releaseAt=0;}while(!testQueue.empty()&&testQueue.front().end<=millis()){completedFrames+=testQueue.front().n;testQueue.pop_front();}return testQueue.size();}
static bool auditionSubmission();
bool browserAudioPlay(const int16_t*p,size_t n,uint32_t r,bool stereo,uint32_t repeat,unsigned c,bool replace){
 assert(c==6&&!stereo&&repeat==1&&!replace&&p&&n&&r);if(browserAudioQueued(c)>=2)return false;
 const double start=testQueue.empty()?double(millis()):std::max(double(millis()),testQueue.back().end);
 testQueue.push_back({p,n,r,pcmHash(p,n),start,start+double(n)*1000/r});played.push_back({millis(),n,pcmHash(p,n),n==holdFirstPCM.size()&&!std::memcmp(p,holdFirstPCM.data(),n*sizeof(int16_t)),channelGain[c],masterLevel,audioMusicDiagnostics().part,auditionSubmission(),submitted.size()});submitted.insert(submitted.end(),p,p+n);return true;
}
void browserAudioStop(int c){if(c>=0&&c!=6)return;++stopCalls;if(delayStop&&!testQueue.empty()){if(!releaseAt)releaseAt=millis()+deferredReleaseMs;}else{for(auto&b:testQueue)discardedFrames+=b.n;testQueue.clear();releaseAt=0;}}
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
static bool auditionSubmission(){return bool(requestWord.load()&requestAuditionBit);}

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

#include "ordinary_main.inc"
struct CopySink:MusicSink{std::vector<int16_t> pcm;unsigned queued()const override{return 0;}bool play(const int16_t*p,size_t n,uint32_t rate)override{assert(rate==44100);pcm.insert(pcm.end(),p,p+n);return true;}};
static std::vector<int16_t> bigPCM,holdPCM;
static void serviceTo(uint32_t end){while(millis()<end){audioUpdate(millis());step(std::min(2u,end-millis()));}audioUpdate(millis());step(0);}
static void refs(){
 MusicStream reference;CopySink big;assert(reference.init(compressed,fileBytes)&&reference.setOneShotRegion(feature_music::awardBeginFrame,feature_music::bigAwardEndFrame)&&reference.setLoopSeekPoint(award_music_seek::point));while(!reference.finished())assert(reference.pump(big));reference.close();bigPCM=std::move(big.pcm);assert(bigPCM.size()==award_cache::frames);
 CopySink hold;assert(reference.init(compressed,fileBytes)&&reference.setLoopRegion(feature_music::loopBeginFrame,feature_music::loopEndFrame));while(hold.pcm.size()<300000)assert(reference.pump(hold));reference.close();holdPCM=std::move(hold.pcm);holdFirstPCM.assign(holdPCM.begin(),holdPCM.begin()+MusicStream::kFrames);
}
static std::vector<int16_t> contextPCM(bool audition){std::vector<int16_t> out;for(const auto&e:played)if(e.audition==audition)out.insert(out.end(),submitted.begin()+e.offset,submitted.begin()+e.offset+e.n);return out;}
static size_t openingCount(bool audition,FeatureMusicPart part,uint32_t hash){return std::count_if(played.begin(),played.end(),[=](const Played&e){return e.audition==audition&&e.part==part&&e.hash==hash&&e.n==MusicStream::kFrames;});}
static void prefixEqual(const std::vector<int16_t>&actual,const std::vector<int16_t>&expected){assert(actual.size()<=expected.size()&&std::equal(actual.begin(),actual.end(),expected.begin()));}
static size_t waitNext(size_t before,FeatureMusicPart part,uint32_t hash,uint32_t maxDelay=100,bool frontend=true){const auto until=millis()+maxDelay;while(played.size()==before&&millis()<until){if(frontend)serviceTo(millis()+2);else step(2);}assert(played.size()>before);assert(played[before].part==part&&played[before].hash==hash);return before;}
static void auditNewPrefix(size_t first,const std::vector<int16_t>&ref){assert(first<played.size());const auto off=played[first].offset;assert(submitted.size()-off<=ref.size());assert(std::equal(submitted.begin()+off,submitted.end(),ref.begin()));}
static int coreMain196(int argc,char**argv){
 assert(argc==2);std::string full=argv[1];if(full.rfind("ordinary-",0)==0){auto s=full.substr(9);char* args[]={argv[0],const_cast<char*>(s.c_str())};return ordinaryMain(2,args);}
 denyAward=full.rfind("streamed-",0)==0;assert(denyAward||full.rfind("cached-",0)==0);const auto mode=full.substr(denyAward?9:7);
 audioInit(false);audioSetVolume(26);audioSetMuted(false);awaitYield();const auto initial=audioMusicDiagnostics();assert(initial.ready&&initial.awardCacheReady==!denyAward&&awardCacheAllocationFailures==unsigned(denyAward));refs();delayStop=true;
 const auto bigHash=pcmHash(bigPCM.data(),MusicStream::kFrames),holdHash=pcmHash(holdPCM.data(),MusicStream::kFrames);
 uint32_t selectedAt=0,firstAt=0,firstHash=0;size_t beforeN=0,beforeFrames=0,parkedFrames=0,verifiedFrames=0;bool accepted=true,parkedExact=false,noResurrection=false,epochIsolated=false;const bool core=mode=="repeat-eof"||mode=="repeat-playing"||mode=="switch-hold";
 if(core){
  audioSetGameplayPaused(true);audioUpdate(millis());assert(audioTestAwardMusic());audioUpdate(millis());step(0);assert(!played.empty()&&played.front().hash==bigHash);serviceTo(mode=="repeat-eof"?6000:1000);
  if(mode=="repeat-eof")assert(audioMusicDiagnostics().sourceFinished&&!audioMusicDiagnostics().playing&&submitted.size()==bigPCM.size());
  selectedAt=millis();beforeN=played.size();beforeFrames=submitted.size();const bool hold=mode=="switch-hold";accepted=hold?audioTestFeatureMusic():audioTestAwardMusic();assert(accepted);audioUpdate(millis());step(0);auto first=waitNext(beforeN,hold?FeatureMusicPart::Hold:FeatureMusicPart::BigAward,hold?holdHash:bigHash);firstAt=played[first].at;firstHash=played[first].hash;serviceTo(selectedAt+400);auditNewPrefix(first,hold?holdPCM:bigPCM);verifiedFrames=submitted.size()-played[first].offset;
 }else if(mode=="parked-game"){
  audioSetFeatureMusic(FeatureMusicPart::Hold);step(0);serviceTo(1000);audioSetGameplayPaused(true);audioUpdate(millis());step(0);serviceTo(1300);parkedFrames=gameHoldFrames();auto game=contextPCM(false);assert(game.size()==parkedFrames);prefixEqual(game,holdPCM);
  assert(audioTestAwardMusic());audioUpdate(millis());step(0);serviceTo(1600);assert(audioTestAwardMusic());audioUpdate(millis());serviceTo(1900);assert(audioTestFeatureMusic());audioUpdate(millis());serviceTo(2250);assert(gameHoldFrames()==parkedFrames&&contextPCM(false)==game);
  selectedAt=millis();beforeN=played.size();beforeFrames=submitted.size();audioSetGameplayPaused(false);audioUpdate(millis());while(gameHoldFrames()==parkedFrames&&millis()<selectedAt+400)serviceTo(millis()+2);assert(gameHoldFrames()>parkedFrames);serviceTo(selectedAt+600);game=contextPCM(false);prefixEqual(game,holdPCM);parkedExact=true;verifiedFrames=game.size();for(size_t i=beforeN;i<played.size();++i)if(!played[i].audition){firstAt=played[i].at;firstHash=played[i].hash;assert(firstHash==pcmHash(holdPCM.data()+parkedFrames,played[i].n));break;}assert(firstAt);
 }else if(mode=="game-epoch"){
  audioSetFeatureMusic(FeatureMusicPart::BigAward,true);step(0);serviceTo(1000);assert(openingCount(false,FeatureMusicPart::BigAward,bigHash)==1);audioSetGameplayPaused(true);audioUpdate(millis());serviceTo(1300);assert(audioTestFeatureMusic());audioUpdate(millis());serviceTo(1650);const auto testBefore=contextPCM(true).size();
  audioMusicBeginAward(FeatureMusicPart::BigAward);step(0);serviceTo(2050);auto test=contextPCM(true);assert(test.size()>testBefore);prefixEqual(test,holdPCM);assert(openingCount(false,FeatureMusicPart::BigAward,bigHash)==1);epochIsolated=true;
  selectedAt=millis();beforeN=played.size();beforeFrames=submitted.size();audioSetGameplayPaused(false);audioUpdate(millis());while(openingCount(false,FeatureMusicPart::BigAward,bigHash)<2&&millis()<selectedAt+400)serviceTo(millis()+2);assert(openingCount(false,FeatureMusicPart::BigAward,bigHash)==2);for(size_t i=beforeN;i<played.size();++i)if(!played[i].audition){firstAt=played[i].at;firstHash=played[i].hash;assert(firstHash==bigHash);break;}assert(firstAt);serviceTo(millis()+400);size_t first=beforeN;while(first<played.size()&&played[first].audition)++first;auditNewPrefix(first,bigPCM);verifiedFrames=submitted.size()-played[first].offset;
 }else if(mode=="stop-both"||mode=="fence-both"||mode=="cancel-game-epoch"){
  audioSetFeatureMusic(FeatureMusicPart::BigAward,true);step(0);serviceTo(1000);audioSetGameplayPaused(true);audioUpdate(millis());serviceTo(1300);assert(audioTestAwardMusic());audioUpdate(millis());serviceTo(1600);selectedAt=millis();beforeN=played.size();beforeFrames=submitted.size();
  uint32_t ticket=0;if(mode=="stop-both")audioStop();else ticket=audioMusicStopFence();step(0);if(ticket)assert(!audioMusicStopFenceReady(ticket));
  if(mode=="cancel-game-epoch"){audioMusicBeginAward(FeatureMusicPart::MajorAward);step(0);}
  serviceTo(1800);if(ticket)assert(audioMusicStopFenceReady(ticket));assert(played.size()==beforeN&&audioMusicDiagnostics().part==FeatureMusicPart::Off);noResurrection=true;
  if(mode=="stop-both"){audioSetGameplayPaused(false);serviceTo(2500);assert(played.size()==beforeN&&audioMusicDiagnostics().part==FeatureMusicPart::Off);}
  else if(mode=="fence-both"){audioSetFeatureMusic(FeatureMusicPart::Off);audioSetGameplayPaused(false);serviceTo(2500);assert(played.size()==beforeN&&audioMusicDiagnostics().part==FeatureMusicPart::Off);}
  else{audioSetGameplayPaused(false);audioSetFeatureMusic(FeatureMusicPart::MajorAward);audioUpdate(millis());auto first=waitNext(beforeN,FeatureMusicPart::MajorAward,bigHash,400);firstAt=played[first].at;firstHash=played[first].hash;assert(openingCount(false,FeatureMusicPart::MajorAward,bigHash)==1);epochIsolated=true;}
 }else if(mode=="explicit-route"){
  audioMusicRoute(FeatureMusicPart::MajorAward,false,true);until(100);assert(played.empty());audioMusicBeginAudition(FeatureMusicPart::MajorAward);step(0);assert(!played.empty()&&played.front().hash==bigHash);until(1000);beforeN=played.size();beforeFrames=submitted.size();audioMusicRoute(FeatureMusicPart::Hold,false,true);until(1300);prefixEqual(submitted,bigPCM);assert(audioMusicDiagnostics().part==FeatureMusicPart::MajorAward);
  audioMusicBeginAudition(FeatureMusicPart::Hold);selectedAt=millis();beforeN=played.size();beforeFrames=submitted.size();step(0);auto first=waitNext(beforeN,FeatureMusicPart::Hold,holdHash,100,false);firstAt=played[first].at;firstHash=played[first].hash;noResurrection=true;
 }else assert(false);
 assert(audioMusicDiagnostics().queuedFrames==submitted.size());
 std::printf("{\"case\":\"%s\",\"pass\":true,\"cache_ready\":%s,\"forced_award_cache_allocation_failures\":%u,\"selection_accepted\":%s,\"selection_at_ms\":%u,\"first_new_submission_at_ms\":%u,\"restart_delay_ms\":%u,\"first_new_chunk_FNV\":%u,\"expected_award_opening_chunk_FNV\":%u,\"expected_hold_opening_chunk_FNV\":%u,\"submissions_before\":%zu,\"submissions_after\":%zu,\"frames_before\":%zu,\"frames_after\":%zu,\"exact_new_PCM_frames_verified\":%zu,\"parked_game_frames\":%zu,\"parked_cursor_exact_continuation\":%s,\"epoch_isolation_verified\":%s,\"no_canceled_preview_resurrection\":%s,\"borrow_hash_checks\":true,\"diagnostic_frames_equal_actual_submissions\":true,\"scope\":\"Actual production frontend+worker+MP3 decoder; controlled two-slot borrowed sink with six-ms deferred stop release; no device/DMA/acoustic claim\"}\n",full.c_str(),initial.awardCacheReady?"true":"false",awardCacheAllocationFailures,accepted?"true":"false",selectedAt,firstAt,firstAt?firstAt-selectedAt:0,firstHash,bigHash,holdHash,beforeN,played.size(),beforeFrames,submitted.size(),verifiedFrames,parkedFrames,parkedExact?"true":"false",epochIsolated?"true":"false",noResurrection?"true":"false");cleanup();return 0;
}

static size_t testDecoderAllocationCount(){return std::count_if(allocations.begin(),allocations.end(),[](const auto&a){return a.second==sizeof(MusicStream);});}
static size_t waitRawNext(size_t before,FeatureMusicPart part,uint32_t hash,uint32_t bound=150){return waitNext(before,part,hash,bound,false);}
int main(int argc,char**argv){
 assert(argc==2);const std::string full=argv[1];denyAward=full.rfind("streamed-",0)==0;assert(denyAward||full.rfind("cached-",0)==0);const auto mode=full.substr(denyAward?9:7);
 audioInit(false);audioSetVolume(26);audioSetMuted(false);awaitYield();assert(audioMusicDiagnostics().ready&&audioMusicDiagnostics().awardCacheReady==!denyAward);refs();delayStop=true;
 const auto bigHash=pcmHash(bigPCM.data(),MusicStream::kFrames),holdHash=pcmHash(holdPCM.data(),MusicStream::kFrames);size_t beforeN=0,first=0;uint32_t selectedAt=0,firstAt=0,firstHash=0,ticket=0;bool primitiveInjection=false,configureFailure=false,unallocatedAck=false,slowRelease=false;
 if(mode=="unallocated-off"){
  assert(!testDecoderAllocationCount());audioMusicRoute(FeatureMusicPart::Off,false,true);step(0);assert(!testDecoderAllocationCount()&&played.empty());ticket=audioMusicStopFence();step(0);assert(audioMusicStopFenceReady(ticket));until(100);assert(!testDecoderAllocationCount()&&played.empty()&&audioMusicDiagnostics().ready);unallocatedAck=true;
  audioMusicBeginAudition(FeatureMusicPart::Hold);selectedAt=millis();step(0);first=waitRawNext(0,FeatureMusicPart::Hold,holdHash);assert(testDecoderAllocationCount()==1);firstAt=played[first].at;firstHash=played[first].hash;
 }else if(mode=="stale-failure"){
  audioMusicBeginAudition(FeatureMusicPart::Hold);audioMusicRoute(FeatureMusicPart::Hold,false,true);step(0);until(500);const auto oldCommand=requestWord.load(),oldAudition=auditionWord.load();assert(!played.empty());
  audioMusicBeginAudition(FeatureMusicPart::BigAward);const auto newCommand=requestWord.load(),newAudition=auditionWord.load();assert(newAudition!=oldAudition);failedCommand(oldCommand,oldAudition);assert(requestWord.load()==newCommand&&auditionWord.load()==newAudition&&audioMusicDiagnostics().ready);primitiveInjection=true;
  selectedAt=millis();beforeN=played.size();step(0);first=waitRawNext(beforeN,FeatureMusicPart::BigAward,bigHash);firstAt=played[first].at;firstHash=played[first].hash;until(millis()+300);auditNewPrefix(first,bigPCM);
 }else if(mode=="configure-failure"){
  audioMusicBeginAudition(FeatureMusicPart::Hold);audioMusicRoute(FeatureMusicPart::Hold,false,true);step(0);until(500);assert(!played.empty());const auto savedBytes=fileBytes;assert(savedBytes);beforeN=played.size();
  fileBytes=0;audioMusicBeginAudition(FeatureMusicPart::Collected);audioMusicRoute(FeatureMusicPart::Collected,false,true);step(0);until(560);assert(requestPart(auditionWord.load())==FeatureMusicPart::Off&&audioMusicDiagnostics().ready&&played.size()==beforeN&&audioMusicDiagnostics().part==FeatureMusicPart::Off);configureFailure=true;
  fileBytes=savedBytes;audioMusicBeginAudition(FeatureMusicPart::Hold);audioMusicRoute(FeatureMusicPart::Hold,false,true);selectedAt=millis();step(0);first=waitRawNext(beforeN,FeatureMusicPart::Hold,holdHash);firstAt=played[first].at;firstHash=played[first].hash;until(millis()+300);auditNewPrefix(first,holdPCM);
 }else if(mode=="late-borrow-release"){
  deferredReleaseMs=80;audioSetGameplayPaused(true);audioUpdate(millis());assert(audioTestAwardMusic());audioUpdate(millis());step(0);serviceTo(1000);assert(!testQueue.empty());selectedAt=millis();beforeN=played.size();assert(audioTestAwardMusic());audioUpdate(millis());step(0);
  serviceTo(selectedAt+40);assert(played.size()==beforeN&&!testQueue.empty());serviceTo(selectedAt+78);assert(played.size()==beforeN&&!testQueue.empty());first=waitNext(beforeN,FeatureMusicPart::BigAward,bigHash);firstAt=played[first].at;firstHash=played[first].hash;assert(firstAt-selectedAt>=80&&firstAt-selectedAt<=100);serviceTo(selectedAt+400);auditNewPrefix(first,bigPCM);slowRelease=true;
 }else assert(false);
 assert(audioMusicDiagnostics().ready&&audioMusicDiagnostics().queuedFrames==submitted.size());
 std::printf("{\"case\":\"%s\",\"pass\":true,\"cached_awards\":%s,\"selected_at_ms\":%u,\"first_submission_at_ms\":%u,\"restart_delay_ms\":%u,\"actual_first_chunk_FNV\":%u,\"expected_hold_opening_chunk_FNV\":%u,\"expected_award_opening_chunk_FNV\":%u,\"submissions_before\":%zu,\"submissions_after\":%zu,\"frames_submitted\":%zu,\"unallocated_off_stop_fence_acknowledged\":%s,\"stale_failure_primitive_injected_not_full_worker_race\":%s,\"actual_configure_zero_byte_failure_injected_then_recovered\":%s,\"eighty_ms_borrow_release_guard_verified\":%s,\"diagnostic_frames_equal_actual_submissions\":true,\"borrow_hash_checks\":true,\"scope\":\"Actual production worker/frontend/decoder plus explicit test-only atomic/helper and fileBytes fault injection; controlled sink, not physical DMA/audio\"}\n",full.c_str(),denyAward?"false":"true",selectedAt,firstAt,firstAt-selectedAt,firstHash,holdHash,bigHash,beforeN,played.size(),submitted.size(),unallocatedAck?"true":"false",primitiveInjection?"true":"false",configureFailure?"true":"false",slowRelease?"true":"false");cleanup();return 0;
}
