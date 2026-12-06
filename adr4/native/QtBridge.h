#pragma once

// The only part of ADR Video that touches Qt (and Audacity's internal QML
// types). Kept free of Qt and Windows types so each side's headers stay
// apart.

#include <string>

namespace qtbridge {

//! Runs fn on Audacity's GUI thread after the current call returns.
void RunOnGuiThread(void (*fn)());

//! Native handle (HWND) of Audacity's main project window, or null.
void *FindMainWindowHandle();

//! Hooks up to Audacity's play position. On failure, error says why.
bool AttachPlayhead(std::wstring &error);

//! Current play position in seconds (follows playback, recording and
//! clicking on the timeline), or a negative value if unavailable.
double PlayheadSeconds();

//! Moves Audacity's play position (does not start playback).
bool Seek(double seconds);

//! Imports an audio file into a new track starting at startTime, the same
//! way dropping the file below the tracks does.
bool ImportAudio(const std::wstring &path, double startTime, std::wstring &error);

} // namespace qtbridge
