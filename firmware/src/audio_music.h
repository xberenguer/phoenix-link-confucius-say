#pragma once
#include <cstdint>
#include "audio.h"
struct MusicDiagnostics {bool ready,wanted,playing;uint32_t fileBytes,queuedFrames,loops,retries,underruns,loopBeginFrame,loopEndFrame;bool loopSeekReady;uint32_t maxPumpUs,maxWrapUs;FeatureMusicPart part;bool collectedSourceReady,sourceFinished,completionCacheReady;uint32_t completionFrames,completionBytes,completionFNV;bool awardSourceReady=false,awardCacheReady=false,finiteDraining=false;uint32_t awardCacheBytes=0,awardCacheFNV=0,awardStarts=0,awardLastStartDelayMs=0,maxConfigureUs=0;
// Appended only: Main/JSON publication is intentionally outside this adapter.
bool twinRootAcceptedForDevice=false,twinSourceReady=false,twinActive=false,twinHostReview=false;
uint32_t twinSampleRate=0,twinFrames=0,twinPCMBytes=0,twinLoopBeginFrame=0,twinLoopEndFrame=0,twinFNV=0,twinCacheBytes=0;
// Fault recovery only; never counted as a successfully played completion.
uint32_t abandonedFiniteTails=0;
};
bool audioMusicInit();
// M5 squares channel gain. The quiet87s award passage needs255 versus180
// for active respin music:6.05dB more gain, with unchanged source samples.
inline uint8_t audioMusicProgramLevel(FeatureMusicPart part){return part==FeatureMusicPart::MajorAward||part==FeatureMusicPart::BigAward?255:180;}
void audioMusicRequest(FeatureMusicPart part);
// A menu pause retains the game decoder/cursor. Auditions use an independent
// worker context so listening to a test cannot rewind the paused feature.
// Routing is idempotent and never starts/restarts a test: preview selections
// must call audioMusicBeginAudition before routing the audition context.
void audioMusicRoute(FeatureMusicPart part,bool paused,bool audition);
// A deliberate preview selection restarts only the independent audition.
// Ordinary routing remains idempotent; the parked game epoch is untouched.
void audioMusicBeginAudition(FeatureMusicPart part);
// Explicit new award event. Repeated audioMusicRequest is idempotent; only
// this call can restart the same award part for a distinct action.
void audioMusicBeginAward(FeatureMusicPart part);
// Explicit stop cancels a protected finite phrase. Ordinary UI changes
// let its already-triggered tail drain before another program takes the lane.
void audioMusicStop();
// Nonblocking exclusive handoff: the worker acknowledges only after lane6
// has released its borrowed buffers. This is not an acoustic/DMA timestamp.
uint32_t audioMusicStopFence();
bool audioMusicStopFenceReady(uint32_t ticket);
void audioMusicVolume(uint8_t value);
// Game-only cumulative submissions exclude menu auditions and other sources.
// Neither counter nor bounded source-duration hint is an acoustic timestamp.
uint32_t audioMusicGameHoldFramesQueued();
uint32_t audioMusicGameFiniteTailDurationMs();
MusicDiagnostics audioMusicDiagnostics();
