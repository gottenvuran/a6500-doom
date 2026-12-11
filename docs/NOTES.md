# Technical notes

These notes record what was found while porting Doom to the Sony α6500 (ILCE-6500, firmware 1.06, CXD90014). For each topic they say what the camera actually does, and why the code is written the way it is.

## Platform

- Android 4.1.2 (API 16), armeabi-v7a, 4× Cortex-A5. The Dalvik heap is 24 MB, and there are no Google services.
- **No NEON.** `/proc/cpuinfo` lists `vfpv3d16 vfpv4` only. The NDK enables NEON for armeabi-v7a by default, and a NEON instruction oopses the kernel. With `panic_on_oops=1` the camera then reboots. Always compile with `-mfpu=vfpv3-d16`.
- **Display.** A `SurfaceView` comes up as 640×480, format 4 (RGB_565). It refreshes at about 30 Hz, and `lockCanvas()` blocks until the next frame slot. So 29–30 fps is the ceiling, whatever the game does.
- **Buttons.** Sony buttons arrive with `keyCode` 0, so CamDoom matches on `scanCode` (see [KEYMAP.md](KEYMAP.md)).
  - The control wheel rotation and the rear dial send an instant down/up pair per click. That is too short for Doom to see, so a wheel click holds a turn for 120 ms.
  - The touch panel delivers normal `MotionEvent`s in screen coordinates.
- **Auto power-off.** A broadcast `com.android.server.DAConnectionManagerService.apo` with `apo_info` set to `APO/NO` or `APO/NORMAL` turns it off while playing and back on afterwards.

## Frame path and performance

Doom renders 8-bit palette indices into a 320×200 buffer. Upstream doomgeneric then expands this to a 32-bit `DG_ScreenBuffer`, and the platform layer converts that to RGB565. Profiling on the camera (the `CamDoom-prof` log line, written every 200 tics) gave these per-frame times:

| Stage | Upstream path | CamDoom path |
|---|---|---|
| Game logic (tics) | ~1 ms | ~1 ms |
| 3D render | ~5 ms | ~5 ms |
| Palette → 32-bit, 2× scale | ~15 ms | – |
| 32-bit → RGB565 copy | ~15 ms | – |
| `DG_DrawFrame8`: palette → RGB565, scaled to 640×480, plus message and touch overlay | – | ~4.5 ms |
| Frame rate | ~23 fps | 29 fps (display limit) |

`DG_DrawFrame8` (in `doomgeneric_android.c`) reads each palette index once:

- A 256-entry table holds every colour as two identical RGB565 pixels, so a single 32-bit store writes both halves of the 2× horizontal scale.
- Vertically, every 5 source rows become 12 output rows (2, 3, 2, 3, 2). That maps 200 rows to 480, the 1.2× pixel aspect Doom was designed for.

The on-screen touch buttons are also blended in C. Drawing them with translucent anti-aliased `Canvas` shapes cost about 9 ms per frame.

## Audio

The normal Android audio path is silent. The camera's audio HAL is AOSP's null sink (`audio.primary.default.so`, and there is no `/dev/snd`), so OpenSL ES and `android.media.AudioTrack` play into nothing.

The camera's built-in beeps play through `MediaPlayer` with `SCALAR_A://BEEP_ID_<name>`, and the *Audio signals* setting must be on. Early versions used beeps as stand-ins for sound effects.

### Real PCM: `com.sony.scalar.media.AudioTrack`

Sony's own `AudioTrack` (in `sony.cameraex`, on the boot classpath) feeds the firmware's movie-playback audio decoder, *AUDDECBGM*. CamDoom drives it by reflection (`SonyAudio.java`). The working sequence:

1. `new AudioTrack(48000, CHANNEL_STEREO, FORMAT_PCM_16BIT, MODE_STREAM)`, with the constants read from the class.
2. `size = getAudioBufferSize(35)`. The buffer holds 35 access units (AUs).
3. `DSP.createProcessor("sony-di-dsp").createBuffer(size)`, then `createAudioBuffer(deviceBuffer, 0, size)`, then `setAudioBuffer(...)`.
4. Write **34 AUs of silence** without end-of-stream. One AU is 1440 frames: 30 ms, or 5760 bytes at 48 kHz stereo 16-bit.
5. Sleep 300 ms, then call `play()`.
6. Stream: keep `written − read` around 6 AUs (about 180 ms latency). Never write more than 35 AUs ahead of the read position, because that overwrites audio that hasn't been played yet.

Why the prefill is needed: the decoder rejects START (SDCom message `0x310b`) until it has published its *audio-unit-group info*. That only happens after about 32 AUs are in the buffer. Starting with less, or setting end-of-stream, leaves the read marker stuck and the camera silent.

The libaudio SDCom message IDs seen in the logs:

| ID | Meaning |
|---|---|
| `0x310a` | setAudioBuffer |
| `0x310b` | start |
| `0x310c` | stop |
| `0x310d` | clearAudioBuffer |
| `0x310e` | pause / resume |

**Session leak.** If the process dies while the session is open (`am force-stop`, `adb install -r`, or a plain `exit()`), the firmware keeps the session. Every later `setAudioBuffer()` then fails with `-2147483648` until the camera is restarted. CamDoom closes the session in two places:

- `onPause()`.
- An `I_AtExit` hook. Doom's *Quit Game* ends with `exit()` and never reaches `onPause()`. The hook is registered last, so it runs first, before the sound and music shutdown.

**Don't guess parameters for Sony hardware APIs.** Calling `DeviceBuffer(int, int)` with a guessed first argument (it is an address, not a size) rebooted the camera. The calls above were taken from Sony's own framework code, found by disassembling the `sony.cameraex` classes with baksmali.

### Firmware log

The camera firmware (`/system/av-cam.bin`, Thumb-2, loaded at `0x43541000`) runs as ITRON tasks inside the kernel. Its text log is kept in RAM at physical `0x82FC0000`. From the root telnet shell (OpenMemories Tweak):

```sh
dd if=/dev/mem of=/data/local/tmp/ulog.bin bs=4096 skip=536512 count=1144
```

Run `tools/re/ulog.py after.bin before.bin` to print the records that are new between two dumps. That is how the AUGI requirement above was found.

### Music

Music uses Chocolate Doom's OPL player (`i_oplmusic.c`, `midifile.c`, `mus2mid.c`). It goes through an SDL-free OPL driver, `opl/opl_cam.c`, whose output is mixed into the SFX stream in `camsound.c`. Music timing callbacks advance with the number of samples rendered, on the audio thread.

- **Emulator speed.** Nuked OPL3 needed about 30 ms of CPU time per 30 ms of audio, and constantly underran. DOSBox's DBOPL (from Chocolate Doom 2.2.1) needs about 4–5 ms.
- **MIDI temp file.** The player writes the song as a temporary MIDI file to `/data/data/dev.camdoom/music.mid`. `/tmp` isn't usable from the app.

## Storage

- **`/data` filesystem.** `/data` is a vfat partition with Sony's `posix_attr` extension. Files the app creates in `/data/local/tmp/doom` (the adb-pushed WAD folder) end up owned by `system` with mode 0700, and the app can't open them again. For that reason the config and savegames live in `getFilesDir()` (`/data/data/dev.camdoom/files`), where ownership works.
- **Memory card.** The card is mounted at `/storage/sdcard0` through Sony's FUSE filesystem (`FuFsys`). Neither the app (even with `WRITE_EXTERNAL_STORAGE`) nor the root telnet shell could list it, so WADs are loaded from `/data/local/tmp/doom`.

## Changes to doomgeneric

Every change is behind `#ifdef CAMDOOM`. The repository's first commit is upstream doomgeneric `e257a09`, unmodified, so `git log -p doomgeneric/` shows them all.

| File | Change |
|---|---|
| `i_video.c` | Keeps `cam_pal2` (doubled RGB565 palette) up to date, and `I_FinishUpdate()` hands the 8-bit buffer to `DG_DrawFrame8`. |
| `doomgeneric.c` | Skips the unused 1 MB 32-bit screen buffer. |
| `hu_stuff.c` | The message line is drawn by `HU_CamDrawMessage`: 1.5× size, Doom's font, word-wrapped, into the final frame. |
| `m_config.c` | Turns config load and save back on (doomgeneric had disabled both). Key bindings are skipped, because the camera's key codes don't survive the DOS scan-code translation. |
| `m_menu.c` | Fills an empty save slot's name with the level (`E1M3`, `MAP07`). There is no keyboard, and Doom refuses to save under an empty name. |
| `d_main.c` | Profiler probes. |
