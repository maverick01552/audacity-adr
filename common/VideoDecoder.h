#pragma once

#include <cstdint>
#include <string>

struct AVFormatContext;
struct AVCodecContext;
struct AVFrame;
struct AVPacket;

// Frame-accurate random access to one video stream.
// Show(t) makes the current frame the one on screen at time t (seconds from
// the start of the video). Moving forward a little decodes sequentially, so
// normal playback costs about one decode per frame; jumping back or far
// ahead seeks to the previous keyframe and decodes forward to t.
class VideoDecoder
{
public:
   VideoDecoder();
   ~VideoDecoder();
   VideoDecoder(const VideoDecoder &) = delete;
   VideoDecoder &operator=(const VideoDecoder &) = delete;

   bool Open(const std::string &utf8Path, std::string &error);
   void Close();
   bool IsOpen() const { return mFormat != nullptr; }

   //! Returns true if the current frame changed.
   bool Show(double t);

   //! Current frame, or null if nothing has been decoded yet.
   const AVFrame *Frame() const;
   double FrameTime() const { return mCurTime; }

   double FrameRate() const { return mFps; }
   double Duration() const { return mDuration; }
   //! Display aspect ratio (width / height), including pixel aspect.
   double AspectRatio() const { return mAspect; }

private:
   bool DecodeInto(AVFrame *frame);
   double TimeOf(const AVFrame *frame) const;
   void Advance(double t);
   void HardSeek(double t);

   AVFormatContext *mFormat = nullptr;
   AVCodecContext *mCodec = nullptr;
   AVPacket *mPacket = nullptr;
   AVFrame *mCur = nullptr;
   AVFrame *mNext = nullptr;   // one-frame lookahead
   int mStream = -1;
   double mTimeBase = 0;
   int64_t mStartPts = 0;
   double mFps = 25;
   double mDuration = 0;
   double mAspect = 16.0 / 9.0;

   bool mHaveCur = false;
   bool mHaveNext = false;
   double mCurTime = 0;
   double mNextTime = 0;
   bool mDraining = false;
};
