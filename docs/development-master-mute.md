# Master mute and presentation time

Master mute silences output while game presentation time keeps running. Streamed
feature music advances under zero master gain, including the low-memory
completion path. Opening a menu separately parks the game decoder. Auditions
retain their independent context; a distinct award still starts its own event.
Cached cue windows retain their existing resume and expiry behavior.

The pinned M5 mixer retained two interpolation-history samples when an idle
channel restarted at master zero. The normal PRE middleware stages an exact
83-file SDK copy and adds one digital PCM output fence. It does not pause
cursors, change sound sources, replace the I²S writer, edit the shared dependency,
or alter DAC-bias and buzzer policies. The complete upstream source, license and
one-hunk delta are pinned in `firmware/scripts/phoenix_master_zero/`.

Run the boundary and real-worker checks with the installed original SDK:

```sh
python3 tools/test_master_zero.py --sdk firmware/.pio/libdeps/m5stack-sticks3/M5Unified
python3 tools/test_music_worker.py
```

Target builds record the selected source and binding in
`phoenix-master-zero-selection.json` under the build directory. Keep that record,
its referenced SDK binding and the image digest together. The source runtime
fingerprint alone does not identify an SDK variant.

The private admission study covers33 real decoder/worker cases, five old-code
failure controls, ten complete UI/native-mixer cases, and14 independent native
speaker cases. Five ordinary fixed-PCM modes produce identical sample counts
and FNV hashes; two old zero-master residue controls produce only zero after
the fence. This bounds software behavior. It does not establish physical DMA,
codec behavior, acoustic onset, original timbre or full soundtrack fidelity.

The cancellable-I²S experiment remains separate. Combining its transport patch
with this mixer fence requires a new qualification; the build tools refuse that
unreviewed composition. Missing original Major programmes remain separate work.
