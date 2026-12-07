// Actual backend/immutable source under the deterministic borrowed sink.
static void runCompactCompletion(const std::string& mode){
 static std::array<int16_t,88200> pcm{};static std::array<int16_t,4609> scratch{};
 for(unsigned i=0;i<pcm.size();++i)pcm[i]=int16_t(int(i%997)-498);scratch.fill(12345);
 const auto original=pcmHash(pcm.data(),pcm.size());
 auto reg=[&]{return audioRegisterCompletion(pcm.data(),pcm.size(),scratch.data(),4608);};
 auto start=[&](unsigned ms=1000){audioSetCompletionCue(true,ms);};
 auto expectedPrefix=[&](unsigned offset,unsigned n){std::vector<int16_t> p(pcm.data()+offset,pcm.data()+offset+n);for(unsigned i=0;i<std::min(n,176u);++i)p[i]=int16_t(int32_t(p[i])*int32_t(i)/int32_t(std::max(1u,std::min(n,176u)-1)));return p;};
 if(mode=="compact-registration"){
  assert(!audioRegisterCompletion(pcm.data(),pcm.size(),scratch.data(),175));
  assert(!audioRegisterCompletion(pcm.data(),pcm.size(),pcm.data()+1,176));
  assert(!audioRegisterCompletion(pcm.data()+1,pcm.size()-1,pcm.data(),176));
  assert(reg()&&audioCompletionReady());assert(audioRegisterCompletion(nullptr,0,nullptr,0)&&!audioCompletionReady());
  return;
 }
 assert(reg()&&audioCompletionReady());
 if(mode=="compact-short-tail"){
  start(1999);assert(events.size()==1&&events[0].frames==45);auto p=expectedPrefix(88155,45);assert(events[0].fnv==pcmHash(p.data(),p.size()));assert(!completionTail.pending);
 }else if(mode=="compact-expired-window"){
  start(2000);assert(events.empty()&&!completionTail.pending);
 }else if(mode=="compact-odd-scratch"){
  assert(audioRegisterCompletion(pcm.data(),pcm.size(),scratch.data(),177));start();
  assert(events.size()==2&&events[0].frames==176&&events[1].frames==43924&&lanes[4][1].data==pcm.data()+44276&&scratch[176]==12345);
 }else if(mode=="compact-prefix-rejection"){
  rejectCall=1;start();assert(events.empty()&&!completionTail.pending&&!audioFeatureBusy());
  tick(1);start(1001);assert(events.size()==2&&events[0].frames==4608&&events[1].frames==44056-4608);auto p=expectedPrefix(44144,4608);assert(events[0].fnv==pcmHash(p.data(),p.size()));
 }else if(mode=="compact-resume"||mode=="compact-zero-gain"||mode=="compact-register-borrow"){
  if(mode=="compact-zero-gain")audioSetVolume(0);start();assert(events.size()==2&&lanes[4].size()==2&&events[0].frames==4608&&events[1].frames==39492);
  assert(lanes[4][0].data==scratch.data()&&lanes[4][1].data==pcm.data()+48708);auto p=expectedPrefix(44100,4608);assert(events[0].fnv==pcmHash(p.data(),p.size()));
  assert(events[0].gain==180&&events[1].gain==180&&!events[0].replace&&!events[1].replace);assert(scratch[4608]==12345);
  std::vector<int16_t> joined(lanes[4][0].data,lanes[4][0].data+4608);joined.insert(joined.end(),lanes[4][1].data,lanes[4][1].data+39492);
  std::vector<int16_t> expected(pcm.begin()+44100,pcm.end());std::copy(p.begin(),p.end(),expected.begin());assert(joined==expected);
  if(mode=="compact-zero-gain"){assert(events[0].master==0&&events[1].master==0);audioSetVolume(26);tick(500);assert(master==26);}
  if(mode=="compact-register-borrow"){assert(!reg()&&!audioRegisterCompletion(nullptr,0,nullptr,0));tick(1002);assert(reg());}
 }else{
  if(mode=="compact-wrap-failure")tick(UINT32_MAX-1000);
  rejectFromCall=playCalls+2;start();assert(events.size()==1&&completionTail.pending&&completionTail.samples==pcm.data()+48708&&completionTail.frames==39492);
  if(mode=="compact-pending-stop"||mode=="compact-pending-stop-cue"||mode=="compact-pending-stop-other"){
   if(mode=="compact-pending-stop")audioStop();else audioStopCue(mode=="compact-pending-stop-cue"?AudioCue::CollectedComplete:AudioCue::FreeStart);
   assert(!completionTail.pending);rejectFromCall=0;tick(5000);assert(events.size()==1&&!audioFeatureBusy());
  }else if(mode=="compact-pending-mute"){
   audioSetMuted(true);assert(!completionTail.pending&&master==0);tick(500);audioSetMuted(false);rejectFromCall=0;start(1500);assert(events.size()==3&&events[2].frames==22050-4608&&lanes[4].back().data==pcm.data()+70758);
  }else if(mode=="compact-pending-audition"){
   audioSetGameplayPaused(true);assert(audioTestFeatureMusic()&&!completionTail.pending);tick(500);audioSetGameplayPaused(false);rejectFromCall=0;start(1001);assert(events.size()==3&&events[2].frames==44056-4608);
  }else if(mode=="compact-guarded-scratch"){
   const auto hash=pcmHash(scratch.data(),4608);browserAudioStop(4);assert(!queueNative(AudioCue::CollectedComplete,1,false,66150));assert(hash==pcmHash(scratch.data(),4608));rejectFromCall=0;tick(5);assert(events.size()==2&&events.back().frames==39492);
  }else if(mode=="compact-closed-window"||mode=="compact-ordinary-menu"){
   if(mode=="compact-closed-window")audioSetCompletionCue(false,0);else audioSetGameplayPaused(true);
   rejectFromCall=0;tick(5);assert(events.size()==2&&!completionTail.pending&&lanes[4].back().data==pcm.data()+48708);
  }else if(mode=="compact-permanent-failure"||mode=="compact-wrap-failure"){
   const uint32_t idle=now+106;tick(idle);assert(completionTail.pending&&audioFeatureBusy());tick(idle+2999);assert(completionTail.pending);tick(idle+3000);assert(!completionTail.pending&&!audioFeatureBusy()&&audioDiagnostics().failed==1&&audioDiagnostics().lastCue==AudioCue::CollectedComplete);
   start(1001);assert(events.size()==1);
  }else if(mode=="compact-pending-preview"){
   tick(106);assert(completionTail.pending&&master==26&&!browserAudioQueued(4));assert(!audioPlay(AudioCue::VolumePreview)&&master==26&&!volumePreviewActive);
   rejectFromCall=0;tick(107);assert(events.size()==2&&events.back().frames==39492&&events.back().master==26);
  }else if(mode=="compact-pending-new-stinger"||mode=="compact-pending-cash"){
   tick(5);assert(audioPlay(mode=="compact-pending-cash"?AudioCue::CashIn:AudioCue::FreeStart));assert(audioDiagnostics().pending==1&&events.size()==1);rejectFromCall=0;tick(6);assert(events.size()==2&&events.back().frames==39492&&events.back().gain==180);tick(1003);assert(events.size()==3&&events.back().gain==255&&audioDiagnostics().pending==0);
  }else if(mode=="compact-tail-retry"){
   tick(5);assert(completionTail.pending&&audioFeatureBusy());assert(!reg());rejectFromCall=0;tick(6);assert(events.size()==2&&!completionTail.pending&&lanes[4].back().data==pcm.data()+48708&&audioDiagnostics().failed==0);
  }else assert(false);
 }
 assert(pcmHash(pcm.data(),pcm.size())==original);for(unsigned c=0;c<8;++c)browserAudioQueued(c);
}

static void runPriorEntryCompletion(){
 static int16_t pcm[88200],scratch[88200];assert(audioRegisterCompletion(pcm,88200,scratch,88200));
 audioSetEntryCueWindow(AudioCue::WisdomThreeStart,true,0);tick(1000);audioSetEntryCueWindow(AudioCue::WisdomThreeStart,true,1000);
 audioSetGameplayPaused(true);tick(2000);audioSetGameplayPaused(false);rejectFrames=134858;
 audioSetEntryCueWindow(AudioCue::WisdomThreeStart,true,1000);assert(events.size()==2&&events.back().frames==88);
 tick(2005);audioSetCompletionCue(true,0);assert(events.size()==2);
 rejectFrames=0;tick(2006);assert(events.size()==3&&events.back().frames==134858&&events.back().gain==255);
}

static void runPriorEntryPreview(){
 audioSetEntryCueWindow(AudioCue::WisdomThreeStart,true,0);tick(1000);audioSetEntryCueWindow(AudioCue::WisdomThreeStart,true,1000);
 audioSetGameplayPaused(true);tick(2000);audioSetGameplayPaused(false);rejectFrames=134858;audioSetEntryCueWindow(AudioCue::WisdomThreeStart,true,1000);tick(2005);
 assert(audioFeatureBusy()&&!browserAudioQueued(4)&&master==26);assert(!audioPlay(AudioCue::VolumePreview)&&master==26);
 rejectFrames=0;tick(2006);assert(events.back().frames==134858&&events.back().master==26&&events.back().gain==255);
}
