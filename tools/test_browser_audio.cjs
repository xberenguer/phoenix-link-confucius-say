/* Exact app.js coordination, controlled WebAudio/DOM. No WASM or acoustics. */
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');
const source = fs.readFileSync(path.join(__dirname, '../browser/site/app.js'), 'utf8')
  .replace(/^import .*;\n/gm, '')
  .replaceAll('import.meta.url', JSON.stringify('https://example.invalid/app.js'));

function fixture(supported = true) {
  let wall = 0, calls = 0, contexts = 0, timer = 0;
  const timers = new Map(), elements = new Map(), winListeners = [], docListeners = [];
  class Element {
    constructor(id) { this.id = id; this.style = {}; this.listeners = []; this.classList = { add() {}, remove() {} }; }
    addEventListener(type, fn, capture) { this.listeners.push({ type, fn, capture }); }
    setPointerCapture() {}
    closest(selector) { return selector.split(',').some(s => s.trim() === '#' + this.id) ? this : null; }
    getContext() { return { createImageData: (w, h) => ({ data: new Uint8ClampedArray(w * h * 4) }), putImageData() {} }; }
  }
  const element = id => { if (!elements.has(id)) elements.set(id, new Element(id)); return elements.get(id); };
  class Context {
    constructor() { ++contexts; this.state = 'suspended'; this.currentTime = 0; this.destination = {}; this.sources = []; this.resumes = 0; }
    stateTo(state) { this.state = state; this.onstatechange?.(); }
    async resume() {
      ++this.resumes;
      if (this.failResume) throw new Error('User gesture required');
      if (this.deferResume) return new Promise(resolve => { this.completeResume = () => { this.stateTo('running'); resolve(); }; });
      this.stateTo('running');
    }
    async suspend() { this.stateTo('suspended'); }
    createGain() { return { gain: { value: 0 }, connect() {}, disconnect() {} }; }
    createBuffer(channels, length, rate) {
      const data = Array.from({ length: channels }, () => new Float32Array(length));
      return { duration: length / rate, getChannelData: n => data[n] };
    }
    createBufferSource() {
      const voice = { starts: [], connect() {}, disconnect() {}, start(t) { this.starts.push(t); }, stop(t) { if (t === undefined) this.onended?.(); } };
      this.sources.push(voice); return voice;
    }
  }
  const document = { hidden: false, querySelector: selector => element(selector.slice(1)), addEventListener(type, fn, capture) { docListeners.push({ type, fn, capture }); } };
  let background;
  class Worker { constructor() { background = this; this.acks = []; } postMessage(message) { this.acks.push(message); } }
  const window = { Worker, AudioContext: supported ? Context : undefined, addEventListener(type, fn, capture) { winListeners.push({ type, fn, capture }); } };
  const sandbox = { window, document, navigator: {}, performance: { now: () => wall }, CONTROL: { holdMs: 600 }, SOURCE: {},
    Uint8ClampedArray, Uint16Array, URL, console, requestAnimationFrame() {},
    setTimeout(fn) { timers.set(++timer, fn); return timer; }, clearTimeout(id) { timers.delete(id); } };
  vm.createContext(sandbox);
  const api = vm.runInContext(source + `\n({audio,bridge,syncPlaybackPause,resumeGameAudio,animationFrame,queueInput,startBackgroundClock,
    arm(){running=true;module={ccall:async()=>{},_pl_snapshot:()=>"{}",UTF8ToString:x=>x,_pl_random_healthy:()=>true,_pl_return_input_fenced:()=>false};syncPlaybackPause();},
    get paused(){return pausedAt!==null;},get queuedInputs(){return inputQueue.slice();},get failed(){return failed;}})`, sandbox);
  // Wrap only the external C++ invocation boundary to count frame submission.
  vm.runInContext('call = async()=>{globalThis.frameCall();}', sandbox);
  sandbox.frameCall = () => { ++calls; };
  function dispatch(type, target = element('game'), extra = {}) {
    const event = { type, target, ...extra, prevented: false, stopped: false,
      preventDefault() { this.prevented = true; }, stopImmediatePropagation() { this.stopped = true; }, stopPropagation() { this.propagationStopped = true; } };
    const invoke = rows => { for (const row of rows) if (row.type === type && !event.stopped) row.fn(event); };
    invoke(winListeners.filter(x => x.capture)); invoke(docListeners.filter(x => x.capture));
    invoke(target.listeners || []);
    if (!event.propagationStopped) { invoke(docListeners.filter(x => !x.capture)); invoke(winListeners.filter(x => !x.capture)); }
    return event;
  }
  return { api, document, element, dispatch, wall(t) { wall = t; }, get frameCalls() { return calls; }, get contexts() { return contexts; },
    async backgroundTick() { (background.port || background).onmessage(); await flush(); },
    useWorklet() { api.audio.context.audioWorklet = {addModule:async()=>{}}; window.AudioWorkletNode = class {
      constructor() { background=this;this.acks=[];this.port={postMessage:message=>this.acks.push(message)}; }
      connect() {}
    }; },
    visibility(hidden) { document.hidden = hidden; for (const row of docListeners) if (row.type === 'visibilitychange') row.fn(); } };
}
const flush = () => new Promise(resolve => setImmediate(resolve));

(async () => {
  const reports = [];
  {
    const f = fixture(); await f.api.audio.enable(); f.api.arm(); const a = f.api.audio, c = a.context;
    a.master(26, 3, false); a.gain(6, 180);
    const pcm = new Int16Array(4608); assert(a.play(pcm, pcm.length, 44100, false, 1, 6, false));
    assert(a.play(pcm, pcm.length, 44100, false, 1, 6, false));
    const voices = a.channels[6].queue.slice(), starts = c.sources.map(s => s.starts.slice());
    c.currentTime = 0.02; f.wall(100); c.stateTo('interrupted'); assert.equal(a.available(), false); assert(f.api.paused);
    f.wall(5100); await f.api.animationFrame(); assert.equal(f.frameCalls, 0); assert.equal(f.api.bridge.clock(), 100);
    const gesture = f.dispatch('pointerdown', f.element('blue'), { pointerId: 1 }); await flush();
    assert(gesture.prevented && gesture.stopped); assert.equal(f.api.bridge.heldButtons, 0); assert.equal(f.api.queuedInputs.length, 0);
    f.dispatch('pointerup', f.element('blue'), { pointerId: 1 }); assert.equal(f.api.queuedInputs.length, 0);
    assert(!f.api.paused); assert.equal(f.api.bridge.clock(), 100); assert.equal(f.contexts, 1); assert.equal(c.currentTime, 0.02);
    assert.equal(a.masterNode.channelCount, 1); assert.equal(a.channels[6].queue[0], voices[0]); assert.equal(a.channels[6].queue[1], voices[1]);
    assert.deepEqual(c.sources.map(s => s.starts), starts); assert.equal(a.queued(6), 2);
    f.wall(5200); await f.api.animationFrame(); assert.equal(f.frameCalls, 1); assert.equal(f.api.bridge.clock(), 200);
    f.dispatch('pointerdown', f.element('blue'), { pointerId: 2 }); f.dispatch('pointerup', f.element('blue'), { pointerId: 2 });
    assert.equal(f.api.queuedInputs.length, 1); assert.equal(f.api.queuedInputs[0], 0);
    reports.push('interrupted: same-context/same-voices/PCM offsets; no paused frame or resume-gesture action; mono master retained');
  }
  {
    const f = fixture(); await f.api.audio.enable(); f.api.arm(); f.wall(100); f.api.audio.context.stateTo('suspended');
    f.wall(500); f.visibility(true); f.wall(5100); f.visibility(false); await flush();
    assert(!f.api.paused); assert.equal(f.api.bridge.clock(), 100); f.wall(5200); assert.equal(f.api.bridge.clock(), 200);
    reports.push('hidden-tab audio suspension: clock freezes only for interrupted output');
  }
  {
    const f = fixture(); await f.api.audio.enable(); f.api.arm(); const c = f.api.audio.context;
    f.wall(100); c.stateTo('suspended'); c.deferResume = true; const before = c.resumes;
    const first = f.dispatch('keydown', f.element('game'), { code: 'Space' }); const second = f.dispatch('keydown', f.element('game'), { code: 'Enter' });
    assert(first.stopped && second.stopped); assert.equal(c.resumes, before + 1); assert(f.api.paused);
    f.wall(1100); c.completeResume(); await flush(); assert(!f.api.paused); assert.equal(f.api.bridge.clock(), 100); assert.equal(f.api.queuedInputs.length, 0);
    reports.push('coalesced keyboard recovery: one resume, no duplicated context/buffers or game input');
  }
  {
    const f = fixture(); await f.api.audio.enable(); f.api.arm(); const c = f.api.audio.context;
    f.wall(100); c.stateTo('interrupted'); c.failResume = true; f.dispatch('pointerdown', f.element('game')); await flush();
    f.wall(1100); await f.api.animationFrame(); assert(f.api.paused); assert.equal(f.frameCalls, 0); assert.equal(f.api.bridge.clock(), 100);
    c.failResume = false; f.dispatch('pointerdown', f.element('game')); await flush(); assert(!f.api.paused); assert.equal(f.api.bridge.clock(), 100);
    reports.push('rejected recovery: stays visibly paused, later gesture retries without frame progress');
  }
  {
    const f = fixture(); await f.api.audio.enable(); f.api.arm(); const c = f.api.audio.context; f.wall(100); c.stateTo('closed');
    f.dispatch('pointerdown', f.element('game')); await flush(); assert(f.api.paused); assert.equal(f.contexts, 1); assert.match(f.element('status').textContent, /Reload/);
    reports.push('closed context: explicit reload notice; no new context or phantom resumed playback');
  }
  {
    const f = fixture(false); assert.equal(await f.api.audio.enable(), false); f.api.arm(); f.wall(100); await f.api.animationFrame();
    assert(!f.api.paused); assert.equal(f.frameCalls, 1); assert.equal(f.contexts, 0);
    reports.push('unsupported audio: silent game remains playable rather than permanently paused');
  }
  {
    const f = fixture(); await f.api.audio.enable(); f.api.arm(); await f.api.startBackgroundClock();
    const c=f.api.audio.context, resumes=c.resumes;
    f.api.queueInput(0); assert.equal(f.api.queuedInputs.length,1);
    f.wall(100); f.visibility(true); assert(!f.api.paused);assert.equal(c.state,'running');assert.equal(f.api.queuedInputs.length,0);
    await f.backgroundTick();assert.equal(f.frameCalls,1);assert.equal(f.api.bridge.clock(),100);
    f.dispatch('keydown',f.element('game'),{code:'Space'});assert.equal(f.api.bridge.heldButtons,0);
    f.wall(5100);await f.backgroundTick();assert.equal(f.frameCalls,2);assert.equal(f.api.bridge.clock(),5100);
    f.visibility(false);await flush();assert.equal(c.resumes,resumes);assert.equal(f.api.bridge.clock(),5100);
    reports.push('hidden tab: clock and frame calls continue, audio stays running, stale and background button input discarded');
  }
  {
    const f=fixture();await f.api.audio.enable();f.api.arm();f.useWorklet();await f.api.startBackgroundClock();
    f.visibility(true);f.wall(1000);await f.backgroundTick();assert.equal(f.frameCalls,1);
    f.visibility(false);await f.backgroundTick();assert.equal(f.frameCalls,1);
    reports.push('app audio-worklet path: hidden ticks submit frames, visible ticks leave rendering to animation frames');
  }
  {
    let Processor;
    const messages=[];
    const worker={AudioWorkletProcessor:class {constructor(){this.port={postMessage:m=>messages.push(m)};}},sampleRate:44100,registerProcessor:(name,p)=>{assert.equal(name,'phoenix-background-clock');Processor=p;}};
    vm.runInNewContext(fs.readFileSync(path.join(__dirname,'../browser/site/background-clock.js'),'utf8'),worker);
    const clock=new Processor();for(let i=0;i<100;++i)assert(clock.process([],[[new Float32Array(128)]]));
    assert.equal(messages.length,1);clock.port.onmessage({data:'ack'});clock.process([],[[new Float32Array(128)]]);assert.equal(messages.length,2);
    reports.push('actual audio-worklet clock: one pending tick, no accumulated catch-up burst');
  }
  console.log(JSON.stringify({ status: 'PASS', cases: reports.length, reports, scope: 'Exact production app.js with controlled DOM/WebAudio clock; no browser hardware, WASM, acoustic or vendor-parity claim.' }, null, 2));
})().catch(error => { console.error(error); process.exitCode = 1; });
