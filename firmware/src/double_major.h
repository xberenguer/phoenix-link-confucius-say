#pragma once
// Stateless source-supported multiplied Major plan. No Engine/phase/audio writes.
#include "phoenix_engine.h"
#include "feature_award_director.h"
#include "collection_pickup.h"
#include "collection_motion.h"
#include <optional>

namespace double_major {
// Local camera fit, not a recovered universal manufacturer timer. A later
// packet comparison is ~1648.84ms; retain the already proposed nominal1640ms.
constexpr uint32_t extraUnitMs=1640;
static_assert(feature_award::durationMs+extraUnitMs<0x80000000u,"bounded wrap-safe phase");
enum class Reason:uint8_t { Double,Presentation,Grand,UnsupportedShape,LockMismatch,Money,Totals,Triple };
struct Plan {
 uint8_t cell=0;
 uint8_t units=2;
 int64_t unitMinor=0,totalMinor=0,cashMinor=0,priorMinor=0,handoffFloorMinor=0;
};
inline bool sameLock(const phoenix::Cell& a,const phoenix::Cell& b){
 return a.symbol==b.symbol&&a.kind==b.kind&&a.multiplier==b.multiplier&&
        a.prizeUnit==b.prizeUnit&&a.prize==b.prize; // highlight is cosmetic
}
inline std::optional<Plan> build(const phoenix::Engine& e,
 const phoenix::Cell (&shown)[phoenix::kCells],Reason* reason=nullptr){
 auto legacy=[&](Reason r)->std::optional<Plan>{if(reason)*reason=r;return std::nullopt;};
 const auto& p=e.presentation;
 if(!p.valid||!p.holdSettled||!p.hasHeldResult)return legacy(Reason::Presentation);
 if(p.grandAwarded)return legacy(Reason::Grand);
 unsigned majors=0,index=0;
 for(unsigned i=0;i<phoenix::kCells;++i)
  if(shown[i].symbol==phoenix::Symbol::Phoenix&&shown[i].kind==phoenix::PrizeKind::Major){++majors;index=i;}
 // Preserve a literal legacy route for Single and unsupported variants; do
 // not run their old values through any new validation/fault path.
 if(majors!=1||(shown[index].multiplier!=2&&shown[index].multiplier!=3))return legacy(Reason::UnsupportedShape);
 for(unsigned i=0;i<phoenix::kCells;++i)
  if(!sameLock(shown[i],p.heldResult[i]))return legacy(Reason::LockMismatch);
 Plan plan;plan.cell=uint8_t(index);plan.units=shown[index].multiplier;
 int64_t cellTotal=0;
 if(!phoenix::Engine::cellBaseAmountMinor(shown[index],e.state.coinValue,plan.unitMinor)||
    !phoenix::Engine::cellAmountMinor(shown[index],e.state.coinValue,cellTotal)||
    plan.unitMinor<=0||!phoenix::money::multiply(plan.unitMinor,plan.units,plan.totalMinor)||
    cellTotal!=plan.totalMinor)return legacy(Reason::Money);
 int64_t sum=0,named=0;
 for(const auto& c:shown){
  int64_t value=0;
  if(!phoenix::Engine::cellAmountMinor(c,e.state.coinValue,value)||
     !phoenix::money::add(sum,value,sum))return legacy(Reason::Money);
  if(c.symbol==phoenix::Symbol::Phoenix&&c.kind==phoenix::PrizeKind::Major){
   if(!phoenix::money::add(named,value,named))return legacy(Reason::Money);
  }else if(!phoenix::money::add(plan.cashMinor,value,plan.cashMinor))return legacy(Reason::Money);
 }
 // Guard every subtraction. All values are locked committed amounts, not
 // a current jackpot-table lookup or aggregate/2 inference.
 if(p.grandWinMinor!=0||named!=plan.totalMinor||p.phoenixWinMinor<0||
    sum!=p.phoenixWinMinor||e.state.roundPayout<0||p.phoenixWinMinor>e.state.roundPayout)
  return legacy(Reason::Totals);
 plan.priorMinor=e.state.roundPayout-p.phoenixWinMinor;
 if(plan.cashMinor>e.state.roundPayout||
    !phoenix::money::add(plan.priorMinor,plan.totalMinor,plan.handoffFloorMinor)||
    plan.handoffFloorMinor!=e.state.roundPayout-plan.cashMinor)return legacy(Reason::Totals);
 if(reason)*reason=plan.units==3?Reason::Triple:Reason::Double;
 return plan;
}
struct Landmarks {
 uint32_t intro=feature_award::introMs;
 uint32_t firstPickup=feature_award::pickupAt,firstImpact=feature_award::amountAt;
 uint32_t secondPickup=feature_award::pickupAt+extraUnitMs;
 uint32_t secondImpact=feature_award::amountAt+extraUnitMs;
 uint32_t reveal=feature_award::revealBurnAt+extraUnitMs;
 uint32_t revealEnd=feature_award::revealEnd+extraUnitMs;
 // Shift the existing coin-phrase landmark. Pickup cue windows are defined
 // separately in major_countup_window.h.
 uint32_t coinPhrase=feature_award::musicAt+extraUnitMs;
 uint32_t fountain=feature_award::fountainAt+extraUnitMs;
 uint32_t exit=feature_award::exitBurnAt+extraUnitMs;
 uint32_t duration=feature_award::durationMs+extraUnitMs;
};
inline constexpr Landmarks landmarks{};
// CxEq0mg0fek native1275.10/1276.75/1278.40 shows one, two, three
// locked Major units. Three source CountUp passages average1635ms apart;
// retain the existing camera-fit1640ms cadence, not a factory timer claim.
inline constexpr Landmarks landmarksFor(const Plan& plan){
 Landmarks result=landmarks;
 const uint32_t extra=plan.units==3?extraUnitMs:0;
 result.reveal+=extra;result.revealEnd+=extra;result.coinPhrase+=extra;
 result.fountain+=extra;result.exit+=extra;result.duration+=extra;
 return result;
}
struct Sample {
 int64_t displayedMinor=0;
 uint32_t animationElapsed=0,fillSample=0,pickupAge=0;
 uint32_t revealAge=0,exitAge=0;
 unsigned units=0,flight=0; // physical Major cell count remains one
 bool revealBand=false,exitBand=false,finished=false;
};
inline Sample sample(const Plan& p,uint32_t elapsed){
 Sample s;s.animationElapsed=elapsed;
 const auto times=landmarksFor(p);
 const uint32_t shift=extraUnitMs*(p.units-1);
 s.fillSample=elapsed>=shift?elapsed-shift:0;
 for(unsigned unit=1;unit<=p.units;++unit){
  if(elapsed>=feature_award::amountAt+extraUnitMs*(unit-1))s.units=unit;
  const uint32_t pickup=feature_award::pickupAt+extraUnitMs*(unit-1);
  if(elapsed>=pickup&&elapsed-pickup<collection_pickup::flightMs){
   s.flight=unit;s.pickupAge=elapsed-pickup;
  }
 }
 s.displayedMinor=s.units==p.units?p.totalMinor:p.unitMinor*s.units;
 s.revealBand=elapsed>=times.reveal&&elapsed<times.revealEnd;
 if(s.revealBand)s.revealAge=elapsed-times.reveal;
 s.exitBand=elapsed>=times.exit&&elapsed<times.duration;
 if(s.exitBand)s.exitAge=elapsed-times.exit;
 s.finished=elapsed>=times.duration;
 return s;
}
inline Sample at(const Plan& p,uint32_t now,uint32_t phaseAt){return sample(p,uint32_t(now-phaseAt));}
inline unsigned fillOpacity(const Sample& s){
 if(s.fillSample<=feature_award::revealBurnAt)return 0;
 if(s.fillSample>=feature_award::revealEnd)return 255;
 return unsigned((s.fillSample-feature_award::revealBurnAt)*255u/
                 (feature_award::revealEnd-feature_award::revealBurnAt));
}
// The existing single bird/full-screen fire programme is not repeated for
// unit2. This is a branch/clock oracle only, not a full raster proof.
inline bool opaqueBirdFire(uint32_t elapsed){
 if(elapsed<feature_award::birdAt+collection_motion::fireDelay||elapsed>=feature_award::pickupAt||
    collection_motion::goldOpacity(elapsed-feature_award::birdAt))return false;
 const uint32_t age=elapsed-feature_award::birdAt-collection_motion::fireDelay;
 const float t=float(age)/collection_motion::fireDuration;
 return age<collection_motion::fireDuration&&t>=.42f&&t<.65f;
}
} // namespace double_major
