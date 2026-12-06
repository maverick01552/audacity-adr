#pragma once

// The built-in user guide: a topic list on the left, the topic on the right.
// A self-contained child window, so it can move between the floating Guide
// window and the ADR Video window's Guide tab.

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

namespace adr {
HWND CreateGuidePanel(HWND parent);
}
