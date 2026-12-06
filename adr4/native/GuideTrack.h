#pragma once

#include <string>

namespace adr {

//! Writes the video's audio (production dialogue) as a mono 16-bit WAV, in
//! step with the picture: WAV time 0 is video time trimStart.
bool ExtractGuideAudio(const std::wstring &videoPath, const std::wstring &wavPath,
                       double trimStart, std::wstring &error);

} // namespace adr
