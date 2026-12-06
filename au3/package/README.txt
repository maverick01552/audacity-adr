ADR Video for Audacity 3
========================

A video window for Audacity that stays frame-locked to the play position,
with the tools used for ADR (automated dialogue replacement): SMPTE timecode,
a cue list, streamers and beeps, a talent display and guide tracks.

Requires: Audacity 3.7.9 for Windows, 64-bit. Audacity 3 only loads modules
built for its exact version, so this will not load in other 3.x versions.
(For Audacity 4, use the .mext file from the same release instead.)

Install
-------
1. Close Audacity.
2. Run install.cmd. It copies the files to %APPDATA%\audacity\modules
   (your user folder, no admin rights needed).
3. Start Audacity, go to Edit > Preferences > Modules, set mod-adr to
   "Enabled", click OK, and restart Audacity.
4. Tools > ADR Video opens the window. Click Guide in it for help.

Uninstall: close Audacity and run uninstall.cmd.

Source code and newer versions:
https://github.com/maverick01552/audacity-adr

Licences
--------
ADR Video is licensed under the GNU GPL version 3, like Audacity.

The mod-adr-ffmpeg folder contains FFmpeg 8.1 (LGPL build) from
https://github.com/BtbN/FFmpeg-Builds; FFmpeg is licensed under the LGPL,
see mod-adr-ffmpeg\FFMPEG-LICENSE.txt. FFmpeg source: https://ffmpeg.org
