#pragma once
#include <cstdint>

// A rejected submission to an EMPTY lane is different from a busy borrower.
// Only the former can expire finite-tail protection. Menu/audition time does
// not consume this budget; successful output or a busy lane clears it.
struct IdleMusicOutput {
 static constexpr uint32_t timeoutMs=3000;
 uint32_t since=0,parkedAt=0;
 bool armed=false,parked=false;
 void clear(){armed=parked=false;}
 void reject(uint32_t now){if(!armed){since=now;armed=true;}}
 void park(uint32_t now){if(armed&&!parked){parkedAt=now;parked=true;}}
 void resume(uint32_t now){if(parked){since+=uint32_t(now-parkedAt);parked=false;}}
 bool expired(uint32_t now)const{return armed&&!parked&&uint32_t(now-since)>=timeoutMs;}
};
