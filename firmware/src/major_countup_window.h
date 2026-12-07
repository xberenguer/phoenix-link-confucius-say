#pragma once
#include <algorithm>
#include <cstdint>
#include "double_major.h"

namespace major_countup_window {
// Source-fit presentation lead, not a recovered acoustic/factory timer.
constexpr uint32_t leadMs=80;
constexpr uint32_t firstStart=feature_award::amountAt-leadMs;
constexpr uint32_t secondStart=firstStart+double_major::extraUnitMs;
constexpr uint32_t thirdStart=secondStart+double_major::extraUnitMs;
static_assert(firstStart==8520&&secondStart==10160,"source-fit landmarks differ");
struct Request {
 bool exists=false,active=false;uint64_t action=0;uint8_t unit=0;uint32_t elapsed=0;
};
inline Request select(bool jackpot,uint64_t action,unsigned units,
 uint32_t elapsed,uint32_t cueDuration){
 if(!jackpot||units<1||units>3||elapsed<firstStart)return {};
 const uint8_t unit=uint8_t(std::min(units,1u+(elapsed-firstStart)/double_major::extraUnitMs));
 const uint32_t age=elapsed-(firstStart+double_major::extraUnitMs*(unit-1));
 return {true,age<cueDuration,action,unit,age};
}
} // namespace major_countup_window
