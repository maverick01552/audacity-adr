#include "FrameWorker.h"

#include <algorithm>

#include "VideoDecoder.h"

extern "C" {
#include <libavutil/frame.h>
#include <libswscale/swscale.h>
}

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

namespace adr {

namespace {
std::string ToUtf8(const std::wstring &s)
{
   if (s.empty())
      return {};
   const int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()),
                                     nullptr, 0, nullptr, nullptr);
   std::string out(n, '\0');
   WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()), out.data(), n,
                       nullptr, nullptr);
   return out;
}

std::wstring FromUtf8(const std::string &s)
{
   if (s.empty())
      return {};
   const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
   std::wstring out(n, L'\0');
   MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), out.data(), n);
   return out;
}
} // namespace

FrameWorker::FrameWorker()
   : mThread([this] { Run(); })
{
}

FrameWorker::~FrameWorker()
{
   {
      std::lock_guard<std::mutex> lock(mMutex);
      mQuit = true;
   }
   mWake.notify_all();
   mThread.join();
}

void FrameWorker::SetNotifyWindow(void *hwnd)
{
   std::lock_guard<std::mutex> lock(mMutex);
   mHwnd = hwnd;
   mFramePosted = false;
}

void FrameWorker::Open(const std::wstring &path)
{
   {
      std::lock_guard<std::mutex> lock(mMutex);
      mOpenPath = path;
      mOpenPending = true;
   }
   mWake.notify_all();
}

void FrameWorker::Show(double videoTime)
{
   {
      std::lock_guard<std::mutex> lock(mMutex);
      mTarget = videoTime;
      mTargetDirty = true;
   }
   mWake.notify_all();
}

void FrameWorker::SetDisplaySize(int width, int height)
{
   {
      std::lock_guard<std::mutex> lock(mMutex);
      if (width == mDisplayW && height == mDisplayH)
         return;
      mDisplayW = width;
      mDisplayH = height;
      mSizeDirty = true;
   }
   mWake.notify_all();
}

VideoInfo FrameWorker::Info()
{
   std::lock_guard<std::mutex> lock(mMutex);
   return mInfo;
}

void FrameWorker::WithFrame(
   const std::function<void(const uint8_t *, int, int)> &paint)
{
   std::lock_guard<std::mutex> lock(mMutex);
   mFramePosted = false;
   if (!mInfo.blank && !mFrame.empty())
      paint(mFrame.data(), mFrameW, mFrameH);
   else
      paint(nullptr, 0, 0);
}

// Called with mMutex held.
void FrameWorker::Notify(unsigned message)
{
   HWND hwnd = static_cast<HWND>(mHwnd);
   if (!hwnd)
      return;
   if (message == kMsgFrameReady) {
      if (mFramePosted)
         return; // the window hasn't painted the previous one yet
      mFramePosted = true;
   }
   PostMessageW(hwnd, message, 0, 0);
}

void FrameWorker::Run()
{
   VideoDecoder decoder;
   SwsContext *sws = nullptr;
   std::vector<uint8_t> scaled;
   bool lastBlank = true;

   while (true) {
      bool open = false, size = false;
      std::wstring path;
      double target = -1;
      int displayW = 0, displayH = 0;
      {
         std::unique_lock<std::mutex> lock(mMutex);
         mWake.wait(lock, [this] {
            return mQuit || mOpenPending || mTargetDirty || mSizeDirty;
         });
         if (mQuit)
            break;
         open = mOpenPending;
         path = mOpenPath;
         size = mSizeDirty;
         target = mTarget;
         displayW = mDisplayW;
         displayH = mDisplayH;
         mOpenPending = mTargetDirty = mSizeDirty = false;
      }

      bool force = size;
      if (open) {
         std::string error;
         const bool ok = decoder.Open(ToUtf8(path), error);
         std::lock_guard<std::mutex> lock(mMutex);
         mInfo = VideoInfo{};
         mInfo.open = ok;
         mInfo.error = ok ? L"" : FromUtf8(error);
         mInfo.fps = ok ? decoder.FrameRate() : 0;
         mInfo.duration = ok ? decoder.Duration() : 0;
         mFrame.clear();
         Notify(kMsgOpened);
         force = true;
      }
      if (!decoder.IsOpen())
         continue;

      const bool blank = target < 0;
      bool changed = force || blank != lastBlank;
      if (!blank)
         changed = decoder.Show(target) || changed;
      lastBlank = blank;
      if (!changed)
         continue;

      const AVFrame *frame = decoder.Frame();
      if (blank || !frame || displayW < 2 || displayH < 2) {
         std::lock_guard<std::mutex> lock(mMutex);
         mInfo.blank = true;
         Notify(kMsgFrameReady);
         continue;
      }

      // Fit inside the display area, keeping the aspect ratio.
      const double aspect = decoder.AspectRatio();
      int w = displayW;
      int h = int(w / aspect);
      if (h > displayH) {
         h = displayH;
         w = int(h * aspect);
      }
      w = std::max(w & ~1, 2);
      h = std::max(h, 2);

      sws = sws_getCachedContext(sws, frame->width, frame->height,
         AVPixelFormat(frame->format), w, h, AV_PIX_FMT_BGRA,
         SWS_BILINEAR, nullptr, nullptr, nullptr);
      if (!sws)
         continue;
      scaled.resize(size_t(w) * h * 4);
      uint8_t *dst[4] = { scaled.data(), nullptr, nullptr, nullptr };
      int dstStride[4] = { w * 4, 0, 0, 0 };
      sws_scale(sws, frame->data, frame->linesize, 0, frame->height, dst, dstStride);

      std::lock_guard<std::mutex> lock(mMutex);
      mFrame.swap(scaled);
      mFrameW = w;
      mFrameH = h;
      mInfo.blank = false;
      mInfo.frameTime = decoder.FrameTime();
      Notify(kMsgFrameReady);
   }
   sws_freeContext(sws);
}

} // namespace adr
