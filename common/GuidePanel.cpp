#include "GuidePanel.h"

#include <iterator>
#include <string>

extern "C" IMAGE_DOS_HEADER __ImageBase;

namespace adr {
namespace {

struct Topic {
   const wchar_t *title;
   const wchar_t *text;
};

const Topic kTopics[] = {
{ L"Getting Started", LR"~(GETTING STARTED

ADR Video shows a video next to Audacity, frame-locked to Audacity's play position, with the tools used for ADR (automated dialogue replacement) and dubbing: timecode, a cue list, streamers, beeps, a talent display and a guide track.

Quick start
 1. Open or create a project in Audacity.
 2. Tools > ADR Video opens this window.
 3. Click "Open Video..." and choose your video. Its audio is added to the timeline as a new track, so you can press play and watch the original straight away.
 4. Press Space in Audacity. The picture follows playback, and clicking on the timeline shows that frame.

The window
 • Top bar: Open Video, Guide Track, the file name, Guide (this help), Dock, and close (X).
 • Tabs: Video, Cues, Talent and Setup. A Guide tab appears when you dock this guide.
 • Bottom line: the current timecode, frame number and frame rate, plus the active cue.

Your keyboard stays with Audacity: clicking buttons here hands focus straight back, so Space and your other shortcuts keep working.

Tools > ADR Video shows or hides the window. Your settings are remembered.)~" },

{ L"Video & Sync", LR"~(VIDEO & SYNC

Opening a video
"Open Video..." reads MP4, MOV, MKV, AVI, M4V, WebM, MXF, MPEG and WMV (anything FFmpeg can decode). The picture is frame-accurate: the frame shown is the one on screen at the play position.

Where the video sits on the timeline
"Start (s)" (Video tab) is the time on Audacity's timeline where the video's first frame plays. Before that point the picture is black.
 • Type a time in seconds, or
 • Put Audacity's cursor where the video should begin and click "At Cursor".
 • A negative start trims the beginning of the video.

Fine-tuning sync
 • −1f / +1f move the video one frame earlier or later against the audio.
 • ◀ / ▶ step Audacity's play position back or forward one frame, to find exact lip positions.

Status line
Shows the timecode of the frame on screen, its frame number and the frame rate, and the cue you're in. "Before video start" means the play position is earlier than the video's first frame.

Burn-in
The timecode is drawn on the picture (Setup > "Timecode burn-in").)~" },

{ L"Cues", LR"~(CUES

A cue is one line to replace: who says it, where it starts (In) and ends (Out), and the words.

Making cues (Cues tab)
 • Add: a new cue at Audacity's cursor, two seconds long. It takes the character name of the selected cue, which speeds up runs of lines by one actor.
 • Set In / Set Out: set the selected cue's start or end from the cursor.
 • Delete: remove the selected cue.
 • Edit the selected cue in the boxes under the list: Character, In, Out and Line.

Times can be typed as timecode (01:00:12:05, with ; for drop-frame) or as seconds on Audacity's timeline (12.5).

Using cues
Click a cue in the list to jump to just before it (the pre-roll, 4 seconds by default; change it in Setup). Press Space or Record and the streamer and beeps count the actor in.

Cue sheets
 • Import... reads a CSV (or tab-separated) cue sheet. It needs a header row; it understands columns named Character, In, Out and Line, and common alternatives such as Start/End, TC In/TC Out, Dialogue or Text.
 • Export... writes a CSV with the columns Cue, Character, In, Out, Line, In (s), Out (s), which opens in Excel or Google Sheets.

Cues are saved automatically next to the video as "<video file>.adrcues.csv" and come back when you open that video again.)~" },

{ L"Streamers & Beeps", LR"~(STREAMERS & BEEPS

These are the standard ADR count-in, so the actor knows exactly when to speak.

Streamer
A yellow line sweeps left to right across the picture and reaches the right edge at the cue's In point. There a flash (the "punch") marks the first frame of the line. The streamer takes 3 seconds by default (Setup > Length).

Line text
The cue's character and line appear at the bottom of the picture: grey while the cue is coming up, white once it starts.

Three beeps
Three short 1 kHz beeps play 3, 2 and 1 seconds before the In point. There is no fourth beep: the actor starts speaking where it would be. Beeps play only during playback or recording, and stop when you stop.

Good to know
 • Beeps go to Windows' default sound output. Route that to the actor's headphones; if Audacity plays to a different device the two can be a little apart.
 • Beeps are not recorded into your project.
 • Turn streamers, beeps and line text on or off in Setup.)~" },

{ L"Talent Display", LR"~(TALENT DISPLAY

The Talent tab shows a clean picture for the actor: large line text and the streamer, without the controls.

For a booth monitor
 • Click "Pop Out to Window" (or double-click the picture) to move it into its own window.
 • Drag that window to the booth monitor and double-click it for full screen. Esc leaves full screen.
 • Close the window to bring it back as a tab.

The window's size and position, and whether it was popped out, are remembered.

Timecode on the talent display is off by default (actors find it distracting). Turn it on with Setup > "Timecode on talent display".)~" },

{ L"Guide Track", LR"~(GUIDE TRACK

The guide track is the video's original production audio, the performance the actor matches and the reference for checking sync.

When you open a video, its audio is put on the timeline for you automatically (turn this off in Setup). "Guide Track" (top bar) does the same again at any time, for example after changing the video's Start time:
 1. Extracts the video's audio as a mono WAV, saved next to the video as "<video name> (guide).wav" (or in your temp folder if that folder isn't writable).
 2. Adds it to your project as a new track, lined up with the picture (it starts at the video's Start time).

Tips
 • Play the guide in the actor's headphones before each take, then mute it while recording.
 • If you change the video's Start time later, move the guide track to match (or delete it and make it again).
 • If the automatic import fails, the WAV is still saved: add it with File > Import.)~" },

{ L"Timecode & Setup", LR"~(TIMECODE & SETUP

Video starts at
The timecode of the video's first frame. Many productions start at 01:00:00:00; check the burn-in or the cue sheet you were given. Cue times and the burn-in all count from here.

Rate
 • From video: the standard rate closest to the video's frame rate (non-drop).
 • 23.976, 24, 25, 29.97 NDF, 29.97 DF, 30, 48, 50, 59.94 NDF, 59.94 DF, 60.
Use DF (drop-frame) only if the production's timecode is drop-frame; it's written with a ";" before the frames (01:00:00;00).

Count-in
 • Streamers, and their length in seconds.
 • Three beeps before each cue.
 • Pre-roll: how far before a cue clicking it in the list goes.

Overlays
 • Show line text.
 • Timecode burn-in (Video tab).
 • Timecode on talent display.

Opening videos
 • Put the video's audio on the timeline when opening a video (on by default).)~" },

{ L"Docking & Layout", LR"~(DOCKING & LAYOUT

The Dock list (top bar) decides where ADR Video sits:
 • Right, Left, Top or Bottom: attached to that edge of Audacity. It moves with Audacity, and minimizes and restores with it.
 • Float: a normal window you can put anywhere, for example on a second monitor.

If Audacity is maximized or there's no room on that side of the screen, Audacity is made smaller so the video fits beside it. Closing ADR Video (or switching to Float) gives Audacity its space back.

Resize a docked window by dragging its outer edge. The size is remembered for each layout.

This guide
"Guide" opens this help in its own window. "Dock in ADR Video" turns it into a Guide tab; from there, "Pop Out to Window" floats it again and "Close Guide" removes the tab.)~" },

{ L"ADR Session Workflow", LR"~(ADR SESSION WORKFLOW

A typical session:

Prepare
 1. In Audacity, set up a track for the actor's microphone.
 2. Tools > ADR Video, then Open Video....
 3. Set Start (s) so the picture lines up with your project. For a new project, 0 is usually right.
 4. Setup: enter the "Video starts at" timecode and check the rate against the production's paperwork.
 5. The original dialogue arrives as a track when the video opens. If you changed Start, delete that track and click Guide Track to make it again.
 6. Build the cue list: Import a cue sheet, or play through and Add a cue at each line to replace, typing the character and line.

Record
 7. Pop out the talent display onto the booth monitor and make it full screen.
 8. Click a cue: Audacity jumps to the pre-roll.
 9. Play the guide for the actor if they want to hear the original.
10. Start recording. The actor watches the streamer, hears the beeps, and speaks on the silent fourth beat as the line turns white.
11. Stop, listen back, and repeat. Recording each take on its own track makes them easy to compare.

Finish
12. Line takes up against the guide track, choose the best, and mute or remove the guide before you export.
13. Export... the cue list if you want a record of the session.)~" },

{ L"Troubleshooting", LR"~(TROUBLESHOOTING

"Sync unavailable: ..." on the bottom line
In Audacity 4, ADR Video reads the play position from the playback toolbar's time display. If you removed that display from the toolbar, add it back. Close and reopen the window afterwards. In Audacity 3, make sure a project window is open.

The picture doesn't move
Make sure a project is open, and that Start (s) isn't later than the play position (the bottom line says "Before video start").

No beeps
 • Check Setup > "Three beeps before each cue".
 • Beeps go to Windows' default output device. Check that device and its volume.
 • Beeps only play while Audacity is playing or recording, approaching a cue.

The video won't open
The file may use a codec FFmpeg can't decode, or be damaged. Try re-exporting it as H.264 MP4.

Guide Track fails
The video may have no audio track. If the WAV was made but not imported, use File > Import.

The window covers Audacity when docked
Audacity couldn't be made small enough to fit the video beside it. Make the docked window smaller (drag its outer edge), choose another side, or use Float. Details are logged to %TEMP%\adr-video-dock.log.

After updating Audacity
ADR Video uses parts of Audacity that may change between versions. If something stops working after an update, look for a new version of the plugin.)~" },
};

constexpr wchar_t kClassName[] = L"AudacityADRGuidePanel";
const COLORREF kBackground = RGB(31, 32, 35);
const COLORREF kPanel = RGB(45, 46, 50);
const COLORREF kText = RGB(220, 222, 226);

struct Panel {
   HWND list = nullptr, text = nullptr;
   HFONT font = nullptr;
   UINT fontDpi = 0;
   HBRUSH background = CreateSolidBrush(kBackground);
   HBRUSH panel = CreateSolidBrush(kPanel);
   ~Panel()
   {
      DeleteObject(font);
      DeleteObject(background);
      DeleteObject(panel);
   }
};

std::wstring WithCrLf(const wchar_t *text)
{
   std::wstring out;
   for (const wchar_t *p = text; *p; ++p) {
      if (*p == L'\n')
         out += L'\r';
      out += *p;
   }
   return out;
}

void ShowTopic(Panel &p, int index)
{
   if (index < 0 || index >= int(std::size(kTopics)))
      return;
   SetWindowTextW(p.text, WithCrLf(kTopics[index].text).c_str());
   SendMessageW(p.text, EM_SETSEL, 0, 0);
   SendMessageW(p.text, EM_SCROLLCARET, 0, 0);
}

void Layout(HWND hwnd, Panel &p)
{
   const UINT dpi = GetDpiForWindow(hwnd);
   auto px = [dpi](int dips) { return MulDiv(dips, dpi, 96); };
   if (!p.font || p.fontDpi != dpi) {
      if (p.font)
         DeleteObject(p.font);
      p.font = CreateFontW(-MulDiv(10, dpi, 72), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
         DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
         DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
      p.fontDpi = dpi;
      SendMessageW(p.list, WM_SETFONT, WPARAM(p.font), TRUE);
      SendMessageW(p.text, WM_SETFONT, WPARAM(p.font), TRUE);
      SendMessageW(p.list, LB_SETITEMHEIGHT, 0, px(26));
      SendMessageW(p.text, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN,
                   MAKELPARAM(px(10), px(10)));
   }
   RECT rc{};
   GetClientRect(hwnd, &rc);
   const int margin = px(6), listWidth = px(170);
   MoveWindow(p.list, margin, margin, listWidth, rc.bottom - 2 * margin, TRUE);
   const int x = margin * 2 + listWidth;
   MoveWindow(p.text, x, margin, rc.right - x - margin, rc.bottom - 2 * margin, TRUE);
}

LRESULT CALLBACK Proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
   auto *p = reinterpret_cast<Panel *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
   switch (msg) {
   case WM_NCCREATE:
      SetWindowLongPtrW(hwnd, GWLP_USERDATA, LONG_PTR(new Panel));
      break;
   case WM_CREATE: {
      const HINSTANCE instance = reinterpret_cast<HINSTANCE>(&__ImageBase);
      p->list = CreateWindowExW(0, L"LISTBOX", L"",
         WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT,
         0, 0, 10, 10, hwnd, nullptr, instance, nullptr);
      p->text = CreateWindowExW(0, L"EDIT", L"",
         WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
         0, 0, 10, 10, hwnd, nullptr, instance, nullptr);
      for (const Topic &t : kTopics)
         SendMessageW(p->list, LB_ADDSTRING, 0, LPARAM(t.title));
      SendMessageW(p->list, LB_SETCURSEL, 0, 0);
      ShowTopic(*p, 0);
      return 0;
   }
   case WM_SIZE:
      if (p && p->list)
         Layout(hwnd, *p);
      return 0;
   case WM_COMMAND:
      if (p && HWND(lp) == p->list && HIWORD(wp) == LBN_SELCHANGE)
         ShowTopic(*p, int(SendMessageW(p->list, LB_GETCURSEL, 0, 0)));
      return 0;
   case WM_CTLCOLORSTATIC: // read-only edit
   case WM_CTLCOLOREDIT:
   case WM_CTLCOLORLISTBOX: {
      HDC dc = reinterpret_cast<HDC>(wp);
      SetTextColor(dc, kText);
      SetBkColor(dc, kPanel);
      return LRESULT(p->panel);
   }
   case WM_ERASEBKGND: {
      RECT rc{};
      GetClientRect(hwnd, &rc);
      FillRect(reinterpret_cast<HDC>(wp), &rc, p->background);
      return 1;
   }
   case WM_NCDESTROY:
      delete p;
      SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
      break;
   }
   return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

HWND CreateGuidePanel(HWND parent)
{
   static bool registered = false;
   const HINSTANCE instance = reinterpret_cast<HINSTANCE>(&__ImageBase);
   if (!registered) {
      WNDCLASSEXW wc{ sizeof(wc) };
      wc.lpfnWndProc = &Proc;
      wc.hInstance = instance;
      wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
      wc.lpszClassName = kClassName;
      registered = RegisterClassExW(&wc) != 0;
   }
   return CreateWindowExW(WS_EX_CONTROLPARENT, kClassName, L"", WS_CHILD | WS_CLIPCHILDREN,
                          0, 0, 10, 10, parent, nullptr, instance, nullptr);
}

} // namespace adr
