#pragma once

// Decodes video on a background thread so Audacity's UI never waits on
// FFmpeg. The GUI thread posts the wanted time; the worker always jumps to
// the latest request, scales the frame to the display size and notifies the
// window with a message.

#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace adr {

constexpr unsigned kMsgFrameReady = 0x8000 + 1; // WM_APP + 1
constexpr unsigned kMsgOpened = 0x8000 + 2;     // WM_APP + 2

struct VideoInfo {
   bool open = false;
   std::wstring error;
   double fps = 0;
   double duration = 0;
   double frameTime = 0;
   bool blank = true;   // before the start of the video
};

class FrameWorker
{
public:
   FrameWorker();
   ~FrameWorker();

   //! Window (HWND) that receives kMsgFrameReady / kMsgOpened.
   void SetNotifyWindow(void *hwnd);
   void Open(const std::wstring &path);
   //! Time in the video, in seconds; negative shows black.
   void Show(double videoTime);
   void SetDisplaySize(int width, int height);

   VideoInfo Info();
   //! Calls paint with the latest frame (BGRA, top-down) under the lock.
   void WithFrame(const std::function<void(const uint8_t *bgra, int w, int h)> &paint);

private:
   void Run();
   void Notify(unsigned message);

   std::mutex mMutex;
   std::condition_variable mWake;
   std::thread mThread;
   bool mQuit = false;

   // Requests (GUI -> worker)
   bool mOpenPending = false;
   std::wstring mOpenPath;
   bool mTargetDirty = false;
   double mTarget = -1;
   bool mSizeDirty = false;
   int mDisplayW = 0, mDisplayH = 0;

   // Results (worker -> GUI)
   void *mHwnd = nullptr;
   VideoInfo mInfo;
   std::vector<uint8_t> mFrame;
   int mFrameW = 0, mFrameH = 0;
   bool mFramePosted = false;
};

} // namespace adr
