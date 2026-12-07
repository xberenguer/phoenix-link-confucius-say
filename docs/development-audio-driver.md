# Speaker transport experiment

The normal firmware retains the original blocking I²S transport and adds the
[digital master-zero mixer fence](development-master-mute.md). The shared
M5Unified dependency is not edited. `cancellable-v1` is a separate development
variant, not an audio-fidelity claim or a replacement release. Its composition
with the master-zero fence is unqualified and rejected before staging.

The variant retains unwritten bytes after a short I2S write and checks for
explicit speaker-task shutdown between finite queue waits. It keeps the
zero-wait healthy path. All five submission sites in the original task use the
same checked writer; it does not replace the mixer or change any sound asset.

## Build in a separate directory

Use Python 3.10+ and the project's PlatformIO toolchain:

```sh
python3 tools/build_audio_transport.py \
  --variant cancellable-v1 \
  --firmware-project /path/to/retained-original-driver-firmware \
  --output /tmp/phoenix-audio-cancellable
```

Use a retained original-driver firmware input tree, such as the191 snapshot,
for this experiment. Use a new output directory for each build. `--pio /path/to/pio` selects an
existing PlatformIO installation. Set `PLATFORMIO_LIBDEPS_DIR` to the existing
firmware dependency directory if reusing installed libraries. No dependency is
patched in place. `--prepare-only` writes the input snapshot and receipt without
running PlatformIO. `--variant original` produces a control build through the
same staging process. `--firmware-project /path/to/project` can select an already
prepared compact dual-game component; it does not create a dual-game bundle.

Run the offline preparation and staging checks with the original dependency:

```sh
python3 tools/test_audio_driver.py \
  --sdk firmware/.pio/libdeps/m5stack-sticks3/M5Unified
```

The build runs one compiler job, checks available storage and records commands,
input hashes, effective driver identity and linked output hashes in
`audio-transport-build.json`. Inspect `build.log` for errors. This tool exposes
no upload or publishing operation. The staged `project/.pio` objects can be
removed after retaining the images, ELF/map, receipt and source bindings needed
for comparison; original source and dependency files must remain intact.

## Source binding

The PRE middleware replaces only the selected `M5Unified.cpp` compiler input.
Normal library discovery still uses the original three dependencies, including
their SPI and Wire/I2C requirements. The build rejects a different platform,
MCU, IDF version or original M5Unified source tree. The recipe pins the complete
83-file upstream source tree and license, the exact unified patch and its helper.
It stages the 84-file effective tree under the build directory and checks it
again after linking. Unknown source changes are rejected rather than silently
repaired. The normal configuration does not load this hook.

The game runtime fingerprint identifies game source; it does **not** identify a
different SDK. Keep the variant receipt, effective SDK binding and image digest
together. Never replace a standard image under its existing release identity.

## Evidence and limits

Software fault tests cover short/zero writes, partial recovery, cancellation and
explicit task-end cleanup through deterministic host facades. A real ESP32-S3
compile/link selects the intended I2S branch. The191 control study reproduced the
then-current compact image, ELF and map byte for byte; the experimental compact build
retains all baseline function identities and fits its existing 4 MiB slot.

This is not automatic recovery from a permanently stalled device. Individual
channel stops cannot execute while the same mixed transfer is waiting. The
legacy IDF mutex can still wait indefinitely if another writer owns it; the
existing single-writer assumption remains necessary. The 20 ms timeout applies
to individual queue operations, not every possible whole-call duration.

Before promotion, validate the complete task on the identified Stick: shutdown
with partial output, borrowed-buffer lifetime, actual RTOS synchronization,
dynamic stack high-water, sustained playback/service timing and acoustic output.
Host SDL playback does not execute this I2S path. Successful linking or flash
readback does not establish any of those physical properties. Missing original
Major sound programmes and other source-quality work remain separate tasks.
