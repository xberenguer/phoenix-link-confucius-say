#include "double_major.h"
#include <array>
#include <cassert>
#include <cstring>
#include <iostream>
#include <limits>
#include <vector>
// Literal production logical-clock bodies, extracted by build.py. This is
// clock-adapter coverage, not a public button/audio-backend integration test.
namespace clock_control {
enum class View {Game,Menu};enum class UiCheckpointPause {None,Busy};
uint32_t wall=0,uiClockOffset=0,uiPauseWallAt=0,uiPauseGameAt=0;
bool menuPaused141=false,awaitingBonusResume=false;
uint32_t menuPauseWall141=0,menuPauseGame141=0,menuDrawWall141=0;
View view=View::Game;UiCheckpointPause storagePause=UiCheckpointPause::None;
uint32_t uiWallMillis(){return wall;}
#include "clock_excerpt.hpp"
}
namespace dm=double_major;
using namespace phoenix;
struct EntropyContext {unsigned calls=0;};
static bool entropy(void* context,uint8_t* out,size_t count){
 auto& c=*static_cast<EntropyContext*>(context);++c.calls;
 for(size_t i=0;i<count;++i)out[i]=uint8_t(17+31*i+13*c.calls);
 return true; // deterministic EXTERNAL TEST fixture, never product entropy
}
static uint64_t checks=0,timingSamples=0,wrapSamples=0,fixtures=0,fallbacks=0;
#define CHECK(x) do{++checks;if(!(x)){std::cerr<<"failure line "<<__LINE__<<": "<<#x<<'\n';return 1;}}while(0)
static Cell named(PrizeKind kind,money::Unit unit,int64_t value,unsigned mult){
 Cell c;c.symbol=Symbol::Phoenix;c.kind=kind;c.prizeUnit=unit;c.prize=value;c.multiplier=uint8_t(mult);return c;
}
static bool commit(Engine& e,int64_t prior){
 int64_t total=0;
 for(const auto& c:e.presentation.heldResult){int64_t n=0;if(!Engine::cellAmountMinor(c,e.state.coinValue,n)||!money::add(total,n,total))return false;}
 auto& p=e.presentation;p.phoenixWinMinor=p.holdWinMinor=p.actionWinMinor=total;
 if(!money::add(prior,total,e.state.roundPayout))return false;
 e.state.balance=e.state.featureWin=e.state.roundPayout;
 p.balanceBefore=prior;p.balanceAfter=e.state.balance;
 std::memcpy(p.heldBefore,p.heldResult,sizeof(p.heldBefore));return true;
}
static bool setup(Engine& e,int64_t denomination,money::Unit unit,int64_t value,unsigned mult,bool companions=true){
 e.state=State{};e.state.coinValue=denomination;
 e.state.practiceState=true;e.state.customJackpotMask=4;
 e.state.jackpotCoins[2]=123456;e.state.jackpotUnits[2]=money::Unit::ExactMinor;
 e.presentation=Presentation{};auto& p=e.presentation;
 p.valid=p.holdSettled=p.hasHeldResult=p.roundCompleted=true;
 p.beforeMode=Mode::Hold;p.afterMode=Mode::Base;p.actionNumber=e.state.actions;
 p.heldResult[2]=named(PrizeKind::Major,unit,value,mult);
 if(companions){
  p.heldResult[0]=named(PrizeKind::Credits,money::Unit::Credits,500,1);
  p.heldResult[4]=named(PrizeKind::Mini,money::Unit::ExactMinor,2000,2);
  p.heldResult[7]=named(PrizeKind::Minor,money::Unit::Credits,5000,3);
 }
 return commit(e,0);
}
int main(){
 EntropyContext ca,cb;random::Service ra,rb;
 CHECK(ra.initialize(entropy,&ca)&&rb.initialize(entropy,&cb));
 Engine e,control;CHECK(e.initializeFresh(ra,0)&&control.initializeFresh(rb,0));
 CHECK(ca.calls==cb.calls);
 const auto entropyBefore=ca.calls;
 // All valid denomination/unit combinations, odd cents, cap values, and a
 // prior prefix reaching exactly INT64_MAX. No settlement is performed.
 for(int64_t denomination:local::denominations)for(auto unit:{money::Unit::Credits,money::Unit::ExactMinor})
  for(unsigned amount=0;amount<3;++amount)for(unsigned priorCase=0;priorCase<3;++priorCase){
   const int64_t cap=unit==money::Unit::Credits?local::maximumCreditPrize:local::maximumCreditPrize*denomination;
   const int64_t value=amount==0?1:amount==1?14105:cap;
   CHECK(setup(e,denomination,unit,value,2));
   const int64_t settled=e.presentation.phoenixWinMinor;
   const int64_t prior=priorCase==0?0:priorCase==1?12345:std::numeric_limits<int64_t>::max()-settled;
   CHECK(commit(e,prior));
   if(priorCase==1){e.presentation.roundCompleted=false;e.presentation.afterMode=Mode::Free;e.state.mode=Mode::Free;e.state.freeSession=true;}
   if(priorCase==2){e.presentation.chainedHoldEntered=true;e.state.pendingMeterHolds=1;}
   Cell shown[kCells];std::memcpy(shown,e.presentation.heldResult,sizeof(shown));shown[2].highlight=true;
   std::array<unsigned char,sizeof(Engine)> before;std::memcpy(before.data(),&e,sizeof(e));
   dm::Reason why;const auto plan=dm::build(e,shown,&why);
   CHECK(plan&&why==dm::Reason::Double&&plan->cell==2);++fixtures;
   int64_t base=0,total=0;CHECK(Engine::cellBaseAmountMinor(shown[2],denomination,base));
   CHECK(Engine::cellAmountMinor(shown[2],denomination,total));
   CHECK(plan->unitMinor==base&&plan->totalMinor==total&&total==base*2);
   CHECK(plan->priorMinor==prior&&plan->cashMinor+total==settled);
   CHECK(plan->handoffFloorMinor==e.state.roundPayout-plan->cashMinor);
   CHECK(plan->handoffFloorMinor-prior==total);
   const uint32_t points[]={0,499,500,5099,5100,5547,5548,5726,5727,7899,7900,8599,8600,9060,9539,9540,
     10239,10240,10700,11639,11640,13039,13040,14289,14290,14339,14340,18400,18539,18540,20039,20040,20041};
   for(uint32_t age:points){
    auto sample=dm::sample(*plan,age);++timingSamples;
    CHECK(sample.displayedMinor==(age<8600?0:age<10240?base:total));
    CHECK(sample.animationElapsed==age);
    CHECK(sample.revealBand==(age>=11640&&age<13040));
    CHECK(sample.exitBand==(age>=18540&&age<20040));
    CHECK(sample.finished==(age>=20040));
   }
   CHECK(std::memcmp(before.data(),&e,sizeof(e))==0);
  }
 // ExactMinor and Credits can encode the same locked $705.25 unit. Future
 // table changes do not reprice a locked cell.
 std::optional<dm::Plan> monetaryPlans[2];
 for(unsigned i=0;i<2;++i){
  CHECK(setup(e,5,i?money::Unit::Credits:money::Unit::ExactMinor,i?14105:70525,2));
  monetaryPlans[i]=dm::build(e,e.presentation.heldResult);CHECK(monetaryPlans[i]);
  CHECK(monetaryPlans[i]->unitMinor==70525&&monetaryPlans[i]->totalMinor==141050);
  int64_t table=0;CHECK(e.jackpotAmountMinor(2,table));CHECK(table!=monetaryPlans[i]->unitMinor);
 }
 // Every millisecond and two wrap origins, including slow jumps over both
 // impacts. Samples are derived values, not mutable award/cue events.
 const auto plan=*monetaryPlans[0];int64_t last=0;unsigned opaqueCount=0;
 for(uint32_t age=0;age<=30000;++age){
  const auto s=dm::sample(plan,age);++timingSamples;
  CHECK(s.displayedMinor>=last);last=s.displayedMinor;
  CHECK(s.displayedMinor==(age<8600?0:age<10240?70525:141050));
  CHECK(s.flight==(age>=7900&&age<9060?1:age>=9540&&age<10700?2:0));
  if(s.flight)CHECK(s.pickupAge==age-(s.flight==1?7900:9540));
  CHECK(dm::fillOpacity(s)==(age<=11640?0:age>=13040?255:(age-11640)*255/1400));
  CHECK(dm::opaqueBirdFire(age)==(age>=5548&&age<=5726));opaqueCount+=dm::opaqueBirdFire(age);
  for(uint32_t origin:{25000u,0xffffe000u,0xffffff00u}){
   const auto wrapped=dm::at(plan,uint32_t(origin+age),origin);++wrapSamples;
   CHECK(wrapped.displayedMinor==s.displayedMinor&&wrapped.flight==s.flight&&
         wrapped.animationElapsed==s.animationElapsed&&wrapped.fillSample==s.fillSample&&wrapped.finished==s.finished);
  }
 }
 CHECK(opaqueCount==179);
 CHECK(dm::sample(plan,20040).displayedMinor==plan.totalMinor); // skip destination, no settlement
 CHECK(dm::sample(plan,18400).finished==false);
 // Interleaved samples are reentrant and retain copied locked values even
 // while another committed fixture/table is being inspected.
 CHECK(setup(e,25,money::Unit::ExactMinor,110001,2));
 const auto other=dm::build(e,e.presentation.heldResult);CHECK(other);
 for(uint32_t age:{0u,8599u,8600u,10239u,10240u,20040u}){
  const auto a=dm::sample(plan,age),b=dm::sample(*other,age);
  CHECK(a.displayedMinor==(age<8600?0:age<10240?70525:141050));
  CHECK(b.displayedMinor==(age<8600?0:age<10240?110001:220002));
 }
 // The actual extracted UI clock functions freeze on both sides of each
 // impact, preserve elapsed on resume, and continue across uint32 wrap.
 unsigned menuClockCases=0;
 for(uint32_t origin:{25000u,0xffffe000u})for(uint32_t pausedAge:{8599u,8600u,8601u,10239u,10240u,10241u})
  for(uint32_t pauseDuration:{1u,1640u,100000u}){
   using namespace clock_control;
   wall=uint32_t(origin+pausedAge);uiClockOffset=0;menuPaused141=false;storagePause=UiCheckpointPause::None;view=View::Game;
   syncMenuPause141();CHECK(uiGameMillis()==wall);
   const auto before=dm::at(plan,uiGameMillis(),origin);
   view=View::Menu;syncMenuPause141();wall+=pauseDuration;
   const auto paused=dm::at(plan,uiGameMillis(),origin);
   CHECK(paused.displayedMinor==before.displayedMinor&&paused.animationElapsed==before.animationElapsed);
   view=View::Game;syncMenuPause141();CHECK(uint32_t(uiGameMillis()-origin)==pausedAge);
   ++wall;const auto resumed=dm::at(plan,uiGameMillis(),origin);
   CHECK(resumed.displayedMinor==dm::sample(plan,pausedAge+1).displayedMinor&&resumed.animationElapsed==pausedAge+1);
   ++menuClockCases;
  }
 // Unsupported shapes and malformed eligible contexts return a literal
 // Legacy decision without executing any caller fault/phase/audio function.
 for(unsigned variant:{0u,2u,3u,4u,5u,6u,7u,8u,9u,10u,11u,12u,13u,14u,15u,16u,17u,18u,19u,20u,21u,22u,23u,24u,25u}){
  CHECK(setup(e,5,money::Unit::ExactMinor,70525,2));
  auto& p=e.presentation;
  switch(variant){
   case 0:p.heldResult[2].multiplier=1;CHECK(commit(e,0));break;
   case 2:p.heldResult[6]=named(PrizeKind::Major,money::Unit::ExactMinor,33333,1);CHECK(commit(e,0));break;
   case 3:p.grandAwarded=true;p.grandWinMinor=900000;break;
   case 4:p.valid=false;break;
   case 5:p.holdSettled=false;break;
   case 6:p.hasHeldResult=false;break;
   case 7:p.heldResult[2].prize=0;break;
   case 8:p.heldResult[2].prize=-1;break;
   case 9:p.heldResult[2].prizeUnit=money::Unit(99);break;
   case 10:e.state.coinValue=0;break;
   case 11:e.state.coinValue=-1;break;
   case 12:e.state.coinValue=std::numeric_limits<int64_t>::max();break;
   case 13:p.phoenixWinMinor=-1;break;
   case 14:--p.phoenixWinMinor;break;
   case 15:e.state.roundPayout=p.phoenixWinMinor-1;break;
   case 16:e.state.roundPayout=-1;break;
   case 17:p.grandWinMinor=1;break;
   case 18:p.heldResult[2].prize=std::numeric_limits<int64_t>::max();break;
   case 19:p.heldResult[2].multiplier=0;break;
   case 20:p.heldResult[2].multiplier=4;break;
   case 21:p.heldResult[0].prizeUnit=money::Unit::ExactMinor;break; // invalid numeric cash tag
   case 22:p.heldResult[4].prize=-1;break;
   case 23:p.heldResult[6]=named(PrizeKind::Major,money::Unit::Credits,14105,2);CHECK(commit(e,0));break;
   case 24:p.heldResult[2]=Cell{};CHECK(commit(e,0));break;
   case 25:p.heldResult[2].kind=PrizeKind::Minor;CHECK(commit(e,0));break;
  }
  Cell shown[kCells];std::memcpy(shown,p.heldResult,sizeof(shown));
  std::array<unsigned char,sizeof(Engine)> before;std::memcpy(before.data(),&e,sizeof(e));
  dm::Reason why;auto noPlan=dm::build(e,shown,&why);CHECK(!noPlan);++fallbacks;
  unsigned legacyCallbacks=0;auto dispatch=[&](){auto candidate=dm::build(e,shown);if(!candidate){++legacyCallbacks;return 18400u;}return dm::landmarks.duration;};
  CHECK(dispatch()==18400&&legacyCallbacks==1);
  CHECK(std::memcmp(before.data(),&e,sizeof(e))==0);
 }
 CHECK(setup(e,5,money::Unit::ExactMinor,70525,2));
 Cell shown[kCells];std::memcpy(shown,e.presentation.heldResult,sizeof(shown));++shown[2].prize;
 dm::Reason mismatch;CHECK(!dm::build(e,shown,&mismatch)&&mismatch==dm::Reason::LockMismatch);++fallbacks;
 CHECK(ca.calls==entropyBefore);
 // Compare actual independent DRBG streams after all plan queries. These
 // services received identical deterministic TEST entropy and initialization;
 // no secret state, random words or seed bytes are printed/serialized.
 CHECK(ra.beginAction()&&rb.beginAction());
 for(unsigned i=0;i<random::Service::kActionWords;++i){uint32_t a=0,b=0;CHECK(ra.nextWord(a)&&rb.nextWord(b)&&a==b);}
 ra.endAction();rb.endAction();CHECK(ca.calls==cb.calls&&ra.healthy()&&rb.healthy());
 std::cout<<"{\"status\":\"PASS_STATELESS_DOUBLE_MAJOR_PLAN\",\"assertions\":"<<checks
  <<",\"eligible_money_fixtures\":"<<fixtures<<",\"legacy_fallback_fixtures\":"<<fallbacks
  <<",\"timing_samples\":"<<timingSamples<<",\"normal_and_wrap_samples\":"<<wrapSamples
  <<",\"opaque_fire_samples\":"<<opaqueCount<<",\"menu_clock_cases\":"<<menuClockCases<<",\"plan_bytes\":"<<sizeof(dm::Plan)
  <<",\"engine_bytes_unchanged\":true,\"entropy_calls_during_queries\":0,\"post_query_DRBG_words_match_independent_control\":true,\"physical_major_cells\":1,\"display_units\":2,\"extra_ms\":1640,\"duration_ms\":20040,\"new_CountUp_audio_lead_defined\":false}\n";
}
