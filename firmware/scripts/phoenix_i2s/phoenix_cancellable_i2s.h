#pragma once
#include <cstddef>
#include <cstdint>

// Single-owned-writer primitive. A finite I2S queue wait does NOT bound the
// legacy IDF driver's internal mutex acquisition; callers must preserve sole
// writer ownership. Never discard a short ESP_OK write or reuse its buffer.
namespace phoenix_i2s {
enum class Outcome : uint8_t { Complete, Cancelled, InvalidProgress };
struct Result { Outcome outcome;size_t transferred;unsigned calls;int lastError; };

template<class Writer,class Running,class Idle>
Result writeAll(const void*data,size_t bytes,uint32_t finiteWait,
                Writer write,Running running,Idle idle) {
  const auto*source=static_cast<const uint8_t*>(data);
  Result result{Outcome::Complete,0,0,0};
  while(result.transferred<bytes) {
    if(!running()){result.outcome=Outcome::Cancelled;return result;}
    const size_t remaining=bytes-result.transferred;
    size_t written=0;
    // Preserve the original zero-wait fast path; only retries wait for DMA.
    const uint32_t wait=result.calls?finiteWait:0;
    result.lastError=write(source+result.transferred,remaining,&written,wait);
    ++result.calls;
    if(written>remaining){result.outcome=Outcome::InvalidProgress;return result;}
    result.transferred+=written;
    if(result.transferred<bytes&&!written)idle();
  }
  return result;
}
}
