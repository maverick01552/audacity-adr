#pragma once

// ADR cue list and its CSV form.
//
// CSV columns: Cue, Character, In, Out, Line, In (s), Out (s). In/Out are
// timecode; "In (s)"/"Out (s)" are seconds from the start of the video and
// win when present, so a file survives timecode setting changes. On import,
// common alternative headers (Start/End, TC In/TC Out, Dialogue, Text...)
// are recognised too.

#include <functional>
#include <string>
#include <vector>

namespace adr {

struct Cue {
   int id = 0;              // stable identity within the session
   std::wstring character;
   std::wstring line;
   double in = 0;           // seconds from the start of the video
   double out = 0;
};

using TimeParser = std::function<bool(const std::wstring &, double &)>;
using TimeFormatter = std::function<std::wstring(double)>;

bool LoadCues(const std::wstring &path, const TimeParser &parseTime,
              std::vector<Cue> &cues, std::wstring &error);
bool SaveCues(const std::wstring &path, const std::vector<Cue> &cues,
              const TimeFormatter &formatTime, std::wstring &error);

} // namespace adr
