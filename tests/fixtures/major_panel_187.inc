// Frozen .187 direct panel composition. Deliberately independent of the new Double branch.
void legacyAwardPanel187(uint32_t elapsed){
 auto paint=[](int x,int y,uint16_t color,unsigned alpha){dot(x,y,color,alpha);};
 if(grandTitleRoute185()){
  const int64_t grand=namedTitleTotal190();if(amountFailureShown190)return;
  if(elapsed>=500)authored_grand185::title(elapsed,paint);
  authored_major112::amountFrame(elapsed,paint);
  if(elapsed>=feature_award::revealEnd){
   const auto value=jackpotBoardMoney207(grand,3);unsigned size=20;
   for(unsigned candidate:{20u,16u,10u}){size=candidate;if(wideCashWidth112(value.c_str(),size)<=164)break;}
   sourceCashText153(value.c_str(),120+wideCashWidth112(value.c_str(),size)/2,73+(20-int(size))/2,size,0xf840);
  }
  // Reuse the existing reveal/exit fire; no Major cell-targeted pickup or
  // letter-shaped MAJOR flames are copied into the Grand programme.
  if(elapsed>=feature_award::revealBurnAt&&elapsed<feature_award::revealEnd)fireBand(22,34,196,66,elapsed-feature_award::revealBurnAt,feature_award::revealEnd-feature_award::revealBurnAt);
  if(elapsed>=feature_award::exitBurnAt)fireBand(22,34,196,66,elapsed-feature_award::exitBurnAt,feature_award::durationMs-feature_award::exitBurnAt);
  return;
 }
 if(engine.presentation.grandAwarded){drawHoldCenterWinner89(phaseAt+elapsed);return;}
 if(elapsed>=500){
  authored_major112::title(elapsed,paint);
 }
 authored_major112::amountFrame(elapsed,paint);
 if(elapsed>=feature_award::amountAt){
  const auto amount=jackpotBoardMoney207(namedAward(),2);unsigned size=20;
  for(unsigned candidate:{20u,16u,10u}){size=candidate;if(wideCashWidth112(amount.c_str(),size)<=164)break;}
  const int right=120+wideCashWidth112(amount.c_str(),size)/2,y=73+(20-int(size))/2;
  sourceCashText153(amount.c_str(),right,y,size);
 }
 // Existing phase clocks and moving Phoenix paths remain untouched. The
 // amount is green when it first appears, independently of the title fill.
 if(elapsed>=feature_award::revealBurnAt&&elapsed<feature_award::revealEnd)fireBand(22,34,196,66,elapsed-feature_award::revealBurnAt,feature_award::revealEnd-feature_award::revealBurnAt);
 if(elapsed>=feature_award::exitBurnAt)fireBand(22,34,196,66,elapsed-feature_award::exitBurnAt,feature_award::durationMs-feature_award::exitBurnAt);
 if(elapsed>=feature_award::birdAt&&elapsed<feature_award::pickupAt)collectBird(elapsed-feature_award::birdAt);
 if(elapsed>=feature_award::pickupAt&&elapsed<feature_award::pickupAt+collection_pickup::flightMs){
  int cell=7;for(int i=0;i<15;++i)if(phoenixCell(visible[i])&&visible[i].kind==phoenix::PrizeKind::Major){cell=i;break;}
  drawPickupFlight(elapsed-feature_award::pickupAt,RX+(cell/3+.5f)*TW,RY+(cell%3+.5f)*TH,120,83);
 }
}
