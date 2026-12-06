#pragma once

// A child window that shows the current video frame with the ADR overlays.
// Used for the engineer's view (Video tab) and the talent display.

#include <string>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

namespace adr {

class FrameWorker;

//! Sent to the parent when the view is double-clicked (LPARAM = view HWND).
constexpr UINT kMsgViewDoubleClick = WM_APP + 4;

struct Overlay {
   bool streamer = false;
   double streamerPos = 0; // 0..1 across the picture; reaches 1 at the cue
   bool punch = false;     // flash at the cue start
   bool showLine = false;
   bool lineLive = false;  // inside the cue (else it's coming up)
   std::wstring character, line;
   bool showTc = false;       // burn-in on the engineer view
   bool showTalentTc = false; // burn-in on the talent display
   std::wstring tc;

   bool operator==(const Overlay &o) const
   {
      return streamer == o.streamer && streamerPos == o.streamerPos && punch == o.punch &&
             showLine == o.showLine && lineLive == o.lineLive && character == o.character &&
             line == o.line && showTc == o.showTc && showTalentTc == o.showTalentTc &&
             tc == o.tc;
   }
   bool operator!=(const Overlay &o) const { return !(*this == o); }
};

HWND CreateVideoView(HWND parent, FrameWorker *worker, const Overlay *overlay, bool talent);

} // namespace adr
