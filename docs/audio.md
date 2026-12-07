# Sounds, music and event order

[← Full player guide](README.md) · [Gallery](graphics.md)

Sounds are triggered by reel and feature events. The game includes reconstructed common cues, dedicated feature-entry material, a long Hold/award stream and a separate reconstructed Twin phrase. These are not a recovered original manufacturer soundbank, and acoustic identity has not been established.

The [audio API](../firmware/src/audio.h), [registered cue bank](../firmware/src/audio_cues.cpp), [UI routing](../firmware/src/ui.cpp) and [music worker](../firmware/src/audio_music.cpp) are the implementation authority. A cue enum existing does not mean that it is registered or dispatched in every state.

## Common play sounds

| Event | Current routing |
|---|---|
| Denomination, line count, BET and voucher digit confirmed | Uses the first click from the existing reel-stop clip as selection feedback |
| Reel motion | No reel-bed effect |
| A reel/group impacts | Finite reel-stop or selected Phoenix-arrival family, with ordered pending tails |
| Phoenix anticipation/arrival | Initial, Follow or Third family where the current landing selector qualifies it |
| Awarded Confucius/Sage win | Scoped win cue; no generic flourish on every winning or stopped reel |
| Cash added | Dedicated cash-in cue |
| A Phoenix amount is collected | Collection/count-up cue tied to the pickup event |
| Three-Wisdom initial entry | Dedicated measured 7.12-second announcement cue |
| Three Wisdoms award three extra Free Games | The same dedicated 7.12-second phrase; the total counter waits for it |

The Phoenix families are **not** a random rising scale and not simply one note for every Phoenix. Current selection examines which presented reel group contains arrivals, how many Phoenixes have already appeared and whether the natural trigger remains possible. The Third-family branch is limited to separately presented ordinary columns; quick-stop/coalesced, Twin and Hold cases retain their scoped behavior. This logic remains a partial reconstruction, not a recovered original event table. See [landing_cues.h](../firmware/src/landing_cues.h).

The bank includes analytically generated material and fresh-phase spectral reconstructions from repeated machine events. The longer clean-reference feature stream has a different provenance. Clearer reconstructed audio can still have an imperfect timbre, envelope or melody.

Single Major uses one pickup. Double and Triple Major collect the same locked cell two or three times, showing each Major amount before the combined total. The title fills after the final pickup; the coin celebration follows. Grand and other mixed award layouts retain their existing presentation. Skipping changes the presentation, not the already-awarded result.

Major pickups reuse the existing CountUp sound. Opening a menu parks its source position; mute advances with the visible presentation. A late frame plays only the remaining sound, and an expired pickup does not replay. Ordinary cash collection and Free Games entry retain their existing sound behavior.

## Feature music programs

| Program | Lifecycle |
|---|---|
| Hold | Independent streamed bed during the bonus; first respin can wait for an audible opening lead |
| Twin Free | Full 27.911-second reconstructed phrase, restarting after its loop boundary |
| Collected | A distinct collection/completion portion rather than the Twin bed |
| Major award | Finite named-award program with its own timing and tail |
| Big award | Finite qualifying cash/coin celebration program |
| Off | Stop requesting a feature bed while preserving the worker's applicable finite-tail policy |

Twin uses immutable mono PCM at 22,050 Hz. START requests its phrase before the first free-spin preparation. It remains eligible through the last Free presentation even if the Engine has already switched its next action to Base. Hold, collection and finite awards take priority. Returning from nested Hold starts a fresh Twin phrase during the source-fitted return fire; it does not resume an arbitrary old elapsed phase.

The longer program is stored in [feature_music.mp3](../firmware/data/feature_music.mp3); the Twin bank is compiled in [twin_music42.cpp](../firmware/src/twin_music42.cpp). Source reconstruction and playback streaming are separate from any perceptual claim of exact vendor identity.

## Celebration programs

The [qQ4gPanpkdU recording](https://www.youtube.com/watch?v=qQ4gPanpkdU&t=87s) provides a reference for the celebration program.

In the simulator, ordinary collection, named awards, large-cash preludes and a qualifying final-Free combined result have separate routes. **Visible coins do not automatically request the Big-award phrase.** The short numeric-only 25–49× Hold burst adds no new celebration jingle: the filmed 25× coin event does not supply a qualified same-song match to the 1:27 reference. Existing Hold/Collected audio continues under its existing routing. The longer 50× cash-program gate remains a separate provisional presentation policy. See [Hold endings](hold-and-spin.md#count-up-and-ending-order).

Manual play and autoplay share those event routes. Backend queue acceptance proves software submission, not the speaker's acoustic onset. Software diagnostics cannot alone establish that all audible stops are aligned to a camera frame.

## Menu pause and resume

Opening a menu pauses the current feature, music and long entry fanfare. Returning continues the remaining source rather than replaying the introduction. Muting leaves the visible game clock running, so unmuting resumes at its current position. Streamed music now advances under zero output gain, including the low-memory completion path. The digital mixer also gates retained interpolation history at master zero. The initial paid Free Games START control retains its existing manual skip.

Sound-menu tests have their own playback context. Parked game completion audio cannot enter an audition, and an audition cannot discard the parked entry fanfare. Short landing buffers already submitted to the output retain their existing finite-tail policy. These are software position and buffer-lifetime guarantees, not measurements of acoustic onset.

If the separate completion cache cannot be allocated, the streaming fallback finishes the complete Collected phrase before returning its music lane to Hold. This fallback cannot reproduce the cached route's overlapping voices. The next Hold opening waits for game-owned Hold samples; audition samples cannot start its lead. A known finite source adds a bounded allowance to the original startup timeout, without moving the deadline on each poll. Silent or unavailable output retains its existing fail-open behavior.

A new award published while returning from a sound test retains its event identity and replaces the prior award. Returning without a new event resumes the parked source. Explicit stop cancels both contexts.

If the browser's audio context is interrupted, the game clock pauses with it. Tap the game or a control to resume the same audio context and queued material. That recovery gesture does not also play a round or change a selection. Unsupported browser audio still permits silent play.

If an idle audio output repeatedly refuses reel sounds, the pending sounds are reported as failed after three seconds and the round can continue. Opening a menu parks that recovery deadline. Busy finite voices retain their normal tails, and later sounds can still play when output recovers. This recovery does not certify that a failed sound was audible.

Queued win and bonus cues use the same three-second recovery for an idle output that refuses submissions. Later eligible cues are attempted before being reported failed. Complete sounds already playing are preserved, and queued funding confirmation keeps its priority in menus.

## Settings and auditions

<img src="media/gameplay/screens/menus/sound.png" alt="The actual Sound menu with the named feature-audition choices" width="720" height="405" loading="lazy">

<img src="media/gameplay/screens/menus/volume.png" alt="The actual volume control" width="720" height="405" loading="lazy">

Hold grey → Settings → Sound provides master sound, a stops/landings switch, fine volume and test playback. Master mute covers cues and feature music.

Sound starts at **10%**. On the first denomination screen on StickS3 or in the browser, hold grey to toggle between 10% and 100%. The shortcut briefly shows the percentage and plays the denomination click at the same level in both directions. Game audio uses the selected volume. In the separate volume menu, blue raises the volume and grey lowers it. The menu uses 1% steps through 10% and 5% steps above that, with limits at 0% and 100%.

TEST FREE-GAMES INTRO auditions the Wisdom entry; TEST HOLD MUSIC auditions the Hold program; TEST AWARD JINGLE auditions the award program. An audition does not stake money or change the counter or outcome generator. Twin music also has a developer audition API.

## Bank and playback checks

The initial Phoenix arrival cues are synthesized from analytic recipes. Backend tests check that landing sounds finish playing. MP3 completion/award music and Twin PCM have separate cache and decoder checks.

Initial three-Wisdom entry and the observed three-Wisdom/three-extra-games retrigger use the dedicated cue. The [recorded retrigger](https://www.youtube.com/watch?v=mQZbc-_wjO4&t=232s) supports that phrase through the announcement, before the total counter advances. This intentionally replaces the old 6.4-second retrigger presentation with the full 7.12-second phrase. Delayed Free after Hold, meter and other unqualified branches retain their separate legacy FreeStart pending source qualification.

Five never-played legacy PCM banks were removed; reserved cue IDs remain stable. The existing 2.6-second Hold introduction is explicit and no longer depends on an unused sound being registered. Every retained static cue and the Twin PCM remain byte-identical. The runtime completion is still decoded separately from the feature MP3.

`tools/export_audio_bank.cpp` exports actual registered WAVs and their sample metadata for review. `tools/test_audio_backend.py` exercises real production routing with a controlled borrowed-buffer sink, including pause, mute, auditions, cancellation, partial submissions and bounded output failure. `tools/test_music_worker.py` adds the actual music worker, MP3 decoder and frontend, covering low-memory tails, early Hold requests, audition ownership, award replacement and borrowed-buffer integrity. `tools/test_browser_audio.cjs` checks interruption, clock and recovery-gesture behavior. These tests do not establish original-machine timbre or physical speaker quality. Source scope is recorded in `tools/sources/audio186/provenance.json` and `tools/sources/audio187/qualification.json`.

## Remaining work

The completion cache retains its original decoded PCM and uses a short fade prefix when resuming, saving 402,740 bytes. Pending entry/completion tails keep their queue position and selected volume.

Explicit Sound-menu selections restart their own preview without rewinding parked game music. A finite phrase that repeatedly fails on an idle output can release the lane for a different requested programme after its bounded failure budget; buffers still owned by the output remain protected.

The complete audio recreation remains unfinished. Direct Confucius recordings and an additional same-family recording corroborate Major buildup, flight and a distinct later phrase before the coin celebration. These additional sounds are not yet in firmware. Both the filtered-recording auditions and the first sparse synthesis were rejected; continuous reconstruction remains separate from the implemented pickup sequence. Normal landing variants, a positively awarded Sage result, original cash-in/selection material, full Twin-loop behavior and perceived speaker balance still need further source or listening qualification. Some events are intentionally quiet; enum entries alone do not establish a missing cabinet sound.

For crackle, missing music or battery resets, use [troubleshooting](troubleshooting.md#audio). The official [StickS3 hardware notes](https://docs.m5stack.com/en/core/StickS3) recommend keeping battery-powered speaker volume below 75% to reduce unexpected power-related resets.
