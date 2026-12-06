#include <M5Unified.h>
#include "audio.h"
#include "audio_cues.h"
#include "audio_music.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <cstdio>
#include <deque>
#include <string>
#include <vector>

// Deterministic borrowed-buffer sink; real production audio.cpp and cue-bank
// object own routing. This is not M5 DMA, real audio output, or music-worker QA.
static uint32_t now=0;
static uint64_t absoluteNow=0;
uint32_t millis(){return now;} uint32_t micros(){return now*1000;}
void delay(uint32_t n){now+=n;}
struct Voice {uint64_t start,end;const int16_t* data;size_t frames;uint32_t fnv;};
struct Event {unsigned at,channel,frames,rate,master,gain,fnv;bool replace;};
std::array<std::deque<Voice>,8> lanes;
std::array<unsigned,8> gains{};
std::vector<Event> events;
unsigned master=0,magnification=0,stops=0;
bool speakerAvailable=true;
unsigned playCalls=0,rejectCall=0,rejectFromCall=0;bool deferredStop=false;
std::array<uint64_t,8> releaseAt{};
static uint32_t pcmHash(const int16_t*p,size_t n){uint32_t h=2166136261u;for(size_t i=0;i<n;++i){const auto v=uint16_t(p[i]);h=(h^uint8_t(v))*16777619u;h=(h^uint8_t(v>>8))*16777619u;}return h;}
bool browserAudioAvailable(){return speakerAvailable;}
void browserAudioMaster(uint8_t v,unsigned m,bool){master=v;magnification=m;}
void browserAudioGain(uint8_t c,uint8_t v){gains[c]=v;}
unsigned browserAudioQueued(unsigned c){auto&q=lanes[c];if(releaseAt[c]&&absoluteNow>=releaseAt[c]){q.clear();releaseAt[c]=0;}while(!q.empty()&&q.front().end<=absoluteNow)q.pop_front();for(auto&v:q)assert(pcmHash(v.data,v.frames)==v.fnv);return unsigned(q.size());}
bool browserAudioPlay(const int16_t*p,size_t n,uint32_t r,bool stereo,uint32_t count,unsigned c,bool replace){
 assert(c<8&&p&&n&&r&&count==1&&!stereo);
 if(++playCalls==rejectCall||(rejectFromCall&&playCalls>=rejectFromCall))return false;
 if(replace)lanes[c].clear();if(browserAudioQueued(c)>=2)return false;
 const auto start=lanes[c].empty()?absoluteNow:std::max(absoluteNow,lanes[c].back().end);
 lanes[c].push_back({start,start+(n*1000ull+r-1)/r,p,n,pcmHash(p,n)});
 events.push_back({now,c,unsigned(n),r,master,gains[c],pcmHash(p,n),replace});return true;
}
void browserAudioStop(int c){++stops;if(c<0){for(auto&q:lanes)q.clear();releaseAt.fill(0);}else if(deferredStop&&!lanes[c].empty()){if(!releaseAt[c])releaseAt[c]=absoluteNow+100;}else{lanes[c].clear();releaseAt[c]=0;}}
bool browserButtonPressed(unsigned){return false;}
void browserPresent(const uint16_t*,int,int,uint8_t,uint8_t){}
static MusicDiagnostics music{};static FeatureMusicPart requested=FeatureMusicPart::Off;static bool fenceReady=true;
bool audioMusicInit(){music.ready=true;music.awardSourceReady=true;music.twinSourceReady=true;return true;}
void audioMusicRequest(FeatureMusicPart p){requested=p;}
void audioMusicRoute(FeatureMusicPart p,bool,bool){requested=p;}
void audioMusicBeginAward(FeatureMusicPart p){requested=p;}
void audioMusicStop(){requested=FeatureMusicPart::Off;}
uint32_t audioMusicStopFence(){audioMusicStop();return 1;}
bool audioMusicStopFenceReady(uint32_t){return fenceReady;}
void audioMusicVolume(uint8_t v){gains[6]=v;}
MusicDiagnostics audioMusicDiagnostics(){return music;}
// Include the exact production unit so the ownership assertion also covers
// its private queue helper, even though public play normally defers that case.
#include "audio.cpp"
static void tick(uint32_t t){absoluteNow+=uint32_t(t-now);now=t;audioUpdate(now);}
static unsigned cueEvents(AudioCue c){auto i=audioCueInfo(c);return unsigned(std::count_if(events.begin(),events.end(),[&](auto&e){return e.frames==i.frames&&e.rate==i.rate&&e.fnv==i.fnv;}));}
static void resumed(const int16_t* source,unsigned offset){
 assert(lanes[4].size()==2);const auto& p=lanes[4][0];const auto&t=lanes[4][1];assert(p.frames==88&&t.data==source+offset+88);
 std::array<int16_t,88> expected{};for(unsigned i=0;i<88;++i)expected[i]=int16_t(int32_t(source[offset+i])*int32_t(i)/87);
 assert(p.fnv==pcmHash(expected.data(),expected.size()));
}
#ifndef EXPECT_CUES
#define EXPECT_CUES 11
#endif
int main(int argc,char**argv){assert(argc==2);const std::string mode=argv[1];assert(audioRegisterReferenceCues()==EXPECT_CUES);audioSetVolume(26);speakerAvailable=mode!="entry-not-ready";audioInit(false);assert(audioReady()==speakerAvailable&&magnification==3);tick(0);
 if(mode=="volume"){
  audioSetVolume(255);assert(audioPlay(AudioCue::VolumePreview));assert(events.back().master==255);tick(25);assert(master==255);
  audioSetVolume(26);assert(audioPlay(AudioCue::VolumePreview));assert(events.back().master==255);tick(50);assert(master==26);
  assert(audioPlay(AudioCue::Selection));assert(events.back().master==26);
 }else if(mode=="landings"){
  const AudioCue cues[]={AudioCue::PhoenixLand,AudioCue::PhoenixFollow,AudioCue::PhoenixThird,AudioCue::PhoenixFollow,AudioCue::PhoenixFollow};
  for(unsigned i=0;i<5;++i){tick(i*170);assert(audioQueueLanding(cues[i],now,now));}
  assert(events.size()==5&&audioDiagnostics().pending==0);
  for(unsigned i=0;i<5;++i){assert(events[i].at==i*170&&!events[i].replace);}
  assert(audioLandingsBusy());tick(2000);assert(!audioLandingsBusy());
 }else if(mode=="raw-pause-tail-compatibility"){
  assert(audioPlay(AudioCue::WisdomThreeStart));tick(1000);audioSetGameplayPaused(true);
  tick(8000);assert(cueEvents(AudioCue::WisdomThreeStart)==1&&browserAudioQueued(4)==0);
  audioSetGameplayPaused(false);tick(8001);assert(cueEvents(AudioCue::WisdomThreeStart)==1&&browserAudioQueued(4)==0);
 }else if(mode=="paused-cash-priority"){
  assert(audioPlay(AudioCue::FreeStart));assert(audioPlay(AudioCue::WisdomThreeStart));assert(audioPlay(AudioCue::CashIn));
  audioSetGameplayPaused(true);tick(6401);assert(cueEvents(AudioCue::CashIn)==1&&cueEvents(AudioCue::WisdomThreeStart)==0);
  tick(7200);assert(cueEvents(AudioCue::WisdomThreeStart)==0);audioSetGameplayPaused(false);tick(7201);assert(cueEvents(AudioCue::WisdomThreeStart)==1);
 }else if(mode=="raw-mute-cancellation"){
  assert(audioPlay(AudioCue::WisdomThreeStart));tick(1000);audioSetMuted(true);assert(master==0&&!browserAudioQueued(4));
  audioSetMuted(false);tick(1001);assert(master==26&&cueEvents(AudioCue::WisdomThreeStart)==1&&!browserAudioQueued(4));
 }else if(mode=="landing-toggle"){
  assert(audioPlay(AudioCue::Win));assert(audioPlay(AudioCue::WisdomThreeStart));assert(audioQueueLanding(AudioCue::PhoenixLand,now));
  audioSetLandingsEnabled(false);assert(!audioLandingsBusy()&&browserAudioQueued(3)&&browserAudioQueued(4));assert(!audioQueueLanding(AudioCue::PhoenixThird,now));assert(audioDiagnostics().lastResult==AudioResult::Disabled);
 }else if(mode=="fifo-long-stall"){
  for(unsigned i=0;i<5;++i)assert(audioPlay(AudioCue::CountUp));assert(!audioPlay(AudioCue::CountUp));assert(audioDiagnostics().pending==4);
  tick(10000);assert(events.size()==2&&events.back().at==10000&&audioDiagnostics().pending==3);
  tick(11121);tick(12242);tick(13363);assert(events.size()==5&&audioDiagnostics().pending==0);
 }else if(mode=="raw-audition-cancellation"){
  assert(audioPlay(AudioCue::WisdomThreeStart));tick(1000);audioSetGameplayPaused(true);assert(audioTestAwardMusic());
  assert(!browserAudioQueued(4));audioSetGameplayPaused(false);tick(1001);assert(cueEvents(AudioCue::WisdomThreeStart)==1&&!browserAudioQueued(4));
 }else if(mode=="hold-audition-parks-game-completion"){
  static int16_t pcm[44100*2],scratch[44100*2];for(unsigned i=0;i<44100*2;++i)pcm[i]=int16_t(i%1000);
  assert(audioRegisterCompletion(pcm,44100*2,scratch,44100*2));fenceReady=false;audioSetCompletionCue(true,0,true);assert(events.empty());
  tick(100);audioSetGameplayPaused(true);assert(audioTestFeatureMusic());fenceReady=true;tick(500);
  assert(events.empty()&&requested==FeatureMusicPart::Hold);
  audioSetGameplayPaused(false);tick(501);assert(events.size()==1&&events.back().channel==4&&events.back().frames==83746);
  audioSetCompletionCue(true,101,true);tick(502);assert(events.size()==1);
 }else if(mode=="entry-pause"||mode=="entry-mute"||mode=="entry-zero"||mode=="entry-audition"||mode=="entry-hold-audition"||mode=="entry-twin-audition"||mode=="entry-jingle-audition"){
  assert(audioSetEntryCueWindow(AudioCue::WisdomThreeStart,true,0));const auto* source=lanes[4].front().data;tick(1000);audioSetEntryCueWindow(AudioCue::WisdomThreeStart,true,1000);
  if(mode=="entry-mute")audioSetMuted(true);else if(mode=="entry-zero")audioSetVolume(0);else{audioSetGameplayPaused(true);if(mode=="entry-audition")assert(audioTestAwardMusic());if(mode=="entry-hold-audition")assert(audioTestFeatureMusic());if(mode=="entry-twin-audition")assert(audioTestTwinMusic());if(mode=="entry-jingle-audition")assert(audioTestJingle());}
  const auto before=events.size();tick(5000);assert(events.size()==before);
  if(mode=="entry-mute")audioSetMuted(false);else if(mode=="entry-zero")audioSetVolume(26);else audioSetGameplayPaused(false);
  tick(5001);assert(events.size()==before);const unsigned elapsed=(mode=="entry-mute"||mode=="entry-zero")?5001:1001;
  audioSetEntryCueWindow(AudioCue::WisdomThreeStart,true,elapsed);assert(events.size()==before+2);
  assert(events[before].frames==88&&events[before+1].frames==156996-uint64_t(elapsed)*22050/1000-88);
  resumed(source,uint64_t(elapsed)*22050/1000);
  audioSetEntryCueWindow(AudioCue::WisdomThreeStart,true,elapsed+1);assert(events.size()==before+2);
 }else if(mode=="entry-initial-muted"){
  audioSetMuted(true);assert(audioSetEntryCueWindow(AudioCue::WisdomThreeStart,true,0));tick(1000);audioSetEntryCueWindow(AudioCue::WisdomThreeStart,true,1000);assert(events.empty());audioSetMuted(false);tick(1001);assert(events.empty());audioSetEntryCueWindow(AudioCue::WisdomThreeStart,true,1001);assert(events.size()==2&&events[0].frames==88&&events[1].frames==134836);
 }else if(mode=="entry-deferred-anchor"){
  assert(audioPlay(AudioCue::FreeStart));assert(audioSetEntryCueWindow(AudioCue::WisdomThreeStart,true,0));tick(6401);assert(events.size()==1);audioSetEntryCueWindow(AudioCue::WisdomThreeStart,true,6401);assert(events.size()==2&&events.back().frames==156996);tick(6500);audioSetEntryCueWindow(AudioCue::WisdomThreeStart,true,6500);audioSetGameplayPaused(true);tick(10000);audioSetGameplayPaused(false);audioSetEntryCueWindow(AudioCue::WisdomThreeStart,true,6501);assert(events.size()==4&&events.back().frames==156996-2205-88);
 }else if(mode=="entry-stop-cancel"){
  audioSetEntryCueWindow(AudioCue::WisdomThreeStart,true,0);audioStop();tick(1000);audioSetEntryCueWindow(AudioCue::WisdomThreeStart,true,1000);assert(events.size()==1);audioSetEntryCueWindow(AudioCue::FreeStart,false,0);audioSetEntryCueWindow(AudioCue::WisdomThreeStart,true,0);assert(events.size()==2&&events.back().frames==156996);
 }else if(mode=="entry-cue-cancel"){
  assert(!audioSetEntryCueWindow(AudioCue::Win,true,0));audioSetEntryCueWindow(AudioCue::FreeStart,true,0);audioStopCue(AudioCue::FreeStart);tick(1000);audioSetEntryCueWindow(AudioCue::FreeStart,true,1000);assert(events.size()==1);audioSetEntryCueWindow(AudioCue::WisdomThreeStart,false,0);assert(!browserAudioQueued(4));audioSetEntryCueWindow(AudioCue::FreeStart,true,0);assert(events.size()==2&&events.back().frames==141120);
 }else if(mode=="completion-stop-cancel"){
  static int16_t pcm[44100*2],scratch[44100*2];assert(audioRegisterCompletion(pcm,44100*2,scratch,44100*2));fenceReady=false;audioSetCompletionCue(true,0,true);audioStop();fenceReady=true;tick(100);audioSetCompletionCue(true,100,true);assert(events.empty());audioSetCompletionCue(false,0);audioSetCompletionCue(true,0);assert(events.size()==1);
 }else if(mode=="completion-direct-audition"){
  static int16_t pcm[44100*2],scratch[44100*2];assert(audioRegisterCompletion(pcm,44100*2,scratch,44100*2));audioSetGameplayPaused(true);assert(audioTestTwinMusic());audioSetCompletionCue(true,500,true);tick(1000);assert(events.empty());audioSetGameplayPaused(false);audioSetCompletionCue(true,501);assert(events.size()==1&&events.back().frames==88200-22094);audioSetMuted(true);audioSetCompletionCue(true,750);assert(events.size()==1);audioSetMuted(false);audioSetCompletionCue(true,1000);assert(events.size()==2&&events.back().frames==44100);
 }else if(mode=="entry-tail-retry"){
  audioSetEntryCueWindow(AudioCue::WisdomThreeStart,true,0);tick(1000);audioSetEntryCueWindow(AudioCue::WisdomThreeStart,true,1000);audioSetGameplayPaused(true);tick(2000);audioSetGameplayPaused(false);rejectCall=3;audioSetEntryCueWindow(AudioCue::WisdomThreeStart,true,1000);assert(events.size()==2&&events.back().frames==88);audioSetEntryCueWindow(AudioCue::WisdomThreeStart,true,1000);assert(events.size()==3&&events.back().frames==134858);audioSetEntryCueWindow(AudioCue::WisdomThreeStart,true,1001);assert(events.size()==3);
 }else if(mode=="entry-deferred-busy"){
  rejectCall=1;audioSetEntryCueWindow(AudioCue::WisdomThreeStart,true,0);assert(events.empty()&&audioFeatureBusy());audioSetGameplayPaused(true);tick(1000);audioSetGameplayPaused(false);assert(audioFeatureBusy());audioSetEntryCueWindow(AudioCue::WisdomThreeStart,true,1);assert(events.size()==1&&events[0].frames==156996);audioSetEntryCueWindow(AudioCue::Win,false,0);assert(!audioFeatureBusy());
 }else if(mode=="entry-helper-ownership"){
  audioSetEntryCueWindow(AudioCue::WisdomThreeStart,true,0);assert(queueNative(AudioCue::CashIn,1,false));assert(lanes[4].size()==2);audioSetGameplayPaused(true);assert(lanes[4].empty());tick(1000);audioSetGameplayPaused(false);audioSetEntryCueWindow(AudioCue::WisdomThreeStart,true,1);assert(events.size()==4);
 }else if(mode=="entry-zero-not-busy"){
  audioSetVolume(0);audioSetEntryCueWindow(AudioCue::WisdomThreeStart,true,0);assert(events.empty()&&!audioFeatureBusy());audioSetVolume(26);assert(audioFeatureBusy());audioSetMuted(true);assert(!audioFeatureBusy());audioSetMuted(false);assert(audioFeatureBusy());audioStop();assert(!audioFeatureBusy());
 }else if(mode=="entry-not-ready"){
  assert(!audioReady());assert(audioSetEntryCueWindow(AudioCue::WisdomThreeStart,true,0));tick(1000);audioSetEntryCueWindow(AudioCue::WisdomThreeStart,true,1000);assert(events.empty()&&!audioFeatureBusy());audioStop();audioSetEntryCueWindow(AudioCue::WisdomThreeStart,true,1001);assert(events.empty()&&!audioFeatureBusy());
 }else if(mode=="entry-permanent-rejection"){
  rejectFromCall=1;audioSetEntryCueWindow(AudioCue::WisdomThreeStart,true,0);assert(audioFeatureBusy());tick(2999);audioSetEntryCueWindow(AudioCue::WisdomThreeStart,true,2999);assert(audioFeatureBusy());tick(3000);audioSetEntryCueWindow(AudioCue::WisdomThreeStart,true,3000);assert(!audioFeatureBusy()&&events.empty()&&audioDiagnostics().lastResult==AudioResult::QueueRejected);rejectFromCall=0;audioSetEntryCueWindow(AudioCue::WisdomThreeStart,true,3001);assert(events.empty());audioSetEntryCueWindow(AudioCue::Win,false,0);audioSetEntryCueWindow(AudioCue::WisdomThreeStart,true,0);assert(events.size()==1&&events[0].frames==156996);
 }else if(mode=="entry-tail-permanent-rejection"){
  audioSetEntryCueWindow(AudioCue::WisdomThreeStart,true,0);tick(1000);audioSetEntryCueWindow(AudioCue::WisdomThreeStart,true,1000);audioSetGameplayPaused(true);tick(2000);audioSetGameplayPaused(false);rejectFromCall=3;audioSetEntryCueWindow(AudioCue::WisdomThreeStart,true,1000);assert(events.size()==2&&audioFeatureBusy());tick(4999);audioSetEntryCueWindow(AudioCue::WisdomThreeStart,true,3999);assert(audioFeatureBusy());tick(5000);audioSetEntryCueWindow(AudioCue::WisdomThreeStart,true,4000);assert(!audioFeatureBusy()&&audioDiagnostics().lastResult==AudioResult::QueueRejected&&events.size()==2);
 }else if(mode=="entry-recovered-after-mute"||mode=="entry-recovered-after-zero"){
  rejectFromCall=1;audioSetEntryCueWindow(AudioCue::WisdomThreeStart,true,0);tick(1000);audioSetEntryCueWindow(AudioCue::WisdomThreeStart,true,1000);if(mode=="entry-recovered-after-mute")audioSetMuted(true);else audioSetVolume(0);tick(5000);audioSetEntryCueWindow(AudioCue::WisdomThreeStart,true,5000);rejectFromCall=0;if(mode=="entry-recovered-after-mute")audioSetMuted(false);else audioSetVolume(26);audioSetEntryCueWindow(AudioCue::WisdomThreeStart,true,5001);assert(events.size()==2&&events.back().frames==68686&&audioFeatureBusy()&&audioDiagnostics().lastResult!=AudioResult::QueueRejected);
 }else if(mode=="entry-stop-fence-borrow"){
  audioSetEntryCueWindow(AudioCue::WisdomThreeStart,true,0);tick(1000);audioSetEntryCueWindow(AudioCue::WisdomThreeStart,true,1000);audioSetGameplayPaused(true);tick(2000);audioSetGameplayPaused(false);audioSetEntryCueWindow(AudioCue::WisdomThreeStart,true,1000);assert(events.size()==3);deferredStop=true;audioSetGameplayPaused(true);tick(2050);audioSetGameplayPaused(false);audioSetEntryCueWindow(AudioCue::WisdomThreeStart,true,1050);assert(events.size()==3);tick(2101);audioSetEntryCueWindow(AudioCue::WisdomThreeStart,true,1101);assert(events.size()==5);
 }else if(mode=="entry-long-stall-wrap"){
  tick(UINT32_MAX-1000);audioSetEntryCueWindow(AudioCue::WisdomThreeStart,true,0);tick(500);audioSetEntryCueWindow(AudioCue::WisdomThreeStart,true,1501);audioSetGameplayPaused(true);tick(3000);audioSetGameplayPaused(false);audioSetEntryCueWindow(AudioCue::WisdomThreeStart,true,1502);assert(events.size()==3&&events.back().frames==156996-uint64_t(1502)*22050/1000-88);tick(20000);audioSetEntryCueWindow(AudioCue::WisdomThreeStart,true,20000);assert(events.size()==3);
 }else if(mode=="completion-resume"){
  static int16_t pcm[44100*2],scratch[44100*2];for(unsigned i=0;i<44100*2;++i)pcm[i]=int16_t(i%1000);
  assert(audioRegisterCompletion(pcm,44100*2,scratch,44100*2));audioSetCompletionCue(true,0);assert(events.back().frames==88200);
  tick(1000);audioSetMuted(true);audioSetMuted(false);audioSetCompletionCue(true,1000);assert(events.back().frames==44100&&events.back().fnv!=pcmHash(pcm+44100,44100));
 }else assert(false);
 auto d=audioDiagnostics();std::printf("{\"case\":\"%s\",\"pass\":true,\"events\":[",mode.c_str());
 for(unsigned i=0;i<events.size();++i){auto&e=events[i];if(i)std::printf(",");std::printf("{\"at\":%u,\"channel\":%u,\"frames\":%u,\"rate\":%u,\"master\":%u,\"gain\":%u,\"fnv\":%u,\"replace\":%s}",e.at,e.channel,e.frames,e.rate,e.master,e.gain,e.fnv,e.replace?"true":"false");}
 std::printf("],\"attempts\":%u,\"accepted\":%u,\"failed\":%u,\"hardwareQueued\":%u,\"pending\":%u,\"scope\":\"production audio.cpp + actual cue PCM; deterministic borrowed-buffer sink and music routing stub, no speaker/DMA or actual music-worker claim\"}\n",d.attempts,d.accepted,d.failed,d.hardwareQueued,d.pending);
}
