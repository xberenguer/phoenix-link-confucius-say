#pragma once
#include "source_major153.h"
#include "major_title112_data.h"
#include "source_word_fire153.h"
#include "source_fire153.h"
#include "feature_award_director.h"
#include "hold_winner.h"
#include "counter_fire89.h"
namespace authored_major112 {
constexpr int left=24,top=16;
static_assert(major_material153_data::fillWidth==source_major153::width&&
              major_material153_data::fillHeight==source_major153::height&&
              major_material153_data::fillStride==3,"Major face dimensions differ");
// The filmed Confucius award ignites the hollow lettering, then reveals its
// green face during the existing fire pass. Do not add a new phase or clock.
inline unsigned filledOpacity(uint32_t elapsed){
 if(elapsed<=feature_award::revealBurnAt)return 0;
 if(elapsed>=feature_award::revealEnd)return 255;
 return unsigned((elapsed-feature_award::revealBurnAt)*255u/
                 (feature_award::revealEnd-feature_award::revealBurnAt));
}
template<class Dot>void title(uint32_t elapsed,Dot dot){
 const auto* filled=major_material153::filled();
 const unsigned mix=filled?filledOpacity(elapsed):0;
 for(unsigned y=0;y<source_major153::height;++y)for(unsigned x=0;x<source_major153::width;++x){
  const unsigned at=y*source_major153::width+x,a=source_major153::hollowAlpha[at];
  const unsigned face=mix?(unsigned(filled[at*3+2])*mix+127u)/255u:0;
  if(a&&face<255){
   const int d=major_title112_data::distanceQ16[at];
   uint16_t color=source_major153::hollowRgb[at];
   if(d>=-8)color=0x0000;
   else if(d>=-28)color=hold_winner::shade(d>=-18?0xfde6:0xfd85,x/2,y/2,elapsed);
   dot(left+int(x),top+int(y),color,a);
  }
  if(face)dot(left+int(x),top+int(y),uint16_t(filled[at*3]|unsigned(filled[at*3+1])<<8),face);
 }
 source_word_fire153::draw(elapsed,dot);
}
template<class Dot>void titleWithReveal(uint32_t elapsed,uint32_t fillElapsed,Dot dot){
 const auto* filled=major_material153::filled();
 const unsigned mix=filled?filledOpacity(fillElapsed):0;
 for(unsigned y=0;y<source_major153::height;++y)for(unsigned x=0;x<source_major153::width;++x){
  const unsigned at=y*source_major153::width+x,a=source_major153::hollowAlpha[at];
  const unsigned face=mix?(unsigned(filled[at*3+2])*mix+127u)/255u:0;
  if(a&&face<255){
   const int d=major_title112_data::distanceQ16[at];
   uint16_t color=source_major153::hollowRgb[at];
   if(d>=-8)color=0x0000;
   else if(d>=-28)color=hold_winner::shade(d>=-18?0xfde6:0xfd85,x/2,y/2,elapsed);
   dot(left+int(x),top+int(y),color,a);
  }
  if(face)dot(left+int(x),top+int(y),uint16_t(filled[at*3]|unsigned(filled[at*3+1])<<8),face);
 }
 source_word_fire153::draw(elapsed,dot);
}
template<class Dot>void amountFrame(uint32_t elapsed,Dot dot){
 for(int y=71;y<98;++y)for(int x=31;x<209;++x)dot(x,y,0x0000,220);
 if(major_material153::bytes()){
  // This registered currency fringe was already decoded at startup; reuse
  // the recorded warm filament rather than approximating its motion.
  source_fire153::draw(elapsed,dot);
  return;
 }
 // Retain the existing readable fallback if the source cache is unavailable.
 counter_fire89::draw(elapsed,31,208,26,[&](int x,int y,uint16_t color,unsigned){
  y+=71;for(int dx=-1;dx<=1;++dx)for(int dy=-1;dy<=1;++dy)if(dx||dy)dot(x+dx,y+dy,color,44);
  dot(x-2,y,color,18);dot(x+2,y,color,18);dot(x,y-2,color,18);dot(x,y+2,color,18);
 });
 counter_fire89::draw(elapsed,31,208,26,[&](int x,int y,uint16_t color,unsigned a){dot(x,y+71,color,a);});
}
}
