#pragma once

// SMPTE timecode: frame counts <-> "HH:MM:SS:FF" (";" before the frames for
// drop-frame), for the usual film and video rates.

#include <string>

namespace adr {

struct TimecodeRate {
   const wchar_t *name;
   double fps;     // exact frames per second (e.g. 24000/1001)
   int base;       // whole frames counted per timecode second
   bool dropFrame; // 29.97 / 59.94 drop-frame counting
};

int TimecodeRateCount();
const TimecodeRate &TimecodeRateAt(int index);
//! The non-drop rate closest to a video's frame rate.
int RateForFps(double fps);

std::wstring FramesToTimecode(long long frames, const TimecodeRate &rate);
//! Accepts ":" ";" "." or "," as separators. False if it isn't a timecode.
bool TimecodeToFrames(const std::wstring &text, const TimecodeRate &rate, long long &frames);

} // namespace adr
