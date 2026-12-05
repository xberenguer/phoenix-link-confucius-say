#pragma once
#include <cstddef>
struct VoucherWordsFit {
 size_t split=0;
 unsigned firstWidth=0,secondWidth=0,firstInk=0,secondInk=0,size=0;
 int center=120;
};
// Uppercase ticket glyphs start atx0; their physical widths match.w.
// Candidate substrings are never allocated: advances are accumulated once
// per font and every space is checked using its running prefix width.
template<class Glyph>
VoucherWordsFit fitVoucherWords(const char* words,Glyph glyph,unsigned limit=192){
 for(unsigned size=6;size>=5;--size){
  size_t length=0;unsigned total=0;for(;words[length];++length)total+=glyph(size,(unsigned char)words[length]).advance;
  if(!length)return {0,0,0,0,0,size,120};
  const auto last=glyph(size,(unsigned char)words[length-1]);
  auto candidate=[&](size_t split,unsigned a,unsigned b,unsigned inkA,unsigned inkB){
   VoucherWordsFit out;if(inkA>limit||inkB>limit)return out;
   const int lowA=18+int(a/2),highA=210+int(a/2)-int(inkA);
   const int lowB=b?18+int(b/2):lowA,highB=b?210+int(b/2)-int(inkB):highA;
   const int low=lowA>lowB?lowA:lowB,high=highA<highB?highA:highB;
   if(low>high)return out;const int nearest=120<low?low:120>high?high:120;
   return VoucherWordsFit{split,a,b,inkA,inkB,size,nearest};
  };
  const unsigned fullInk=total-last.advance+last.w;
  if(const auto whole=candidate(length,total,0,fullInk,0);whole.size)return whole;
  unsigned prefix=0,bestMax=~0u,bestDelta=~0u;VoucherWordsFit best;
  for(size_t i=0;i<length;++i){
   const auto g=glyph(size,(unsigned char)words[i]);
   if(words[i]==' '&&i&&i+1<length){
    const auto prior=glyph(size,(unsigned char)words[i-1]);const unsigned rest=total-prefix-g.advance;
    const unsigned inkA=prefix-prior.advance+prior.w,inkB=rest-last.advance+last.w;
    const unsigned maximum=inkA>inkB?inkA:inkB,delta=inkA>inkB?inkA-inkB:inkB-inkA;
    if(maximum<bestMax||(maximum==bestMax&&delta<bestDelta))if(const auto fit=candidate(i,prefix,rest,inkA,inkB);fit.size){best=fit;bestMax=maximum;bestDelta=delta;}
   }
   prefix+=g.advance;
  }
  if(best.size)return best;
 }
 return {}; // All valid voucher phrases have a bounded5px fit.
}
