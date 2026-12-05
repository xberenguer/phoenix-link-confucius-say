#pragma once
#include "major_material153.h"
#include "feature_award_director.h"
#include "pixel_blend.h"
namespace authored_grand185 {
// One coverage mask is applied once, including throughout the reveal. Blending
// two source-over sprites would brighten the shared semitransparent rim.
template<class Dot>void title(uint32_t elapsed,Dot dot){
 const auto* hollow=major_material153::grandHollow();
 if(!hollow)return;
 const auto* filled=major_material153::grandFilled();
 const auto* alpha=major_material153::grandAlpha();
 const unsigned mix=elapsed<=feature_award::revealBurnAt?0:
  elapsed>=feature_award::revealEnd?255:
  unsigned((elapsed-feature_award::revealBurnAt)*255u/
           (feature_award::revealEnd-feature_award::revealBurnAt));
 for(unsigned y=0;y<major_material153_data::grandHeight;++y)
  for(unsigned x=0;x<major_material153_data::grandWidth;++x){
   const unsigned at=y*major_material153_data::grandWidth+x,a=alpha[at];
   if(!a)continue;
   const auto* source=mix==255?filled:hollow;
   uint16_t color=uint16_t(source[at*2]|unsigned(source[at*2+1])<<8);
   if(mix&&mix!=255)color=pixel_blend::over(uint16_t(filled[at*2]|unsigned(filled[at*2+1])<<8),color,mix);
   dot(24+int(x),16+int(y),color,a);
  }
}
}
