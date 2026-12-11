# CamDoom: Doom on the Sony α6500

This project runs Doom as an Android app on the **Sony α6500 (ILCE-6500)** mirrorless camera. It includes sound effects, OPL music, saved games and camera-button controls. It runs at about 29 fps, which is the refresh limit of the camera's display.

The engine is [doomgeneric](https://github.com/ozkl/doomgeneric), a portable fork of Chocolate Doom. On top of it there is a small Android platform layer written for this camera:

- It draws frames straight into an RGB565 bitmap.
- It mixes sound in software.
- It plays the mixed sound through the firmware's own audio decoder. The camera's regular Android audio output is a null sink.

> This project is not affiliated with Sony or id Software, and it does not include any game data. Use the shareware `DOOM1.WAD`, your own copy of Doom, or [Freedoom](https://freedoom.github.io/).

## What works

- **Game:** Doom 1.9 behaviour, using shareware, registered/Ultimate Doom, Doom II or Freedoom IWADs. Add-on PWADs load automatically.
- **Video:** 320×200 scaled to the full 640×480 screen. That is 2× horizontally and 2.4× vertically, the original 4:3 look. Pickup messages are drawn 1.5× larger so they are readable on the small screen.
- **Sound:** 16-channel SFX mixer at 48 kHz stereo, plus OPL2/OPL3 FM music using the DOSBox DBOPL emulator. Both MUS and MIDI music lumps play.
- **Persistence:** savegames (including quick save and quick load) and settings survive restarts. Key bindings are fixed in code.
- **Controls:** camera buttons, the control wheel, and on-screen touch buttons. See [Controls](#controls).

## Requirements

- A Sony α6500 that can install apps through [OpenMemories](https://openmemories.readthedocs.io/):
  - [Sony-PMCA-RE](https://github.com/ma1co/Sony-PMCA-RE) to install apps.
  - [OpenMemories: Tweak](https://github.com/ma1co/OpenMemories-Tweak) to enable adb and telnet over Wi-Fi.

  Other PMCA cameras on Android 4.1 with the same platform (CXD90014) may work, but only the α6500 has been tested. The screen size and button scan codes are hard-coded.
- To build from source: Linux, Python 3, and the toolchain described under [Building](#building).

## Installing and playing

1. **Install the APK.** Either over USB with Sony-PMCA-RE (`pmca-console install -f camdoom/camdoom.apk`), or over Wi-Fi adb (`adb connect <camera-ip>:5555`, then `adb install -r camdoom/camdoom.apk`).
2. **Copy a WAD to the camera** with adb:
   ```sh
   adb shell mkdir -p /data/local/tmp/doom
   adb push DOOM1.WAD /data/local/tmp/doom/doom1.wad
   ```
   The app picks the first WAD it finds in this order: `doom2.wad`, `doom.wad`, `doom1.wad`, `freedoom2.wad`, `freedoom1.wad`. File names are case-insensitive. Add-on `.wad` files placed in `/data/local/tmp/doom/pwad/` load in alphabetical order.

   The app also looks in a `DOOM` folder on the memory card. On the α6500, apps can't read that folder, so for now use the adb location.
3. **Start CamDoom** from the camera's application list. If no WAD is found, the screen explains where to put one.
4. **Leave the game** with the Doom menu's **Quit Game**, or with the camera's MENU button.

> **Never kill the app with `adb shell am force-stop`** (or `adb install -r`) while it is running. The firmware audio session stays open, and every later audio start fails until the camera is restarted. Quit the game first, then reinstall.

Settings and savegames are kept in the app's private folder, `/data/data/dev.camdoom/files`.

## Controls

| Button | In game | In menus |
|---|---|---|
| Shutter (full press) | Fire | – |
| C1 / C2 | Walk forward / back | Up / down |
| Touch ▲ / ▼ (bottom left) | Run forward / back | Up / down |
| Control wheel rotation | Turn right / left | Next / previous item |
| Wheel up / down edge | Walk forward / back | Up / down |
| Wheel left / right edge | Sidestep left / right | Left / right |
| Wheel centre | Use (doors, switches) | Select / "yes" |
| Rear dial | Next / previous weapon | – |
| C3 | Automap | – |
| Fn / Movie | Quick save / quick load | – |
| MENU | Doom menu | Back |

Raw scan codes are listed in [docs/KEYMAP.md](docs/KEYMAP.md).

## Building

The build uses no Gradle and no SDK manager project files. `build-apk.sh` calls `aapt2`, `javac`, `d8`, `apksigner` and the NDK's clang directly. It expects this toolchain layout in `tools/`, which is ignored by git:

| Path | Contents |
|---|---|
| `tools/jdk/` | JDK 17 |
| `tools/android-sdk/build-tools/34.0.0/` | aapt2, d8, zipalign, apksigner |
| `tools/android-sdk/platforms/android-16/` | `android.jar` for API 16 |
| `tools/android-sdk/ndk/23.2.8568313/` | NDK r23c. This is the last NDK that supports minSdk 16. |

With those in place, run:

```sh
./camdoom/build.sh        # -> camdoom/camdoom.apk
```

The first build generates a debug signing key, `debug.keystore`, in the repository root. Keep that file: Android only accepts an update signed with the same key, so a different key means uninstalling first.

> **No NEON.** The camera's Cortex-A5 has VFPv3-D16 and VFPv4 but **no NEON**. A NEON instruction oopses the kernel, and the camera reboots. `build-apk.sh` compiles with `-mfpu=vfpv3-d16`. Never remove that flag. After changing native code, you can confirm no NEON instructions slipped in:
> ```sh
> llvm-objdump -d camdoom/build/apk/lib/armeabi-v7a/libcamdoom.so | grep -cE '\bq[0-9]+\b|vld1|vst1'   # must print 0
> ```

## Repository layout

| Path | What it is |
|---|---|
| `camdoom/` | The app: `DoomActivity` (input, touch, frame loop), `SonyAudio` (firmware audio streaming), and native code in `jni/` |
| `camdoom/jni/doomgeneric_android.c` | Platform layer: frame blit, touch overlay, keys, JNI |
| `camdoom/jni/camsound.c` | SFX mixer that pulls the OPL music in |
| `camdoom/jni/i_oplmusic.c`, `midifile.c`, `opl/` | Music, from Chocolate Doom. `opl/opl_cam.c` drives DBOPL without SDL. |
| `doomgeneric/` | Vendored doomgeneric. The first commit is the unmodified upstream at `e257a09`, so `git log -p doomgeneric/` shows exactly what changed. |
| `build-apk.sh` | Gradle-free APK build |
| `hello/` | Tiny test app used to measure the camera's key codes and display |
| `hosttest/` | Helpers used to run the engine on a Linux PC while debugging |
| `tools/make_icon.py` | Draws the launcher icon |
| `tools/re/` | Small Capstone scripts used to study the camera firmware. The firmware itself is not included. |
| `docs/NOTES.md` | How the camera's audio, display and storage actually work, and what each change was for |

## License

GPL-2.0, the same as doomgeneric, Chocolate Doom and the DOSBox OPL emulator this is built on. See [LICENSE](LICENSE).

Doom is a trademark of id Software. Sony and α are trademarks of Sony Group Corporation.
