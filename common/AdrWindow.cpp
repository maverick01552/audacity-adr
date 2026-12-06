// The ADR Video window.
//
// Tabs: Video (engineer's picture and sync controls), Cues (the ADR cue
// list), Talent (a clean picture for the actor that can pop out into its own
// window for a booth monitor) and Setup (timecode, streamers, beeps,
// overlays).
//
// The window is owned by Audacity's main window, so it stays above Audacity
// and minimizes with it. Docked, it sits against one edge of Audacity and
// follows it as Audacity moves or resizes (outside that edge if there is room
// on the monitor, otherwise just inside it). Floating, it is a normal window.

#include "AdrWindow.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cwctype>
#include <iterator>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <dwmapi.h>
#include <uxtheme.h>

#include "Beeper.h"
#include "Cues.h"
#include "FrameWorker.h"
#include "GuidePanel.h"
#include "GuideTrack.h"
#include "Host.h"
#include "Timecode.h"
#include "VideoView.h"

extern "C" IMAGE_DOS_HEADER __ImageBase;

namespace adr {
namespace {

enum class Dock { Right = 0, Left, Top, Bottom, Float };
enum Tab : int { TabVideo = 0, TabCues, TabTalent, TabSetup, TabGuide, TabCount };
const wchar_t *const kTabNames[TabCount] = { L"Video", L"Cues", L"Talent", L"Setup", L"Guide" };
constexpr int kAlwaysVisible = -1;
constexpr int kManualVisibility = -2;

enum : int {
   IdOpen = 101, IdGuide, IdFile, IdDock, IdClose, IdStatus,
   IdPrevFrame, IdNextFrame, IdStartLabel, IdStart, IdAtCursor, IdNudgeBack, IdNudgeFwd,
   IdCueAdd, IdCueDelete, IdCueSetIn, IdCueSetOut, IdCueImport, IdCueExport, IdCueList,
   IdCharLabel, IdCharEdit, IdInLabel, IdInEdit, IdOutLabel, IdOutEdit, IdLineLabel, IdLineEdit,
   IdPopOut, IdTalentNote,
   IdTcLabel, IdTcEdit, IdRateLabel, IdRateCombo, IdStreamerCheck, IdStreamerLabel,
   IdStreamerEdit, IdBeepCheck, IdPrerollLabel, IdPrerollEdit, IdLineCheck, IdBurnInCheck,
   IdTalentTcCheck, IdAutoAudioCheck,
   IdGuideButton, IdGuidePopOut, IdGuideClose, IdGuideDock,
};

constexpr UINT kMsgGuideDone = WM_APP + 3;
constexpr UINT kMsgResortCues = WM_APP + 5;
constexpr UINT_PTR kSyncTimer = 1;
constexpr wchar_t kClassName[] = L"AudacityADRVideoWindow";
constexpr wchar_t kPopupClassName[] = L"AudacityADRTalentWindow";
constexpr wchar_t kGuideClassName[] = L"AudacityADRGuideWindow";
constexpr wchar_t kRegistryKey[] = L"Software\\Audacity ADR";

const COLORREF kBackground = RGB(31, 32, 35);
const COLORREF kText = RGB(220, 222, 226);
const COLORREF kDimText = RGB(150, 152, 158);
const COLORREF kEditBackground = RGB(45, 46, 50);
const COLORREF kAccent = RGB(86, 148, 255);
const COLORREF kLine = RGB(58, 59, 64);

HINSTANCE Instance()
{
   return reinterpret_cast<HINSTANCE>(&__ImageBase);
}

// ---------------------------------------------------------------------------
// Settings (HKCU\Software\Audacity ADR)

DWORD ReadSetting(const wchar_t *name, DWORD fallback)
{
   DWORD value = 0, size = sizeof(value);
   if (RegGetValueW(HKEY_CURRENT_USER, kRegistryKey, name, RRF_RT_REG_DWORD,
                    nullptr, &value, &size) == ERROR_SUCCESS)
      return value;
   return fallback;
}

void WriteSetting(const wchar_t *name, DWORD value)
{
   RegSetKeyValueW(HKEY_CURRENT_USER, kRegistryKey, name, REG_DWORD, &value,
                   sizeof(value));
}

std::wstring ReadString(const wchar_t *name, const wchar_t *fallback)
{
   wchar_t buffer[256];
   DWORD size = sizeof(buffer);
   if (RegGetValueW(HKEY_CURRENT_USER, kRegistryKey, name, RRF_RT_REG_SZ, nullptr,
                    buffer, &size) == ERROR_SUCCESS)
      return buffer;
   return fallback;
}

void WriteString(const wchar_t *name, const std::wstring &value)
{
   RegSetKeyValueW(HKEY_CURRENT_USER, kRegistryKey, name, REG_SZ, value.c_str(),
                   DWORD((value.size() + 1) * sizeof(wchar_t)));
}

// ---------------------------------------------------------------------------

std::wstring Trim(const std::wstring &s)
{
   size_t a = 0, b = s.size();
   while (a < b && iswspace(s[a]))
      ++a;
   while (b > a && iswspace(s[b - 1]))
      --b;
   return s.substr(a, b - a);
}

std::wstring FormatNumber(double value, int decimals)
{
   wchar_t text[64];
   swprintf(text, 64, L"%.*f", decimals, value);
   return text;
}

bool ParseNumber(const std::wstring &text, double &value)
{
   const std::wstring t = Trim(text);
   if (t.empty())
      return false;
   wchar_t *end = nullptr;
   value = wcstod(t.c_str(), &end);
   return end && *end == 0 && std::isfinite(value);
}

std::wstring WindowText(HWND h)
{
   const int n = GetWindowTextLengthW(h);
   std::wstring s(n, L'\0');
   GetWindowTextW(h, s.data(), n + 1);
   return s;
}

std::wstring FileNameOf(const std::wstring &path)
{
   const size_t slash = path.find_last_of(L"\\/");
   return slash == std::wstring::npos ? path : path.substr(slash + 1);
}

bool FileExists(const std::wstring &path)
{
   const DWORD attributes = GetFileAttributesW(path.c_str());
   return attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY);
}

bool IsChecked(HWND h)
{
   return SendMessageW(h, BM_GETCHECK, 0, 0) == BST_CHECKED;
}

struct GuideResult {
   bool ok;
   std::wstring text; // path, or the error
   double at;         // timeline position for the new track
   bool automatic;    // made because a video was opened, not by the button
};

// ---------------------------------------------------------------------------

class VideoWindow
{
public:
   void Toggle();

private:
   static LRESULT CALLBACK Proc(HWND, UINT, WPARAM, LPARAM);
   static LRESULT CALLBACK PopupProc(HWND, UINT, WPARAM, LPARAM);
   static LRESULT CALLBACK GuideProc(HWND, UINT, WPARAM, LPARAM);
   LRESULT HandleGuide(HWND, UINT, WPARAM, LPARAM);
   static void CALLBACK OnWinEvent(HWINEVENTHOOK, DWORD, HWND, LONG, LONG, DWORD, DWORD);
   LRESULT Handle(UINT, WPARAM, LPARAM);
   LRESULT HandlePopup(HWND, UINT, WPARAM, LPARAM);
   void OnCommand(int id, int code);
   void OnSetupCommand(int id, int code);
   void OnNotify(const NMHDR *header);

   // Window
   bool Create();
   HWND Make(const wchar_t *cls, const wchar_t *text, DWORD style, int id, int tab);
   void CreateControls();
   void Show();
   void Hide();
   void Layout();
   void Paint();
   void SelectTab(int tab);
   void Reposition();
   void MakeRoomForDock();
   void RestoreMain();
   void SetDock(Dock dock);
   void ApplyStyle();
   void SaveSize();
   void ReturnFocusToAudacity();
   int Px(int dips) const { return MulDiv(dips, mDpi, 96); }
   int Dips(int px) const { return MulDiv(px, 96, mDpi); }

   // Video
   void OpenVideo();
   void StepFrame(int direction);
   void SetOffset(double offset);
   void MakeGuideTrack(bool automatic = false);
   void OnGuideDone(std::unique_ptr<GuideResult> result);
   void UpdateDisplaySize();
   void InvalidateViews();

   // Timecode
   const TimecodeRate &Rate() const;
   long long StartFrame() const;
   std::wstring Tc(double videoTime) const;
   bool ParseTime(const std::wstring &text, double &videoTime) const;
   void OnTimecodeChanged();

   // Cues
   int CueIndex(int id) const;
   Cue *SelectedCue();
   void RefreshCueList();
   void SetCueRow(int index);
   void SelectCue(int index);
   void LoadEditor();
   void SortCues();
   std::wstring SidecarPath() const;
   void LoadSidecar();
   void SaveSidecar();
   void AddCue();
   void DeleteCue();
   void SetCueTimeFromCursor(bool in);
   void CommitTimeEdit(bool in);
   void JumpToCue(int index);
   void ImportCues();
   void ExportCues();

   // Talent display
   void PopOutTalent();
   void DockTalent();
   void ToggleFullscreen();

   // User guide
   bool TabShown(int tab) const { return tab != TabGuide || mGuideDocked; }
   void OpenGuide();
   void FloatGuide();
   void DockGuide();
   void CloseGuideTab();
   void CloseGuideWindow();

   // Sync
   void OnSyncTimer();
   void CheckBeeps(double from, double to);
   void StopBeeps();
   void UpdateOverlay();
   void UpdateStatus();
   void Note(const std::wstring &text);
   void LoadSetupControls();

   HWND mHwnd = nullptr;
   HWND mMain = nullptr;
   HWND mPopup = nullptr;
   HWINEVENTHOOK mHook = nullptr;
   HFONT mFont = nullptr;
   HBRUSH mBackgroundBrush = CreateSolidBrush(kBackground);
   HBRUSH mEditBrush = CreateSolidBrush(kEditBackground);
   HBRUSH mAccentBrush = CreateSolidBrush(kAccent);
   HBRUSH mLineBrush = CreateSolidBrush(kLine);
   UINT mDpi = 96;
   UINT mFontDpi = 0;

   std::vector<std::pair<HWND, int>> mTabControls;
   std::vector<HWND> mAllControls;
   HWND mOpen = nullptr, mGuide = nullptr, mFile = nullptr, mDock = nullptr, mClose = nullptr,
        mStatus = nullptr;
   HWND mEngView = nullptr, mPrevFrame = nullptr, mNextFrame = nullptr, mStartLabel = nullptr,
        mStart = nullptr, mAtCursor = nullptr, mNudgeBack = nullptr, mNudgeFwd = nullptr;
   HWND mCueAdd = nullptr, mCueDelete = nullptr, mCueSetIn = nullptr, mCueSetOut = nullptr,
        mCueImport = nullptr, mCueExport = nullptr, mCueList = nullptr, mCharLabel = nullptr,
        mCharEdit = nullptr, mInLabel = nullptr, mInEdit = nullptr, mOutLabel = nullptr,
        mOutEdit = nullptr, mLineLabel = nullptr, mLineEdit = nullptr;
   HWND mTalentView = nullptr, mPopOut = nullptr, mTalentNote = nullptr;
   HWND mGuideButton = nullptr, mGuidePanel = nullptr, mGuidePopOut = nullptr,
        mGuideClose = nullptr, mGuideWindow = nullptr, mGuideDock = nullptr;
   bool mGuideDocked = ReadSetting(L"GuideDocked", 0) != 0;
   HWND mTcLabel = nullptr, mTcEdit = nullptr, mRateLabel = nullptr, mRateCombo = nullptr,
        mStreamerCheck = nullptr, mStreamerLabel = nullptr, mStreamerEdit = nullptr,
        mBeepCheck = nullptr, mPrerollLabel = nullptr, mPrerollEdit = nullptr,
        mLineCheck = nullptr, mBurnInCheck = nullptr, mTalentTcCheck = nullptr,
        mAutoAudioCheck = nullptr;
   RECT mTabRects[TabCount]{};
   int mTabBottom = 0;

   // Layout and settings
   Dock mDockSide = Dock(ReadSetting(L"Dock", DWORD(Dock::Right)));
   int mDockedWidth = int(ReadSetting(L"DockedWidth", 520));   // dips
   int mDockedHeight = int(ReadSetting(L"DockedHeight", 360)); // dips
   RECT mFloatRect{};
   bool mInside = false; // docked just inside Audacity's edge (no room outside)
   // Audacity's window as it was before we shrank it to make room.
   bool mShrunkMain = false;
   bool mMainWasMaximized = false;
   RECT mMainBefore{};
   RECT mMainShrunk{};
   int mTab = std::min(int(ReadSetting(L"Tab", TabVideo)), TabCount - 1);
   std::wstring mStartTc = ReadString(L"StartTC", L"00:00:00:00");
   int mRateIndex = int(ReadSetting(L"Rate", 0)); // 0 = from the video
   bool mStreamers = ReadSetting(L"Streamers", 1) != 0;
   double mStreamerLength = ReadSetting(L"StreamerMs", 3000) / 1000.0;
   bool mBeeps = ReadSetting(L"Beeps", 1) != 0;
   double mPreroll = ReadSetting(L"PrerollMs", 4000) / 1000.0;
   bool mLineText = ReadSetting(L"LineText", 1) != 0;
   bool mBurnIn = ReadSetting(L"BurnIn", 1) != 0;
   bool mTalentTc = ReadSetting(L"TalentTc", 0) != 0;
   // Put the video's audio on the timeline when a video is opened.
   bool mAutoAudio = ReadSetting(L"AutoAudio", 1) != 0;
   bool mAutoAudioPending = false;
   bool mTalentPopped = ReadSetting(L"TalentPopped", 0) != 0;
   RECT mTalentRect = { LONG(int(ReadSetting(L"TalentX", 0))), LONG(int(ReadSetting(L"TalentY", 0))),
                        LONG(int(ReadSetting(L"TalentX", 0)) + int(ReadSetting(L"TalentW", 0))),
                        LONG(int(ReadSetting(L"TalentY", 0)) + int(ReadSetting(L"TalentH", 0))) };
   bool mFullscreen = false;
   RECT mRestoreRect{};

   // Video and sync
   std::unique_ptr<FrameWorker> mWorker = std::make_unique<FrameWorker>();
   VideoInfo mInfo;
   std::wstring mVideoPath;
   bool mPlayheadOk = false;
   std::wstring mPlayheadError;
   double mOffset = 0; // timeline time of the video's first frame
   double mLastProjectTime = 0;
   double mLastSent = NAN;
   ULONGLONG mLastMove = 0;
   bool mSettingOffset = false;
   bool mGuideBusy = false;
   Overlay mOverlay;
   int mActiveCue = -1;
   std::wstring mNote;
   ULONGLONG mNoteUntil = 0;
   std::wstring mStatusText;

   // Beeps
   Beeper mBeeper;
   bool mBeepArmed = false;
   double mBeepArmedUntil = 0;

   // Cues
   std::vector<Cue> mCues;
   int mNextCueId = 1;
   int mSelectedId = -1;
   bool mRefreshing = false;
   bool mLoadingEditor = false;
   bool mLoadingSetup = false;
};

VideoWindow *gWindow = nullptr;

// ---------------------------------------------------------------------------
// Window

void VideoWindow::Toggle()
{
   if (mHwnd && IsWindow(mHwnd)) {
      IsWindowVisible(mHwnd) ? Hide() : Show();
      return;
   }
   if (Create())
      Show();
}

bool VideoWindow::Create()
{
   mMain = static_cast<HWND>(host::FindMainWindowHandle());
   if (!mMain) {
      MessageBoxW(nullptr, L"Could not find Audacity's main window.", L"ADR Video",
                  MB_OK | MB_ICONERROR);
      return false;
   }

   static bool registered = false;
   if (!registered) {
      INITCOMMONCONTROLSEX icc{ sizeof(icc), ICC_LISTVIEW_CLASSES };
      InitCommonControlsEx(&icc);
      WNDCLASSEXW wc{ sizeof(wc) };
      wc.lpfnWndProc = &VideoWindow::Proc;
      wc.hInstance = Instance();
      wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
      wc.lpszClassName = kClassName;
      RegisterClassExW(&wc);
      wc.lpfnWndProc = &VideoWindow::PopupProc;
      wc.lpszClassName = kPopupClassName;
      wc.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
      RegisterClassExW(&wc);
      wc.lpfnWndProc = &VideoWindow::GuideProc;
      wc.lpszClassName = kGuideClassName;
      wc.hbrBackground = mBackgroundBrush;
      RegisterClassExW(&wc);
      registered = true;
   }

   mDpi = GetDpiForWindow(mMain);
   mHwnd = CreateWindowExW(0, kClassName, L"ADR Video", WS_POPUP | WS_THICKFRAME | WS_CLIPCHILDREN,
      CW_USEDEFAULT, CW_USEDEFAULT, Px(mDockedWidth), Px(mDockedHeight), mMain, nullptr,
      Instance(), this);
   if (!mHwnd)
      return false;
   mDpi = GetDpiForWindow(mHwnd);

   const BOOL dark = TRUE;
   DwmSetWindowAttribute(mHwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof(dark));

   CreateControls();
   mWorker->SetNotifyWindow(mHwnd);

   // Follow Audacity's window as it moves, resizes, minimizes and restores.
   mHook = SetWinEventHook(EVENT_OBJECT_LOCATIONCHANGE, EVENT_OBJECT_LOCATIONCHANGE, nullptr,
      &VideoWindow::OnWinEvent, GetCurrentProcessId(),
      GetWindowThreadProcessId(mMain, nullptr), WINEVENT_OUTOFCONTEXT);

   // Default floating position: centred over Audacity.
   RECT main{};
   GetWindowRect(mMain, &main);
   const int fw = Px(int(ReadSetting(L"FloatW", 640)));
   const int fh = Px(int(ReadSetting(L"FloatH", 480)));
   const int fx = int(ReadSetting(L"FloatX", DWORD((main.left + main.right - fw) / 2)));
   const int fy = int(ReadSetting(L"FloatY", DWORD((main.top + main.bottom - fh) / 2)));
   mFloatRect = { fx, fy, fx + fw, fy + fh };

   ApplyStyle();
   return true;
}

HWND VideoWindow::Make(const wchar_t *cls, const wchar_t *text, DWORD style, int id, int tab)
{
   if (tab == kAlwaysVisible)
      style |= WS_VISIBLE;
   HWND h = CreateWindowExW(0, cls, text, WS_CHILD | style, 0, 0, 10, 10, mHwnd,
      reinterpret_cast<HMENU>(INT_PTR(id)), Instance(), nullptr);
   if (tab >= 0)
      mTabControls.push_back({ h, tab });
   mAllControls.push_back(h);
   return h;
}

void VideoWindow::CreateControls()
{
   mTabControls.clear();
   mAllControls.clear();
   mFontDpi = 0;
   const DWORD button = BS_PUSHBUTTON, check = BS_AUTOCHECKBOX | WS_TABSTOP;
   const DWORD label = SS_LEFT | SS_CENTERIMAGE | SS_NOPREFIX;
   const DWORD rightLabel = SS_RIGHT | SS_CENTERIMAGE | SS_NOPREFIX;
   const DWORD edit = ES_AUTOHSCROLL | WS_TABSTOP;

   // Toolbar (all tabs)
   mOpen = Make(L"BUTTON", L"Open Video...", button, IdOpen, kAlwaysVisible);
   mGuide = Make(L"BUTTON", L"Guide Track", button, IdGuide, kAlwaysVisible);
   mFile = Make(L"STATIC", mVideoPath.empty() ? L"No video loaded" : FileNameOf(mVideoPath).c_str(),
                label | SS_ENDELLIPSIS, IdFile, kAlwaysVisible);
   mGuideButton = Make(L"BUTTON", L"Guide", button, IdGuideButton, kAlwaysVisible);
   mDock = Make(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL, IdDock, kAlwaysVisible);
   mClose = Make(L"BUTTON", L"\x2715", button, IdClose, kAlwaysVisible);
   mStatus = Make(L"STATIC", L"", label | SS_ENDELLIPSIS, IdStatus, kAlwaysVisible);
   EnableWindow(mGuide, mInfo.open);

   // Video tab
   mEngView = CreateVideoView(mHwnd, mWorker.get(), &mOverlay, false);
   mTabControls.push_back({ mEngView, TabVideo });
   mPrevFrame = Make(L"BUTTON", L"\x25C0", button, IdPrevFrame, TabVideo);
   mNextFrame = Make(L"BUTTON", L"\x25B6", button, IdNextFrame, TabVideo);
   mStartLabel = Make(L"STATIC", L"Start (s)", rightLabel, IdStartLabel, TabVideo);
   mStart = Make(L"EDIT", L"0.000", edit | ES_RIGHT, IdStart, TabVideo);
   mAtCursor = Make(L"BUTTON", L"At Cursor", button, IdAtCursor, TabVideo);
   mNudgeBack = Make(L"BUTTON", L"\x2212" L"1f", button, IdNudgeBack, TabVideo);
   mNudgeFwd = Make(L"BUTTON", L"+1f", button, IdNudgeFwd, TabVideo);

   // Cues tab
   mCueAdd = Make(L"BUTTON", L"Add", button, IdCueAdd, TabCues);
   mCueDelete = Make(L"BUTTON", L"Delete", button, IdCueDelete, TabCues);
   mCueSetIn = Make(L"BUTTON", L"Set In", button, IdCueSetIn, TabCues);
   mCueSetOut = Make(L"BUTTON", L"Set Out", button, IdCueSetOut, TabCues);
   mCueImport = Make(L"BUTTON", L"Import...", button, IdCueImport, TabCues);
   mCueExport = Make(L"BUTTON", L"Export...", button, IdCueExport, TabCues);
   mCueList = Make(WC_LISTVIEWW, L"",
      LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | LVS_NOSORTHEADER | WS_TABSTOP,
      IdCueList, TabCues);
   mCharLabel = Make(L"STATIC", L"Character", rightLabel, IdCharLabel, TabCues);
   mCharEdit = Make(L"EDIT", L"", edit, IdCharEdit, TabCues);
   mInLabel = Make(L"STATIC", L"In", rightLabel, IdInLabel, TabCues);
   mInEdit = Make(L"EDIT", L"", edit, IdInEdit, TabCues);
   mOutLabel = Make(L"STATIC", L"Out", rightLabel, IdOutLabel, TabCues);
   mOutEdit = Make(L"EDIT", L"", edit, IdOutEdit, TabCues);
   mLineLabel = Make(L"STATIC", L"Line", rightLabel, IdLineLabel, TabCues);
   mLineEdit = Make(L"EDIT", L"", edit, IdLineEdit, TabCues);

   // Talent tab
   mTalentView = CreateVideoView(mHwnd, mWorker.get(), &mOverlay, true);
   mPopOut = Make(L"BUTTON", L"Pop Out", button, IdPopOut, TabTalent);
   mTalentNote = Make(L"STATIC",
      L"The talent display is in its own window. Drag it to the booth monitor and "
      L"double-click it for full screen (Esc leaves full screen). Close it to bring it "
      L"back here as a tab.",
      SS_LEFT | SS_NOPREFIX, IdTalentNote, kManualVisibility);

   // Guide tab (only when the guide is docked)
   mGuidePanel = CreateGuidePanel(mHwnd);
   mGuidePopOut = Make(L"BUTTON", L"Pop Out to Window", button, IdGuidePopOut, TabGuide);
   mGuideClose = Make(L"BUTTON", L"Close Guide", button, IdGuideClose, TabGuide);
   if (mTab == TabGuide && !mGuideDocked)
      mTab = TabVideo;

   // Setup tab
   mTcLabel = Make(L"STATIC", L"Video starts at", label, IdTcLabel, TabSetup);
   mTcEdit = Make(L"EDIT", L"", edit, IdTcEdit, TabSetup);
   mRateLabel = Make(L"STATIC", L"Rate", rightLabel, IdRateLabel, TabSetup);
   mRateCombo = Make(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL, IdRateCombo, TabSetup);
   mStreamerCheck = Make(L"BUTTON", L"Streamers", check, IdStreamerCheck, TabSetup);
   mStreamerLabel = Make(L"STATIC", L"Length (s)", rightLabel, IdStreamerLabel, TabSetup);
   mStreamerEdit = Make(L"EDIT", L"", edit | ES_RIGHT, IdStreamerEdit, TabSetup);
   mBeepCheck = Make(L"BUTTON", L"Three beeps before each cue", check, IdBeepCheck, TabSetup);
   mPrerollLabel = Make(L"STATIC", L"Pre-roll when jumping to a cue (s)", label,
                        IdPrerollLabel, TabSetup);
   mPrerollEdit = Make(L"EDIT", L"", edit | ES_RIGHT, IdPrerollEdit, TabSetup);
   mLineCheck = Make(L"BUTTON", L"Show line text", check, IdLineCheck, TabSetup);
   mBurnInCheck = Make(L"BUTTON", L"Timecode burn-in", check, IdBurnInCheck, TabSetup);
   mTalentTcCheck = Make(L"BUTTON", L"Timecode on talent display", check, IdTalentTcCheck,
                         TabSetup);
   mAutoAudioCheck = Make(L"BUTTON", L"Put the video's audio on the timeline when opening a video",
                          check, IdAutoAudioCheck, TabSetup);

   for (const wchar_t *side : { L"Right", L"Left", L"Top", L"Bottom", L"Float" })
      SendMessageW(mDock, CB_ADDSTRING, 0, LPARAM(side));
   SendMessageW(mDock, CB_SETCURSEL, WPARAM(mDockSide), 0);
   SendMessageW(mRateCombo, CB_ADDSTRING, 0, LPARAM(L"From video"));
   for (int i = 0; i < TimecodeRateCount(); ++i)
      SendMessageW(mRateCombo, CB_ADDSTRING, 0, LPARAM(TimecodeRateAt(i).name));

   ListView_SetExtendedListViewStyle(mCueList, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
   ListView_SetBkColor(mCueList, kEditBackground);
   ListView_SetTextBkColor(mCueList, kEditBackground);
   ListView_SetTextColor(mCueList, kText);
   const wchar_t *columns[] = { L"#", L"Character", L"In", L"Out", L"Line" };
   for (int i = 0; i < int(std::size(columns)); ++i) {
      LVCOLUMNW column{};
      column.mask = LVCF_TEXT | LVCF_WIDTH;
      column.pszText = const_cast<wchar_t *>(columns[i]);
      column.cx = 60;
      ListView_InsertColumn(mCueList, i, &column);
   }

   // Dark control styles (Windows 10 1809+; older versions keep light ones).
   for (HWND h : mAllControls) {
      wchar_t cls[32];
      GetClassNameW(h, cls, 32);
      if (!_wcsicmp(cls, L"Button"))
         SetWindowTheme(h, L"DarkMode_Explorer", nullptr);
      else if (!_wcsicmp(cls, L"Edit") || !_wcsicmp(cls, L"ComboBox"))
         SetWindowTheme(h, L"DarkMode_CFD", nullptr);
      else if (!_wcsicmp(cls, WC_LISTVIEWW))
         SetWindowTheme(h, L"DarkMode_Explorer", nullptr);
   }

   LoadSetupControls();
   SetOffset(mOffset);
   RefreshCueList();
   Layout();
}

void VideoWindow::LoadSetupControls()
{
   mLoadingSetup = true;
   SetWindowTextW(mTcEdit, mStartTc.c_str());
   SendMessageW(mRateCombo, CB_SETCURSEL, WPARAM(mRateIndex), 0);
   SendMessageW(mStreamerCheck, BM_SETCHECK, mStreamers ? BST_CHECKED : BST_UNCHECKED, 0);
   SetWindowTextW(mStreamerEdit, FormatNumber(mStreamerLength, 1).c_str());
   SendMessageW(mBeepCheck, BM_SETCHECK, mBeeps ? BST_CHECKED : BST_UNCHECKED, 0);
   SetWindowTextW(mPrerollEdit, FormatNumber(mPreroll, 1).c_str());
   SendMessageW(mLineCheck, BM_SETCHECK, mLineText ? BST_CHECKED : BST_UNCHECKED, 0);
   SendMessageW(mBurnInCheck, BM_SETCHECK, mBurnIn ? BST_CHECKED : BST_UNCHECKED, 0);
   SendMessageW(mTalentTcCheck, BM_SETCHECK, mTalentTc ? BST_CHECKED : BST_UNCHECKED, 0);
   SendMessageW(mAutoAudioCheck, BM_SETCHECK, mAutoAudio ? BST_CHECKED : BST_UNCHECKED, 0);
   mLoadingSetup = false;
}

void VideoWindow::Layout()
{
   if (!mOpen)
      return; // still being created
   if (!mFont || mFontDpi != mDpi) {
      if (mFont)
         DeleteObject(mFont);
      mFont = CreateFontW(-MulDiv(9, mDpi, 72), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
         DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
         DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
      mFontDpi = mDpi;
      for (HWND h : mAllControls)
         SendMessageW(h, WM_SETFONT, WPARAM(mFont), TRUE);
   }

   RECT client{};
   GetClientRect(mHwnd, &client);
   const int width = client.right;
   const int margin = Px(6), gap = Px(6), ch = Px(24);
   const int bar = Px(36), tabH = Px(28), statusH = Px(24), strip = Px(36);
   int left = 0, right = 0;
   auto fromLeft = [&](HWND h, int w, int top, int height = 0) {
      MoveWindow(h, left, top, w, height ? height : ch, TRUE);
      left += w + gap;
   };
   auto fromRight = [&](HWND h, int w, int top, int height = 0) {
      right -= w;
      MoveWindow(h, right, top, w, height ? height : ch, TRUE);
      right -= gap;
   };

   // Toolbar
   const int y = (bar - ch) / 2;
   right = width - margin;
   fromRight(mClose, Px(26), y);
   fromRight(mDock, Px(84), y, Px(200)); // combobox height includes its list
   fromRight(mGuideButton, Px(54), y);
   left = margin;
   fromLeft(mOpen, Px(92), y);
   fromLeft(mGuide, Px(84), y);
   MoveWindow(mFile, left, y, std::max(0, right - left), ch, TRUE);

   // Tabs
   HDC dc = GetDC(mHwnd);
   HGDIOBJ oldFont = SelectObject(dc, mFont);
   int x = margin;
   for (int i = 0; i < TabCount; ++i) {
      if (!TabShown(i)) {
         mTabRects[i] = {};
         continue;
      }
      SIZE size{};
      GetTextExtentPoint32W(dc, kTabNames[i], int(wcslen(kTabNames[i])), &size);
      const int w = size.cx + Px(28);
      mTabRects[i] = { x, bar, x + w, bar + tabH };
      x += w + Px(2);
   }
   SelectObject(dc, oldFont);
   ReleaseDC(mHwnd, dc);
   mTabBottom = bar + tabH;

   // Status line
   MoveWindow(mStatus, margin, client.bottom - statusH, width - 2 * margin, statusH, TRUE);
   const RECT c = { 0, mTabBottom, width, std::max(LONG(mTabBottom), client.bottom - statusH) };

   for (auto &[h, tab] : mTabControls)
      ShowWindow(h, tab == mTab ? SW_SHOWNA : SW_HIDE);
   const bool talentHere = mTalentView && GetParent(mTalentView) == mHwnd;
   if (talentHere)
      ShowWindow(mTalentView, mTab == TabTalent ? SW_SHOWNA : SW_HIDE);
   ShowWindow(mTalentNote, mTab == TabTalent && mPopup ? SW_SHOWNA : SW_HIDE);
   if (mGuidePanel && GetParent(mGuidePanel) == mHwnd)
      ShowWindow(mGuidePanel, mTab == TabGuide && mGuideDocked ? SW_SHOWNA : SW_HIDE);

   switch (mTab) {
   case TabVideo: {
      const int stripTop = c.bottom - strip;
      MoveWindow(mEngView, 0, c.top, width, std::max(0, int(stripTop - c.top)), TRUE);
      const int cy = stripTop + (strip - ch) / 2;
      left = margin;
      fromLeft(mPrevFrame, Px(30), cy);
      fromLeft(mNextFrame, Px(30), cy);
      left += gap;
      fromLeft(mStartLabel, Px(52), cy);
      fromLeft(mStart, Px(64), cy);
      fromLeft(mAtCursor, Px(70), cy);
      fromLeft(mNudgeBack, Px(36), cy);
      fromLeft(mNudgeFwd, Px(36), cy);
      break;
   }
   case TabCues: {
      int top = c.top + Px(6);
      left = margin;
      fromLeft(mCueAdd, Px(48), top);
      fromLeft(mCueDelete, Px(56), top);
      fromLeft(mCueSetIn, Px(54), top);
      fromLeft(mCueSetOut, Px(60), top);
      fromLeft(mCueImport, Px(66), top);
      fromLeft(mCueExport, Px(66), top);
      const int listTop = top + ch + gap;
      const int row2 = c.bottom - margin - ch;
      const int row1 = row2 - gap - ch;
      const int listWidth = width - 2 * margin;
      MoveWindow(mCueList, margin, listTop, listWidth, std::max(Px(40), row1 - gap - listTop), TRUE);
      const int fixed[] = { Px(32), Px(90), Px(92), Px(92) };
      int used = 0;
      for (int i = 0; i < 4; ++i) {
         ListView_SetColumnWidth(mCueList, i, fixed[i]);
         used += fixed[i];
      }
      ListView_SetColumnWidth(mCueList, 4, std::max(Px(80), listWidth - used - Px(24)));

      left = margin;
      fromLeft(mCharLabel, Px(58), row1);
      fromLeft(mCharEdit, Px(110), row1);
      fromLeft(mInLabel, Px(18), row1);
      fromLeft(mInEdit, Px(92), row1);
      fromLeft(mOutLabel, Px(26), row1);
      fromLeft(mOutEdit, Px(92), row1);
      left = margin;
      fromLeft(mLineLabel, Px(58), row2);
      MoveWindow(mLineEdit, left, row2, std::max(Px(60), width - margin - left), ch, TRUE);
      break;
   }
   case TabTalent: {
      const int stripTop = c.bottom - strip;
      if (talentHere)
         MoveWindow(mTalentView, 0, c.top, width, std::max(0, int(stripTop - c.top)), TRUE);
      MoveWindow(mTalentNote, margin * 2, c.top + Px(12), width - margin * 4,
                 std::max(0, int(stripTop - c.top - Px(24))), TRUE);
      left = margin;
      fromLeft(mPopOut, Px(150), stripTop + (strip - ch) / 2);
      SetWindowTextW(mPopOut, mPopup ? L"Dock Back as Tab" : L"Pop Out to Window");
      break;
   }
   case TabGuide: {
      const int stripTop = c.bottom - strip;
      if (mGuidePanel && GetParent(mGuidePanel) == mHwnd)
         MoveWindow(mGuidePanel, 0, c.top, width, std::max(0, int(stripTop - c.top)), TRUE);
      left = margin;
      const int cy = stripTop + (strip - ch) / 2;
      fromLeft(mGuidePopOut, Px(130), cy);
      fromLeft(mGuideClose, Px(96), cy);
      break;
   }
   case TabSetup: {
      const int row = Px(34);
      int top = c.top + Px(10);
      left = margin;
      fromLeft(mTcLabel, Px(96), top);
      fromLeft(mTcEdit, Px(96), top);
      fromLeft(mRateLabel, Px(32), top);
      fromLeft(mRateCombo, Px(120), top, Px(320));
      top += row;
      left = margin;
      fromLeft(mStreamerCheck, Px(96), top);
      fromLeft(mStreamerLabel, Px(64), top);
      fromLeft(mStreamerEdit, Px(48), top);
      top += row;
      left = margin;
      fromLeft(mBeepCheck, Px(240), top);
      top += row;
      left = margin;
      fromLeft(mPrerollLabel, Px(210), top);
      fromLeft(mPrerollEdit, Px(48), top);
      top += row;
      left = margin;
      fromLeft(mLineCheck, Px(130), top);
      fromLeft(mBurnInCheck, Px(140), top);
      top += row;
      left = margin;
      fromLeft(mTalentTcCheck, Px(240), top);
      top += row;
      left = margin;
      fromLeft(mAutoAudioCheck, Px(400), top);
      break;
   }
   }

   UpdateDisplaySize();
   InvalidateRect(mHwnd, nullptr, FALSE);
}

void VideoWindow::Paint()
{
   PAINTSTRUCT ps;
   HDC dc = BeginPaint(mHwnd, &ps);
   RECT client{};
   GetClientRect(mHwnd, &client);
   FillRect(dc, &client, mBackgroundBrush); // children are clipped out

   RECT line = { 0, mTabBottom - Px(1), client.right, mTabBottom };
   FillRect(dc, &line, mLineBrush);
   HGDIOBJ oldFont = SelectObject(dc, mFont);
   SetBkMode(dc, TRANSPARENT);
   for (int i = 0; i < TabCount; ++i) {
      RECT r = mTabRects[i];
      if (IsRectEmpty(&r))
         continue;
      if (i == mTab) {
         FillRect(dc, &r, mEditBrush);
         RECT accent = { r.left, r.bottom - Px(2), r.right, r.bottom };
         FillRect(dc, &accent, mAccentBrush);
      }
      SetTextColor(dc, i == mTab ? kText : kDimText);
      DrawTextW(dc, kTabNames[i], -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
   }
   SelectObject(dc, oldFont);
   EndPaint(mHwnd, &ps);
}

void VideoWindow::SelectTab(int tab)
{
   if (tab == mTab)
      return;
   mTab = tab;
   WriteSetting(L"Tab", DWORD(tab));
   Layout();
}

void VideoWindow::Show()
{
   if (!mPlayheadOk)
      mPlayheadOk = host::AttachPlayhead(mPlayheadError);
   if (mDockSide != Dock::Float) {
      MakeRoomForDock();
      Reposition();
   }
   ShowWindow(mHwnd, SW_SHOWNOACTIVATE);
   if (mTalentPopped) {
      if (!mPopup)
         PopOutTalent();
      else
         ShowWindow(mPopup, SW_SHOWNOACTIVATE);
   }
   mLastSent = NAN;
   SetTimer(mHwnd, kSyncTimer, 15, nullptr);
   UpdateDisplaySize();
   UpdateStatus();
}

void VideoWindow::Hide()
{
   KillTimer(mHwnd, kSyncTimer);
   StopBeeps();
   if (mPopup)
      ShowWindow(mPopup, SW_HIDE);
   ShowWindow(mHwnd, SW_HIDE);
   RestoreMain();
}

void VideoWindow::MakeRoomForDock()
{
   // A docked window goes beside Audacity. If Audacity is maximized or
   // there's no room on that side of the monitor, shrink Audacity (like
   // Windows snap) so the video fits next to it.
   if (mDockSide == Dock::Float || !IsWindow(mMain) || IsIconic(mMain))
      return;
   MONITORINFO mi{ sizeof(mi) };
   GetMonitorInfoW(MonitorFromWindow(mMain, MONITOR_DEFAULTTONEAREST), &mi);
   const RECT work = mi.rcWork;
   const int w = Px(mDockedWidth), h = Px(mDockedHeight);

   auto visible = [this] {
      RECT r{};
      if (FAILED(DwmGetWindowAttribute(mMain, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof(r))))
         GetWindowRect(mMain, &r);
      return r;
   };
   const bool zoomed = IsZoomed(mMain) != FALSE;
   RECT m = visible();
   bool room = false;
   switch (mDockSide) {
   case Dock::Right: room = work.right - m.right >= w; break;
   case Dock::Left: room = m.left - work.left >= w; break;
   case Dock::Top: room = m.top - work.top >= h; break;
   case Dock::Bottom: room = work.bottom - m.bottom >= h; break;
   default: return;
   }
   if (room && !zoomed)
      return;

   if (!mShrunkMain) {
      mShrunkMain = true;
      mMainWasMaximized = zoomed;
      GetWindowRect(mMain, &mMainBefore);
   }
   if (zoomed) {
      ShowWindow(mMain, SW_RESTORE);
      m = work; // fill the monitor, less the video
   }

   // Target visible bounds for Audacity.
   RECT t = m;
   const int minW = Px(500), minH = Px(300);
   switch (mDockSide) {
   case Dock::Right:
      t.right = work.right - w;
      t.left = std::max(work.left, std::min(t.left, t.right - minW));
      break;
   case Dock::Left:
      t.left = work.left + w;
      t.right = std::min(work.right, std::max(t.right, t.left + minW));
      break;
   case Dock::Top:
      t.top = work.top + h;
      t.bottom = std::min(work.bottom, std::max(t.bottom, t.top + minH));
      break;
   case Dock::Bottom:
      t.bottom = work.bottom - h;
      t.top = std::max(work.top, std::min(t.top, t.bottom - minH));
      break;
   default:
      break;
   }

   // Visible bounds -> window rect (add the invisible resize borders back).
   RECT wr{};
   GetWindowRect(mMain, &wr);
   const RECT v = visible();
   RECT target = { t.left - (v.left - wr.left), t.top - (v.top - wr.top),
                   t.right + (wr.right - v.right), t.bottom + (wr.bottom - v.bottom) };
   SetWindowPos(mMain, nullptr, target.left, target.top, target.right - target.left,
                target.bottom - target.top, SWP_NOZORDER | SWP_NOACTIVATE);

   // Audacity has a minimum size. If it stayed bigger than asked, slide it
   // away from the docking side instead (within the monitor).
   const RECT got = visible();
   int dx = 0, dy = 0;
   switch (mDockSide) {
   case Dock::Right:
      if (got.right > t.right)
         dx = std::max(t.right - got.right, work.left - got.left);
      break;
   case Dock::Left:
      if (got.left < t.left)
         dx = std::min(t.left - got.left, work.right - got.right);
      break;
   case Dock::Top:
      if (got.top < t.top)
         dy = std::min(t.top - got.top, work.bottom - got.bottom);
      break;
   case Dock::Bottom:
      if (got.bottom > t.bottom)
         dy = std::max(t.bottom - got.bottom, work.top - got.top);
      break;
   default:
      break;
   }
   if (dx || dy) {
      RECT now{};
      GetWindowRect(mMain, &now);
      SetWindowPos(mMain, nullptr, now.left + dx, now.top + dy, 0, 0,
                   SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
   }
   GetWindowRect(mMain, &mMainShrunk);
}

void VideoWindow::RestoreMain()
{
   // Give Audacity its space back, unless it has been moved or resized since.
   if (!mShrunkMain)
      return;
   mShrunkMain = false;
   if (!IsWindow(mMain) || IsIconic(mMain))
      return;
   RECT now{};
   GetWindowRect(mMain, &now);
   if (!EqualRect(&now, &mMainShrunk))
      return;
   if (mMainWasMaximized)
      ShowWindow(mMain, SW_MAXIMIZE);
   else
      SetWindowPos(mMain, nullptr, mMainBefore.left, mMainBefore.top,
                   mMainBefore.right - mMainBefore.left, mMainBefore.bottom - mMainBefore.top,
                   SWP_NOZORDER | SWP_NOACTIVATE);
}

void VideoWindow::ApplyStyle()
{
   const bool visible = IsWindowVisible(mHwnd);
   LONG_PTR style = WS_CLIPCHILDREN | (visible ? WS_VISIBLE : 0);
   style |= mDockSide == Dock::Float ? WS_OVERLAPPEDWINDOW : (WS_POPUP | WS_THICKFRAME);
   SetWindowLongPtrW(mHwnd, GWL_STYLE, style);
   SetWindowPos(mHwnd, nullptr, 0, 0, 0, 0,
      SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);

   if (mDockSide == Dock::Float)
      SetWindowPos(mHwnd, nullptr, mFloatRect.left, mFloatRect.top,
         mFloatRect.right - mFloatRect.left, mFloatRect.bottom - mFloatRect.top,
         SWP_NOZORDER | SWP_NOACTIVATE);
   else
      Reposition();
   Layout();
}

void VideoWindow::Reposition()
{
   if (!mHwnd || mDockSide == Dock::Float || !IsWindow(mMain) || IsIconic(mMain))
      return;

   // Visible bounds of Audacity's window (without the invisible resize border).
   RECT m{};
   if (FAILED(DwmGetWindowAttribute(mMain, DWMWA_EXTENDED_FRAME_BOUNDS, &m, sizeof(m))))
      GetWindowRect(mMain, &m);
   MONITORINFO mi{ sizeof(mi) };
   GetMonitorInfoW(MonitorFromWindow(mMain, MONITOR_DEFAULTTONEAREST), &mi);
   const RECT work = mi.rcWork;
   const int w = Px(mDockedWidth), h = Px(mDockedHeight);
   // Outside Audacity if there's room for at least this much of the video
   // (it gets a little smaller when Audacity couldn't shrink all the way).
   const int minSize = Px(160);

   RECT r{};
   switch (mDockSide) {
   case Dock::Right: {
      const int room = std::min(w, int(work.right - m.right));
      mInside = room < minSize;
      r = mInside ? RECT{ m.right - w, m.top, m.right, m.bottom }
                  : RECT{ m.right, m.top, m.right + room, m.bottom };
      break;
   }
   case Dock::Left: {
      const int room = std::min(w, int(m.left - work.left));
      mInside = room < minSize;
      r = mInside ? RECT{ m.left, m.top, m.left + w, m.bottom }
                  : RECT{ m.left - room, m.top, m.left, m.bottom };
      break;
   }
   case Dock::Top: {
      const int room = std::min(h, int(m.top - work.top));
      mInside = room < minSize;
      r = mInside ? RECT{ m.left, m.top, m.right, m.top + h }
                  : RECT{ m.left, m.top - room, m.right, m.top };
      break;
   }
   case Dock::Bottom: {
      const int room = std::min(h, int(work.bottom - m.bottom));
      mInside = room < minSize;
      r = mInside ? RECT{ m.left, m.bottom - h, m.right, m.bottom }
                  : RECT{ m.left, m.bottom, m.right, m.bottom + room };
      break;
   }
   default:
      return;
   }
   if (mInside) {
      // Diagnostics for docking trouble: %TEMP%\adr-video-dock.log
      wchar_t path[MAX_PATH];
      GetTempPathW(MAX_PATH, path);
      wcscat_s(path, L"adr-video-dock.log");
      if (FILE *log = _wfopen(path, L"a")) {
         RECT wr{};
         GetWindowRect(mMain, &wr);
         fwprintf(log, L"dock=%d inside: audacity visible %ld,%ld-%ld,%ld window %ld,%ld-%ld,%ld "
                       L"zoomed=%d work %ld,%ld-%ld,%ld panel %dx%d dpi=%u\n",
                  int(mDockSide), m.left, m.top, m.right, m.bottom, wr.left, wr.top, wr.right,
                  wr.bottom, IsZoomed(mMain) ? 1 : 0, work.left, work.top, work.right,
                  work.bottom, w, h, mDpi);
         fclose(log);
      }
   }
   SetWindowPos(mHwnd, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top,
                SWP_NOZORDER | SWP_NOACTIVATE);
}

void VideoWindow::SetDock(Dock dock)
{
   if (mDockSide == Dock::Float) {
      GetWindowRect(mHwnd, &mFloatRect);
      SaveSize();
   }
   RestoreMain(); // the new side may need room elsewhere, or none
   mDockSide = dock;
   WriteSetting(L"Dock", DWORD(dock));
   MakeRoomForDock();
   ApplyStyle();
}

void VideoWindow::SaveSize()
{
   RECT r{};
   GetWindowRect(mHwnd, &r);
   if (mDockSide == Dock::Float) {
      mFloatRect = r;
      WriteSetting(L"FloatX", DWORD(r.left));
      WriteSetting(L"FloatY", DWORD(r.top));
      WriteSetting(L"FloatW", DWORD(Dips(r.right - r.left)));
      WriteSetting(L"FloatH", DWORD(Dips(r.bottom - r.top)));
   }
   else if (mDockSide == Dock::Left || mDockSide == Dock::Right) {
      mDockedWidth = Dips(r.right - r.left);
      WriteSetting(L"DockedWidth", DWORD(mDockedWidth));
   }
   else {
      mDockedHeight = Dips(r.bottom - r.top);
      WriteSetting(L"DockedHeight", DWORD(mDockedHeight));
   }
}

void VideoWindow::ReturnFocusToAudacity()
{
   // Keep Audacity's keyboard shortcuts (Space to play) working.
   if (IsWindow(mMain))
      SetActiveWindow(mMain);
}

// ---------------------------------------------------------------------------
// Video

void VideoWindow::OpenVideo()
{
   wchar_t path[MAX_PATH * 4] = L"";
   OPENFILENAMEW ofn{ sizeof(ofn) };
   ofn.hwndOwner = mHwnd;
   ofn.lpstrFilter =
      L"Video files\0*.mp4;*.mov;*.mkv;*.avi;*.m4v;*.webm;*.mxf;*.mpg;*.mpeg;*.wmv\0"
      L"All files\0*.*\0";
   ofn.lpstrFile = path;
   ofn.nMaxFile = DWORD(std::size(path));
   ofn.lpstrTitle = L"Open Video";
   ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_EXPLORER;
   if (!GetOpenFileNameW(&ofn))
      return;

   mVideoPath = path;
   SetWindowTextW(mFile, FileNameOf(mVideoPath).c_str());
   EnableWindow(mGuide, FALSE);
   Note(L"Opening...");
   mAutoAudioPending = mAutoAudio;
   mWorker->Open(mVideoPath);
   mLastSent = NAN;
}

void VideoWindow::StepFrame(int direction)
{
   if (!mPlayheadOk)
      return;
   const double fps = mInfo.fps > 0 ? mInfo.fps : Rate().fps;
   const double videoTime = mLastProjectTime - mOffset;
   const double frame = std::floor(videoTime * fps + 1e-6) + direction;
   // Land a hair inside the frame so rounding can't show the one before.
   host::Seek(mOffset + frame / fps + 0.0005);
}

void VideoWindow::SetOffset(double offset)
{
   mOffset = offset;
   mSettingOffset = true;
   SetWindowTextW(mStart, FormatNumber(offset, 3).c_str());
   mSettingOffset = false;
   mLastSent = NAN;
   UpdateOverlay();
}

void VideoWindow::MakeGuideTrack(bool automatic)
{
   if (!mInfo.open || mGuideBusy || mVideoPath.empty())
      return;
   if (!mPlayheadOk) {
      MessageBoxW(mHwnd, (L"Can't reach Audacity: " + mPlayheadError).c_str(), L"ADR Video",
                  MB_OK | MB_ICONERROR);
      return;
   }

   // "<video> (guide).wav" next to the video, or in the temp folder.
   const size_t dot = mVideoPath.find_last_of(L'.');
   const size_t slash = mVideoPath.find_last_of(L"\\/");
   const std::wstring stem = dot != std::wstring::npos && (slash == std::wstring::npos || dot > slash)
      ? mVideoPath.substr(0, dot) : mVideoPath;
   std::wstring out = stem + L" (guide).wav";
   if (FILE *test = _wfopen(out.c_str(), L"ab"))
      fclose(test);
   else {
      wchar_t temp[MAX_PATH];
      GetTempPathW(MAX_PATH, temp);
      const std::wstring name = FileNameOf(stem);
      out = std::wstring(temp) + name + L" (guide).wav";
   }

   const double trim = mOffset < 0 ? -mOffset : 0.0;
   const double at = std::max(0.0, mOffset);
   mGuideBusy = true;
   EnableWindow(mGuide, FALSE);
   Note(L"Putting the video's audio on the timeline...");

   const HWND hwnd = mHwnd;
   const std::wstring video = mVideoPath;
   std::thread([hwnd, video, out, trim, at, automatic] {
      std::wstring error;
      const bool ok = ExtractGuideAudio(video, out, trim, error);
      if (!ok)
         DeleteFileW(out.c_str()); // don't leave an empty or partial WAV behind
      auto *result = new GuideResult{ ok, ok ? out : error, at, automatic };
      if (!PostMessageW(hwnd, kMsgGuideDone, 0, LPARAM(result)))
         delete result;
   }).detach();
}

void VideoWindow::OnGuideDone(std::unique_ptr<GuideResult> result)
{
   mGuideBusy = false;
   EnableWindow(mGuide, mInfo.open);
   std::wstring error;
   if (result->ok && host::ImportAudio(result->text, result->at, error)) {
      Note(L"Video audio added as a track: " + FileNameOf(result->text));
      return;
   }
   // A video without sound is fine when it was just opened; say so quietly.
   if (result->automatic && !result->ok) {
      Note(result->text + L" Nothing was added to the timeline.");
      return;
   }
   if (result->ok)
      error += L"\n\nThe guide audio was saved as:\n" + result->text +
               L"\nYou can import it with File > Import.";
   else
      error = result->text;
   mNoteUntil = 0;
   UpdateStatus();
   MessageBoxW(mHwnd, (L"Could not make a guide track.\n\n" + error).c_str(), L"ADR Video",
               MB_OK | MB_ICONERROR);
}

void VideoWindow::UpdateDisplaySize()
{
   // Frames are scaled once, to the largest visible view.
   int w = 0, h = 0;
   for (HWND view : { mEngView, mTalentView }) {
      if (view && IsWindowVisible(view)) {
         RECT r{};
         GetClientRect(view, &r);
         w = std::max(w, int(r.right));
         h = std::max(h, int(r.bottom));
      }
   }
   if (w > 1 && h > 1)
      mWorker->SetDisplaySize(w, h);
}

void VideoWindow::InvalidateViews()
{
   for (HWND view : { mEngView, mTalentView })
      if (view && IsWindowVisible(view))
         InvalidateRect(view, nullptr, FALSE);
}

// ---------------------------------------------------------------------------
// Timecode

const TimecodeRate &VideoWindow::Rate() const
{
   if (mRateIndex > 0 && mRateIndex <= TimecodeRateCount())
      return TimecodeRateAt(mRateIndex - 1);
   return TimecodeRateAt(RateForFps(mInfo.fps > 0 ? mInfo.fps : 24.0));
}

long long VideoWindow::StartFrame() const
{
   long long frames = 0;
   return TimecodeToFrames(mStartTc, Rate(), frames) ? frames : 0;
}

std::wstring VideoWindow::Tc(double videoTime) const
{
   const TimecodeRate &rate = Rate();
   const long long frame = (long long)std::floor(videoTime * rate.fps + 1e-6);
   return FramesToTimecode(StartFrame() + frame, rate);
}

bool VideoWindow::ParseTime(const std::wstring &text, double &videoTime) const
{
   // Timecode (video), or plain seconds on Audacity's timeline.
   const std::wstring t = Trim(text);
   const TimecodeRate &rate = Rate();
   long long frames = 0;
   if (t.find_first_of(L":;") != std::wstring::npos) {
      if (!TimecodeToFrames(t, rate, frames))
         return false;
      videoTime = (frames - StartFrame()) / rate.fps;
      return true;
   }
   double seconds = 0;
   if (!ParseNumber(t, seconds))
      return false;
   videoTime = seconds - mOffset;
   return true;
}

void VideoWindow::OnTimecodeChanged()
{
   RefreshCueList();
   UpdateOverlay();
   UpdateStatus();
}

// ---------------------------------------------------------------------------
// Cues

int VideoWindow::CueIndex(int id) const
{
   for (size_t i = 0; i < mCues.size(); ++i)
      if (mCues[i].id == id)
         return int(i);
   return -1;
}

Cue *VideoWindow::SelectedCue()
{
   const int i = CueIndex(mSelectedId);
   return i >= 0 ? &mCues[i] : nullptr;
}

void VideoWindow::RefreshCueList()
{
   if (!mCueList)
      return;
   mRefreshing = true;
   ListView_DeleteAllItems(mCueList);
   for (int i = 0; i < int(mCues.size()); ++i) {
      std::wstring number = std::to_wstring(i + 1);
      LVITEMW item{};
      item.mask = LVIF_TEXT;
      item.iItem = i;
      item.pszText = number.data();
      ListView_InsertItem(mCueList, &item);
      SetCueRow(i);
   }
   mRefreshing = false;
   const int selected = CueIndex(mSelectedId);
   if (selected >= 0)
      SelectCue(selected);
   else {
      mSelectedId = -1;
      LoadEditor();
   }
}

void VideoWindow::SetCueRow(int index)
{
   const Cue &c = mCues[index];
   std::wstring texts[] = { c.character, Tc(c.in), Tc(c.out), c.line };
   for (int column = 0; column < 4; ++column)
      ListView_SetItemText(mCueList, index, column + 1, texts[column].data());
}

void VideoWindow::SelectCue(int index)
{
   ListView_SetItemState(mCueList, index, LVIS_SELECTED | LVIS_FOCUSED,
                         LVIS_SELECTED | LVIS_FOCUSED);
   ListView_EnsureVisible(mCueList, index, FALSE);
   mSelectedId = mCues[index].id;
   LoadEditor();
}

void VideoWindow::LoadEditor()
{
   mLoadingEditor = true;
   const Cue *c = SelectedCue();
   SetWindowTextW(mCharEdit, c ? c->character.c_str() : L"");
   SetWindowTextW(mInEdit, c ? Tc(c->in).c_str() : L"");
   SetWindowTextW(mOutEdit, c ? Tc(c->out).c_str() : L"");
   SetWindowTextW(mLineEdit, c ? c->line.c_str() : L"");
   for (HWND h : { mCharEdit, mInEdit, mOutEdit, mLineEdit, mCueDelete, mCueSetIn, mCueSetOut })
      EnableWindow(h, c != nullptr);
   mLoadingEditor = false;
}

void VideoWindow::SortCues()
{
   std::stable_sort(mCues.begin(), mCues.end(),
                    [](const Cue &a, const Cue &b) { return a.in < b.in; });
   RefreshCueList();
   UpdateOverlay();
}

std::wstring VideoWindow::SidecarPath() const
{
   return mVideoPath.empty() ? std::wstring() : mVideoPath + L".adrcues.csv";
}

void VideoWindow::LoadSidecar()
{
   const std::wstring path = SidecarPath();
   if (path.empty())
      return;
   if (!FileExists(path)) {
      SaveSidecar(); // keep cues made before the video was opened
      return;
   }
   std::vector<Cue> cues;
   std::wstring error;
   if (LoadCues(path, [this](const std::wstring &t, double &v) { return ParseTime(t, v); },
                cues, error)) {
      for (Cue &c : cues)
         c.id = mNextCueId++;
      mCues = std::move(cues);
      mSelectedId = -1;
      SortCues();
      if (!mCues.empty())
         Note(std::to_wstring(mCues.size()) + L" cues loaded for this video.");
   }
}

void VideoWindow::SaveSidecar()
{
   const std::wstring path = SidecarPath();
   if (path.empty() || (mCues.empty() && !FileExists(path)))
      return;
   std::wstring error;
   SaveCues(path, mCues, [this](double v) { return Tc(v); }, error);
}

void VideoWindow::AddCue()
{
   Cue cue;
   cue.id = mNextCueId++;
   cue.in = mLastProjectTime - mOffset;
   cue.out = cue.in + 2.0;
   if (const Cue *previous = SelectedCue())
      cue.character = previous->character;
   mCues.push_back(cue);
   mSelectedId = cue.id;
   SortCues();
   SaveSidecar();
}

void VideoWindow::DeleteCue()
{
   const int index = CueIndex(mSelectedId);
   if (index < 0)
      return;
   mCues.erase(mCues.begin() + index);
   mSelectedId = mCues.empty() ? -1 : mCues[std::min(index, int(mCues.size()) - 1)].id;
   RefreshCueList();
   UpdateOverlay();
   SaveSidecar();
}

void VideoWindow::SetCueTimeFromCursor(bool in)
{
   Cue *c = SelectedCue();
   if (!c)
      return;
   const double v = mLastProjectTime - mOffset;
   if (in) {
      c->in = v;
      if (c->out < c->in)
         c->out = c->in + 2.0;
   }
   else {
      c->out = v;
      if (c->out < c->in)
         std::swap(c->in, c->out);
   }
   SortCues();
   SaveSidecar();
}

void VideoWindow::CommitTimeEdit(bool in)
{
   Cue *c = SelectedCue();
   if (!c)
      return;
   double v = 0;
   if (!ParseTime(WindowText(in ? mInEdit : mOutEdit), v)) {
      LoadEditor(); // put the old value back
      return;
   }
   if (in) {
      if (v == c->in)
         return;
      c->in = v;
      if (c->out < c->in)
         c->out = c->in + 2.0;
   }
   else {
      if (v == c->out)
         return;
      c->out = v;
      if (c->out < c->in)
         std::swap(c->in, c->out);
   }
   // Re-sort after the click or keypress that moved focus has been handled.
   PostMessageW(mHwnd, kMsgResortCues, 0, 0);
   SaveSidecar();
}

void VideoWindow::JumpToCue(int index)
{
   if (index >= 0 && index < int(mCues.size()))
      host::Seek(mOffset + mCues[index].in - mPreroll);
}

void VideoWindow::ImportCues()
{
   wchar_t path[MAX_PATH * 4] = L"";
   OPENFILENAMEW ofn{ sizeof(ofn) };
   ofn.hwndOwner = mHwnd;
   ofn.lpstrFilter = L"Cue sheets (*.csv, *.txt)\0*.csv;*.txt;*.tsv\0All files\0*.*\0";
   ofn.lpstrFile = path;
   ofn.nMaxFile = DWORD(std::size(path));
   ofn.lpstrTitle = L"Import Cue Sheet";
   ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_EXPLORER;
   if (!GetOpenFileNameW(&ofn))
      return;

   std::vector<Cue> cues;
   std::wstring error;
   if (!LoadCues(path, [this](const std::wstring &t, double &v) { return ParseTime(t, v); },
                 cues, error)) {
      MessageBoxW(mHwnd, (L"Could not import the cue sheet.\n\n" + error).c_str(),
                  L"ADR Video", MB_OK | MB_ICONERROR);
      return;
   }
   if (!mCues.empty() &&
       MessageBoxW(mHwnd, (L"Replace the " + std::to_wstring(mCues.size()) +
                           L" cues in the list with the " + std::to_wstring(cues.size()) +
                           L" from this file?").c_str(),
                   L"ADR Video", MB_YESNO | MB_ICONQUESTION) != IDYES)
      return;
   for (Cue &c : cues)
      c.id = mNextCueId++;
   mCues = std::move(cues);
   mSelectedId = mCues.empty() ? -1 : mCues.front().id;
   SortCues();
   SaveSidecar();
   Note(L"Imported " + std::to_wstring(mCues.size()) + L" cues.");
}

void VideoWindow::ExportCues()
{
   std::wstring name = mVideoPath.empty() ? L"cues" : FileNameOf(mVideoPath) + L" cues";
   wchar_t path[MAX_PATH * 4] = L"";
   wcsncpy_s(path, (name + L".csv").c_str(), _TRUNCATE);
   OPENFILENAMEW ofn{ sizeof(ofn) };
   ofn.hwndOwner = mHwnd;
   ofn.lpstrFilter = L"CSV (*.csv)\0*.csv\0";
   ofn.lpstrFile = path;
   ofn.nMaxFile = DWORD(std::size(path));
   ofn.lpstrTitle = L"Export Cue Sheet";
   ofn.lpstrDefExt = L"csv";
   ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_EXPLORER;
   if (!GetSaveFileNameW(&ofn))
      return;
   std::wstring error;
   if (SaveCues(path, mCues, [this](double v) { return Tc(v); }, error))
      Note(L"Exported " + std::to_wstring(mCues.size()) + L" cues.");
   else
      MessageBoxW(mHwnd, error.c_str(), L"ADR Video", MB_OK | MB_ICONERROR);
}

// ---------------------------------------------------------------------------
// Talent display

void VideoWindow::PopOutTalent()
{
   if (!mTalentView || mPopup)
      return;
   RECT r = mTalentRect;
   if (r.right - r.left < 160 || r.bottom - r.top < 90) {
      RECT main{};
      GetWindowRect(mMain, &main);
      const int w = Px(800), h = Px(480);
      r = { (main.left + main.right - w) / 2, (main.top + main.bottom - h) / 2, 0, 0 };
      r.right = r.left + w;
      r.bottom = r.top + h;
   }
   mFullscreen = false;
   mPopup = CreateWindowExW(0, kPopupClassName, L"ADR Talent Display",
      WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, r.left, r.top, r.right - r.left,
      r.bottom - r.top, mMain, nullptr, Instance(), this);
   if (!mPopup)
      return;
   const BOOL dark = TRUE;
   DwmSetWindowAttribute(mPopup, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof(dark));
   SetParent(mTalentView, mPopup);
   RECT client{};
   GetClientRect(mPopup, &client);
   MoveWindow(mTalentView, 0, 0, client.right, client.bottom, TRUE);
   ShowWindow(mTalentView, SW_SHOWNA);
   if (IsWindowVisible(mHwnd))
      ShowWindow(mPopup, SW_SHOWNOACTIVATE);
   mTalentPopped = true;
   WriteSetting(L"TalentPopped", 1);
   Layout();
}

void VideoWindow::DockTalent()
{
   if (mPopup) {
      if (mFullscreen)
         ToggleFullscreen();
      GetWindowRect(mPopup, &mTalentRect);
      WriteSetting(L"TalentX", DWORD(mTalentRect.left));
      WriteSetting(L"TalentY", DWORD(mTalentRect.top));
      WriteSetting(L"TalentW", DWORD(mTalentRect.right - mTalentRect.left));
      WriteSetting(L"TalentH", DWORD(mTalentRect.bottom - mTalentRect.top));
      if (mTalentView)
         SetParent(mTalentView, mHwnd);
      const HWND popup = mPopup;
      mPopup = nullptr;
      DestroyWindow(popup);
   }
   mTalentPopped = false;
   WriteSetting(L"TalentPopped", 0);
   Layout();
}

void VideoWindow::ToggleFullscreen()
{
   if (!mPopup)
      return;
   if (!mFullscreen) {
      GetWindowRect(mPopup, &mRestoreRect);
      MONITORINFO mi{ sizeof(mi) };
      GetMonitorInfoW(MonitorFromWindow(mPopup, MONITOR_DEFAULTTONEAREST), &mi);
      SetWindowLongPtrW(mPopup, GWL_STYLE, WS_POPUP | WS_VISIBLE | WS_CLIPCHILDREN);
      const RECT m = mi.rcMonitor;
      SetWindowPos(mPopup, HWND_TOP, m.left, m.top, m.right - m.left, m.bottom - m.top,
                   SWP_FRAMECHANGED);
      mFullscreen = true;
   }
   else {
      SetWindowLongPtrW(mPopup, GWL_STYLE, WS_OVERLAPPEDWINDOW | WS_VISIBLE | WS_CLIPCHILDREN);
      const RECT r = mRestoreRect;
      SetWindowPos(mPopup, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top,
                   SWP_FRAMECHANGED | SWP_NOZORDER);
      mFullscreen = false;
   }
}

// ---------------------------------------------------------------------------
// User guide: a floating window that can dock into the ADR Video window as a
// tab. The same panel window moves between the two.

void VideoWindow::OpenGuide()
{
   if (mGuideDocked) {
      SelectTab(TabGuide);
      return;
   }
   if (mGuideWindow) {
      ShowWindow(mGuideWindow, SW_SHOWNORMAL);
      SetForegroundWindow(mGuideWindow);
      return;
   }
   FloatGuide();
}

void VideoWindow::FloatGuide()
{
   if (!mGuidePanel || mGuideWindow)
      return;
   RECT r = { LONG(int(ReadSetting(L"GuideX", 0))), LONG(int(ReadSetting(L"GuideY", 0))), 0, 0 };
   const int w = int(ReadSetting(L"GuideW", 0)), h = int(ReadSetting(L"GuideH", 0));
   if (w < 300 || h < 200) {
      RECT main{};
      GetWindowRect(mMain, &main);
      r.left = (main.left + main.right - Px(760)) / 2;
      r.top = (main.top + main.bottom - Px(560)) / 2;
      r.right = r.left + Px(760);
      r.bottom = r.top + Px(560);
   }
   else {
      r.right = r.left + w;
      r.bottom = r.top + h;
   }
   mGuideWindow = CreateWindowExW(0, kGuideClassName, L"ADR Video Guide",
      WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, r.left, r.top, r.right - r.left, r.bottom - r.top,
      mMain, nullptr, Instance(), this);
   if (!mGuideWindow)
      return;
   const BOOL dark = TRUE;
   DwmSetWindowAttribute(mGuideWindow, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof(dark));
   mGuideDock = CreateWindowExW(0, L"BUTTON", L"Dock in ADR Video",
      WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 0, 0, 10, 10, mGuideWindow,
      reinterpret_cast<HMENU>(INT_PTR(IdGuideDock)), Instance(), nullptr);
   SetWindowTheme(mGuideDock, L"DarkMode_Explorer", nullptr);
   SendMessageW(mGuideDock, WM_SETFONT, WPARAM(mFont), TRUE);
   SetParent(mGuidePanel, mGuideWindow);
   ShowWindow(mGuidePanel, SW_SHOWNA);
   RECT client{};
   GetClientRect(mGuideWindow, &client);
   SendMessageW(mGuideWindow, WM_SIZE, 0, MAKELPARAM(client.right, client.bottom));
   ShowWindow(mGuideWindow, SW_SHOWNORMAL);
}

void VideoWindow::CloseGuideWindow()
{
   if (!mGuideWindow)
      return;
   RECT r{};
   GetWindowRect(mGuideWindow, &r);
   WriteSetting(L"GuideX", DWORD(r.left));
   WriteSetting(L"GuideY", DWORD(r.top));
   WriteSetting(L"GuideW", DWORD(r.right - r.left));
   WriteSetting(L"GuideH", DWORD(r.bottom - r.top));
   if (mGuidePanel && mHwnd) {
      ShowWindow(mGuidePanel, SW_HIDE);
      SetParent(mGuidePanel, mHwnd); // keep it for next time
   }
   const HWND window = mGuideWindow;
   mGuideWindow = nullptr;
   mGuideDock = nullptr;
   DestroyWindow(window);
}

void VideoWindow::DockGuide()
{
   CloseGuideWindow();
   mGuideDocked = true;
   WriteSetting(L"GuideDocked", 1);
   if (!IsWindowVisible(mHwnd))
      Show();
   mTab = -1; // force the layout
   SelectTab(TabGuide);
}

void VideoWindow::CloseGuideTab()
{
   mGuideDocked = false;
   WriteSetting(L"GuideDocked", 0);
   if (mTab == TabGuide) {
      mTab = -1;
      SelectTab(TabVideo);
   }
   else
      Layout();
}

LRESULT CALLBACK VideoWindow::GuideProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
   if (msg == WM_NCCREATE)
      SetWindowLongPtrW(hwnd, GWLP_USERDATA,
         LONG_PTR(reinterpret_cast<CREATESTRUCTW *>(lp)->lpCreateParams));
   auto *self = reinterpret_cast<VideoWindow *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
   return self ? self->HandleGuide(hwnd, msg, wp, lp) : DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT VideoWindow::HandleGuide(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
   switch (msg) {
   case WM_SIZE: {
      const int w = LOWORD(lp), h = HIWORD(lp);
      const int strip = Px(40), ch = Px(26);
      if (mGuidePanel && GetParent(mGuidePanel) == hwnd)
         MoveWindow(mGuidePanel, 0, 0, w, std::max(0, h - strip), TRUE);
      if (mGuideDock)
         MoveWindow(mGuideDock, Px(8), h - strip + (strip - ch) / 2, Px(140), ch, TRUE);
      return 0;
   }
   case WM_GETMINMAXINFO: {
      auto *mmi = reinterpret_cast<MINMAXINFO *>(lp);
      mmi->ptMinTrackSize = { Px(420), Px(280) };
      return 0;
   }
   case WM_COMMAND:
      if (LOWORD(wp) == IdGuideDock && HIWORD(wp) == BN_CLICKED)
         PostMessageW(mHwnd, WM_COMMAND, MAKEWPARAM(IdGuideDock, BN_CLICKED), 0);
      return 0;
   case WM_CTLCOLORBTN:
      return LRESULT(mBackgroundBrush);
   case WM_CLOSE:
      CloseGuideWindow();
      return 0;
   case WM_DESTROY:
      if (hwnd == mGuideWindow) { // destroyed with Audacity's window
         mGuideWindow = nullptr;
         mGuideDock = nullptr;
         if (mGuidePanel && GetParent(mGuidePanel) == hwnd)
            mGuidePanel = nullptr;
      }
      return 0;
   }
   return DefWindowProcW(hwnd, msg, wp, lp);
}

// ---------------------------------------------------------------------------
// Sync, beeps and overlays

void VideoWindow::OnSyncTimer()
{
   const double t = host::PlayheadSeconds();
   if (t < 0)
      return;
   const ULONGLONG now = GetTickCount64();
   const double previous = mLastProjectTime;
   const bool moved = t != previous;
   if (moved) {
      // Small forward steps are playback; anything else is a jump.
      const bool jumped = t < previous || t - previous > 0.25;
      if (jumped)
         StopBeeps();
      else
         CheckBeeps(previous - mOffset, t - mOffset);
      mLastMove = now;
      mLastProjectTime = t;
   }
   else if (mBeepArmed && now - mLastMove > 150)
      StopBeeps(); // playback stopped

   const double videoTime = t - mOffset;
   if (!(videoTime == mLastSent)) {
      mLastSent = videoTime;
      mWorker->Show(videoTime);
   }
   if (moved) {
      UpdateOverlay();
      UpdateStatus();
   }
   if (mNoteUntil && now >= mNoteUntil) {
      mNoteUntil = 0;
      UpdateStatus();
   }
}

void VideoWindow::CheckBeeps(double from, double to)
{
   if (mBeepArmed && to >= mBeepArmedUntil)
      mBeepArmed = false;
   if (!mBeeps || mBeepArmed)
      return;
   // Beeps one, two and three seconds before the cue; the line starts on
   // the silent fourth.
   for (const Cue &c : mCues) {
      for (int k = 0; k < 3; ++k) {
         const double beep = c.in - 3.0 + k;
         if (from < beep && beep <= to) {
            std::vector<double> starts;
            for (int j = k; j < 3; ++j)
               starts.push_back(c.in - 3.0 + j - to);
            mBeeper.Play(starts, 2.0 / Rate().fps);
            mBeepArmed = true;
            mBeepArmedUntil = c.in;
            return;
         }
      }
   }
}

void VideoWindow::StopBeeps()
{
   if (mBeepArmed)
      mBeeper.Stop();
   mBeepArmed = false;
}

void VideoWindow::UpdateOverlay()
{
   const double v = mLastProjectTime - mOffset;
   const double lead = mStreamerLength;
   const double fps = Rate().fps;
   Overlay o;
   mActiveCue = -1;
   for (int i = 0; i < int(mCues.size()); ++i) {
      const Cue &c = mCues[i];
      if (mStreamers && !o.streamer && v >= c.in - lead && v < c.in) {
         o.streamer = true;
         o.streamerPos = (v - (c.in - lead)) / lead;
      }
      if (mStreamers && v >= c.in && v < c.in + 2.0 / fps)
         o.punch = true;
      if (mActiveCue < 0 && v >= c.in - lead && v < std::max(c.out, c.in + 0.5)) {
         mActiveCue = i;
         o.showLine = mLineText && !(c.character.empty() && c.line.empty());
         o.lineLive = v >= c.in;
         o.character = c.character;
         o.line = c.line;
      }
   }
   o.showTc = mBurnIn;
   o.showTalentTc = mTalentTc;
   if (o.showTc || o.showTalentTc)
      o.tc = mInfo.open && !mInfo.blank ? Tc(mInfo.frameTime) : Tc(v);
   if (o != mOverlay) {
      mOverlay = o;
      InvalidateViews();
   }
}

void VideoWindow::Note(const std::wstring &text)
{
   mNote = text;
   mNoteUntil = GetTickCount64() + 4000;
   UpdateStatus();
}

void VideoWindow::UpdateStatus()
{
   if (!mStatus)
      return;
   std::wstring text;
   if (!mPlayheadOk)
      text = L"Sync unavailable: " + mPlayheadError;
   else if (mGuideBusy || mNoteUntil)
      text = mNote;
   else if (!mInfo.open)
      text = mInfo.error.empty() ? L"Open a video to start." : L"Error: " + mInfo.error;
   else {
      const double v = mLastProjectTime - mOffset;
      if (mInfo.blank)
         text = L"Before video start   " + Tc(v);
      else {
         wchar_t details[96];
         swprintf(details, 96, L"   frame %lld   %.3f fps",
                  (long long)std::floor(mInfo.frameTime * mInfo.fps + 1e-6), mInfo.fps);
         text = Tc(mInfo.frameTime) + details;
      }
      if (mActiveCue >= 0 && mActiveCue < int(mCues.size())) {
         text += L"   Cue " + std::to_wstring(mActiveCue + 1);
         if (!mCues[mActiveCue].character.empty())
            text += L": " + mCues[mActiveCue].character;
      }
   }
   if (text != mStatusText) {
      mStatusText = text;
      SetWindowTextW(mStatus, text.c_str());
   }
}

// ---------------------------------------------------------------------------
// Messages

LRESULT CALLBACK VideoWindow::Proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
   if (msg == WM_NCCREATE) {
      auto *self = static_cast<VideoWindow *>(reinterpret_cast<CREATESTRUCTW *>(lp)->lpCreateParams);
      SetWindowLongPtrW(hwnd, GWLP_USERDATA, LONG_PTR(self));
      self->mHwnd = hwnd;
   }
   auto *self = reinterpret_cast<VideoWindow *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
   return self ? self->Handle(msg, wp, lp) : DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT CALLBACK VideoWindow::PopupProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
   if (msg == WM_NCCREATE)
      SetWindowLongPtrW(hwnd, GWLP_USERDATA,
         LONG_PTR(reinterpret_cast<CREATESTRUCTW *>(lp)->lpCreateParams));
   auto *self = reinterpret_cast<VideoWindow *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
   return self ? self->HandlePopup(hwnd, msg, wp, lp) : DefWindowProcW(hwnd, msg, wp, lp);
}

void CALLBACK VideoWindow::OnWinEvent(HWINEVENTHOOK, DWORD, HWND hwnd, LONG idObject,
                                      LONG idChild, DWORD, DWORD)
{
   if (gWindow && gWindow->mHwnd && hwnd == gWindow->mMain && idObject == OBJID_WINDOW &&
       idChild == CHILDID_SELF && IsWindowVisible(gWindow->mHwnd)) {
      // Maximizing Audacity while docked: shrink it back beside the video.
      if (gWindow->mDockSide != Dock::Float && IsZoomed(hwnd))
         gWindow->MakeRoomForDock();
      gWindow->Reposition();
   }
}

LRESULT VideoWindow::HandlePopup(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
   switch (msg) {
   case WM_SIZE:
      if (mTalentView && GetParent(mTalentView) == hwnd) {
         MoveWindow(mTalentView, 0, 0, LOWORD(lp), HIWORD(lp), TRUE);
         UpdateDisplaySize();
      }
      return 0;
   case WM_ERASEBKGND:
      return 1;
   case kMsgViewDoubleClick:
      ToggleFullscreen();
      return 0;
   case WM_KEYDOWN:
      if (wp == VK_ESCAPE && mFullscreen) {
         ToggleFullscreen();
         return 0;
      }
      break;
   case WM_EXITSIZEMOVE:
      if (!mFullscreen) {
         GetWindowRect(hwnd, &mTalentRect);
         WriteSetting(L"TalentX", DWORD(mTalentRect.left));
         WriteSetting(L"TalentY", DWORD(mTalentRect.top));
         WriteSetting(L"TalentW", DWORD(mTalentRect.right - mTalentRect.left));
         WriteSetting(L"TalentH", DWORD(mTalentRect.bottom - mTalentRect.top));
      }
      return 0;
   case WM_CLOSE:
      DockTalent();
      return 0;
   case WM_DESTROY:
      if (hwnd == mPopup) { // destroyed with Audacity's window, not docked
         mPopup = nullptr;
         mTalentView = nullptr;
      }
      return 0;
   }
   return DefWindowProcW(hwnd, msg, wp, lp);
}

void VideoWindow::OnCommand(int id, int code)
{
   const bool clicked = code == BN_CLICKED;
   switch (id) {
   case IdOpen:
      if (clicked) { OpenVideo(); ReturnFocusToAudacity(); }
      return;
   case IdGuide:
      if (clicked) { MakeGuideTrack(); ReturnFocusToAudacity(); }
      return;
   case IdClose:
      if (clicked) { Hide(); ReturnFocusToAudacity(); }
      return;
   case IdDock:
      if (code == CBN_SELCHANGE)
         SetDock(Dock(SendMessageW(mDock, CB_GETCURSEL, 0, 0)));
      else if (code == CBN_CLOSEUP)
         ReturnFocusToAudacity();
      return;
   case IdPrevFrame:
   case IdNextFrame:
      if (clicked) { StepFrame(id == IdNextFrame ? 1 : -1); ReturnFocusToAudacity(); }
      return;
   case IdAtCursor:
      if (clicked) { SetOffset(mLastProjectTime); ReturnFocusToAudacity(); }
      return;
   case IdNudgeBack:
   case IdNudgeFwd:
      if (clicked) {
         const double fps = mInfo.fps > 0 ? mInfo.fps : Rate().fps;
         SetOffset(mOffset + (id == IdNudgeFwd ? 1 : -1) / fps);
         ReturnFocusToAudacity();
      }
      return;
   case IdStart:
      if (code == EN_CHANGE && !mSettingOffset) {
         double value = 0;
         if (ParseNumber(WindowText(mStart), value)) {
            mOffset = value;
            mLastSent = NAN;
            UpdateOverlay();
         }
      }
      return;
   case IdCueAdd:
      if (clicked) { AddCue(); ReturnFocusToAudacity(); }
      return;
   case IdCueDelete:
      if (clicked) { DeleteCue(); ReturnFocusToAudacity(); }
      return;
   case IdCueSetIn:
   case IdCueSetOut:
      if (clicked) { SetCueTimeFromCursor(id == IdCueSetIn); ReturnFocusToAudacity(); }
      return;
   case IdCueImport:
      if (clicked) { ImportCues(); ReturnFocusToAudacity(); }
      return;
   case IdCueExport:
      if (clicked) { ExportCues(); ReturnFocusToAudacity(); }
      return;
   case IdCharEdit:
   case IdLineEdit:
      if (code == EN_CHANGE && !mLoadingEditor) {
         if (Cue *c = SelectedCue()) {
            (id == IdCharEdit ? c->character : c->line) = WindowText(id == IdCharEdit ? mCharEdit : mLineEdit);
            SetCueRow(CueIndex(c->id));
            UpdateOverlay();
         }
      }
      else if (code == EN_KILLFOCUS)
         SaveSidecar();
      return;
   case IdInEdit:
   case IdOutEdit:
      if (code == EN_KILLFOCUS && !mLoadingEditor)
         CommitTimeEdit(id == IdInEdit);
      return;
   case IdPopOut:
      if (clicked) {
         mPopup ? DockTalent() : PopOutTalent();
         ReturnFocusToAudacity();
      }
      return;
   case IdGuideButton:
      if (clicked)
         OpenGuide();
      return;
   case IdGuideDock:
      if (clicked)
         DockGuide();
      return;
   case IdGuidePopOut:
      if (clicked) {
         CloseGuideTab();
         FloatGuide();
      }
      return;
   case IdGuideClose:
      if (clicked) {
         CloseGuideTab();
         ReturnFocusToAudacity();
      }
      return;
   default:
      OnSetupCommand(id, code);
   }
}

void VideoWindow::OnSetupCommand(int id, int code)
{
   if (mLoadingSetup)
      return;
   double value = 0;
   switch (id) {
   case IdTcEdit:
      if (code == EN_CHANGE) {
         const std::wstring text = Trim(WindowText(mTcEdit));
         long long frames = 0;
         if (TimecodeToFrames(text, Rate(), frames)) {
            mStartTc = text;
            WriteString(L"StartTC", text);
            OnTimecodeChanged();
         }
      }
      break;
   case IdRateCombo:
      if (code == CBN_SELCHANGE) {
         mRateIndex = int(SendMessageW(mRateCombo, CB_GETCURSEL, 0, 0));
         WriteSetting(L"Rate", DWORD(mRateIndex));
         OnTimecodeChanged();
      }
      else if (code == CBN_CLOSEUP)
         ReturnFocusToAudacity();
      break;
   case IdStreamerEdit:
      if (code == EN_CHANGE && ParseNumber(WindowText(mStreamerEdit), value) &&
          value >= 0.5 && value <= 10) {
         mStreamerLength = value;
         WriteSetting(L"StreamerMs", DWORD(std::lround(value * 1000)));
         UpdateOverlay();
      }
      break;
   case IdPrerollEdit:
      if (code == EN_CHANGE && ParseNumber(WindowText(mPrerollEdit), value) &&
          value >= 0 && value <= 60) {
         mPreroll = value;
         WriteSetting(L"PrerollMs", DWORD(std::lround(value * 1000)));
      }
      break;
   case IdStreamerCheck:
   case IdBeepCheck:
   case IdLineCheck:
   case IdBurnInCheck:
   case IdTalentTcCheck:
   case IdAutoAudioCheck:
      if (code == BN_CLICKED) {
         struct { int id; bool *value; const wchar_t *name; HWND box; } boxes[] = {
            { IdStreamerCheck, &mStreamers, L"Streamers", mStreamerCheck },
            { IdBeepCheck, &mBeeps, L"Beeps", mBeepCheck },
            { IdLineCheck, &mLineText, L"LineText", mLineCheck },
            { IdBurnInCheck, &mBurnIn, L"BurnIn", mBurnInCheck },
            { IdTalentTcCheck, &mTalentTc, L"TalentTc", mTalentTcCheck },
            { IdAutoAudioCheck, &mAutoAudio, L"AutoAudio", mAutoAudioCheck },
         };
         for (auto &b : boxes)
            if (b.id == id) {
               *b.value = IsChecked(b.box);
               WriteSetting(b.name, *b.value ? 1 : 0);
            }
         if (!mBeeps)
            StopBeeps();
         UpdateOverlay();
         ReturnFocusToAudacity();
      }
      break;
   }
}

void VideoWindow::OnNotify(const NMHDR *header)
{
   if (header->idFrom != IdCueList || mRefreshing)
      return;
   if (header->code == LVN_ITEMCHANGED) {
      const auto *change = reinterpret_cast<const NMLISTVIEW *>(header);
      if (!(change->uChanged & LVIF_STATE) || change->iItem < 0 ||
          change->iItem >= int(mCues.size()))
         return;
      const bool now = change->uNewState & LVIS_SELECTED;
      const bool before = change->uOldState & LVIS_SELECTED;
      if (now && !before) {
         mSelectedId = mCues[change->iItem].id;
         LoadEditor();
      }
      else if (!now && before && mCues[change->iItem].id == mSelectedId) {
         mSelectedId = -1;
         LoadEditor();
      }
   }
   else if (header->code == NM_CLICK) {
      // Clicking a cue jumps to its pre-roll, ready to play.
      const auto *click = reinterpret_cast<const NMITEMACTIVATE *>(header);
      if (click->iItem >= 0) {
         JumpToCue(click->iItem);
         ReturnFocusToAudacity();
      }
   }
}

LRESULT VideoWindow::Handle(UINT msg, WPARAM wp, LPARAM lp)
{
   const bool docked = mDockSide != Dock::Float;
   switch (msg) {
   case WM_NCCALCSIZE:
      if (docked && wp)
         return 0; // docked: no title bar or borders, the client is the whole window
      break;

   case WM_NCHITTEST: {
      if (!docked)
         break;
      // Docked: only the edge away from Audacity resizes; nothing moves it.
      POINT p{ short(LOWORD(lp)), short(HIWORD(lp)) };
      RECT r{};
      GetWindowRect(mHwnd, &r);
      const int grip = Px(6);
      const bool outside = !mInside;
      switch (mDockSide) {
      case Dock::Right:
         if (outside && p.x >= r.right - grip) return HTRIGHT;
         if (!outside && p.x < r.left + grip) return HTLEFT;
         break;
      case Dock::Left:
         if (outside && p.x < r.left + grip) return HTLEFT;
         if (!outside && p.x >= r.right - grip) return HTRIGHT;
         break;
      case Dock::Top:
         if (outside && p.y < r.top + grip) return HTTOP;
         if (!outside && p.y >= r.bottom - grip) return HTBOTTOM;
         break;
      case Dock::Bottom:
         if (outside && p.y >= r.bottom - grip) return HTBOTTOM;
         if (!outside && p.y < r.top + grip) return HTTOP;
         break;
      default:
         break;
      }
      return HTCLIENT;
   }

   case WM_GETMINMAXINFO: {
      auto *mmi = reinterpret_cast<MINMAXINFO *>(lp);
      mmi->ptMinTrackSize = { Px(400), Px(240) };
      return 0;
   }

   case WM_MOUSEACTIVATE: {
      // Clicking buttons, tabs or the video doesn't take focus from Audacity;
      // text boxes and drop-down lists need it to work.
      POINT p{};
      GetCursorPos(&p);
      HWND target = WindowFromPoint(p);
      for (HWND h : { target, GetParent(target) }) {
         wchar_t cls[32] = L"";
         if (h)
            GetClassNameW(h, cls, 32);
         if (!_wcsicmp(cls, L"Edit") || !_wcsicmp(cls, L"ComboBox"))
            return MA_ACTIVATE;
      }
      return MA_NOACTIVATE;
   }

   case WM_LBUTTONDOWN: {
      POINT p{ short(LOWORD(lp)), short(HIWORD(lp)) };
      for (int i = 0; i < TabCount; ++i)
         if (PtInRect(&mTabRects[i], p))
            SelectTab(i);
      return 0;
   }

   case WM_EXITSIZEMOVE:
      SaveSize();
      if (docked)
         Reposition();
      return 0;

   case WM_SIZE:
      Layout();
      return 0;

   case WM_DPICHANGED: {
      mDpi = HIWORD(wp);
      if (!docked) {
         const RECT *r = reinterpret_cast<RECT *>(lp);
         SetWindowPos(mHwnd, nullptr, r->left, r->top, r->right - r->left,
                      r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
      }
      else
         Reposition();
      Layout();
      return 0;
   }

   case WM_ERASEBKGND:
      return 1;

   case WM_PAINT:
      Paint();
      return 0;

   case WM_CTLCOLORSTATIC: {
      HDC dc = reinterpret_cast<HDC>(wp);
      SetTextColor(dc, kText);
      SetBkColor(dc, kBackground);
      return LRESULT(mBackgroundBrush);
   }
   case WM_CTLCOLOREDIT:
   case WM_CTLCOLORLISTBOX: {
      HDC dc = reinterpret_cast<HDC>(wp);
      SetTextColor(dc, kText);
      SetBkColor(dc, kEditBackground);
      return LRESULT(mEditBrush);
   }
   case WM_CTLCOLORBTN:
      return LRESULT(mBackgroundBrush);

   case WM_COMMAND:
      OnCommand(LOWORD(wp), HIWORD(wp));
      return 0;

   case WM_NOTIFY:
      OnNotify(reinterpret_cast<const NMHDR *>(lp));
      return 0;

   case WM_TIMER:
      if (wp == kSyncTimer)
         OnSyncTimer();
      return 0;

   case kMsgViewDoubleClick:
      // Double-clicking the talent tab's picture pops it out.
      if (HWND(lp) == mTalentView && !mPopup)
         PopOutTalent();
      return 0;

   case kMsgFrameReady:
      mInfo = mWorker->Info();
      UpdateOverlay();
      InvalidateViews();
      UpdateStatus();
      return 0;

   case kMsgOpened: {
      mInfo = mWorker->Info();
      mNoteUntil = 0;
      if (!mInfo.open) {
         SetWindowTextW(mFile, L"No video loaded");
         mVideoPath.clear();
         MessageBoxW(mHwnd, (L"Could not open the video.\n\n" + mInfo.error).c_str(),
                     L"ADR Video", MB_OK | MB_ICONERROR);
      }
      else
         LoadSidecar();
      EnableWindow(mGuide, mInfo.open && !mGuideBusy);
      mLastSent = NAN;
      OnTimecodeChanged(); // the rate may come from the video
      if (mInfo.open && mAutoAudioPending)
         MakeGuideTrack(true); // so the source plays along right away
      mAutoAudioPending = false;
      return 0;
   }

   case kMsgGuideDone:
      OnGuideDone(std::unique_ptr<GuideResult>(reinterpret_cast<GuideResult *>(lp)));
      return 0;

   case kMsgResortCues:
      SortCues();
      return 0;

   case WM_CLOSE:
      Hide();
      return 0;

   case WM_DESTROY:
      // Audacity's window is closing (owned windows go with it).
      KillTimer(mHwnd, kSyncTimer);
      StopBeeps();
      if (mHook)
         UnhookWinEvent(mHook);
      mHook = nullptr;
      mWorker->SetNotifyWindow(nullptr);
      if (mPopup) {
         const HWND popup = mPopup;
         mPopup = nullptr;
         DestroyWindow(popup);
      }
      if (mGuideWindow) {
         const HWND guide = mGuideWindow;
         mGuideWindow = nullptr;
         mGuideDock = nullptr;
         DestroyWindow(guide);
      }
      mGuidePanel = nullptr;
      mHwnd = nullptr;
      mOpen = nullptr;
      mStatus = nullptr;
      mCueList = nullptr;
      mEngView = mTalentView = nullptr;
      mTabControls.clear();
      mAllControls.clear();
      mPlayheadOk = false;
      return 0;
   }
   return DefWindowProcW(mHwnd, msg, wp, lp);
}

} // namespace

void ToggleWindow()
{
   if (!gWindow)
      gWindow = new VideoWindow();
   gWindow->Toggle();
}

} // namespace adr
