// Actual production UI/backend with committed test presentations. No natural-win,
// speaker, DMA or music-worker claim. Clock/borrowed sink and fences are controlled.
#include <M5Unified.h>
#include "audio.h"
#include "audio_music.h"
#include "audio_cues.h"
#include "phoenix_random.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <string>
#include <vector>
#ifdef __APPLE__
#include <CommonCrypto/CommonDigest.h>
#else
#include <openssl/sha.h>
#endif
namespace fs=std::filesystem;
static uint32_t clockMs=1000;
uint32_t millis(){return clockMs;}
uint32_t micros(){return uint32_t(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());}
void delay(uint32_t value){clockMs+=value;}
void browserPresent(const uint16_t*,int,int,uint8_t,uint8_t){}
bool browserAudioAvailable(){return true;}
void browserAudioMaster(uint8_t,unsigned,bool){}
void browserAudioGain(uint8_t,uint8_t){}
bool browserButtonPressed(unsigned){return false;}
int browserSha256(const unsigned char*p,size_t n,unsigned char*out,int sha224){
 if(sha224)return -1;
#ifdef __APPLE__
 CC_SHA256(p,CC_LONG(n),out);
#else
 SHA256(p,n,out);
#endif
 return 0;
}
int xTaskCreatePinnedToCore(void(*)(void*),const char*,unsigned,void*,unsigned,void*,unsigned){return 0;}
void vTaskDelay(uint32_t value){clockMs+=value;}
#include <deque>
#include <cassert>
#include <sstream>
bool observedEntry(AudioCue,bool,uint32_t);
bool observedPresentation(bool,uint64_t,uint8_t,uint32_t);
#define audioSetEntryCueWindow observedEntry
#define audioSetPresentationCountUpWindow observedPresentation
#define UI_HOST_TEST
#define UI_WISDOM_BACKEND_TEST
#ifdef TEST_REAL_LANDINGS
#define UI_LANDING_BACKEND_TEST
#endif
#define UI_MUSIC_TEST_HOOK
#include "ui.cpp"
#undef audioSetEntryCueWindow
#undef audioSetPresentationCountUpWindow
#include "fixtures/major_panel_187.inc"
struct Pub {unsigned frame;bool inFrame,presentation,active;uint64_t action;unsigned unit;uint32_t elapsed;int phase;};
struct Voice {uint64_t end;const int16_t* data;size_t frames;uint32_t hash;};
struct Submission {uint32_t wall,age;unsigned channel,frames,rate;uint32_t hash;int phase;bool window;unsigned unit,offset;const int16_t* data;};
static std::vector<Pub> pubs;static std::vector<Submission> submissions;
static std::deque<Voice> voices[8];static uint64_t absoluteWall=0;static uint32_t seenWall=0;
static unsigned frameSerial=0;static bool inFrame=false,windowSubmitting=false;
static uint32_t windowElapsed=0;static unsigned windowUnit=0;
static std::vector<int16_t> countup;static bool learningCountUp=false;static bool rejectMajor=false,rejectLandings=false,rejectCash=false;static unsigned rejectEntry=0;
static unsigned entropyCalls=0;static uint32_t initialWall=0;
static uint32_t fnv(const int16_t* p,size_t n){uint32_t h=2166136261u;for(size_t i=0;i<n;++i){const uint16_t v=uint16_t(p[i]);h=(h^uint8_t(v))*16777619u;h=(h^uint8_t(v>>8))*16777619u;}return h;}
static uint64_t bytesHash(const void* p,size_t n){auto*b=static_cast<const uint8_t*>(p);uint64_t h=14695981039346656037ull;while(n--)h=(h^*b++)*1099511628211ull;return h;}
static void syncAbsolute(){absoluteWall+=uint32_t(clockMs-seenWall);seenWall=clockMs;}
unsigned browserAudioQueued(unsigned c){syncAbsolute();auto& q=voices[c];while(!q.empty()&&q.front().end<=absoluteWall)q.pop_front();for(const auto& v:q)assert(fnv(v.data,v.frames)==v.hash);return unsigned(q.size());}
bool browserAudioPlay(const int16_t* data,size_t n,uint32_t rate,bool stereo,uint32_t repeat,unsigned c,bool replace){
 assert(!stereo&&repeat==1&&c<8);syncAbsolute();auto& q=voices[c];browserAudioQueued(c);
 if(rejectMajor&&c==4&&phase==Phase::Jackpot)return false;
 if(rejectLandings&&(c==1||c==2||c==5||c==7))return false;
 if(rejectCash&&c==4&&n==audioCueInfo(AudioCue::CashIn).frames)return false;
 if(c==4&&n==156996&&rejectEntry){--rejectEntry;return false;}
 if(learningCountUp){assert(c==3&&rate==22050&&n==24696);countup.assign(data,data+n);}
 if(replace)q.clear();if(q.size()>=2)return false;
 const uint64_t start=q.empty()?absoluteWall:std::max(absoluteWall,q.back().end);
 const uint32_t hash=fnv(data,n);q.push_back({start+(n*1000ull+rate-1)/rate,data,n,hash});
 unsigned offset=0;
 if(windowSubmitting&&c==4){
  offset=uint64_t(windowElapsed)*22050/1000;
  const unsigned remaining=countup.size()-offset,fade=std::min(remaining,88u);
  if(!offset){assert(n==countup.size()&&hash==fnv(countup.data(),countup.size()));}
  else if(n==fade){for(unsigned i=0;i<fade;++i)assert(data[i]==int16_t(int32_t(countup[offset+i])*int32_t(i)/int32_t(std::max(1u,fade-1))));}
  else{assert(n==remaining-fade);assert(!std::memcmp(data,countup.data()+offset+fade,n*2));}
 }
 submissions.push_back({clockMs,uint32_t(uiGameMillis()-phaseAt),c,unsigned(n),rate,hash,int(phase),windowSubmitting,windowUnit,offset,data});return true;
}
void browserAudioStop(int c){if(c<0)for(auto& q:voices)q.clear();else voices[c].clear();}
static MusicDiagnostics music{};
bool audioMusicInit(){music.ready=music.awardSourceReady=music.twinSourceReady=true;return true;}
void audioMusicRequest(FeatureMusicPart p){music.part=p;}void audioMusicRoute(FeatureMusicPart p,bool,bool){music.part=p;}
void audioMusicBeginAudition(FeatureMusicPart){}
void audioMusicBeginAward(FeatureMusicPart p){music.part=p;}void audioMusicStop(){music.part=FeatureMusicPart::Off;}
uint32_t audioMusicStopFence(){audioMusicStop();return 1;}bool audioMusicStopFenceReady(uint32_t){return true;}
void audioMusicVolume(uint8_t){}MusicDiagnostics audioMusicDiagnostics(){return music;}
bool observedEntry(AudioCue cue,bool active,uint32_t elapsed){pubs.push_back({frameSerial,inFrame,false,active,0,0,elapsed,int(phase)});return audioSetEntryCueWindow(cue,active,elapsed);}
bool observedPresentation(bool active,uint64_t action,uint8_t unit,uint32_t elapsed){
 pubs.push_back({frameSerial,inFrame,true,active,action,unit,elapsed,int(phase)});
 windowSubmitting=active;windowElapsed=elapsed;windowUnit=unit;
 const bool ok=audioSetPresentationCountUpWindow(active,action,unit,elapsed);windowSubmitting=false;return ok;
}
static bool entropy(void* c,uint8_t* out,size_t n){auto& calls=*static_cast<unsigned*>(c);++calls;for(size_t i=0;i<n;++i)out[i]=uint8_t(13+37*i+11*calls);return true;}
static bool owned(){return uiRandomHealthy();}
static void frame(uint32_t step=20){clockMs+=step;syncAbsolute();audioUpdate(clockMs);++frameSerial;inFrame=true;uiFrame();inFrame=false;}
static std::string pixelsSHA(){unsigned char h[32];browserSha256(reinterpret_cast<const unsigned char*>(pixels),sizeof(pixels),h,0);static const char hex[]="0123456789abcdef";std::string s;for(auto c:h){s+=hex[c>>4];s+=hex[c&15];}return s;}
static void arrayJSON(std::ostream& o,const std::vector<std::string>& rows){o<<'[';for(size_t i=0;i<rows.size();++i){if(i)o<<',';o<<rows[i];}o<<']';}
static void freeFixture(bool paid,bool expanded,const std::string& mode){
 auto& p=engine.presentation;p=phoenix::Presentation{};p.valid=p.hasSpinResult=true;p.paidSpin=paid;p.freeSpin=!paid;p.freeAwarded=true;
 p.scatterCount=3;p.freeAwardedCount=paid?6:3;p.freeBefore=paid?0:2;p.beforeMode=paid?Mode::Base:Mode::Free;p.afterMode=Mode::Free;
 p.actionNumber=engine.state.actions;p.meterBefore=p.meterAfter=engine.state.meter;p.balanceBefore=100000;p.stakeMinor=paid?engine.betMinor():0;p.actionWinMinor=p.scatterWinMinor=engine.betMinor()*(paid?phoenix::local::baseScatterBetMultipliers[3]:phoenix::local::freeScatterBetMultipliers[3]);p.balanceAfter=p.balanceBefore-p.stakeMinor+p.actionWinMinor;
 for(auto& c:p.spinResult){c=Cell{};c.symbol=Symbol::Book;}for(unsigned i:{0u,6u,12u}){p.spinResult[i].symbol=Symbol::Scatter;p.spinResult[i].highlight=true;p.scatterMask|=uint16_t(1u<<i);p.winMask|=uint16_t(1u<<i);}
 if(expanded){p.expandedWild=true;for(unsigned i=0;i<15;++i)p.beforeExpansion[i]=p.spinResult[i];}
 engine.state.actions=10;p.actionNumber=10;engine.state.mode=Mode::Free;engine.state.freeSession=engine.state.roundOpen=true;
 engine.state.freeLeft=paid?6:4;engine.state.freePlayed=paid?0:8;engine.state.roundPayout=engine.state.featureWin=p.actionWinMinor;engine.state.balance=p.balanceAfter;
 memcpy(engine.state.cells,p.spinResult,sizeof(p.spinResult));for(auto& c:visible){c=Cell{};c.symbol=Symbol::Book;}copy(previous,visible);copy(holdBase,visible);
 pendingFree=pendingHold=pendingOutro=pendingChained=false;wisdomEntry30={};holdView=false;autoPlay=autoRefill=false;startupWager160=false;displayWin=winFrom=winTo=0;displayBank=100000;
 view=View::Game;phase=Phase::Ready;
 if(mode.find("legacy-")==0){
  p.paidSpin=p.freeSpin=p.freeAwarded=p.hasSpinResult=false;p.holdRespin=p.holdSettled=p.hasHeldResult=true;p.beforeMode=Mode::Hold;p.afterMode=Mode::Free;
  p.meterTriggered=p.holdFromMeter=mode=="legacy-meter";p.actionWinMinor=p.holdWinMinor=p.phoenixWinMinor=600;p.scatterWinMinor=0;p.stakeMinor=0;p.balanceAfter=p.balanceBefore+600;
  for(unsigned i=0;i<15;++i){auto& c=p.heldResult[i];c=Cell{};if(i<6){c.symbol=Symbol::Phoenix;c.prize=100;}}
  copy(visible,p.heldResult);copy(target,visible);copy(previous,visible);copy(holdBase,visible);memcpy(engine.state.cells,visible,sizeof(visible));
  engine.state.roundPayout=engine.state.featureWin=600;engine.state.balance=p.balanceAfter;
  pendingFree=true;pendingFreeCount=3;freeIntroIsRetrigger=true;freeIntroOldTotal=9;holdView=true;collectionNamedDone=false;
  phase=Phase::ReturnWipe;phaseAt=uiGameMillis();afterCollection();
 }else presentAction();
}
static void runFreeCase(const std::string& mode,const fs::path& out,phoenix::random::Service& rng){
 std::ofstream report(out/"proof.json");
 const bool paid=mode.find("initial")==0;const bool rejected=mode=="retrigger-reject";if(rejected)rejectEntry=100000;const bool legacy=mode.find("legacy-")==0;freeFixture(paid,mode=="initial-expand",mode);
 const auto kept=bytesHash(&engine,sizeof(engine)),random=bytesHash(&rng,sizeof(rng));const auto entropyBefore=entropyCalls;
 for(unsigned i=0;i<2000&&phase!=Phase::FreeIntro;++i)frame();assert(phase==Phase::FreeIntro);
 const uint32_t introAt=uiGameMillis();const uint32_t expected=paid?remainingWisdomStart87(uiGameMillis()):legacy?6400:7120;
 assert(phaseMs==expected);
 if(rejected){
  assert(submissions.empty());frame(3001);assert(phase==Phase::FreeIntro&&!audioFeatureBusy()&&audioDiagnostics().lastResult==AudioResult::QueueRejected);
  frame(7120-(uiGameMillis()-phaseAt));assert(phase==Phase::FreeCounter&&submissions.empty());
  assert(bytesHash(&engine,sizeof(engine))==kept&&bytesHash(&rng,sizeof(rng))==random&&entropyCalls==entropyBefore);
  report<<"{\"pass\":true,\"mode\":\"retrigger-reject\",\"counter_game_age\":7120,\"permanent_output_failure_bounded\":true,\"submissions\":0,\"Engine_RNG_entropy_unchanged\":true}\n";return;
 }
 assert(submissions.size()&&submissions[0].frames==(legacy?141120u:156996u));const auto* source=submissions[0].data;assert(submissions[0].hash==audioCueInfo(legacy?AudioCue::FreeStart:AudioCue::WisdomThreeStart).fnv);
 bool pauseChecked=false,rapidBlocked=false,initialSkip=false;
 if(mode=="retrigger-menu"||mode=="initial-menu"||mode=="initial-skip"){
  frame(1000);uiMenu();frame();assert(menuPaused141);const uint32_t age=uiGameMillis()-phaseAt;const auto before=submissions.size();
  frame(8000);assert(uiGameMillis()-phaseAt==age&&submissions.size()==before);
  // Real menu hold-audition, then return to Game WITHOUT a fresh uiFrame.
  for(unsigned i=0;i<20&&menuItem!=10;++i)uiButtonB();uiButtonA();frame();uiButtonA();frame();for(unsigned i=0;i<4;++i)uiButtonB();uiButtonA();frame();assert(testJingleQueued);
  frame(500);uiMenu();frame();uiMenu();frame();for(unsigned i=0;i<20&&menuItem!=8;++i)uiButtonB();uiButtonA();assert(view==View::Game);
  const auto oldPhase=phase;if(!paid||mode=="initial-skip")uiButtonA();
  if(paid&&mode=="initial-skip"){assert(phase==Phase::Ready);initialSkip=true;}else if(paid){assert(phase==oldPhase);}
  else{assert(phase==oldPhase&&audioFeatureBusy());rapidBlocked=true;}
  uiFrame();audioUpdate(clockMs);uiFrame();pauseChecked=true;
  if(!initialSkip){const uint32_t elapsed=paid?uiGameMillis()-wisdomEntry30.cueAt:uiGameMillis()-phaseAt;const size_t offset=uint64_t(elapsed)*22050/1000;assert(submissions.size()>=3&&submissions.back().data==source+offset+88&&submissions.back().frames==156996-offset-88);}
 }
 if(mode=="retrigger-mute"||mode=="retrigger-zero"){
  frame(1000);if(mode=="retrigger-mute")audioSetMuted(true);else audioSetVolume(0);
  frame(2000);const auto before=submissions.size();if(mode=="retrigger-mute")audioSetMuted(false);else audioSetVolume(26);
  audioUpdate(clockMs);assert(submissions.size()==before);uiFrame();audioUpdate(clockMs);assert(submissions.size()>before);assert(submissions.back().data==source+66150+88&&submissions.back().frames==156996-66150-88);
 }
 if(!paid&&mode=="retrigger-normal"){
  const uint32_t age=uiGameMillis()-phaseAt;frame(6400-age);uiButtonA();assert(phase==Phase::FreeIntro);
  frame(719);uiButtonA();assert(phase==Phase::FreeIntro);frame(1);assert(phase==Phase::FreeCounter);
 }
 if(!initialSkip)for(unsigned i=0;i<1500&&(paid?phase!=Phase::Ready:phase!=Phase::FreeCounter);++i){
  frame();if(paid&&phase==Phase::FreeIntro&&!featureAudioBusy()&&uiGameMillis()-wisdomEntry30.cueAt>=7120)uiButtonA();
 }
 assert(paid?phase==Phase::Ready:phase==Phase::FreeCounter);
 assert(bytesHash(&engine,sizeof(engine))==kept&&bytesHash(&rng,sizeof(rng))==random&&entropyCalls==entropyBefore);
 report<<"{\"pass\":true,\"mode\":\""<<mode<<"\",\"intro_phase_ms\":"<<expected<<",\"counter_or_accept_game_age\":"<<uint32_t(uiGameMillis()-introAt)<<",\"entry_source_frames\":"<<(legacy?141120:156996)<<",\"pause_checked\":"<<pauseChecked<<",\"rapid_retrigger_blue_blocked\":"<<rapidBlocked<<",\"initial_manual_skip_contract_preserved\":"<<initialSkip<<",\"submissions\":"<<submissions.size()<<",\"Engine_RNG_entropy_unchanged\":true,\"music_worker_stub_not_acoustic_proof\":true}\n";
}

static void runProtectedCase(const std::string& mode,const fs::path& out,phoenix::random::Service& rng){
 freeFixture(false,false,"retrigger-normal");
 for(unsigned i=0;i<2000&&phase!=Phase::FreeIntro;++i)frame();
 assert(phase==Phase::FreeIntro&&submissions.size()==1&&submissions.front().frames==156996);
 const auto origin=uiGameMillis();const auto gameBefore=bytesHash(&engine,sizeof(engine)),randomBefore=bytesHash(&rng,sizeof(rng));
 const auto entropyBefore=entropyCalls;const auto queuedBefore=audioDiagnostics().hardwareQueued;
 assert(audioPlay(AudioCue::CashIn));assert(audioDiagnostics().pending==1);rejectCash=true;
 frame(7120);assert(phase==Phase::FreeIntro&&audioDiagnostics().failed==0&&audioDiagnostics().pending==1);
 if(mode=="protected-menu"){
  frame(1000);uiMenu();frame(0);assert(menuPaused141);
  const auto age=uint32_t(uiGameMillis()-origin);frame(5000);
  assert(phase==Phase::FreeIntro&&audioDiagnostics().failed==0&&uint32_t(uiGameMillis()-origin)==age);
  uiMenu();frame(0);assert(view==View::Game&&!menuPaused141);
 }
 while(uint32_t(uiGameMillis()-origin)<12000&&phase==Phase::FreeIntro)frame(10);
 assert(phase==Phase::FreeCounter&&!featureAudioBusy()&&audioDiagnostics().pending==0&&audioDiagnostics().failed==1);
 assert(audioDiagnostics().hardwareQueued==queuedBefore&&submissions.size()==1);
 assert(gameBefore==bytesHash(&engine,sizeof(engine))&&randomBefore==bytesHash(&rng,sizeof(rng))&&entropyBefore==entropyCalls);
 rejectCash=false;assert(audioPlay(AudioCue::CashIn));assert(submissions.size()==2&&submissions.back().frames==audioCueInfo(AudioCue::CashIn).frames);
 std::ofstream report(out/"proof.json");report<<"{\"pass\":true,\"mode\":\""<<mode<<"\",\"failed_cues\":1,\"counter_game_age_ms\":"<<uint32_t(uiGameMillis()-origin)<<",\"later_cue_recovers\":true,\"no_failed_cue_counted_audible\":true,\"Engine_RNG_entropy_unchanged\":true,\"borrowed_sink_not_speaker_proof\":true}\n";
}

static void runLandingCase(const std::string& mode,const fs::path& out,phoenix::random::Service& rng){
 engine.presentation={};engine.state.mode=phoenix::Mode::Base;
 engine.state.balance=100000;engine.state.roundPayout=0;engine.state.roundOpen=false;
 pendingFree=pendingHold=pendingOutro=pendingChained=introChained=false;
 holdView=autoPlay=autoRefill=startupWager160=winCuePending=false;
 clearSpinAward();displayBank=100000;displayWin=winFrom=winTo=0;
 view=View::Game;rejectLandings=true;startPhase(Phase::Land,400);
 const auto gameBefore=bytesHash(&engine,sizeof(engine)),randomBefore=bytesHash(&rng,sizeof(rng));
 const auto entropyBefore=entropyCalls;const auto origin=uiGameMillis();
 // Exercise the same production UI cue wrapper that real reel impacts call.
 for(unsigned i=0;i<5;++i)cueStop(uiGameMillis());
 assert(audioLandingsBusy()&&audioDiagnostics().pending==5);
 if(mode=="landing-menu"){
  frame(1000);uiButtonBHold();frame(0);assert(view==View::Menu);
  const auto age=uint32_t(uiGameMillis()-origin);frame(5000);
  assert(phase==Phase::Land&&audioDiagnostics().failed==0&&uint32_t(uiGameMillis()-origin)==age);
  uiMenu();frame(0);assert(view==View::Game);
 }
 while(uint32_t(uiGameMillis()-origin)<4500&&phase!=Phase::Ready)frame(10);
 assert(phase==Phase::Ready&&!audioLandingsBusy()&&audioDiagnostics().pending==0&&audioDiagnostics().failed==5);
 assert(gameBefore==bytesHash(&engine,sizeof(engine))&&randomBefore==bytesHash(&rng,sizeof(rng))&&entropyBefore==entropyCalls);
 assert(submissions.empty());
 const auto failed=audioDiagnostics().failed;rejectLandings=false;
 cueStop(uiGameMillis());assert(submissions.size()==1&&audioDiagnostics().failed==failed);
 assert(submissions.back().frames==audioCueInfo(AudioCue::ReelStop).frames);
 std::ofstream report(out/"proof.json");report<<"{\"pass\":true,\"mode\":\""<<mode<<"\",\"firstReady\":true,\"failed_cues\":5,\"later_cue_recovers\":true,\"no_failed_cue_counted_audible\":true,\"Engine_RNG_entropy_unchanged\":true,\"ready_game_age_ms\":"<<uint32_t(uiGameMillis()-origin)<<",\"borrowed_sink_not_speaker_proof\":true}\n";
}

int main(int argc,char** argv){
 assert(argc==4);const std::string mode=argv[2];const bool wrap=std::string(argv[3])=="wrap";fs::path out=argv[1];fs::create_directories(out);
 clockMs=wrap?0xffff0000u:100000;initialWall=clockMs;
 phoenix::random::Service rng,referenceRng;unsigned referenceEntropy=0;
 assert(rng.initialize(entropy,&entropyCalls)&&uiInitFresh(rng));assert(referenceRng.initialize(entropy,&referenceEntropy));
 phoenix::Engine referenceEngine;assert(referenceEngine.initializeFresh(referenceRng,0));assert(entropyCalls==referenceEntropy);
 uiSetOutcomeCheckpointHandler(owned);audioInit(false);assert(audioRegisterReferenceCues()==11);audioSetVolume(26);// Learn only the registered immutable source through its ordinary lane-3 API.
 learningCountUp=true;assert(audioPlay(AudioCue::CountUp));learningCountUp=false;
 assert(countup.size()==24696&&fnv(countup.data(),countup.size())==audioCueInfo(AudioCue::CountUp).fnv);
 audioStop();audioInit(false);audioSetVolume(26);audioSetMuted(false);
 submissions.clear();pubs.clear();for(auto& q:voices)q.clear();
 assert(uiPrepareEffects());
 if(mode.rfind("protected-",0)==0){runProtectedCase(mode,out,rng);return 0;}
 if(mode.rfind("landing-",0)==0){runLandingCase(mode,out,rng);return 0;}
 if(mode.rfind("initial",0)==0||mode.rfind("retrigger",0)==0||mode.rfind("legacy-",0)==0){runFreeCase(mode,out,rng);return 0;}
 const bool ordinary=mode=="ordinary",grand=mode.rfind("grand",0)==0,pureGrand=mode=="grand-pure",multiple=mode=="multiple";
 const bool tripleShape=mode.rfind("triple",0)==0;
 const std::string caseMode=tripleShape?"double"+mode.substr(6):mode;
 const bool doubleShape=caseMode.rfind("double",0)==0;const unsigned mult=tripleShape?3:doubleShape?2:1;
 const bool stale=caseMode=="double-stale",nested=caseMode=="double-nested";
 const bool eligibleMultiplied=doubleShape&&!stale;const int64_t prior=caseMode=="double-prior"?12345:0;
 const bool credits=caseMode=="double-credits";
 engine.state.coinValue=5;engine.state.actions=11;engine.presentation=phoenix::Presentation{};auto& p=engine.presentation;
 p.valid=p.holdRespin=p.holdSettled=p.hasHeldResult=true;p.roundCompleted=!nested;p.beforeMode=Mode::Hold;p.afterMode=nested?Mode::Free:Mode::Base;p.actionNumber=stale?10:11;p.respinsBefore=1;p.meterBefore=p.meterAfter=engine.state.meter;
 auto cell=[&](unsigned i,phoenix::PrizeKind kind,int64_t value,unsigned multiple,phoenix::money::Unit tag){auto& c=p.heldResult[i];c.symbol=Symbol::Phoenix;c.kind=kind;c.prize=value;c.multiplier=uint8_t(multiple);c.prizeUnit=tag;};
 cell(0,phoenix::PrizeKind::Credits,500,1,phoenix::money::Unit::Credits);
 cell(1,phoenix::PrizeKind::Mini,2000,2,phoenix::money::Unit::ExactMinor);
 if(!ordinary&&!pureGrand)cell(2,phoenix::PrizeKind::Major,credits?14105:70525,mult,credits?phoenix::money::Unit::Credits:phoenix::money::Unit::ExactMinor);
 cell(3,phoenix::PrizeKind::Minor,5000,1,phoenix::money::Unit::Credits);cell(4,phoenix::PrizeKind::Credits,250,1,phoenix::money::Unit::Credits);
 if(multiple)cell(6,phoenix::PrizeKind::Major,33333,1,phoenix::money::Unit::ExactMinor);
 if(grand)for(unsigned i=0;i<15;++i)if(p.heldResult[i].symbol!=Symbol::Phoenix)cell(i,phoenix::PrizeKind::Credits,100,1,phoenix::money::Unit::Credits);
 int64_t cash=0,named=0,total=0;
 for(const auto& c:p.heldResult){int64_t v=0;assert(phoenix::Engine::cellAmountMinor(c,5,v));assert(phoenix::money::add(total,v,total));if(c.symbol==Symbol::Phoenix&&c.kind==phoenix::PrizeKind::Major)named+=v;else cash+=v;}
 p.grandAwarded=engine.state.grandAwarded=grand;p.grandWinMinor=grand?1234567:0;total+=p.grandWinMinor;
 p.phoenixWinMinor=p.holdWinMinor=p.actionWinMinor=total;p.balanceBefore=100000+prior;p.balanceAfter=100000+prior+total;
 std::memcpy(p.heldBefore,p.heldResult,sizeof(p.heldBefore));if(grand){p.heldBefore[14]=Cell{};p.landedMask=1u<<14;}p.heldMask=phoenix::Engine::phoenixMask(p.heldBefore);
 engine.state.mode=nested?Mode::Free:Mode::Base;engine.state.freeSession=engine.state.roundOpen=nested;engine.state.freeLeft=nested?3:0;engine.state.respinsLeft=0;
 engine.state.roundPayout=engine.state.featureWin=prior+total;engine.state.balance=p.balanceAfter;std::memcpy(engine.state.cells,p.heldResult,sizeof(engine.state.cells));
 copy(visible,p.heldBefore);copy(previous,visible);copy(holdBase,visible);holdView=holdBackdropCaptured=true;collectionNamedDone=fountainActive=false;pendingFree=pendingHold=pendingChained=pendingOutro=false;startupWager160=autoRefill=false;autoPlay=caseMode=="double-auto-stop";displayWin=winFrom=winTo=prior;displayBank=p.balanceBefore;view=View::Game;phase=Phase::Ready;clearSpinAward();
 const auto engineBefore=bytesHash(&engine,sizeof(engine)),rngBefore=bytesHash(&rng,sizeof(rng));const unsigned entropyBefore=entropyCalls;
 presentAction();std::vector<std::string> phases,pictures;std::set<uint32_t> seen;int previousPhase=-1;
 const uint32_t marks[]={0,499,500,5099,5100,5547,5548,5726,5727,7899,7900,8519,8520,8599,8600,8601,9060,9539,9540,9639,9640,9999,10000,10159,10160,10239,10240,10241,10700,11179,11180,11399,11400,11639,11640,11641,11799,11800,11879,11880,11881,12340,12649,12650,12699,12700,13039,13040,13041,13279,13280,13281,14289,14290,14339,14340,14679,14680,14681,15929,15930,15979,15980,16899,16900,18399,18400,18539,18540,20039,20179,20180,21679,21680};
 bool ready=false,controlDone=false,autoStopped=false,jumped=false;unsigned majorWindows=0;
 const uint32_t origin=uiGameMillis();
 while(uint32_t(uiGameMillis()-origin)<120000){
  if(previousPhase!=int(phase)){previousPhase=int(phase);std::ostringstream r;r<<"{\"at\":"<<uint32_t(uiGameMillis()-origin)<<",\"phase\":\""<<phaseName()<<"\",\"duration\":"<<phaseMs<<'}';phases.push_back(r.str());}
  assert(engineBefore==bytesHash(&engine,sizeof(engine))&&rngBefore==bytesHash(&rng,sizeof(rng))&&entropyCalls==entropyBefore);
  if(phase==Phase::Ready){ready=true;break;}
  const uint32_t age=uint32_t(uiGameMillis()-phaseAt);
  if(phase==Phase::Jackpot){
   assert(phaseMs==(eligibleMultiplied?18400u+1640u*(mult-1):18400u));
   if(std::find(std::begin(marks),std::end(marks),age)!=std::end(marks)&&seen.insert(age).second){
    uiRedraw();frame(0);if(phase!=Phase::Jackpot)continue;
    if(!eligibleMultiplied){
     std::array<uint16_t,240*135> expected{},actual{},saved{};
     std::memcpy(saved.data(),pixels,sizeof(pixels));
     std::fill(std::begin(pixels),std::end(pixels),uint16_t(0x2345));
     awardPanel(age);std::memcpy(actual.data(),pixels,sizeof(pixels));
     std::fill(std::begin(pixels),std::end(pixels),uint16_t(0x2345));
     legacyAwardPanel187(age);std::memcpy(expected.data(),pixels,sizeof(pixels));
     assert(actual==expected);std::memcpy(pixels,saved.data(),sizeof(pixels));
    }
    std::ostringstream r;r<<"{\"age\":"<<age<<",\"sha256\":\""<<pixelsSHA()<<"\"}";pictures.push_back(r.str());
    if(std::getenv("PHOENIX_MAJOR_PREVIEW_DIR")&&caseMode=="double-exact"&&!wrap&&(age==8600||age==10240||age==11880||age==13280||age==14680||age==15980)){
     std::ofstream f(out/("major-"+std::to_string(age)+".rgb565"),std::ios::binary);f.write(reinterpret_cast<const char*>(pixels),sizeof(pixels));
    }
   }
   if(eligibleMultiplied&&caseMode=="double-late"&&!jumped){jumped=true;frame(10300-age);continue;}
   if(eligibleMultiplied&&caseMode=="double-lategap"&&age==8520&&!jumped){jumped=true;frame(10300-age);continue;}
   if(!controlDone&&((caseMode=="double-menu1"&&age==8599)||(caseMode=="double-menu2"&&age==10239)||(caseMode=="double-audition"&&age==8600)||(caseMode=="double-menu3"&&age==11879))){
    controlDone=true;const auto pausedAge=age;uiButtonBHold();frame(0);assert(menuPaused141);frame(5000);assert(uint32_t(uiGameMillis()-phaseAt)==pausedAge);
    if(caseMode=="double-audition"){
     for(unsigned i=0;i<20&&menuItem!=10;++i)uiButtonB();uiButtonA();frame(0);uiButtonA();frame(0);for(unsigned i=0;i<4;++i)uiButtonB();uiButtonA();frame(0);assert(testJingleQueued);frame(500);uiMenu();frame(0);uiMenu();frame(0);
    }
    assert(view==View::Menu);uiMenu();frame(0);assert(view==View::Game&&uint32_t(uiGameMillis()-phaseAt)==pausedAge);
   }
   if(!controlDone&&((caseMode=="double-blue"&&age>=8620)||(caseMode=="double-skip-before"&&age>=7000))){controlDone=true;uiButtonA();assert(phase==Phase::Collect&&!browserAudioQueued(4));continue;}
   if(caseMode=="double-auto-stop"&&age>=8620&&!autoStopped){const auto old=phase;uiButtonA();assert(phase==old&&!autoPlay);autoStopped=true;}
   if(caseMode=="double-auto-stop"&&autoStopped&&age>=8820&&!controlDone){controlDone=true;uiButtonA();assert(phase==Phase::Collect&&!browserAudioQueued(4));continue;}
   if(caseMode=="double-mute"&&age==8600&&!controlDone){controlDone=true;audioSetMuted(true);frame(500);audioSetMuted(false);frame(0);}
   if(caseMode=="double-reject")rejectMajor=true;
  }
  uint32_t step=20;
  if(phase==Phase::Jackpot)for(uint32_t mark:marks)if(mark>uint32_t(uiGameMillis()-phaseAt)){step=std::min(step,mark-uint32_t(uiGameMillis()-phaseAt));break;}
  frame(step);
 }
 const int64_t expectedBank=engine.state.roundOpen?engine.state.balance-engine.state.roundPayout:p.balanceAfter;
 assert(ready&&displayWin==prior+total&&displayBank==expectedBank&&engineBefore==bytesHash(&engine,sizeof(engine)));
 std::set<unsigned> observedUnits;
 for(const auto& s:submissions)if(s.window){++majorWindows;assert(s.channel==4);observedUnits.insert(s.unit);}
 if((eligibleMultiplied||caseMode=="single")){
  if(caseMode=="double-skip-before"||caseMode=="double-reject")assert(majorWindows==0);
  else if(caseMode=="double-late")assert(observedUnits==(tripleShape?std::set<unsigned>{2,3}:std::set<unsigned>{2}));
  else if(caseMode=="double-blue"||caseMode=="double-auto-stop")assert(observedUnits==std::set<unsigned>{1});
  else assert(observedUnits==(tripleShape?std::set<unsigned>{1,2,3}:eligibleMultiplied?std::set<unsigned>{1,2}:std::set<unsigned>{1}));
 }else assert(majorWindows==0);
 for(const auto& a:pubs)if(a.inFrame&&a.presentation&&a.active){
  assert(a.phase==int(Phase::Jackpot)&&a.action==11);
  for(const auto& b:pubs)if(a.frame==b.frame&&b.inFrame)assert(b.presentation); // no inactive Free cancellation
 }
 assert(rngBefore==bytesHash(&rng,sizeof(rng))&&entropyCalls==entropyBefore);
 assert(rng.beginAction()&&referenceRng.beginAction());for(unsigned i=0;i<phoenix::random::Service::kActionWords;++i){uint32_t a,b;assert(rng.nextWord(a)&&referenceRng.nextWord(b)&&a==b);}rng.endAction();referenceRng.endAction();
 std::ofstream report(out/"proof.json");report<<"{\"mode\":\""<<mode<<"\",\"candidate\":"<<"true"<<",\"wrap\":"<<(wrap?"true":"false")<<",\"pass\":true,\"firstReady\":true,\"Engine_RNG_entropy_unchanged\":true,\"postquery_DRBG_matches_control\":true,\"final_win\":"<<displayWin<<",\"final_bank\":"<<displayBank<<",\"expected_cash\":"<<cash<<",\"expected_named\":"<<named<<",\"expected_total\":"<<prior+total<<",\"presentation_CountUp_submissions\":"<<majorWindows<<",\"one_current_state_owner\":true,\"phases\":";arrayJSON(report,phases);report<<",\"pictures\":";arrayJSON(report,pictures);report<<",\"source_submissions\":[";
 for(size_t i=0;i<submissions.size();++i){const auto&s=submissions[i];if(i)report<<',';report<<"{\"wall\":"<<s.wall<<",\"age\":"<<s.age<<",\"channel\":"<<s.channel<<",\"frames\":"<<s.frames<<",\"window\":"<<(s.window?"true":"false")<<",\"unit\":"<<s.unit<<",\"offset\":"<<s.offset<<'}';}report<<"]}\n";
}
