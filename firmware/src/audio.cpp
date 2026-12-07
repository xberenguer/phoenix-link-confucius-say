#include "audio.h"
#include "audio_music.h"
#include <M5Unified.h>
#include <algorithm>

namespace {
constexpr size_t kCueCount = static_cast<size_t>(AudioCue::Count);
struct Clip {
  const int16_t* samples = nullptr;
  size_t count = 0;
  uint32_t rate = 16000;
};
Clip clips[kCueCount];
bool muted = false, available = false,gameplayPaused141=false;
bool landingsEnabled = true;
uint8_t volume = 26;
constexpr uint8_t kVolumePreviewChannel = 0;
bool volumePreviewActive = false;
uint8_t gainMagnification = 0;
AudioDiagnostics diagnostics = {0, 0, 0, AudioCue::Count, AudioResult::None, 0, 0, 0, 0};
constexpr size_t kPendingCapacity=4;
struct Pending { AudioCue cue;uint32_t offset=0; };
Pending pending[2][kPendingCapacity];
uint8_t pendingCount[2]={};
bool protectedOutputFailing[2]={};
uint32_t protectedOutputFailureAt[2]={};
constexpr uint32_t kProtectedOutputFailureMs=3000;
uint32_t clockMs=0;
uint8_t stopVoice=0,phoenixVoice=0;
constexpr uint8_t kLandingCapacity=8;
constexpr uint32_t kLandingSpacingMs=140;
struct Landing {AudioCue cue;uint32_t at,impact;bool timed;};
Landing landingPending[kLandingCapacity]={};
AudioLandingTiming landingTiming={};
uint8_t landingPendingCount=0;
uint32_t lastLandingAt=0;
bool landingHasPlayed=false;
// A ready but idle output may still reject playRaw. Do not make the UI wait
// forever on such a queue. A genuinely occupied finite voice is not a failure.
bool landingOutputFailing=false;
uint32_t landingOutputFailureAt=0;
constexpr uint32_t kLandingOutputFailureMs=3000;
FeatureMusicPart featureMusicScope=FeatureMusicPart::Off;
FeatureMusicPart musicTestPart=FeatureMusicPart::Hold;
uint32_t musicTestUntil=0,musicSuppressUntil=0,musicClock=0;
uint8_t musicLevel=0;
uint8_t musicFadeLevel=180;
uint16_t musicGainQ8=0;
bool musicTesting=false,musicSuppressed=false;
bool jingleAudition=false;
int16_t* completionScratch=nullptr;size_t completionScratchFrames=0;
bool completionActive=false,completionDelivered=false;uint32_t completionElapsed=0;
// A queued fade prefix lends scratch until voice4 releases it. Its immutable
// source remainder owns the lane ahead of newer cues, including queue retries.
struct CompletionTail {const int16_t* samples=nullptr;size_t frames=0;bool pending=false,failing=false;uint32_t failureAt=0;};
CompletionTail completionTail;
constexpr size_t kCompletionFadeFrames=44100*4/1000;
bool completionFencePending=false;uint32_t completionFenceTicket=0,completionClock=0,completionFenceElapsed=0;
struct EntryWindow {
 AudioCue cue=AudioCue::Count;
 bool active=false,timeline=false,delivered=false,voice=false,refresh=false,tailPending=false,cancelled=false,failing=false,presentation=false;
 uint32_t elapsed=0,anchor=0,tailOffset=0,failureAt=0;
};
EntryWindow entry;
struct PresentationWindowState {
 uint64_t action=0;uint32_t elapsed=0;uint8_t unit=0;
 bool known=false,retired=false;
};
PresentationWindowState presentationWindow;
// Only voice4 borrows this prefix, and it is never rewritten until that
// voice is idle. The rest remains the immutable registered source PCM.
alignas(4) int16_t entryRamp[192]{};
void parkEntry(){
 if(!entry.active)return;
 if(entry.voice&&available)M5.Speaker.stop(4);
 entry.voice=entry.tailPending=entry.delivered=false;entry.refresh=true;
}
void quietEntry(){
 if(entry.active&&!entry.timeline){entry.timeline=true;entry.anchor=entry.elapsed;}
 parkEntry();
}
void closeEntry(){
 if(entry.presentation&&presentationWindow.known)presentationWindow.retired=true;
 if(entry.voice&&available)M5.Speaker.stop(4);
 entry=EntryWindow{};
}
void cancelEntry(){parkEntry();if(entry.active){entry.cancelled=true;if(entry.presentation)presentationWindow.retired=true;}}
void entryOutputFailure(){
 if(!entry.failing){entry.failing=true;entry.failureAt=entry.elapsed;}
 else if(uint32_t(entry.elapsed-entry.failureAt)>=3000){
  cancelEntry();++diagnostics.attempts;++diagnostics.failed;
  diagnostics.lastCue=entry.cue;diagnostics.lastResult=AudioResult::QueueRejected;
 }
}
void clearLandings(){diagnostics.pending-=landingPendingCount;landingPendingCount=0;landingHasPlayed=false;landingOutputFailing=false;}
void clearPending(){completionTail={};pendingCount[0]=pendingCount[1]=0;protectedOutputFailing[0]=protectedOutputFailing[1]=false;landingPendingCount=0;landingHasPlayed=false;landingOutputFailing=false;diagnostics.pending=0;}

void applyOutputVolume() {
  M5.Speaker.setVolume(muted ? 0 : volumePreviewActive ? 255 : volume);
}

void finishVolumePreview() {
  if (!volumePreviewActive) return;
  volumePreviewActive = false;
  applyOutputVolume();
  if (M5.Speaker.isPlaying(kVolumePreviewChannel)) M5.Speaker.stop(kVolumePreviewChannel);
}

void pumpCompletionTail(){
 if(!completionTail.pending||!available||muted||musicTesting||musicSuppressed)return;
 if(M5.Speaker.isPlaying(4)>=2){completionTail.failing=false;return;}
 finishVolumePreview();M5.Speaker.setChannelVolume(4,180);
 if(M5.Speaker.playRaw(completionTail.samples,completionTail.frames,44100,false,1,4,false)){
  ++diagnostics.hardwareQueued;completionTail={};return;
 }
 // A genuinely occupied finite prefix is not an output failure. Retry the
 // same immutable remainder, never rewind or rewrite borrowed fade storage.
 if(M5.Speaker.isPlaying(4)){completionTail.failing=false;return;}
 const uint32_t now=::millis();
 if(!completionTail.failing){completionTail.failing=true;completionTail.failureAt=now;}
 else if(uint32_t(now-completionTail.failureAt)>=3000){
  completionTail={};++diagnostics.failed;diagnostics.lastCue=AudioCue::CollectedComplete;diagnostics.lastResult=AudioResult::QueueRejected;
 }
}
void interruptCuePlayback(bool preserveCompletion = false) {
  // The visual window still owns the completion. Its next update can resume
  // from the current offset after mute or an audition interrupts the speaker.
  completionDelivered = false;
  if(!preserveCompletion)completionFencePending = false;
  parkEntry();
  jingleAudition=false;
  finishVolumePreview();
  clearPending();
  if (available) for (uint8_t channel = 0; channel < 8; ++channel) {
    if (channel != 6) M5.Speaker.stop(channel);
  }
}

uint8_t channelFor(AudioCue cue) {
  switch (cue) {
    case AudioCue::SpinClick:
    case AudioCue::ReelSpin:
    case AudioCue::Selection: return 0;
    case AudioCue::VolumePreview: return kVolumePreviewChannel;
    case AudioCue::ReelStop:
    case AudioCue::PhoenixLand:
    case AudioCue::PhoenixFollow:
    case AudioCue::PhoenixThird: return 5;
    case AudioCue::Button: return 2;
    case AudioCue::Win:
    case AudioCue::CountUp: return 3;
    case AudioCue::CoinRain: return 3;
    default: return 4;
  }
}
bool isSpin(AudioCue cue) {
  return cue == AudioCue::ReelSpin || cue == AudioCue::SpinClick;
}
bool isLanding(AudioCue cue) {
  return cue == AudioCue::ReelStop || cue == AudioCue::PhoenixLand || cue == AudioCue::PhoenixFollow || cue == AudioCue::PhoenixThird;
}
bool finish(AudioResult result) {
  diagnostics.lastResult = result;
  if (result == AudioResult::Accepted || result == AudioResult::Deferred) { ++diagnostics.accepted; return true; }
  ++diagnostics.failed;
  return false;
}
bool queueNative(AudioCue cue,uint32_t repeat,bool replace,uint32_t offset=0,bool presentationLane=false) {
  const Clip&clip=clips[static_cast<size_t>(cue)];
  if(offset>=clip.count)return false;
  const int16_t* samples=clip.samples+offset;const size_t count=clip.count-offset;
  uint8_t channel=presentationLane?4:channelFor(cue);
  if(isLanding(cue)){
    // Longer clean Phoenix flourishes need more than two voices when
    // consecutive columns arrive170ms apart. Share the four finite landing
    // channels without replacing any audible tail or using the music lane.
    const uint8_t voices[4]={uint8_t(cue==AudioCue::ReelStop?1:5),uint8_t(cue==AudioCue::ReelStop?2:7),uint8_t(cue==AudioCue::ReelStop?5:1),uint8_t(cue==AudioCue::ReelStop?7:2)};
    const uint8_t count=4;
    uint8_t& next=cue==AudioCue::ReelStop?stopVoice:phoenixVoice;bool found=false;
    for(uint8_t i=0;i<count;++i){const uint8_t at=(next+i)%count,c=voices[at];if(!M5.Speaker.isPlaying(c)){channel=c;next=(at+1)%count;found=true;break;}}
    if(!found)return false; // coalesce excess arrivals, never truncate a voice.
    replace=false;
  }
  if(channel==4&&(completionTail.pending||entry.tailPending))return false;
  if(cue==AudioCue::CollectedComplete&&offset){
    if(!completionScratch||completionScratchFrames<std::min(count,kCompletionFadeFrames))return false;
    if(completionScratchFrames<count){
      if(repeat!=1||M5.Speaker.isPlaying(4))return false;
      // Keep a normal stream quantum in the first packet. A fade-only4ms
      // packet gives the mixer less runway if main is preempted between calls.
      const size_t prefix=std::min(count,completionScratchFrames&~size_t(1));
      const size_t fade=std::min(prefix,kCompletionFadeFrames);
      std::copy(samples,samples+prefix,completionScratch);
      for(size_t i=0;i<fade;++i)completionScratch[i]=int16_t(int32_t(completionScratch[i])*int32_t(i)/int32_t(std::max(size_t(1),fade-1)));
      finishVolumePreview();M5.Speaker.setChannelVolume(4,180);
      if(!M5.Speaker.playRaw(completionScratch,prefix,clip.rate,false,1,4,false))return false;
      ++diagnostics.hardwareQueued;entry.voice=false;jingleAudition=false;
      completionTail={samples+prefix,count-prefix,true,false,0};pumpCompletionTail();return true;
    }
    // Only entered with protected voice4 idle. A pending tail carries its
    // offset, so scratch is never rewritten while an old tail is sounding.
    std::copy(samples,samples+count,completionScratch);
    const size_t fade=std::min(count,size_t(clip.rate*4/1000));
    for(size_t i=0;i<fade;++i)completionScratch[i]=int16_t(int32_t(completionScratch[i])*int32_t(i)/int32_t(std::max(size_t(1),fade-1)));
    samples=completionScratch;
  }
  // Match the previous180/255 streamed-lane level without changing the
  // original PCM. Other protected stingers retain their full channel gain.
  if(channel==4)M5.Speaker.setChannelVolume(4,cue==AudioCue::CollectedComplete?180:255);
  const bool preview=cue==AudioCue::VolumePreview;
  if(preview){
    if(completionTail.pending||entry.tailPending){finishVolumePreview();return false;}
    // The startup click uses fixed loudness. Never boost a voice already
    // playing on another channel when an audition is active.
    for(uint8_t other=1;other<8;++other){
      if(M5.Speaker.isPlaying(other)){finishVolumePreview();return false;}
    }
    volumePreviewActive=true;
    applyOutputVolume();
  }else finishVolumePreview();
  const uint32_t submittedAt=micros();
  const bool priorVoice4=channel==4&&M5.Speaker.isPlaying(4);
  const bool queued=M5.Speaker.playRaw(samples,count,clip.rate,false,repeat,channel,replace);
  if(queued&&channel==4&&!priorVoice4){entry.voice=false;jingleAudition=false;}
  if(preview&&!queued)finishVolumePreview();
  if(isLanding(cue))landingTiming.maxSubmitUs=std::max(landingTiming.maxSubmitUs,uint32_t(micros()-submittedAt));
  if(queued)++diagnostics.hardwareQueued;
  return queued;
}

void pumpProtectedCue(uint8_t queue, bool cashInOnly = false) {
  if (!pendingCount[queue] || M5.Speaker.isPlaying(queue + 3) || (queue==1&&(completionTail.pending||entry.tailPending))) {
    protectedOutputFailing[queue]=false;return;
  }
  // A busy finite voice may take as long as its actual source needs. Only
  // repeated submissions refused by an idle output start this fault clock.
  // After expiry, try each later eligible cue before reporting it failed:
  // a cue-specific refusal must not silence the whole protected FIFO.
  for(unsigned checked=0;pendingCount[queue]&&checked<kPendingCapacity;++checked){
    auto* const first=pending[queue];
    auto* const end=first+pendingCount[queue];
    auto* const next=cashInOnly
        ?std::find_if(first,end,[](const Pending& entry){return entry.cue==AudioCue::CashIn;})
        :first;
    if(next==end){protectedOutputFailing[queue]=false;return;}
    const bool queued=queueNative(next->cue,1,false,next->offset);
    if(!queued){
      const auto faultNow=::millis();
      if(!protectedOutputFailing[queue]){
        protectedOutputFailing[queue]=true;protectedOutputFailureAt[queue]=faultNow;return;
      }
      if(uint32_t(faultNow-protectedOutputFailureAt[queue])<kProtectedOutputFailureMs)return;
      ++diagnostics.attempts;++diagnostics.failed;
      diagnostics.lastCue=next->cue;diagnostics.lastResult=AudioResult::QueueRejected;
    }
    std::move(next+1,end,next);--pendingCount[queue];--diagnostics.pending;
    if(queued){protectedOutputFailing[queue]=false;return;}
  }
  if(!pendingCount[queue])protectedOutputFailing[queue]=false;
}

void pumpExclusiveCompletion(uint32_t nowMs);
void popLanding(){
 for(uint8_t i=1;i<landingPendingCount;++i)landingPending[i-1]=landingPending[i];
 --landingPendingCount;--diagnostics.pending;
}
void pumpLandings(uint32_t nowMs){
 if(!available||muted||!landingPendingCount||
    (!landingPending[0].timed&&landingHasPlayed&&uint32_t(nowMs-lastLandingAt)<kLandingSpacingMs))return;
 // At most one accepted sound, or the bounded queue's failed heads, per poll.
 // After an idle-output fault, still attempt each next head before discarding
 // it: a cue-specific rejection must not lose a later playable sound.
 for(unsigned checked=0;landingPendingCount&&checked<kLandingCapacity;++checked){
  const auto next=landingPending[0];
  if(queueNative(next.cue,1,false)){
   ++landingTiming.events;
   landingTiming.maxQueueMs=std::max(landingTiming.maxQueueMs,uint32_t(nowMs-next.at));
   landingTiming.maxLateMs=std::max(landingTiming.maxLateMs,uint32_t(nowMs-next.impact));
   popLanding();lastLandingAt=nowMs;landingHasPlayed=true;landingOutputFailing=false;
   return;
  }
  bool idle=false;
  for(uint8_t channel:{1,2,5,7})if(!M5.Speaker.isPlaying(channel)){idle=true;break;}
  if(!idle){landingOutputFailing=false;return;}
  // Native wall time also works before the first audioUpdate. A timed UI
  // arrival may use its parked game clock and must not anchor this deadline.
  const uint32_t faultNow=::millis();
  if(!landingOutputFailing){landingOutputFailing=true;landingOutputFailureAt=faultNow;return;}
  if(uint32_t(faultNow-landingOutputFailureAt)<kLandingOutputFailureMs)return;
  ++diagnostics.attempts;++diagnostics.failed;
  diagnostics.lastCue=next.cue;diagnostics.lastResult=AudioResult::QueueRejected;
  popLanding(); // explicitly failed, never counted as a hardware submission
 }
 if(!landingPendingCount)landingOutputFailing=false;
}
bool play(AudioCue cue, uint32_t repeat, bool orderedLanding=false,uint32_t offset=0,
          bool timed=false,uint32_t at=0,uint32_t impact=0) {
  ++diagnostics.attempts;
  diagnostics.lastCue = cue;
  const size_t index = static_cast<size_t>(cue);
  if (index >= kCueCount) return finish(AudioResult::InvalidCue);
  if (!available) return finish(AudioResult::NotReady);
  if (muted) return finish(AudioResult::Muted);
  if (isSpin(cue) || (isLanding(cue) && !landingsEnabled))
    return finish(AudioResult::Disabled);
  const Clip& clip = clips[index];
  if (!clip.samples || !clip.count||offset>=clip.count) return finish(AudioResult::MissingClip);
  if(orderedLanding){
    if(!isLanding(cue))return finish(AudioResult::InvalidCue);
    if(landingPendingCount>=kLandingCapacity)return finish(AudioResult::QueueRejected);
    landingPending[landingPendingCount++]={cue,timed?at:clockMs,timed?impact:clockMs,timed};
    ++diagnostics.pending;++diagnostics.deferred;
    return finish(AudioResult::Deferred);
  }
  const auto channel=channelFor(cue);
  // Finite win/bonus cues finish naturally. A later event enters a
  // bounded FIFO, instead of always replacing the audible current stinger.
  if((channel==3||channel==4) && (M5.Speaker.isPlaying(channel)||pendingCount[channel-3]||(channel==4&&(completionTail.pending||entry.tailPending)))) {
    const auto q=channel-3;
    if(pendingCount[q]>=kPendingCapacity)return finish(AudioResult::QueueRejected);
    pending[q][pendingCount[q]++]={cue,offset};++diagnostics.deferred;++diagnostics.pending;
    return finish(AudioResult::Deferred);
  }
  return finish(queueNative(cue,repeat,channel<3,offset)?AudioResult::Accepted:AudioResult::QueueRejected);
}
void pumpExclusiveCompletion(uint32_t nowMs){
 if(!completionFencePending||!available||muted||gameplayPaused141||musicTesting||musicSuppressed||!audioCompletionReady())return;
 const auto& clip=clips[static_cast<size_t>(AudioCue::CollectedComplete)];
 const uint64_t elapsed=uint64_t(completionFenceElapsed)+uint32_t(nowMs-completionClock);
 const uint64_t offset=elapsed*clip.rate/1000;
 if(offset>=clip.count){completionDelivered=true;completionFencePending=false;return;}
 if(!audioMusicStopFenceReady(completionFenceTicket)||M5.Speaker.isPlaying(4)||pendingCount[1]||completionTail.pending||entry.tailPending)return;
 // Do not put this clocked tail behind a busy voice: its offset would become
 // stale. Retry without blocking; preserve every older protected stinger.
 if(play(AudioCue::CollectedComplete,1,false,uint32_t(offset))){completionDelivered=true;completionFencePending=false;}
}
void pumpEntry(bool published=false){
 if(!entry.active||entry.cancelled||entry.refresh||!available||muted||!volume||gameplayPaused141||musicTesting||musicSuppressed)return;
 const auto& clip=clips[static_cast<size_t>(entry.cue)];
 // A fixed-clock presentation may not retry an old unsubmitted tail from
 // audioUpdate before fresh UI elapsed. Wait for the borrowed ramp to be
 // released, then reconstruct only the current remaining source position.
 if(entry.tailPending&&entry.presentation){
  if(!published)return;
  const uint64_t current=uint64_t(entry.elapsed)*clip.rate/1000;
  if(current>entry.tailOffset){
   if(M5.Speaker.isPlaying(4))return;
   entry.tailPending=entry.delivered=entry.voice=false;
  }
 }
 if(entry.tailPending){
  if(M5.Speaker.isPlaying(4)>=2)return;
  if(M5.Speaker.playRaw(clip.samples+entry.tailOffset,clip.count-entry.tailOffset,clip.rate,false,1,4,false)){
   ++diagnostics.hardwareQueued;entry.tailPending=entry.failing=false;
  }else entryOutputFailure();
  return;
 }
 // Only a fresh UI publication may anchor/reposition a source. A stale
 // elapsed value from before a long queue stall must never skip its intro.
 if(!published)return;
 if(entry.delivered||completionFencePending||pendingCount[1]||completionTail.pending||M5.Speaker.isPlaying(4))return;
 const uint64_t offset=entry.timeline?uint64_t(entry.elapsed-entry.anchor)*clip.rate/1000:0;
 if(offset>=clip.count){entry.delivered=true;return;}
 if(!offset){
  if(!queueNative(entry.cue,1,false,0,entry.presentation)){entryOutputFailure();return;}
  entry.failing=false;
 }else{
  const size_t count=clip.count-size_t(offset),fade=std::min(count,size_t(clip.rate*4/1000));
  for(size_t i=0;i<fade;++i)entryRamp[i]=int16_t(int32_t(clip.samples[offset+i])*int32_t(i)/int32_t(std::max(size_t(1),fade-1)));
  finishVolumePreview();M5.Speaker.setChannelVolume(4,255);
  if(!M5.Speaker.playRaw(entryRamp,fade,clip.rate,false,1,4,false)){entryOutputFailure();return;}
  ++diagnostics.hardwareQueued;entry.failing=false;
  entry.tailOffset=uint32_t(offset+fade);
  if(entry.tailOffset<clip.count){
   entry.tailPending=true;
   if(M5.Speaker.playRaw(clip.samples+entry.tailOffset,clip.count-entry.tailOffset,clip.rate,false,1,4,false)){
    ++diagnostics.hardwareQueued;entry.tailPending=false;
   }else entryOutputFailure();
  }
 }
 if(!entry.timeline){entry.timeline=true;entry.anchor=entry.elapsed;}
 entry.delivered=entry.voice=true;
}
}

void audioInit(bool value) {
  finishVolumePreview();
  muted = value;gameplayPaused141=false;
  landingTiming={};
  completionActive=completionDelivered=false;completionElapsed=0;completionFencePending=false;completionClock=clockMs;
  closeEntry();presentationWindow={};
  clearPending();
  auto config = M5.Speaker.config();
  // Pinned M5Unified StickS3 profile: BCK17, DOUT14, magnification1.
  // Gain8 could saturate overlapping finite voices at high master volume.
  // Gain3 has headroom for all8configured channels at their registered peaks,
  // including music plus2Phoenix tones. Preserve codec pins/rate/settings.
  if (config.pin_bck == 17 && config.pin_data_out == 14 && config.magnification == 1) {
    M5.Speaker.end();  // gain is captured at mixer-task start; restart safely.
    config.magnification = 3;
    config.sample_rate = 44100;
    M5.Speaker.config(config);
  }
  gainMagnification = config.magnification;
  applyOutputVolume();
  available = M5.Speaker.begin();
  // M5Unified squares both master and channel settings. The former160/255
  // landing gain attenuated Phoenix notes by8.1dB relative to feature stingers.
  // All four interchangeable landing voices now have equal full gain; cue
  // PCM envelopes determine their relative dynamics.
  M5.Speaker.setChannelVolume(0, 255);
  M5.Speaker.setChannelVolume(1, 255);
  M5.Speaker.setChannelVolume(2, 255);
  M5.Speaker.setChannelVolume(3, 255);
  M5.Speaker.setChannelVolume(4, 255);
  M5.Speaker.setChannelVolume(5,255);
  M5.Speaker.setChannelVolume(7,255);
  audioMusicInit();musicLevel=0;musicGainQ8=0;audioMusicVolume(0);musicClock=clockMs;
}
// Mute gates output, not visual time. Keep streamed music advancing silently;
// only a gameplay pause parks its cursor, matching cached presentation cues.
void audioSetMuted(bool value) {
  if(value)quietEntry();
  muted = value;
  applyOutputVolume();
  if(muted)interruptCuePlayback();
  audioMusicRoute(musicTesting?musicTestPart:featureMusicScope,(gameplayPaused141&&!musicTesting),musicTesting);
}
void audioSetGameplayPaused(bool paused){
 const bool leaving=gameplayPaused141&&!paused;
 if(paused!=gameplayPaused141){completionTail.failing=false;parkEntry();landingOutputFailing=false;protectedOutputFailing[0]=protectedOutputFailing[1]=false;}
 gameplayPaused141=paused;
 if(leaving&&jingleAudition){if(available)M5.Speaker.stop(4);jingleAudition=false;}
 if(!paused){finishVolumePreview();musicTesting=false;musicSuppressed=false;}
 audioMusicRoute(musicTesting?musicTestPart:featureMusicScope,(paused&&!musicTesting),musicTesting);
}
bool audioMuted() { return muted; }
bool audioReady() { return available; }
uint32_t audioCueDurationMs(AudioCue cue) {
  const auto index=static_cast<size_t>(cue);
  if(index>=kCueCount||!clips[index].rate)return 0;
  const uint64_t ms=(uint64_t(clips[index].count)*1000+clips[index].rate-1)/clips[index].rate;
  return ms>UINT32_MAX?UINT32_MAX:uint32_t(ms);
}
bool audioFeatureBusy() { return available&&!muted&&(pendingCount[1]||landingPendingCount||completionTail.pending||M5.Speaker.isPlaying(4)||
 (volume&&entry.active&&!entry.cancelled&&(entry.tailPending||!entry.delivered))); }
bool audioLandingsBusy(){return available&&!muted&&(landingPendingCount||M5.Speaker.isPlaying(1)||M5.Speaker.isPlaying(2)||M5.Speaker.isPlaying(5)||M5.Speaker.isPlaying(7));}
void audioSetSpinEnabled(bool) {}
bool audioSpinEnabled() { return false; }
void audioSetLandingsEnabled(bool value) {
  landingsEnabled = value;
  if(!value){clearLandings();if(available)for(uint8_t c:{1,2,5,7})M5.Speaker.stop(c);}
}
bool audioLandingsEnabled() { return landingsEnabled; }
void audioSetVolume(uint8_t value) {
  if(!value)quietEntry();
  volume = value;
  applyOutputVolume();
}
uint8_t audioVolume() { return volume; }
uint8_t audioMusicOutputLevel(){return musicLevel;}
uint8_t audioGainMagnification() { return gainMagnification; }
AudioOutputConfig audioOutputConfig(){const auto c=M5.Speaker.config();return {c.sample_rate,uint32_t(c.dma_buf_len),uint32_t(c.dma_buf_count)};}
AudioDiagnostics audioDiagnostics() { return diagnostics; }
AudioLandingTiming audioLandingTiming(){return landingTiming;}
const char* audioResultName(AudioResult result) {
  switch (result) {
    case AudioResult::None: return "none";
    case AudioResult::Accepted: return "queued";
    case AudioResult::NotReady: return "not ready";
    case AudioResult::Muted: return "muted";
    case AudioResult::Disabled: return "disabled";
    case AudioResult::MissingClip: return "missing clip";
    case AudioResult::InvalidCue: return "invalid cue";
    case AudioResult::QueueRejected: return "queue rejected";
    case AudioResult::Deferred: return "deferred";
  }
  return "unknown";
}
bool audioTestJingle() {
  interruptCuePlayback(true);musicTesting=false;
  musicSuppressUntil=clockMs+audioCueDurationMs(AudioCue::WisdomThreeStart)+500;
  musicSuppressed=true;
  jingleAudition=audioPlay(AudioCue::WisdomThreeStart);return jingleAudition;
}
void audioSetFeatureMusic(FeatureMusicPart part,bool beginAward){
 if(part!=FeatureMusicPart::Off)finishVolumePreview();
 featureMusicScope=part;
 if(available&&!gameplayPaused141&&!musicSuppressed&&!musicTesting&&!completionFencePending&&part!=FeatureMusicPart::Off){
  // Both programs begin with a scored attack. Preserve that opening and
  // submit the requested stage before an expensive transition render.
  const auto live=audioMusicDiagnostics();const auto level=audioMusicProgramLevel(!beginAward&&live.finiteDraining?live.part:part);
  musicFadeLevel=level;musicGainQ8=uint16_t(level)*256;musicLevel=level;audioMusicVolume(level);
  if(beginAward)audioMusicBeginAward(part);else audioMusicRequest(part);
 }
}
bool audioRegisterCompletion(const int16_t* pcm,size_t frames,int16_t* scratch,size_t scratchFrames){
 // Neither a pending remainder nor a borrowed prefix may lose its owner.
 if(completionTail.pending||(available&&M5.Speaker.isPlaying(4)))return false;
 if(!pcm&&!frames&&!scratch&&!scratchFrames){completionFencePending=false;completionScratch=nullptr;completionScratchFrames=0;completionDelivered=false;return audioRegister(AudioCue::CollectedComplete,nullptr,0,44100);}
 if(!pcm||!frames||!scratch||scratchFrames<std::min(frames,kCompletionFadeFrames))return false;
 const uintptr_t p=reinterpret_cast<uintptr_t>(pcm),q=reinterpret_cast<uintptr_t>(scratch);
 if((p<=q&&(q-p)/sizeof(int16_t)<frames)||(q<p&&(p-q)/sizeof(int16_t)<scratchFrames))return false;
 if(!audioRegister(AudioCue::CollectedComplete,pcm,frames,44100))return false;
 completionScratch=scratch;completionScratchFrames=scratchFrames;completionDelivered=false;completionFencePending=false;return true;
}
bool audioCompletionReady(){const auto& c=clips[static_cast<size_t>(AudioCue::CollectedComplete)];return c.samples&&c.count&&completionScratch&&completionScratchFrames>=std::min(c.count,kCompletionFadeFrames);}
bool audioSetEntryCueWindow(AudioCue cue,bool active,uint32_t elapsed){
 if(!active){closeEntry();return true;}
 if(cue!=AudioCue::WisdomThreeStart&&cue!=AudioCue::FreeStart)return false;
 const auto& clip=clips[static_cast<size_t>(cue)];if(!clip.samples||!clip.count)return false;
 const bool fresh=!entry.active||entry.cue!=cue||elapsed<entry.elapsed;
 if(fresh){closeEntry();entry.active=true;entry.cue=cue;entry.elapsed=elapsed;
  if(muted||!volume){entry.timeline=true;entry.anchor=elapsed;}
  ++diagnostics.attempts;diagnostics.lastCue=cue;
 }else entry.elapsed=elapsed;
 entry.refresh=false;pumpEntry(true);
 if(fresh){++diagnostics.accepted;diagnostics.lastResult=entry.delivered?AudioResult::Accepted:AudioResult::Deferred;if(!entry.delivered)++diagnostics.deferred;}
 return true;
}
// Presentation CountUp reuses immutable PCM; ordinary routing and entry anchoring stay separate.
// Key is derived from committed actionNumber and unit1/2, not audio delivery.
bool audioSetPresentationCountUpWindow(bool active,uint64_t action,uint8_t unit,uint32_t elapsed){
 if(unit<1||unit>3)return false;
 const auto& clip=clips[static_cast<size_t>(AudioCue::CountUp)];
 if(!clip.samples||!clip.count||!clip.rate)return false;
 const bool same=presentationWindow.known&&action==presentationWindow.action&&unit==presentationWindow.unit;
 const bool older=presentationWindow.known&&(action<presentationWindow.action||
   (action==presentationWindow.action&&unit<presentationWindow.unit));
 if(older)return true; // stale active/close must not interrupt a newer owner
 if(same&&presentationWindow.retired)return true;
 if(!same){
  // A stale inactive publication for another owner must never stop Wisdom.
  if(entry.presentation)closeEntry();
  presentationWindow={action,elapsed,unit,true,false};
 }
 elapsed=std::max(elapsed,presentationWindow.elapsed); // no same-key rewind
 presentationWindow.elapsed=elapsed;
 if(!active||uint64_t(elapsed)*clip.rate/1000>=clip.count){
  if(entry.presentation)closeEntry();
  presentationWindow.retired=true;return true;
 }
 const bool fresh=!same;
 if(fresh){
  closeEntry();
  // closeEntry may retire the previous presentation, not this new identity.
  presentationWindow={action,elapsed,unit,true,false};
  entry.active=true;entry.cue=AudioCue::CountUp;entry.presentation=true;
  entry.timeline=true;entry.anchor=0; // fixed visual origin, even if busy/muted
  ++diagnostics.attempts;diagnostics.lastCue=AudioCue::CountUp;
 }else if(!entry.active||!entry.presentation||entry.cancelled){
  presentationWindow.retired=true;return true;
 }
 entry.elapsed=elapsed;entry.refresh=false;pumpEntry(true);
 if(fresh){++diagnostics.accepted;diagnostics.lastResult=entry.delivered?AudioResult::Accepted:AudioResult::Deferred;if(!entry.delivered)++diagnostics.deferred;}
 return true;
}
void audioSetCompletionCue(bool active,uint32_t elapsed,bool finishHoldMusic){
 // An unheard request belongs to this visual window. Closing it must not
 // delay new music or resurrect a completion after a manual phase skip.
 // Already-submitted voice4 audio retains its ordinary finite-tail policy.
 if(!active){completionActive=completionDelivered=false;completionElapsed=0;completionFencePending=false;return;}
 if(!completionActive||elapsed<completionElapsed){completionDelivered=false;completionFencePending=false;}
 completionActive=true;completionElapsed=elapsed;
 if(completionDelivered||!available||muted||gameplayPaused141||musicTesting||musicSuppressed||!audioCompletionReady())return;
 const auto& clip=clips[static_cast<size_t>(AudioCue::CollectedComplete)];
 const uint64_t offset=uint64_t(elapsed)*clip.rate/1000;
 if(offset>=clip.count){completionDelivered=true;completionFencePending=false;return;}
 // An already-triggered finite award keeps its existing protected tail.
 if(finishHoldMusic&&(completionFencePending||!audioMusicDiagnostics().finiteDraining)){
  if(!completionFencePending){
   completionFencePending=true;featureMusicScope=FeatureMusicPart::Off;musicTesting=false;
   musicGainQ8=0;musicLevel=0;audioMusicVolume(0);
   completionFenceTicket=audioMusicStopFence();
  }
  completionClock=clockMs;completionFenceElapsed=elapsed;
  pumpExclusiveCompletion(clockMs);return;
 }
 // Recheck the current visual offset on the next update if a stinger owns
 // this voice. A deferred FIFO entry would retain an outdated offset.
 if(M5.Speaker.isPlaying(4)||pendingCount[1]||completionTail.pending||entry.tailPending)return;
 if(play(AudioCue::CollectedComplete,1,false,uint32_t(offset)))completionDelivered=true;
}
bool audioTestFeatureMusic(){if(!available||muted||!audioMusicDiagnostics().ready)return false;interruptCuePlayback(true);musicTestPart=FeatureMusicPart::Hold;musicTestUntil=clockMs+15000;musicTesting=true;musicSuppressed=false;audioMusicBeginAudition(musicTestPart);return true;}
bool audioTestTwinMusic(){if(!available||muted||!audioMusicDiagnostics().twinSourceReady)return false;interruptCuePlayback(true);musicTestPart=FeatureMusicPart::TwinFree;musicTestUntil=clockMs+29000;musicTesting=true;musicSuppressed=false;audioMusicBeginAudition(musicTestPart);return true;}
bool audioTestAwardMusic(){if(!available||muted||!audioMusicDiagnostics().awardSourceReady)return false;interruptCuePlayback(true);musicTestPart=FeatureMusicPart::BigAward;musicTestUntil=clockMs+8000;musicTesting=true;musicSuppressed=false;audioMusicBeginAudition(musicTestPart);return true;}
size_t audioConfiguredCount() {
  size_t count = 0;
  for (const Clip& clip : clips) count += clip.samples && clip.count;
  return count;
}
AudioCueInfo audioCueInfo(AudioCue cue){
 const size_t index=static_cast<size_t>(cue);if(index>=kCueCount)return {};
 const auto& clip=clips[index];if(!clip.samples||!clip.count)return {};
 const auto* bytes=reinterpret_cast<const uint8_t*>(clip.samples);uint32_t h=2166136261u;
 for(size_t i=0;i<clip.count*sizeof(int16_t);++i)h=(h^bytes[i])*16777619u;
 return {uint32_t(clip.count),clip.rate,h,true};
}
bool audioRegister(AudioCue cue, const int16_t* samples, size_t sampleCount,
                   uint32_t sampleRate) {
  const size_t index = static_cast<size_t>(cue);
  if (index >= kCueCount || isSpin(cue) || sampleRate < 8000 || sampleRate > 48000 ||
      (sampleCount && !samples)) return false;
  // Zero-copy registration: static generated PCM outlives asynchronous play.
  if(cue==AudioCue::CollectedComplete){completionFencePending=false;completionDelivered=false;}
  clips[index] = {samples, sampleCount, sampleRate};
  return true;
}
bool audioPlay(AudioCue cue) { return play(cue, 1); }
bool audioQueueLanding(AudioCue cue){return play(cue,1,true);}
bool audioQueueLanding(AudioCue cue,uint32_t nowMs){return audioQueueLanding(cue,nowMs,nowMs);}
bool audioQueueLanding(AudioCue cue,uint32_t nowMs,uint32_t impactMs){const bool accepted=play(cue,1,true,0,true,nowMs,impactMs);if(accepted)pumpLandings(nowMs);return accepted;}
bool audioStartReels() {
  // A new action cancels unheard stops while sounding finite voices finish.
  clearLandings();
  return false;
}
void audioStopReels() {}
void audioUpdate(uint32_t nowMs) {
  clockMs=nowMs;
  if(volumePreviewActive&&!M5.Speaker.isPlaying(kVolumePreviewChannel))finishVolumePreview();
  const uint32_t elapsed=nowMs-musicClock;musicClock=nowMs;
  // A pending game handoff owns visual time, not time spent in a menu.
  // Auditions may use lane6 while this fence remains parked.
  if(completionFencePending&&gameplayPaused141)completionClock+=elapsed;
  if(musicTesting&&int32_t(nowMs-musicTestUntil)>=0)musicTesting=false;
  if(musicSuppressed&&int32_t(nowMs-musicSuppressUntil)>=0)musicSuppressed=false;
  const auto liveMusic=audioMusicDiagnostics();const bool keepTail=liveMusic.finiteDraining;
  const bool wants=available&&(featureMusicScope!=FeatureMusicPart::Off||musicTesting||keepTail)&&!musicSuppressed&&(musicTesting||!completionFencePending);
  const auto part=musicTesting?musicTestPart:featureMusicScope;
  if(wants){musicFadeLevel=audioMusicProgramLevel(keepTail?liveMusic.part:part);musicGainQ8=uint16_t(musicFadeLevel)*256;}
  else {const unsigned down=std::min(elapsed,250u)*musicFadeLevel*256/250;musicGainQ8=down>=musicGainQ8?0:uint16_t(musicGainQ8-down);}
  musicLevel=musicGainQ8/256;
  audioMusicVolume(musicLevel);
  const bool paused=(gameplayPaused141&&!musicTesting);
  audioMusicRoute(paused?featureMusicScope:wants?part:FeatureMusicPart::Off,paused,musicTesting);
  if(!available||muted)return;
  if(musicTesting||musicSuppressed)return;
  // An already accepted finite cue retains its tail through ordinary menus,
  // matching a single borrowed full-source buffer. Auditions/mute cancel it.
  pumpCompletionTail();
  if(gameplayPaused141){
    // Funding can finish on a menu or the startup chooser. Let it confirm
    // as soon as voice 4 is free while gameplay stingers stay paused.
    pumpProtectedCue(1, true);
    return;
  }
  pumpExclusiveCompletion(nowMs);
  pumpLandings(nowMs);
  pumpProtectedCue(0);
  pumpEntry();
  pumpProtectedCue(1);
}
void audioStopCue(AudioCue cue) {
  if(entry.active&&entry.cue==cue)cancelEntry();
  if (available && static_cast<size_t>(cue) < kCueCount) {
    const auto channel=channelFor(cue);
    if(channel==kVolumePreviewChannel&&volumePreviewActive){finishVolumePreview();return;}
    if(cue==AudioCue::CollectedComplete){completionFencePending=false;completionDelivered=true;}
    if(isLanding(cue)){clearLandings();for(uint8_t c:{1,2,5,7})M5.Speaker.stop(c);return;}
    if(channel==4)completionTail={};
    if(channel==3||channel==4){diagnostics.pending-=pendingCount[channel-3];pendingCount[channel-3]=0;protectedOutputFailing[channel-3]=false;}
    M5.Speaker.stop(channel);
  }
}
void audioStop() {
  cancelEntry();jingleAudition=false;
  finishVolumePreview();
  featureMusicScope=FeatureMusicPart::Off;
  completionDelivered=true;completionFencePending=false;
  audioMusicStop();musicTesting=false;musicLevel=0;musicGainQ8=0;audioMusicVolume(0); clearPending();if (available) M5.Speaker.stop(); }
