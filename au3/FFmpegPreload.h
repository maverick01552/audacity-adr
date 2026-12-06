#pragma once

// Loads the FFmpeg DLLs from the mod-adr-ffmpeg folder next to mod-adr.dll.
// Must run before the first FFmpeg call (they are delay-loaded).
// Returns false if any of them could not be loaded.
bool PreloadFFmpeg();

//! Keeps the DLL containing address loaded until the process exits.
bool PinModuleOf(const void *address);
