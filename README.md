# ADR Video for Audacity 4

An easy drag-and-drop plugin that lets you perform ADR right inside Audacity 4. 😁

A video window for Audacity 4 that stays frame-locked to Audacity's play position, with the tools used for **ADR** (automated dialogue replacement) and dubbing.

- **Frame-accurate video** next to Audacity. It docks to any edge of the Audacity window, or floats.
- **SMPTE timecode** with a burn-in on the picture. Supports 23.976 to 60 fps, including 29.97 and 59.94 drop-frame.
- **Cue list:** character, In/Out and line text. Click a cue to jump to its pre-roll. Cue sheets import and export as CSV and save automatically next to the video.
- **Streamers, punch and three beeps:** the standard ADR count-in.
- **Talent display:** a clean picture with large line text. It pops out to a full-screen window on a booth monitor.
- **Guide track:** brings the video's original dialogue into your project as a new track, lined up with the picture.
- **Built-in guide** covering every feature and a full ADR session workflow.

Windows 64-bit, Audacity 4.0.x.

## Install

1. Download `ADR-Video-<version>.mext` from [Releases](https://github.com/maverick01552/audacity-adr/releases).
2. Drag the file onto the Audacity 4 window.
3. Open a project, then choose **Tools > ADR Video**.

Click **Guide** in the ADR Video window for help on every feature.

> ADR Video reads the play position and imports guide tracks through parts of Audacity that aren't an official extension API yet. A future Audacity update may break it; if so, look for a newer release.

## Build

Requirements:
- Visual Studio 2022 or 2026 with the "Desktop development with C++" workload, which includes CMake and Ninja.
- Python 3, used once to download Qt headers.

Steps:

```bat
fetch-deps.cmd        :: downloads Qt 6.10.1 headers/libs and FFmpeg 8.1 (LGPL)
adr4\build.cmd        :: builds build-adr4\ADR-Video-<version>.mext
```

Tests:

```bat
adr4\test\run-timecode-test.cmd            :: timecode and drop-frame conversions
mod-adr\decoder-test\run-decoder-test.cmd  :: frame-accurate seeking
```

## How it works

Audacity 4 extensions are a `manifest.json` plus scripts. ADR Video's `main.js` loads a native library (`adr_video.dll`) through Audacity's native-extension API, and that library does the work inside Audacity's process:

- **Play position.** Audacity has no play-position API for extensions, so `QtBridge.cpp` creates the playback toolbar's own QML model in Audacity's QML engine and reads its time value. Writing that value seeks.
- **Guide track import.** This uses Audacity's drag-and-drop import controller.
- **The window.** It's a native Win32 window owned by Audacity's main window. It follows Audacity's window as it moves and resizes.
- **Decoding.** FFmpeg decodes on a background thread. `VideoDecoder` seeks frame-accurately, including with B-frames.
- **Runtime libraries.** The DLL builds against Qt 6.10.1 headers and uses the Qt that Audacity already loaded; it ships no Qt files. It uses a static C++ runtime.

| Path | What |
| --- | --- |
| `adr4/extension/` | `manifest.json` and `main.js` |
| `adr4/native/` | The native library: window, cues, timecode, beeps, guide track, user guide, Qt bridge |
| `mod-adr/VideoDecoder.*` | Frame-accurate FFmpeg decoder |
| `adr4/test/`, `mod-adr/decoder-test/` | Tests |

## License

ADR Video is licensed under the [GNU GPL v3](LICENSE), the same license as Audacity.

The release package includes FFmpeg 8.1 (LGPL build from [BtbN/FFmpeg-Builds](https://github.com/BtbN/FFmpeg-Builds)) under the GNU LGPL; its license is included in the package. Qt is used under the LGPL through the copy that ships with Audacity.
