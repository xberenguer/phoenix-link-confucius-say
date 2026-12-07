#include "major_countup_window.h"
#include <cassert>
#include <cstring>
#include <array>
#include <climits>
#include <iostream>

using namespace phoenix;
namespace dm=double_major;
int main(){
 unsigned fixtures=0;uint64_t samples=0;
 for(int64_t denom:local::denominations)
 for(auto tag:{money::Unit::Credits,money::Unit::ExactMinor})
 for(int64_t value:{int64_t(1),int64_t(279488),int64_t(70525)}){
  Engine e;e.state=State{};e.state.coinValue=denom;e.presentation=Presentation{};
  auto& p=e.presentation;p.valid=p.holdSettled=p.hasHeldResult=true;
  auto& c=p.heldResult[2];c.symbol=Symbol::Phoenix;c.kind=PrizeKind::Major;
  c.prize=value;c.prizeUnit=tag;c.multiplier=3;
  int64_t base=0,total=0;
  assert(Engine::cellBaseAmountMinor(c,denom,base));
  assert(Engine::cellAmountMinor(c,denom,total)&&total==base*3);
  p.phoenixWinMinor=total;e.state.roundPayout=total;
  std::array<unsigned char,sizeof(e)> before;std::memcpy(before.data(),&e,sizeof(e));
  dm::Reason why;auto plan=dm::build(e,p.heldResult,&why);
  assert(plan&&why==dm::Reason::Triple&&plan->units==3&&plan->unitMinor==base&&plan->totalMinor==total);
  const auto t=dm::landmarksFor(*plan);
  assert(t.duration==21680&&t.reveal==13280&&t.revealEnd==14680&&t.coinPhrase==15930&&t.fountain==15980);
  int64_t last=0;
  for(uint32_t age=0;age<=t.duration+1;++age){
   const auto s=dm::sample(*plan,age);++samples;
   const unsigned units=age<8600?0:age<10240?1:age<11880?2:3;
   assert(s.units==units&&s.displayedMinor==base*units&&s.displayedMinor>=last);
   last=s.displayedMinor;
   assert(s.revealBand==(age>=13280&&age<14680));
   assert(s.exitBand==(age>=20180&&age<21680)&&s.finished==(age>=21680));
   const unsigned flight=age>=7900&&age<9060?1:age>=9540&&age<10700?2:age>=11180&&age<12340?3:0;
   assert(s.flight==flight);
   if(flight)assert(s.pickupAge==age-(7900+1640*(flight-1)));
   for(uint32_t origin:{0xffffe000u,0xffffff00u}){
    const auto wrap=dm::at(*plan,uint32_t(origin+age),origin);
    assert(wrap.displayedMinor==s.displayedMinor&&wrap.flight==s.flight&&wrap.fillSample==s.fillSample&&wrap.finished==s.finished);
   }
   const auto request=major_countup_window::select(true,11,3,age,1120);
   if(age<8520)assert(!request.exists);
   else{
    const unsigned unit=age<10160?1:age<11800?2:3;
    const uint32_t elapsed=age-(8520+1640*(unit-1));
    assert(request.exists&&request.unit==unit&&request.action==11&&request.elapsed==elapsed&&request.active==(elapsed<1120));
   }
  }
  assert(std::memcmp(before.data(),&e,sizeof(e))==0);++fixtures;
  // The visual plan reads locked units and cannot silently divide an invalid
  // aggregate or reprice it from the current jackpot table.
  --p.phoenixWinMinor;assert(!dm::build(e,p.heldResult));++p.phoenixWinMinor;
  e.state.roundPayout=total-1;assert(!dm::build(e,p.heldResult));e.state.roundPayout=total;
  p.grandAwarded=true;assert(!dm::build(e,p.heldResult));p.grandAwarded=false;
  c.prize=INT64_MAX;assert(!dm::build(e,p.heldResult));
 }
 std::cout<<"{\"status\":\"PASS_TRIPLE_PLAN_CLOCK_AND_OVERFLOW_GUARDS\",\"money_fixtures\":"<<fixtures<<",\"millisecond_samples\":"<<samples<<",\"normal_and_wrap_checked\":true,\"engine_unchanged_during_queries\":true}\n";
}
