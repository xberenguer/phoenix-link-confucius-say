#include "audio_music.h"
#ifdef ARDUINO
#include <M5Unified.h>
#include <SPIFFS.h>
#include <esp_heap_caps.h>
#include <mbedtls/sha256.h>
#include <atomic>
#include <algorithm>
#include <cstring>
#include <new>
#include "music_asset.h"
#include "music_seek_data.h"
#include "collected_music_seek.h"
#include "award_music_seek.h"
#include "music_stream.h"
#include "feature_music_timeline.h"
#include "completion_cache.h"
#include "award_cache.h"
#include "immutable_pcm_loop89.h"
#include "idle_music_output.h"
#include "twin_music_bank39.h"
namespace {
constexpr uint8_t kChannel=6;
MusicStream stream;
// Worker-owned scalar cursor only; immutable PCM stays in flash, never copied.
ImmutablePcmLoop89 twinStream;
// One atomic snapshot binds the requested part to its event identity.
// Equality handles27-bit wrap; no chronological ordering comparison is used.
constexpr uint32_t requestPartBits=5,requestPartMask=7,requestPauseBit=8,requestAuditionBit=16,requestEpochMask=UINT32_MAX>>requestPartBits;
static_assert(unsigned(FeatureMusicPart::TwinFree)<=requestPartMask,"Music parts must fit the command word");
static_assert(std::atomic<uint32_t>::is_always_lock_free,"Music request publication must remain lock-free");
std::atomic<uint32_t> requestWord{0};
// A second lock-free snapshot keeps the preview part and its restart identity
// together, without borrowing bits or events from the parked game's epoch.
constexpr uint32_t auditionPartBits=3,auditionEpochMask=UINT32_MAX>>auditionPartBits;
std::atomic<uint32_t> auditionWord{0};
std::atomic<FeatureMusicPart> currentPart{FeatureMusicPart::Off};
FeatureMusicPart requestPart(uint32_t word){return FeatureMusicPart(word&requestPartMask);}
bool isAwardPart(FeatureMusicPart part){return part==FeatureMusicPart::MajorAward||part==FeatureMusicPart::BigAward;}
bool isFinitePart(FeatureMusicPart part){return isAwardPart(part)||part==FeatureMusicPart::Collected;}
constexpr uint32_t finiteDurationMs(FeatureMusicPart part){
 const uint32_t frames=part==FeatureMusicPart::Collected?feature_music::collectedEndFrame-feature_music::collectedBeginFrame:
  part==FeatureMusicPart::MajorAward?feature_music::majorAwardEndFrame-feature_music::awardBeginFrame:
  part==FeatureMusicPart::BigAward?feature_music::bigAwardEndFrame-feature_music::awardBeginFrame:0;
 return uint32_t((uint64_t(frames)*1000+44099)/44100);
}
std::atomic<uint32_t> gameHoldQueuedFrames{0},gameFiniteTailDurationMs{0};
void publishRequest(FeatureMusicPart part,bool newAward=false);
void publishAudition(FeatureMusicPart part,bool forceRestart);
std::atomic<bool> ready{false},playing{false},fastPoint{false},collectedSourceReady{false},sourceFinished{false};
std::atomic<bool> awardSourceReady{false};
std::atomic<bool> finiteDraining{false};
std::atomic<uint32_t> stopAcknowledged{0};
std::atomic<uint32_t> stopGeneration{0},awardRequestedAt{0},awardStarts{0},awardLastStartDelayMs{0},maxConfigureUs{0};
std::atomic<uint32_t> queuedFrames{0},loops{0},retries{0},underruns{0};
std::atomic<uint32_t> maxPumpUs{0},maxWrapUs{0};
std::atomic<uint32_t> abandonedFiniteTails{0};
std::atomic<uint32_t> rangeBegin{0},rangeEnd{0};
void failedCommand(uint32_t command,uint32_t auditionCommand){
 if(command&requestAuditionBit){
  // A stale decoder failure must not cancel a later preview selection or
  // disable the healthy game source parked behind this audition.
  auto expected=auditionCommand;
  auditionWord.compare_exchange_strong(expected,auditionCommand&~requestPartMask,std::memory_order_release,std::memory_order_relaxed);
 }else{ready=false;publishRequest(FeatureMusicPart::Off);}
}
uint8_t* compressed=nullptr;uint32_t fileBytes=0;
bool holdIndexMatches=false;
int16_t* completionBlock=nullptr;uint32_t completionFNV=0;
int16_t* awardBlock=nullptr;uint32_t awardFNV=0;
bool prepareAwardCache(){
 if(awardBlock)return true;
 if(!awardSourceReady)return false;
 auto* block=static_cast<int16_t*>(heap_caps_malloc(award_cache::storageBytes,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));if(!block)return false;
 if(!award_cache::decode(stream,compressed,fileBytes,block,awardFNV)){heap_caps_free(block);return false;}
 awardBlock=block;return true;
}
bool prepareCompletionCache(){
 if(completionBlock)return audioRegisterCompletion(completionBlock,completion_cache::frames,completionBlock+completion_cache::alignedFrames,completion_cache::scratchFrames);
 if(!collectedSourceReady)return false;
 auto* block=static_cast<int16_t*>(heap_caps_malloc(completion_cache::storageBytes,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));if(!block)return false;
 if(!completion_cache::decode(stream,compressed,fileBytes,block,completionFNV)||!audioRegisterCompletion(block,completion_cache::frames,block+completion_cache::alignedFrames,completion_cache::scratchFrames)){heap_caps_free(block);return false;}
 completionBlock=block;return true;
}
bool twinSourceAvailable39(){
 if constexpr(!twin_music_bank39::enabled)return false;
 else return twin_music_bank39::metadataValid&&!(reinterpret_cast<uintptr_t>(twin_music_bank39::data())&1u);
}
bool configure(FeatureMusicPart part,MusicStream& stream=::stream,ImmutablePcmLoop89& twinStream=::twinStream){
 if(part==FeatureMusicPart::TwinFree){
  if constexpr(!twin_music_bank39::enabled)return false;
  else{
   if(!twinSourceAvailable39()||!twinStream.bind(twin_music_bank39::data(),twin_music_bank39::frames,twin_music_bank39::sampleRate,twin_music_bank39::loopBegin,twin_music_bank39::loopEnd))return false;
   rangeBegin=twin_music_bank39::loopBegin;rangeEnd=twin_music_bank39::loopEnd;
   fastPoint=false;sourceFinished=false;return true;
  }
 }
 if(!stream.init(compressed,fileBytes))return false;
 const bool collected=part==FeatureMusicPart::Collected;
 const bool award=part==FeatureMusicPart::MajorAward||part==FeatureMusicPart::BigAward;
 if(award){
  const uint32_t end=part==FeatureMusicPart::MajorAward?feature_music::majorAwardEndFrame:feature_music::bigAwardEndFrame;
  if(!awardSourceReady||!stream.setOneShotRegion(feature_music::awardBeginFrame,end)||!stream.setLoopSeekPoint(award_music_seek::point))return false;
 }else if(collected){
  if(!collectedSourceReady||!stream.setOneShotRegion(feature_music::collectedBeginFrame,feature_music::collectedEndFrame)||!stream.setLoopSeekPoint(collected_music_seek::point))return false;
 }else{
  if(!stream.setLoopRegion(feature_music::loopBeginFrame,feature_music::loopEndFrame))return false;
  if(holdIndexMatches)stream.setLoopSeekPoint(music_seek::loopPoint);
 }
 rangeBegin=uint32_t(stream.loopBegin());rangeEnd=uint32_t(stream.loopEnd());fastPoint=stream.loopSeekReady();sourceFinished=false;return true;
}
class Sink final:public MusicSink {
 public:unsigned queued()const override{return unsigned(M5.Speaker.isPlaying(kChannel));}
 bool play(const int16_t* data,size_t count,uint32_t rate)override{return M5.Speaker.playRaw(data,count,rate,false,1,kChannel,false);}
} sink;
struct Playback141 {
 MusicStream* decoder=nullptr;ImmutablePcmLoop89 twin;
 IdleMusicOutput idleOutput;
 FeatureMusicPart active=FeatureMusicPart::Off,configured=FeatureMusicPart::Hold;
 bool everQueued=false,cached=false;uint32_t mayRestartAt=0;
 size_t cachedAt=0,cachedEnd=0;uint64_t beforeFrames=0;uint32_t beforeRetries=0,seenAwardEpoch=0;
};
void worker(void*){
 Playback141 game;game.decoder=&::stream;game.twin=::twinStream;
 Playback141 test;test.configured=FeatureMusicPart::Off;
 Playback141* selected=&game;bool selectedTest=false;
 uint32_t seenAuditionCommand=0;
 uint32_t seenStop=stopGeneration.load();
 if(!M5.Speaker.isPlaying(kChannel))stopAcknowledged.store(seenStop,std::memory_order_release);
 for(;;){
  const uint32_t command=requestWord.load(std::memory_order_acquire);
  const bool audition=command&requestAuditionBit,paused=command&requestPauseBit;
  const uint32_t auditionCommand=audition?auditionWord.load(std::memory_order_acquire):0;
  const auto wanted=requestPart(audition?auditionCommand:command);
  const uint32_t epoch=command>>requestPartBits;
  // Global cancellation must be serviced even if the test decoder cannot be
  // allocated or an empty audition context never becomes selectable.
  const uint32_t stop=stopGeneration.load(std::memory_order_acquire);
  if(stop!=seenStop){
   M5.Speaker.stop(kChannel);seenStop=stop;
   for(auto* context:{&game,&test}){context->active=FeatureMusicPart::Off;context->everQueued=context->cached=false;context->idleOutput.clear();context->mayRestartAt=millis()+40;}
   currentPart=FeatureMusicPart::Off;playing=finiteDraining=false;gameFiniteTailDurationMs=0;
  }
  // stop() can borrow a mixer marker until its next service. Acknowledge
  // only after lane6 has actually released every stopped buffer.
  if(!M5.Speaker.isPlaying(kChannel))stopAcknowledged.store(seenStop,std::memory_order_release);
  const bool contextChanged=audition!=selectedTest;
  if(contextChanged){
   selected->idleOutput.park(millis());
   // The speaker borrows PCM. Release the old lane before changing decoders;
   // neither the parked game stream nor its queued buffers are overwritten.
   if(M5.Speaker.isPlaying(kChannel)){selected->idleOutput.clear();vTaskDelay(1);continue;}
   if(audition&&!test.decoder){
    if(wanted==FeatureMusicPart::Off){vTaskDelay(1);continue;}
    void* memory=heap_caps_malloc(sizeof(MusicStream),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if(!memory){failedCommand(command,auditionCommand);vTaskDelay(1);continue;}
    test.decoder=new(memory)MusicStream;
   }
   selected=audition?&test:&game;selectedTest=audition;
   if(audition){test.active=FeatureMusicPart::Off;test.cached=false;test.idleOutput.clear();}
   selected->everQueued=false;
   // A new audition starts at its own command. A returning GAME retains its
   // processed epoch so a coalesced new game award is not swallowed.
   if(audition)seenAuditionCommand=auditionCommand;
  }
  auto& active=selected->active;auto& configured=selected->configured;
  auto& everQueued=selected->everQueued;auto& mayRestartAt=selected->mayRestartAt;
  auto& cached=selected->cached;auto& cachedAt=selected->cachedAt;auto& cachedEnd=selected->cachedEnd;
  auto& beforeFrames=selected->beforeFrames;auto& beforeRetries=selected->beforeRetries;
  auto& seenAwardEpoch=selected->seenAwardEpoch;auto& stream=*selected->decoder;auto& twinStream=selected->twin;
  auto& idleOutput=selected->idleOutput;
  // Publish only the parked/live GAME source. Audition frames and duration
  // must not start or continually extend a game's first-respin wait.
  if(!selectedTest){
   const bool tail=isFinitePart(active)&&(cached?(cachedAt<cachedEnd||sink.queued()):(!stream.finished()||sink.queued()));
   gameFiniteTailDurationMs=tail?finiteDurationMs(active):0;
  }
  currentPart=active;
  if(contextChanged){
   // Diagnostics describe the restored game, not the last menu audition.
   playing=false;
   if(cached){rangeBegin=feature_music::awardBeginFrame;rangeEnd=feature_music::awardBeginFrame+cachedEnd;fastPoint=false;sourceFinished=cachedAt==cachedEnd;finiteDraining=cachedAt<cachedEnd;}
   else if(active==FeatureMusicPart::TwinFree){rangeBegin=twin_music_bank39::loopBegin;rangeEnd=twin_music_bank39::loopEnd;fastPoint=false;sourceFinished=finiteDraining=false;}
   else{rangeBegin=uint32_t(stream.loopBegin());rangeEnd=uint32_t(stream.loopEnd());fastPoint=stream.loopSeekReady();sourceFinished=active!=FeatureMusicPart::Off&&stream.finished();finiteDraining=isFinitePart(active)&&!stream.finished();}
  }
  // An ordinary menu does not publish Off and never restarts a source.
  // Drain borrowed buffers, then retain every decoder/pending/loop cursor.
  if(paused){idleOutput.park(millis());everQueued=false;playing=bool(sink.queued());vTaskDelay(pdMS_TO_TICKS(4));continue;}
  idleOutput.resume(millis());
  if(sink.queued())idleOutput.clear();
  const bool newAward=!selectedTest&&epoch!=seenAwardEpoch;
  if(!selectedTest)seenAwardEpoch=epoch;
  const bool newAudition=selectedTest&&auditionCommand!=seenAuditionCommand;
  if(selectedTest)seenAuditionCommand=auditionCommand;
  // Only the selected game's epoch is consumed here. Preview selections have
  // their own identity; a new game award while auditioning cannot rewind the
  // test or be lost before the game returns.
  if((newAudition||(newAward&&isAwardPart(wanted)))&&active!=FeatureMusicPart::Off){
   M5.Speaker.stop(kChannel);active=FeatureMusicPart::Off;currentPart=active;
   playing=finiteDraining=false;everQueued=cached=false;mayRestartAt=millis()+40;
   idleOutput.clear();
   if(!selectedTest)gameFiniteTailDurationMs=0;
  }
  // Finite streaming sources, including low-memory Collected, retain their
  // tail through ordinary UI changes. Stop/new award events still cancel.
  const bool failedTail=isFinitePart(active)&&active!=wanted&&!sink.queued()&&idleOutput.expired(millis());
  const bool keepTail=!failedTail&&(cached?(cachedAt<cachedEnd||sink.queued()):
   (isFinitePart(active)&&(!stream.finished()||sink.queued())));
  if(active!=FeatureMusicPart::Off&&active!=wanted&&!keepTail){
   // Failure releases only an idle, obsolete source. It is not audible EOF.
   if(failedTail){++abandonedFiniteTails;sourceFinished=false;}
   M5.Speaker.stop(kChannel);active=FeatureMusicPart::Off;currentPart=active;
   playing=finiteDraining=false;everQueued=cached=false;idleOutput.clear();
   mayRestartAt=millis()+40;if(!selectedTest)gameFiniteTailDurationMs=0;
  }
  if(wanted==FeatureMusicPart::Off&&active==FeatureMusicPart::Off){
   vTaskDelay(pdMS_TO_TICKS(4));continue;
  }
  if(active==FeatureMusicPart::Off){
   if(M5.Speaker.isPlaying(kChannel)||int32_t(millis()-mayRestartAt)<0){vTaskDelay(1);continue;}
   cached=awardBlock&&(wanted==FeatureMusicPart::MajorAward||wanted==FeatureMusicPart::BigAward);
   if(!cached&&configured!=wanted){
    const uint32_t began=micros();
    configured=FeatureMusicPart::Off; // configure may mutate before failing.
    if(!configure(wanted,stream,twinStream)){failedCommand(command,auditionCommand);vTaskDelay(1);continue;}
    const uint32_t used=micros()-began;if(used>maxConfigureUs)maxConfigureUs=used;
    configured=wanted;beforeFrames=beforeRetries=0;
   }
   if(requestWord.load(std::memory_order_acquire)!=command||
      (selectedTest&&auditionWord.load(std::memory_order_acquire)!=auditionCommand)||
      stopGeneration.load(std::memory_order_acquire)!=seenStop)continue;
   if(cached){
    cachedAt=0;cachedEnd=(wanted==FeatureMusicPart::MajorAward?feature_music::majorAwardEndFrame:feature_music::bigAwardEndFrame)-feature_music::awardBeginFrame;
    rangeBegin=feature_music::awardBeginFrame;rangeEnd=feature_music::awardBeginFrame+cachedEnd;finiteDraining=true;
   }else{
    if(!(wanted==FeatureMusicPart::TwinFree?twinStream.restart():stream.restart())){configured=FeatureMusicPart::Off;failedCommand(command,auditionCommand);vTaskDelay(1);continue;}
    if(wanted==FeatureMusicPart::TwinFree){
     rangeBegin=twin_music_bank39::loopBegin;rangeEnd=twin_music_bank39::loopEnd;fastPoint=false;
    }
    // MP3 restart preserves cumulative counters; PCM-loop restart resets them.
    // Snapshot either adapter so a replay never recounts prior submissions.
    beforeFrames=wanted==FeatureMusicPart::TwinFree?twinStream.framesQueued():stream.framesQueued();
    beforeRetries=wanted==FeatureMusicPart::TwinFree?twinStream.retries():stream.retries();
    finiteDraining=isFinitePart(wanted);
   }
   active=wanted;currentPart=active;sourceFinished=false;
   idleOutput.clear();
  }
  // Decoder setup/restart can take time. A newer selection or explicit stop
  // must be observed before the first PCM of this captured command is queued.
  if(requestWord.load(std::memory_order_acquire)!=command||
     (selectedTest&&auditionWord.load(std::memory_order_acquire)!=auditionCommand)||
     stopGeneration.load(std::memory_order_acquire)!=seenStop)continue;
  if(cached){
   if(everQueued&&!sink.queued()){if(cachedAt<cachedEnd)++underruns;everQueued=false;}
   if(cachedAt<cachedEnd&&sink.queued()<2){
    const size_t count=std::min(size_t(MusicStream::kFrames),cachedEnd-cachedAt);
    if(sink.play(awardBlock+cachedAt,count,44100)){
     if(!cachedAt){++awardStarts;awardLastStartDelayMs=millis()-awardRequestedAt.load();}
     cachedAt+=count;queuedFrames+=count;everQueued=true;
     idleOutput.clear();
    }else{++retries;if(!sink.queued())idleOutput.reject(millis());}
   }
   sourceFinished=cachedAt==cachedEnd;playing=bool(sink.queued());finiteDraining=cachedAt<cachedEnd||sink.queued();
   vTaskDelay(pdMS_TO_TICKS(2));continue;
  }
  if(active==FeatureMusicPart::TwinFree){
   if(everQueued&&!sink.queued()){++underruns;everQueued=false;}
   const uint32_t beforeLoops=twinStream.loops(),started=micros();
   const bool pumped=twinStream.pump(sink);const uint32_t elapsed=micros()-started;
   if(elapsed>maxPumpUs.load(std::memory_order_relaxed))maxPumpUs.store(elapsed,std::memory_order_relaxed);
   if(twinStream.loops()!=beforeLoops&&elapsed>maxWrapUs.load(std::memory_order_relaxed))maxWrapUs.store(elapsed,std::memory_order_relaxed);
   queuedFrames+=uint32_t(twinStream.framesQueued()-beforeFrames);retries+=twinStream.retries()-beforeRetries;loops+=twinStream.loops()-beforeLoops;
   beforeFrames=twinStream.framesQueued();beforeRetries=twinStream.retries();
   if(pumped)everQueued=true;
   playing=bool(sink.queued());sourceFinished=false;finiteDraining=false;
   vTaskDelay(pdMS_TO_TICKS(2));continue;
  }
  if(everQueued&&!sink.queued()){if(!stream.finished())++underruns;everQueued=false;}
  const uint32_t beforeLoops=stream.loops(),started=micros();const bool pumped=stream.pump(sink);const uint32_t elapsed=micros()-started;
  // Only this worker writes the peaks; main reads atomics for diagnostics.
  if(elapsed>maxPumpUs.load(std::memory_order_relaxed))maxPumpUs.store(elapsed,std::memory_order_relaxed);
  if(stream.loops()!=beforeLoops&&elapsed>maxWrapUs.load(std::memory_order_relaxed))maxWrapUs.store(elapsed,std::memory_order_relaxed);
  // Counters remain cumulative even when a new program reinitializes the
  // decoder. A finite source draining normally is not an underrun.
  const uint32_t newlyQueued=uint32_t(stream.framesQueued()-beforeFrames);queuedFrames+=newlyQueued;
  if(active==FeatureMusicPart::Hold&&!selectedTest)gameHoldQueuedFrames+=newlyQueued;
  const uint32_t rejected=stream.retries()-beforeRetries;
  retries+=rejected;loops+=stream.loops()-beforeLoops;
  beforeFrames=stream.framesQueued();beforeRetries=stream.retries();
  if(pumped){playing=true;everQueued=true;idleOutput.clear();}
  else if(rejected&&!sink.queued())idleOutput.reject(millis());
  sourceFinished=stream.finished();finiteDraining=isFinitePart(active)&&(!stream.finished()||sink.queued());if(stream.finished()&&!sink.queued())playing=false;
  vTaskDelay(pdMS_TO_TICKS(2));
 }
}
}
bool audioMusicInit(){
 if(ready)return true;
 // Never format storage on boot. A missing/mismatched asset disables music
 // while the local game and financial checkpoint continue normally.
 if(!SPIFFS.begin(false))return false;auto file=SPIFFS.open("/feature_music.mp3","r");if(!file||file.size()!=music_asset::bytes)return false;
 compressed=static_cast<uint8_t*>(heap_caps_malloc(music_asset::bytes,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));if(!compressed)return false;
 size_t read=0;while(read<music_asset::bytes){const size_t n=file.read(compressed+read,music_asset::bytes-read);if(!n)break;read+=n;}file.close();
 uint8_t hash[32];if(read!=music_asset::bytes||mbedtls_sha256_ret(compressed,read,hash,0)||memcmp(hash,music_asset::sha256,32)||!stream.init(compressed,read)||!stream.setLoopRegion(feature_music::loopBeginFrame,feature_music::loopEndFrame)){stream.close();heap_caps_free(compressed);compressed=nullptr;return false;}
 // A stale generated index must never seek into a different encoded file.
 // The verified legacy path remains available if its identity does not match.
 holdIndexMatches=read==music_seek::sourceBytes&&!memcmp(hash,music_seek::sha256,32);if(holdIndexMatches)stream.setLoopSeekPoint(music_seek::loopPoint);
 collectedSourceReady=read==collected_music_seek::sourceBytes&&!memcmp(hash,collected_music_seek::sha256,32);
 awardSourceReady=read==award_music_seek::sourceBytes&&!memcmp(hash,award_music_seek::sha256,32);
 fileBytes=read;
 // Decode once, before this stream has a worker/speaker consumer. The
 // independent finite voice can keep its tail while Hold music restarts.
 prepareCompletionCache();
 prepareAwardCache();
 if(!configure(FeatureMusicPart::Hold)){stream.close();heap_caps_free(compressed);compressed=nullptr;fileBytes=0;return false;}
 M5.Speaker.setChannelVolume(kChannel,0);
 if(xTaskCreatePinnedToCore(worker,"phoenix-music",8192,nullptr,2,nullptr,0)!=pdPASS){stream.close();heap_caps_free(compressed);compressed=nullptr;fileBytes=0;return false;}
 ready=true;return true;
}
namespace {
void publishAudition(FeatureMusicPart part,bool forceRestart){
 uint32_t previous=auditionWord.load(std::memory_order_relaxed);
 for(;;){
  if(!forceRestart&&requestPart(previous)==part)return;
  const uint32_t epoch=((previous>>auditionPartBits)+1)&auditionEpochMask;
  const uint32_t next=(epoch<<auditionPartBits)|uint32_t(part);
  if(auditionWord.compare_exchange_weak(previous,next,std::memory_order_release,std::memory_order_relaxed))return;
 }
}
void publishRequest(FeatureMusicPart part,bool newAward){
 uint32_t previous=requestWord.load(std::memory_order_relaxed);
 for(;;){
  const uint32_t epoch=((previous>>requestPartBits)+unsigned(newAward))&requestEpochMask;
  const uint32_t next=(epoch<<requestPartBits)|(previous&(requestPauseBit|requestAuditionBit))|uint32_t(part);
  if(isAwardPart(part)&&(newAward||part!=requestPart(previous)))awardRequestedAt=millis();
  if(requestWord.compare_exchange_weak(previous,next,std::memory_order_release,std::memory_order_relaxed))return;
 }
}
}
void audioMusicRequest(FeatureMusicPart part){
 const bool award=isAwardPart(part);
 const auto wanted=ready&&(part!=FeatureMusicPart::Collected||collectedSourceReady)&&(!award||awardSourceReady)&&(part!=FeatureMusicPart::TwinFree||twinSourceAvailable39())?part:FeatureMusicPart::Off;
 publishRequest(wanted);
}
void audioMusicRoute(FeatureMusicPart part,bool paused,bool audition){
 uint32_t previous=requestWord.load(std::memory_order_relaxed);
 // Routing never creates a preview event. In particular, stale frontend
 // assertions after stop/failure cannot resurrect a cancelled audition.
 for(;;){
  const uint32_t next=(previous&~uint32_t(31))|uint32_t(part)|(paused?requestPauseBit:0)|(audition?requestAuditionBit:0);
  if(requestWord.compare_exchange_weak(previous,next,std::memory_order_release,std::memory_order_relaxed))return;
 }
}
void audioMusicBeginAudition(FeatureMusicPart part){
 const bool award=isAwardPart(part);
 const auto wanted=ready&&(part!=FeatureMusicPart::Collected||collectedSourceReady)&&(!award||awardSourceReady)&&(part!=FeatureMusicPart::TwinFree||twinSourceAvailable39())?part:FeatureMusicPart::Off;
 publishAudition(wanted,true);
}
void audioMusicBeginAward(FeatureMusicPart part){
 if(!isAwardPart(part)){audioMusicRequest(part);return;}
 if(!ready||!awardSourceReady){publishRequest(FeatureMusicPart::Off);return;}
 publishRequest(part,true);
}
uint32_t audioMusicStopFence(){publishAudition(FeatureMusicPart::Off,false);publishRequest(FeatureMusicPart::Off);return stopGeneration.fetch_add(1,std::memory_order_release)+1;}
bool audioMusicStopFenceReady(uint32_t ticket){return !M5.Speaker.isPlaying(kChannel)&&(!ready.load()||stopAcknowledged.load(std::memory_order_acquire)==ticket);}
void audioMusicStop(){(void)audioMusicStopFence();}
void audioMusicVolume(uint8_t value){M5.Speaker.setChannelVolume(kChannel,value);}
uint32_t audioMusicGameHoldFramesQueued(){return gameHoldQueuedFrames.load();}
uint32_t audioMusicGameFiniteTailDurationMs(){return gameFiniteTailDurationMs.load();}
MusicDiagnostics audioMusicDiagnostics(){return {ready.load(),requestPart(requestWord.load())!=FeatureMusicPart::Off,playing.load(),fileBytes,queuedFrames.load(),loops.load(),retries.load(),underruns.load(),rangeBegin.load(),rangeEnd.load(),fastPoint.load(),maxPumpUs.load(),maxWrapUs.load(),currentPart.load(),collectedSourceReady.load(),sourceFinished.load(),audioCompletionReady(),completionBlock?uint32_t(completion_cache::frames):0,completionBlock?uint32_t(completion_cache::storageBytes):0,completionFNV,awardSourceReady.load(),awardBlock!=nullptr,finiteDraining.load(),awardBlock?uint32_t(award_cache::storageBytes):0,awardFNV,awardStarts.load(),awardLastStartDelayMs.load(),maxConfigureUs.load(),
twin_music_bank39::rootAcceptedForDevice,ready.load()&&twinSourceAvailable39(),currentPart.load()==FeatureMusicPart::TwinFree,twin_music_bank39::hostReviewEnabled,
twin_music_bank39::sampleRate,twin_music_bank39::frames,twin_music_bank39::pcmBytes,twin_music_bank39::loopBegin,twin_music_bank39::loopEnd,twin_music_bank39::pcmFNV1a,0,abandonedFiniteTails.load()};}
#else
bool audioMusicInit(){return false;}
void audioMusicRequest(FeatureMusicPart){}
void audioMusicRoute(FeatureMusicPart,bool,bool){}
void audioMusicBeginAudition(FeatureMusicPart){}
void audioMusicBeginAward(FeatureMusicPart){}
void audioMusicStop(){}
uint32_t audioMusicStopFence(){return 0;}
bool audioMusicStopFenceReady(uint32_t){return true;}
void audioMusicVolume(uint8_t){}
uint32_t audioMusicGameHoldFramesQueued(){return 0;}
uint32_t audioMusicGameFiniteTailDurationMs(){return 0;}
MusicDiagnostics audioMusicDiagnostics(){return {};}
#endif
