#include "VideoView.h"

#include <algorithm>

#include "FrameWorker.h"

extern "C" IMAGE_DOS_HEADER __ImageBase;

namespace adr {
namespace {

constexpr wchar_t kClassName[] = L"AudacityADRVideoView";
const COLORREF kStreamerColor = RGB(255, 214, 10);

struct View {
   FrameWorker *worker;
   const Overlay *overlay;
   bool talent;
};

HFONT MakeFont(int height, int weight, const wchar_t *face)
{
   return CreateFontW(-height, 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                      OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                      DEFAULT_PITCH | FF_DONTCARE, face);
}

void DrawOverlay(HDC dc, const RECT &pic, const Overlay &o, bool talent)
{
   const int w = pic.right - pic.left, h = pic.bottom - pic.top;
   if (w < 16 || h < 16)
      return;
   SetBkMode(dc, TRANSPARENT);
   HBRUSH black = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));

   // Timecode burn-in, top centre.
   if ((talent ? o.showTalentTc : o.showTc) && !o.tc.empty()) {
      HFONT font = MakeFont(std::max(12, h / (talent ? 24 : 15)), FW_BOLD, L"Consolas");
      HGDIOBJ old = SelectObject(dc, font);
      SIZE size{};
      GetTextExtentPoint32W(dc, o.tc.c_str(), int(o.tc.size()), &size);
      const int pad = std::max(3, int(size.cy / 6));
      RECT box = { pic.left + (w - size.cx) / 2 - pad, pic.top + pad,
                   pic.left + (w + size.cx) / 2 + pad, pic.top + 3 * pad + size.cy };
      FillRect(dc, &box, black);
      SetTextColor(dc, RGB(255, 255, 255));
      TextOutW(dc, box.left + pad, box.top + pad, o.tc.c_str(), int(o.tc.size()));
      SelectObject(dc, old);
      DeleteObject(font);
   }

   // Line text, bottom centre: grey while coming up, white during the cue.
   if (o.showLine) {
      std::wstring text = o.character.empty() ? o.line
         : o.line.empty() ? o.character : o.character + L":  " + o.line;
      HFONT font = MakeFont(std::max(13, h / (talent ? 11 : 17)), FW_SEMIBOLD, L"Segoe UI");
      HGDIOBJ old = SelectObject(dc, font);
      RECT calc = { 0, 0, w * 9 / 10, 0 };
      DrawTextW(dc, text.c_str(), -1, &calc,
                DT_CALCRECT | DT_CENTER | DT_WORDBREAK | DT_NOPREFIX);
      const int pad = std::max(4, h / 80);
      const int tw = calc.right, th = calc.bottom;
      RECT box = { pic.left + (w - tw) / 2 - pad, pic.bottom - th - 3 * pad,
                   pic.left + (w + tw) / 2 + pad, pic.bottom - pad };
      FillRect(dc, &box, black);
      RECT inner = { box.left + pad, box.top + pad, box.right - pad, box.bottom - pad };
      SetTextColor(dc, o.lineLive ? RGB(255, 255, 255) : RGB(150, 150, 150));
      DrawTextW(dc, text.c_str(), -1, &inner, DT_CENTER | DT_WORDBREAK | DT_NOPREFIX);
      SelectObject(dc, old);
      DeleteObject(font);
   }

   HBRUSH streamer = CreateSolidBrush(kStreamerColor);
   // Streamer: a bar sweeping left to right, reaching the right edge at the cue.
   if (o.streamer) {
      const int bar = std::max(4, w / 90);
      const int x = pic.left + int(o.streamerPos * w);
      RECT r = { std::max(pic.left, LONG(x - bar)), pic.top, std::max(LONG(x), pic.left + 1), pic.bottom };
      FillRect(dc, &r, streamer);
   }
   // Punch: a flash in the middle of the picture as the line starts.
   if (o.punch) {
      const int d = h / 3;
      HGDIOBJ oldBrush = SelectObject(dc, streamer);
      HGDIOBJ oldPen = SelectObject(dc, GetStockObject(NULL_PEN));
      const int cx = pic.left + w / 2, cy = pic.top + h / 2;
      Ellipse(dc, cx - d / 2, cy - d / 2, cx + d / 2, cy + d / 2);
      SelectObject(dc, oldPen);
      SelectObject(dc, oldBrush);
   }
   DeleteObject(streamer);
}

void Paint(HWND hwnd, View &view)
{
   PAINTSTRUCT ps;
   HDC dc = BeginPaint(hwnd, &ps);
   RECT rc{};
   GetClientRect(hwnd, &rc);
   const int w = rc.right, h = rc.bottom;
   if (w > 0 && h > 0) {
      // Draw off-screen, then copy: no flicker from the overlays.
      HDC mem = CreateCompatibleDC(dc);
      HBITMAP bitmap = CreateCompatibleBitmap(dc, w, h);
      HGDIOBJ oldBitmap = SelectObject(mem, bitmap);
      FillRect(mem, &rc, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));

      RECT pic = rc;
      view.worker->WithFrame([&](const uint8_t *bgra, int fw, int fh) {
         if (!bgra)
            return;
         const double scale = std::min(double(w) / fw, double(h) / fh);
         const int dw = std::max(1, int(fw * scale + 0.5));
         const int dh = std::max(1, int(fh * scale + 0.5));
         const int x = (w - dw) / 2, y = (h - dh) / 2;
         BITMAPINFO bi{};
         bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
         bi.bmiHeader.biWidth = fw;
         bi.bmiHeader.biHeight = -fh; // top-down
         bi.bmiHeader.biPlanes = 1;
         bi.bmiHeader.biBitCount = 32;
         bi.bmiHeader.biCompression = BI_RGB;
         if (dw == fw && dh == fh)
            SetStretchBltMode(mem, COLORONCOLOR);
         else {
            SetStretchBltMode(mem, HALFTONE);
            SetBrushOrgEx(mem, 0, 0, nullptr);
         }
         StretchDIBits(mem, x, y, dw, dh, 0, 0, fw, fh, bgra, &bi, DIB_RGB_COLORS, SRCCOPY);
         pic = { x, y, x + dw, y + dh };
      });
      DrawOverlay(mem, pic, *view.overlay, view.talent);

      BitBlt(dc, 0, 0, w, h, mem, 0, 0, SRCCOPY);
      SelectObject(mem, oldBitmap);
      DeleteObject(bitmap);
      DeleteDC(mem);
   }
   EndPaint(hwnd, &ps);
}

LRESULT CALLBACK Proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
   if (msg == WM_NCCREATE)
      SetWindowLongPtrW(hwnd, GWLP_USERDATA,
         LONG_PTR(reinterpret_cast<CREATESTRUCTW *>(lp)->lpCreateParams));
   auto *view = reinterpret_cast<View *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
   switch (msg) {
   case WM_ERASEBKGND:
      return 1;
   case WM_PAINT:
      if (view) {
         Paint(hwnd, *view);
         return 0;
      }
      break;
   case WM_LBUTTONDBLCLK:
      SendMessageW(GetParent(hwnd), kMsgViewDoubleClick, 0, LPARAM(hwnd));
      return 0;
   case WM_NCDESTROY:
      delete view;
      SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
      break;
   }
   return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

HWND CreateVideoView(HWND parent, FrameWorker *worker, const Overlay *overlay, bool talent)
{
   const HINSTANCE instance = reinterpret_cast<HINSTANCE>(&__ImageBase);
   static bool registered = false;
   if (!registered) {
      WNDCLASSEXW wc{ sizeof(wc) };
      wc.style = CS_DBLCLKS | CS_HREDRAW | CS_VREDRAW;
      wc.lpfnWndProc = &Proc;
      wc.hInstance = instance;
      wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
      wc.lpszClassName = kClassName;
      registered = RegisterClassExW(&wc) != 0;
   }
   return CreateWindowExW(0, kClassName, L"", WS_CHILD | WS_CLIPSIBLINGS, 0, 0, 10, 10,
                          parent, nullptr, instance, new View{ worker, overlay, talent });
}

} // namespace adr
