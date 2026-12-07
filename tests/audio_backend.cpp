#include <M5Unified.h>
#include "audio.h"
#include "major_countup_window.h"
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
unsigned playCalls=0,rejectCall=0,rejectFromCall=0,rejectFrames=0;bool deferredStop=false;
std::array<uint64_t,8> releaseAt{};
static uint32_t pcmHash(const int16_t*p,size_t n){uint32_t h=2166136261u;for(size_t i=0;i<n;++i){const auto v=uint16_t(p[i]);h=(h^uint8_t(v))*16777619u;h=(h^uint8_t(v>>8))*16777619u;}return h;}
bool browserAudioAvailable(){return speakerAvailable;}
void browserAudioMaster(uint8_t v,unsigned m,bool){master=v;magnification=m;}
void browserAudioGain(uint8_t c,uint8_t v){gains[c]=v;}
unsigned browserAudioQueued(unsigned c){auto&q=lanes[c];if(releaseAt[c]&&absoluteNow>=releaseAt[c]){q.clear();releaseAt[c]=0;}while(!q.empty()&&q.front().end<=absoluteNow)q.pop_front();for(auto&v:q)assert(pcmHash(v.data,v.frames)==v.fnv);return unsigned(q.size());}
bool browserAudioPlay(const int16_t*p,size_t n,uint32_t r,bool stereo,uint32_t count,unsigned c,bool replace){
 assert(c<8&&p&&n&&r&&count==1&&!stereo);
 if(++playCalls==rejectCall||(rejectFromCall&&playCalls>=rejectFromCall)||(rejectFrames&&n==rejectFrames))return false;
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
void audioMusicBeginAudition(FeatureMusicPart){}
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
// Test transaction adapter: production UI owns exactly one synchronous publisher.
static void publishTestSelected(major_countup_window::Request request, AudioCue freeCue,
 bool freeActive, uint32_t freeElapsed, unsigned& publications) {
 ++publications;
 if(request.exists)audioSetPresentationCountUpWindow(request.active,request.action,request.unit,request.elapsed);
 else audioSetEntryCueWindow(freeCue,freeActive,freeElapsed);
}
static void runPresentationCase(const std::string& mode) {
 const auto* source=clips[static_cast<size_t>(AudioCue::CountUp)].samples;
 const unsigned count=audioCueInfo(AudioCue::CountUp).frames;
 auto pub=[](uint64_t action,unsigned unit,uint32_t elapsed,bool active=true){return audioSetPresentationCountUpWindow(active,action,uint8_t(unit),elapsed);};
 assert(count==24696&&audioCueDurationMs(AudioCue::CountUp)==1120);
 if(mode=="presentation-lane"){
  assert(audioPlay(AudioCue::CountUp));assert(events.back().channel==3);
  assert(pub(10,1,0));assert(events.back().channel==4&&events.back().frames==count&&lanes[4].front().data==source);
  assert(pub(10,1,100,false));assert(lanes[4].empty()&&!lanes[3].empty());
 }else if(mode=="presentation-late-first"){
  assert(pub(10,1,300));resumed(source,6615);assert(events.size()==2&&events.front().channel==4);
 }else if(mode=="presentation-expired-first"){
  assert(pub(10,1,1120));assert(events.empty()&&!audioFeatureBusy());
  assert(pub(10,1,0));assert(events.empty());
  assert(pub(10,2,5000,false));assert(pub(10,2,0));assert(events.empty());
 }else if(mode=="presentation-end-boundary"){
  assert(pub(10,1,1119));assert(events.size()==1&&events.back().frames==23);
  assert(pub(10,1,1120));assert(!browserAudioQueued(4));assert(pub(10,1,1119));assert(events.size()==1);
 }else if(mode=="presentation-busy"){
  assert(audioPlay(AudioCue::CashIn));assert(pub(10,1,0));assert(events.size()==1);
  tick(500);assert(pub(10,1,500));assert(events.size()==1);
  tick(721);assert(events.size()==1);assert(pub(10,1,721));resumed(source,15898);assert(events.size()==3);
 }else if(mode=="presentation-busy-expired"){
  assert(audioPlay(AudioCue::FreeStart));assert(pub(10,1,0));tick(1120);assert(pub(10,1,1120));assert(events.size()==1&&browserAudioQueued(4));
  tick(7000);assert(events.size()==1&&!audioFeatureBusy());assert(pub(10,1,0));assert(events.size()==1);
 }else if(mode=="presentation-pause"||mode=="presentation-audition"){
  assert(pub(10,1,0));tick(300);assert(pub(10,1,300));audioSetGameplayPaused(true);
  if(mode=="presentation-audition")assert(audioTestAwardMusic());
  const auto before=events.size();tick(2300);assert(events.size()==before);
  audioSetGameplayPaused(false);tick(2301);assert(events.size()==before);
  assert(pub(10,1,300));resumed(source,6615);assert(events.size()==before+2);
  assert(pub(10,1,200));assert(events.size()==before+2); // rewind doesn't restart
 }else if(mode=="presentation-mute"||mode=="presentation-zero"){
  assert(pub(10,1,0));tick(300);assert(pub(10,1,300));
  if(mode=="presentation-mute")audioSetMuted(true);else audioSetVolume(0);
  tick(700);assert(pub(10,1,700));assert(events.size()==1);
  if(mode=="presentation-mute")audioSetMuted(false);else audioSetVolume(26);
  tick(701);assert(events.size()==1);assert(pub(10,1,701));resumed(source,15457);
 }else if(mode=="presentation-muted-expiry"){
  audioSetMuted(true);assert(pub(10,1,0));tick(1120);assert(pub(10,1,1120));audioSetMuted(false);
  assert(pub(10,1,0));assert(events.empty()&&!audioFeatureBusy());
 }else if(mode=="presentation-skipped-gap"){
  assert(pub(10,1,0));tick(1740);assert(pub(10,2,100));resumed(source,2205);
  assert(events.size()==3); // local100>=oldlocal0 still starts unit2 by key
 }else if(mode=="presentation-duplicate-rewind"){
  assert(pub(10,1,100));assert(events.size()==2);
  assert(pub(10,1,100)&&pub(10,1,0));assert(events.size()==2);
  tick(1200);assert(pub(10,1,1200));assert(!audioFeatureBusy());
  assert(pub(10,1,0));assert(events.size()==2);
 }else if(mode=="presentation-stale-close"){
  assert(pub(10,1,0));tick(1640);assert(pub(10,2,0));assert(events.size()==2&&browserAudioQueued(4));
  assert(pub(10,1,1120,false));assert(browserAudioQueued(4));
  assert(pub(9,2,0));assert(events.size()==2&&browserAudioQueued(4));
  assert(audioSetEntryCueWindow(AudioCue::WisdomThreeStart,true,0));const auto before=events.size();
  assert(pub(10,1,1120,false)&&pub(10,2,0));assert(events.size()==before&&browserAudioQueued(4));
 }else if(mode=="presentation-stop"){
  assert(pub(10,1,0));audioStop();assert(pub(10,1,0));assert(events.size()==1&&!audioFeatureBusy());
  assert(pub(10,2,0));assert(events.size()==2);audioStopCue(AudioCue::CountUp);
  assert(pub(10,2,0));assert(events.size()==2&&!audioFeatureBusy());
 }else if(mode=="presentation-phase-skip"){
  assert(pub(10,1,0));assert(audioSetEntryCueWindow(AudioCue::WisdomThreeStart,false,0));
  assert(pub(10,1,0));assert(events.size()==1&&!audioFeatureBusy());
  assert(audioSetEntryCueWindow(AudioCue::WisdomThreeStart,true,0));assert(events.back().frames==156996);
 }else if(mode=="presentation-wrap"){
  tick(UINT32_MAX-100);assert(pub(10,1,0));tick(100);assert(pub(10,1,201));audioSetGameplayPaused(true);
  tick(1000);audioSetGameplayPaused(false);assert(pub(10,1,202));resumed(source,4454);
 }else if(mode=="presentation-rejection"){
  rejectFromCall=1;assert(pub(10,1,0));assert(audioFeatureBusy());tick(1119);assert(pub(10,1,1119));
  tick(1120);assert(pub(10,1,1120));assert(!audioFeatureBusy()&&events.empty());
  assert(pub(10,1,0));assert(events.empty());
 }else if(mode=="presentation-tail-retime"){
  rejectCall=2;assert(pub(10,1,300));assert(events.size()==1&&entry.tailPending);
  tick(500);assert(events.size()==1); // never queue old tail before publication
  assert(pub(10,1,800));resumed(source,17640);assert(events.size()==3);
 }else if(mode=="presentation-tail-contiguous"){
  rejectCall=2;assert(pub(10,1,300));assert(events.size()==1&&entry.tailPending);
  assert(pub(10,1,300));assert(events.size()==2&&events.back().frames==count-6615-88);
 }else if(mode=="presentation-borrow-release"){
  assert(pub(10,1,100));assert(events.size()==2);deferredStop=true;audioSetGameplayPaused(true);
  tick(50);audioSetGameplayPaused(false);assert(pub(10,2,150));assert(events.size()==2);
  browserAudioQueued(4); // verifies all still-borrowed PCM hashes
  tick(101);assert(events.size()==2);assert(pub(10,2,201));resumed(source,4432);assert(events.size()==4);
 }else if(mode=="presentation-key-max-session"){
  assert(pub(UINT64_MAX,1,0));tick(1640);assert(pub(UINT64_MAX,2,0));assert(events.size()==2);
  assert(pub(UINT64_MAX-1,2,1120,false));assert(browserAudioQueued(4));
  assert(pub(UINT64_MAX,2,1120));audioInit(false);assert(pub(1,1,0));assert(events.size()==3&&events.back().channel==4);
 }else if(mode=="presentation-single-publisher"){
  unsigned publications=0;
  auto r=major_countup_window::select(true,10,2,8520,1120);publishTestSelected(r,AudioCue::WisdomThreeStart,false,0,publications);assert(publications==1&&events.size()==1);
  tick(1780);r=major_countup_window::select(true,10,2,10300,1120);publishTestSelected(r,AudioCue::WisdomThreeStart,false,0,publications);resumed(source,3087);assert(publications==2&&events.size()==3);
  // First Blue autoplay stop keeps phase/window; next skip closes phase.
  r=major_countup_window::select(true,10,2,10300,1120);publishTestSelected(r,AudioCue::WisdomThreeStart,false,0,publications);assert(events.size()==3);
  r=major_countup_window::select(false,10,2,10300,1120);publishTestSelected(r,AudioCue::WisdomThreeStart,false,0,publications);assert(!audioFeatureBusy());
 }else if(mode=="presentation-third-key"){
  assert(pub(10,1,0));tick(1640);assert(pub(10,2,0));tick(3280);assert(pub(10,3,0));
  assert(events.size()==3&&events.back().channel==4&&events.back().frames==count);
  assert(pub(10,2,1120,false));assert(browserAudioQueued(4));
  assert(pub(10,3,0));assert(events.size()==3);
 }else if(mode=="presentation-third-mute-expiry"){
  assert(pub(10,3,100));resumed(source,2205);assert(events.size()==2);
  audioSetMuted(true);tick(1200);assert(pub(10,3,1120));audioSetMuted(false);
  assert(pub(10,3,0)&&events.size()==2&&!audioFeatureBusy());
  assert(pub(11,1,0)&&events.size()==3);
 }else if(mode=="presentation-third-borrow-release"){
  assert(pub(10,2,100));assert(events.size()==2);deferredStop=true;audioSetGameplayPaused(true);
  tick(50);audioSetGameplayPaused(false);assert(pub(10,3,150));assert(events.size()==2);
  browserAudioQueued(4); // unchanged old borrowed ramp/tail must remain valid
  tick(101);assert(pub(10,3,201));resumed(source,4432);assert(events.size()==4);
 }else if(mode=="presentation-fourth-invalid"){
  assert(pub(10,3,0));assert(!pub(10,4,0));
  assert(events.size()==1&&browserAudioQueued(4));
 }else if(mode=="presentation-free-selector"){
  unsigned publications=0;major_countup_window::Request none;
  publishTestSelected(none,AudioCue::FreeStart,true,0,publications);
  assert(events.size()==1&&events.back().frames==141120&&events.back().channel==4);
  publishTestSelected(none,AudioCue::FreeStart,false,0,publications);
  publishTestSelected(none,AudioCue::WisdomThreeStart,true,0,publications);
  assert(events.size()==2&&events.back().frames==156996&&publications==3);
 }else assert(false);
}
#ifndef EXPECT_CUES
#define EXPECT_CUES 11
#endif
#include "compact_completion.inc"
int main(int argc,char**argv){assert(argc==2);const std::string mode=argv[1];assert(audioRegisterReferenceCues()==EXPECT_CUES);audioSetVolume(26);speakerAvailable=mode!="entry-not-ready";audioInit(false);assert(audioReady()==speakerAvailable&&magnification==3);tick(0);
 if(mode=="entry-pending-preview"){runPriorEntryPreview();
 }else if(mode=="completion-prior-entry-tail"){runPriorEntryCompletion();
 }else if(mode.rfind("compact-",0)==0){runCompactCompletion(mode);
 }else if(mode.rfind("presentation-",0)==0){runPresentationCase(mode);
 }else if(mode=="volume"){
  audioSetVolume(255);assert(audioPlay(AudioCue::VolumePreview));assert(events.back().master==255);tick(25);assert(master==255);
  audioSetVolume(26);assert(audioPlay(AudioCue::VolumePreview));assert(events.back().master==255);tick(50);assert(master==26);
  assert(audioPlay(AudioCue::Selection));assert(events.back().master==26);
 }else if(mode=="landings"){
  const AudioCue cues[]={AudioCue::PhoenixLand,AudioCue::PhoenixFollow,AudioCue::PhoenixThird,AudioCue::PhoenixFollow,AudioCue::PhoenixFollow};
  for(unsigned i=0;i<5;++i){tick(i*170);assert(audioQueueLanding(cues[i],now,now));}
  assert(events.size()==5&&audioDiagnostics().pending==0);
  for(unsigned i=0;i<5;++i){assert(events[i].at==i*170&&!events[i].replace);}
  assert(audioLandingsBusy());tick(2000);assert(!audioLandingsBusy());
 }else if(mode=="landing-output-rejection"){
  rejectFromCall=1;
  for(unsigned i=0;i<5;++i)assert(audioQueueLanding(AudioCue::PhoenixFollow,now,now));
  assert(audioDiagnostics().pending==5&&audioLandingsBusy());
  tick(2999);assert(events.empty()&&audioLandingsBusy());
  tick(3000);assert(events.empty()&&!audioLandingsBusy());
  assert(audioDiagnostics().pending==0&&audioDiagnostics().failed==5&&audioDiagnostics().lastResult==AudioResult::QueueRejected);
  rejectFromCall=0;tick(3001);assert(audioQueueLanding(AudioCue::PhoenixLand,now,now));
  assert(events.size()==1&&audioDiagnostics().pending==0);
 }else if(mode=="landing-output-recovers"){
  rejectFromCall=1;
  for(unsigned i=0;i<3;++i)assert(audioQueueLanding(AudioCue::PhoenixFollow,now,now));
  tick(2999);rejectFromCall=0;tick(3000);tick(3001);tick(3002);
  assert(events.size()==3&&audioDiagnostics().pending==0&&audioDiagnostics().failed==0);
  for(const auto&e:events)assert(e.frames==audioCueInfo(AudioCue::PhoenixFollow).frames&&!e.replace);
  tick(4000);assert(!audioLandingsBusy());
 }else if(mode=="landing-output-paused"){
  rejectFromCall=1;assert(audioQueueLanding(AudioCue::PhoenixLand,now,now));
  tick(1000);audioSetGameplayPaused(true);tick(11000);
  assert(audioLandingsBusy()&&audioDiagnostics().failed==0);
  audioSetGameplayPaused(false);tick(11001);tick(14000);
  assert(audioLandingsBusy()&&audioDiagnostics().failed==0);
  tick(14001);assert(!audioLandingsBusy()&&audioDiagnostics().failed==1);
 }else if(mode=="landing-output-busy"){
  for(unsigned i=0;i<5;++i)assert(audioQueueLanding(AudioCue::PhoenixThird,now,now));
  assert(events.size()==4&&audioDiagnostics().pending==1);
  tick(500);assert(events.size()==4&&audioDiagnostics().failed==0);
  tick(1001);assert(events.size()==5&&audioDiagnostics().pending==0&&audioDiagnostics().failed==0);
  tick(2002);assert(!audioLandingsBusy());
 }else if(mode=="landing-output-wrap"){
  tick(UINT32_MAX-1000);rejectFromCall=1;assert(audioQueueLanding(AudioCue::ReelStop,now,now));
  tick(1998);assert(audioLandingsBusy()&&audioDiagnostics().failed==0);
  tick(1999);assert(!audioLandingsBusy()&&audioDiagnostics().failed==1);
 }else if(mode=="landing-output-cue-specific"){
  rejectFrames=audioCueInfo(AudioCue::PhoenixThird).frames;
  assert(audioQueueLanding(AudioCue::PhoenixThird,now,now));
  assert(audioQueueLanding(AudioCue::PhoenixFollow,now,now));
  tick(3000);assert(events.size()==1&&events.back().frames==audioCueInfo(AudioCue::PhoenixFollow).frames);
  assert(audioDiagnostics().failed==1&&audioDiagnostics().pending==0);
 }else if(mode=="landing-output-busy-resets-fault"){
  rejectFromCall=1;assert(audioQueueLanding(AudioCue::PhoenixLand,now,now));tick(2000);
  rejectFromCall=0;for(unsigned i=0;i<4;++i)assert(audioPlay(AudioCue::PhoenixThird));
  tick(2500);assert(audioDiagnostics().failed==0);
  rejectFromCall=playCalls+1;tick(3001);tick(6000);assert(audioDiagnostics().failed==0&&audioLandingsBusy());
  tick(6001);assert(audioDiagnostics().failed==1&&!audioLandingsBusy());
 }else if(mode=="landing-output-clock-domain"){
  tick(100000);rejectFromCall=1;assert(audioQueueLanding(AudioCue::PhoenixLand,5,5));
  tick(102999);assert(audioLandingsBusy()&&audioDiagnostics().failed==0);
  tick(103000);assert(!audioLandingsBusy()&&audioDiagnostics().failed==1);
 }else if(mode=="landing-output-before-update"){
  now=100000;absoluteNow=100000;rejectFromCall=1;
  assert(audioQueueLanding(AudioCue::PhoenixLand,5,5));
  tick(100001);assert(audioLandingsBusy()&&audioDiagnostics().failed==0);
  tick(102999);assert(audioLandingsBusy()&&audioDiagnostics().failed==0);
  tick(103000);assert(!audioLandingsBusy()&&audioDiagnostics().failed==1);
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
 }else if(mode=="fifo-output-rejection"||mode=="fifo-win-output-rejection"){
  const auto cue=mode=="fifo-output-rejection"?AudioCue::CashIn:AudioCue::CountUp;
  const auto channel=channelFor(cue);const auto duration=audioCueDurationMs(cue);
  for(unsigned i=0;i<5;++i)assert(audioPlay(cue));
  rejectFromCall=playCalls+1;
  tick(duration);assert(audioDiagnostics().pending==4&&!browserAudioQueued(channel));
  tick(duration+2999);assert(audioDiagnostics().pending==4&&audioDiagnostics().failed==0);
  tick(duration+3000);assert(events.size()==1&&audioDiagnostics().pending==0&&audioDiagnostics().failed==4);
  assert(audioDiagnostics().hardwareQueued==1&&audioDiagnostics().lastResult==AudioResult::QueueRejected&&!audioFeatureBusy());
  rejectFromCall=0;assert(audioPlay(cue));assert(events.size()==2);
 }else if(mode=="fifo-output-lanes-independent"){
  assert(audioPlay(AudioCue::CountUp));assert(audioPlay(AudioCue::CountUp));
  assert(audioPlay(AudioCue::CashIn));assert(audioPlay(AudioCue::FreeStart));
  rejectFrames=audioCueInfo(AudioCue::CountUp).frames;
  tick(audioCueDurationMs(AudioCue::CashIn));assert(cueEvents(AudioCue::FreeStart)==1&&audioDiagnostics().pending==1);
  const auto start=audioCueDurationMs(AudioCue::CountUp);tick(start);tick(start+3000);
  assert(audioDiagnostics().pending==0&&audioDiagnostics().failed==1&&audioDiagnostics().hardwareQueued==3);
  assert(browserAudioQueued(4)&&audioFeatureBusy());
 }else if(mode=="fifo-output-cash-switch"){
  assert(audioPlay(AudioCue::CashIn));assert(audioPlay(AudioCue::WisdomThreeStart));assert(audioPlay(AudioCue::CashIn));
  rejectFromCall=playCalls+1;const auto duration=audioCueDurationMs(AudioCue::CashIn);
  tick(duration);tick(duration+2000);audioSetGameplayPaused(true);
  tick(duration+4000);tick(duration+6999);assert(audioDiagnostics().failed==0&&audioDiagnostics().pending==2);
  tick(duration+7000);assert(audioDiagnostics().failed==1&&audioDiagnostics().pending==1&&audioDiagnostics().lastCue==AudioCue::CashIn);
  audioSetGameplayPaused(false);tick(duration+7001);tick(duration+10000);
  assert(audioDiagnostics().failed==1&&audioDiagnostics().pending==1);
  tick(duration+10001);assert(audioDiagnostics().failed==2&&audioDiagnostics().pending==0);
 }else if(mode=="fifo-output-recovers"){
  const auto duration=audioCueDurationMs(AudioCue::CashIn);
  assert(audioPlay(AudioCue::CashIn));assert(audioPlay(AudioCue::WisdomThreeStart));assert(audioPlay(AudioCue::FreeStart));
  rejectFromCall=playCalls+1;tick(duration);tick(duration+2999);
  rejectFromCall=0;tick(duration+3000);
  assert(events.size()==2&&cueEvents(AudioCue::WisdomThreeStart)==1&&audioDiagnostics().pending==1&&audioDiagnostics().failed==0);
  tick(duration+3000+audioCueDurationMs(AudioCue::WisdomThreeStart));
  assert(events.size()==3&&cueEvents(AudioCue::FreeStart)==1&&audioDiagnostics().pending==0&&audioDiagnostics().failed==0);
 }else if(mode=="fifo-output-paused"){
  const auto duration=audioCueDurationMs(AudioCue::CashIn);
  assert(audioPlay(AudioCue::CashIn));assert(audioPlay(AudioCue::WisdomThreeStart));rejectFromCall=playCalls+1;
  tick(duration);tick(duration+1000);audioSetGameplayPaused(true);tick(duration+11000);
  assert(audioDiagnostics().pending==1&&audioDiagnostics().failed==0);
  audioSetGameplayPaused(false);tick(duration+11001);tick(duration+14000);
  assert(audioDiagnostics().pending==1&&audioDiagnostics().failed==0);
  tick(duration+14001);assert(!audioFeatureBusy()&&audioDiagnostics().pending==0&&audioDiagnostics().failed==1);
 }else if(mode=="fifo-cash-output-rejection"){
  const auto duration=audioCueDurationMs(AudioCue::FreeStart);
  assert(audioPlay(AudioCue::FreeStart));assert(audioPlay(AudioCue::WisdomThreeStart));assert(audioPlay(AudioCue::CashIn));
  audioSetGameplayPaused(true);rejectFromCall=playCalls+1;tick(duration);tick(duration+3000);
  assert(audioDiagnostics().pending==1&&audioDiagnostics().failed==1&&audioDiagnostics().lastCue==AudioCue::CashIn);
  assert(cueEvents(AudioCue::CashIn)==0&&cueEvents(AudioCue::WisdomThreeStart)==0);
  rejectFromCall=0;tick(duration+3100);assert(audioDiagnostics().pending==1);
  audioSetGameplayPaused(false);tick(duration+3101);
  assert(cueEvents(AudioCue::WisdomThreeStart)==1&&audioDiagnostics().pending==0&&audioDiagnostics().failed==1);
 }else if(mode=="fifo-output-cue-specific"){
  const auto duration=audioCueDurationMs(AudioCue::CashIn);
  assert(audioPlay(AudioCue::CashIn));assert(audioPlay(AudioCue::WisdomThreeStart));assert(audioPlay(AudioCue::FreeStart));
  rejectFrames=audioCueInfo(AudioCue::WisdomThreeStart).frames;
  tick(duration);tick(duration+3000);
  assert(events.size()==2&&cueEvents(AudioCue::FreeStart)==1&&cueEvents(AudioCue::WisdomThreeStart)==0);
  assert(audioDiagnostics().pending==0&&audioDiagnostics().failed==1&&audioDiagnostics().hardwareQueued==2);
 }else if(mode=="fifo-output-busy-resets-fault"){
  const auto duration=audioCueDurationMs(AudioCue::CashIn);
  assert(audioPlay(AudioCue::CashIn));assert(audioPlay(AudioCue::WisdomThreeStart));rejectFromCall=playCalls+1;
  tick(duration);tick(duration+2000);rejectFromCall=0;
  assert(queueNative(AudioCue::FreeStart,1,false));tick(duration+2001);
  rejectFromCall=playCalls+1;tick(duration+2000+audioCueDurationMs(AudioCue::FreeStart));
  const auto start=now;tick(start+2999);assert(audioDiagnostics().failed==0&&audioDiagnostics().pending==1);
  tick(start+3000);assert(audioDiagnostics().failed==1&&audioDiagnostics().pending==0);
 }else if(mode=="fifo-output-wrap"){
  tick(UINT32_MAX-2000);assert(audioPlay(AudioCue::CashIn));assert(audioPlay(AudioCue::FreeStart));
  rejectFromCall=playCalls+1;const uint32_t start=now+audioCueDurationMs(AudioCue::CashIn);tick(start);
  tick(start+2999);assert(audioDiagnostics().pending==1&&audioDiagnostics().failed==0);
  tick(start+3000);assert(audioDiagnostics().pending==0&&audioDiagnostics().failed==1&&!audioFeatureBusy());
 }else if(mode=="fifo-output-stop-resets-fault"||mode=="fifo-output-mute-resets-fault"||mode=="fifo-output-init-resets-fault"){
  const auto duration=audioCueDurationMs(AudioCue::CashIn);
  assert(audioPlay(AudioCue::CashIn));assert(audioPlay(AudioCue::WisdomThreeStart));rejectFromCall=playCalls+1;
  tick(duration);tick(duration+2000);
  if(mode=="fifo-output-stop-resets-fault")audioStopCue(AudioCue::WisdomThreeStart);
  else if(mode=="fifo-output-mute-resets-fault"){audioSetMuted(true);audioSetMuted(false);}
  else audioInit(false);
  assert(audioDiagnostics().pending==0);rejectFromCall=0;
  assert(audioPlay(AudioCue::CashIn));assert(audioPlay(AudioCue::FreeStart));rejectFromCall=playCalls+1;
  const auto start=now+duration;tick(start);tick(start+2999);
  assert(audioDiagnostics().pending==1&&audioDiagnostics().failed==0);
  tick(start+3000);assert(audioDiagnostics().pending==0&&audioDiagnostics().failed==1);
 }else if(mode=="fifo-output-before-update"){
  assert(audioPlay(AudioCue::CashIn));assert(audioPlay(AudioCue::FreeStart));
  now=100000;absoluteNow=100000;rejectFromCall=playCalls+1;audioUpdate(now);
  tick(102999);assert(audioDiagnostics().pending==1&&audioDiagnostics().failed==0);
  tick(103000);assert(audioDiagnostics().pending==0&&audioDiagnostics().failed==1);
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
