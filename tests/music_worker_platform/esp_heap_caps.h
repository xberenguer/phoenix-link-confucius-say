#pragma once
#include <cstddef>
constexpr unsigned MALLOC_CAP_SPIRAM=1,MALLOC_CAP_8BIT=2;
void* audioWorkerTestAlloc(std::size_t);
void audioWorkerTestFree(void*);
inline void* heap_caps_malloc(std::size_t n,unsigned){return audioWorkerTestAlloc(n);}
inline void heap_caps_free(void*p){audioWorkerTestFree(p);}
