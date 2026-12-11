/* One outstanding tick at a time: no queued catch-up burst after a frozen tab. */
if (typeof AudioWorkletProcessor !== 'undefined') {
  class PhoenixBackgroundClock extends AudioWorkletProcessor {
    constructor() {
      super();
      this.frames = 0;
      this.pending = false;
      this.port.onmessage = () => { this.pending = false; };
    }
    process(inputs, outputs) {
      this.frames += outputs[0]?.[0]?.length || 128;
      if (this.frames >= sampleRate / 60 && !this.pending) {
        this.frames %= sampleRate / 60;
        this.pending = true;
        this.port.postMessage('tick');
      }
      return true;
    }
  }
  registerProcessor('phoenix-background-clock', PhoenixBackgroundClock);
} else {
  const tick = () => self.postMessage('tick');
  self.onmessage = () => setTimeout(tick, 16);
  tick();
}
