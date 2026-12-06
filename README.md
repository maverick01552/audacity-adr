# ADR Video for Audacity 4 and Audacity 3

An easy drag-and-drop plugin that lets you perform ADR right inside Audacity 4. 😁 Still on Audacity 3? There's a version for that too.

A video window that stays frame-locked to Audacity's play position, with the tools used for **ADR** (automated dialogue replacement) and dubbing.

- **Frame-accurate video** next to Audacity. It docks to any edge of the Audacity window, or floats.
- **SMPTE timecode** with a burn-in on the picture. Supports 23.976 to 60 fps, including 29.97 and 59.94 drop-frame.
- **Cue list:** character, In/Out and line text. Click a cue to jump to its pre-roll. Cue sheets import and export as CSV and save automatically next to the video.
- **Streamers, punch and three beeps:** the standard ADR count-in.
- **Talent display:** a clean picture with large line text. It pops out to a full-screen window on a booth monitor.
- **Video audio on the timeline:** opening a video puts its sound into your project as a track, lined up with the picture, so you can press play and watch the original right away. The **Guide Track** button does it again any time.
- **Built-in guide** covering every feature and a full ADR session workflow.

Both versions have the same features. Windows 64-bit only.

## Install

Download from [Releases](https://github.com/maverick01552/audacity-adr/releases).

**Installer (Audacity 4 and/or 3.7.9):** `ADR-Video-Setup-<version>.exe`
1. Close Audacity and run the installer. It finds the Audacity versions on your computer, removes any earlier ADR Video from them, and installs and switches on ADR Video. No admin rights needed.
2. Start Audacity and choose **Tools > ADR Video**.

The installer isn't code-signed, so Windows may show "Windows protected your PC" the first time. Click **More info**, then **Run anyway**. Uninstall from **Settings > Apps**.

**Or drag and drop (Audacity 4 only):** `ADR-Video-<version>.mext`
1. Drag the file onto the Audacity 4 window.
2. Open a project, then choose **Tools > ADR Video**.

Audacity 3 only loads modules built for its exact version, so the Audacity 3 version works with 3.7.9 only.

Click **Guide** in the ADR Video window for help on every feature.

> The Audacity 4 version reads the play position and imports guide tracks through parts of Audacity that aren't an official extension API yet. A future Audacity update may break it; if so, look for a newer release.

## Build

Requirements:
- Visual Studio 2022 or 2026 with the "Desktop development with C++" workload.
- Python 3: used to download Qt headers, and (Audacity 3 only) for Conan, `pip install conan`.
- git (Audacity 3 only).

Steps:

```bat
fetch-deps.cmd   :: downloads Qt 6.10.1 headers/libs and FFmpeg 8.1 (LGPL)
au4\build.cmd    :: Audacity 4: build-au4\ADR-Video-<version>.mext
au3\build.cmd    :: Audacity 3: fetches Audacity 3.7.9 source and builds
                 ::   build\ADR-Video-<version>-Audacity3.zip (first build is slow)
setup\build.cmd  :: both of the above, then the installer:
                 ::   build-setup\ADR-Video-Setup-<version>.exe (needs Inno Setup 6)
```

The version number for everything is in `VERSION`.

Tests (after `au4\build.cmd`):

```bat
tests\run-timecode-test.cmd   :: timecode and drop-frame conversions
tests\run-decoder-test.cmd    :: frame-accurate seeking
```

## How it works

Almost everything lives in `common/` and is plain Win32 plus FFmpeg, so both Audacity versions share it. Each version supplies a small adapter that implements `common/Host.h`: find Audacity's window, read and set the play position, and import an audio file.

- **The window.** A native Win32 window owned by Audacity's main window. It follows Audacity's window as it moves and resizes, and makes room for itself when docking.
- **Decoding.** FFmpeg decodes on a background thread. `VideoDecoder` seeks frame-accurately, including with B-frames.
- **Audacity 4 (`au4/`).** Extensions are a `manifest.json` plus scripts. `main.js` loads `adr_video.dll` through Audacity's native-extension API. Audacity 4 has no play-position API for extensions, so `QtHost.cpp` creates the playback toolbar's own QML model and reads its time value; writing it seeks. Guide tracks go through Audacity's drag-and-drop import controller. Builds against Qt 6.10.1 headers and uses the Qt Audacity already loaded, with a static C++ runtime.
- **Audacity 3 (`au3/`).** A regular Audacity module (`mod-adr.dll`) built inside the Audacity 3.7.9 source tree. `WxHost.cpp` adds the Tools menu item and uses Audacity's own audio, selection and import APIs.

| Path | What |
| --- | --- |
| `common/` | Shared: window, video, cues, timecode, beeps, guide track, user guide, decoder |
| `au4/` | Audacity 4 extension: `manifest.json`, `main.js`, Qt adapter, packaging |
| `au3/` | Audacity 3 module: wx adapter, installer scripts, packaging |
| `setup/` | Windows installer for both (Inno Setup script and its helper) |
| `tests/` | Timecode and decoder tests |

## License

ADR Video is licensed under the [GNU GPL v3](LICENSE), the same license as Audacity.

The release packages include FFmpeg 8.1 (LGPL build from [BtbN/FFmpeg-Builds](https://github.com/BtbN/FFmpeg-Builds)) under the GNU LGPL; its license is included in each package. The Audacity 4 version uses Qt under the LGPL through the copy that ships with Audacity.
