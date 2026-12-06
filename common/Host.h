#pragma once

// What ADR Video needs from Audacity. The rest of ADR Video (common/) is
// plain Win32 and FFmpeg; each Audacity version implements this interface:
//   au4/QtHost.cpp  Audacity 4 (Qt/QML internals)
//   au3/WxHost.cpp  Audacity 3 (wxWidgets module API)
// Kept free of Qt, wx and Windows types so their headers stay apart.

#include <string>

namespace host {

//! Runs fn on Audacity's GUI thread after the current call returns.
void RunOnGuiThread(void (*fn)());

//! Native handle (HWND) of the Audacity project window to attach to, or null.
void *FindMainWindowHandle();

//! Hooks up to Audacity's play position. On failure, error says why.
bool AttachPlayhead(std::wstring &error);

//! Current play position in seconds (follows playback, recording and
//! clicking on the timeline), or a negative value if unavailable.
double PlayheadSeconds();

//! Moves Audacity's play position (does not start playback).
bool Seek(double seconds);

//! Imports an audio file into a new track starting at startTime.
bool ImportAudio(const std::wstring &path, double startTime, std::wstring &error);

} // namespace host
