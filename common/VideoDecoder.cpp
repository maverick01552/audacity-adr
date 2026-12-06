#include "VideoDecoder.h"

#include <algorithm>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
}

namespace {
// Forward jumps shorter than this are decoded through instead of seeking.
constexpr double kMaxForwardDecode = 2.0;
// Times within this of a frame's start count as inside that frame, so
// rounding (0.2499999 vs 0.25) doesn't show the previous frame.
constexpr double kEpsilon = 1e-6;
}

VideoDecoder::VideoDecoder() = default;

VideoDecoder::~VideoDecoder()
{
   Close();
}

bool VideoDecoder::Open(const std::string &utf8Path, std::string &error)
{
   Close();

   if (avformat_open_input(&mFormat, utf8Path.c_str(), nullptr, nullptr) < 0) {
      error = "Could not open the file.";
      return false;
   }
   if (avformat_find_stream_info(mFormat, nullptr) < 0) {
      error = "Could not read the file's stream information.";
      Close();
      return false;
   }

   const AVCodec *codec = nullptr;
   mStream = av_find_best_stream(mFormat, AVMEDIA_TYPE_VIDEO, -1, -1, &codec, 0);
   if (mStream < 0 || !codec) {
      error = "The file has no video stream FFmpeg can decode.";
      Close();
      return false;
   }

   AVStream *stream = mFormat->streams[mStream];
   mCodec = avcodec_alloc_context3(codec);
   avcodec_parameters_to_context(mCodec, stream->codecpar);
   mCodec->thread_count = 0; // let FFmpeg pick
   if (avcodec_open2(mCodec, codec, nullptr) < 0) {
      error = "Could not open the video decoder.";
      Close();
      return false;
   }

   mTimeBase = av_q2d(stream->time_base);
   mStartPts = stream->start_time != AV_NOPTS_VALUE ? stream->start_time : 0;

   AVRational rate = av_guess_frame_rate(mFormat, stream, nullptr);
   mFps = (rate.num > 0 && rate.den > 0) ? av_q2d(rate) : 25.0;

   mDuration = mFormat->duration != AV_NOPTS_VALUE
      ? mFormat->duration / double(AV_TIME_BASE) : 0.0;

   AVRational sar = av_guess_sample_aspect_ratio(mFormat, stream, nullptr);
   double pixelAspect = (sar.num > 0 && sar.den > 0) ? av_q2d(sar) : 1.0;
   if (mCodec->height > 0)
      mAspect = mCodec->width * pixelAspect / mCodec->height;

   mPacket = av_packet_alloc();
   mCur = av_frame_alloc();
   mNext = av_frame_alloc();

   HardSeek(0);
   return true;
}

void VideoDecoder::Close()
{
   av_frame_free(&mCur);
   av_frame_free(&mNext);
   av_packet_free(&mPacket);
   avcodec_free_context(&mCodec);
   avformat_close_input(&mFormat);
   mStream = -1;
   mHaveCur = mHaveNext = mDraining = false;
}

const AVFrame *VideoDecoder::Frame() const
{
   return mHaveCur ? mCur : nullptr;
}

bool VideoDecoder::Show(double t)
{
   if (!IsOpen())
      return false;

   if (mHaveCur && t + kEpsilon >= mCurTime) {
      // Still inside the current frame (or past the last one)?
      if (!mHaveNext || t + kEpsilon < mNextTime)
         return false;
      if (t - mCurTime < kMaxForwardDecode) {
         Advance(t);
         return true;
      }
   }
   HardSeek(t);
   return true;
}

bool VideoDecoder::DecodeInto(AVFrame *frame)
{
   av_frame_unref(frame);
   while (true) {
      int r = avcodec_receive_frame(mCodec, frame);
      if (r == 0)
         return true;
      if (r != AVERROR(EAGAIN) || mDraining)
         return false; // end of stream or error

      r = av_read_frame(mFormat, mPacket);
      if (r < 0) {
         // End of file: flush out the frames still inside the decoder.
         avcodec_send_packet(mCodec, nullptr);
         mDraining = true;
         continue;
      }
      if (mPacket->stream_index == mStream)
         avcodec_send_packet(mCodec, mPacket);
      av_packet_unref(mPacket);
   }
}

double VideoDecoder::TimeOf(const AVFrame *frame) const
{
   int64_t pts = frame->best_effort_timestamp;
   if (pts == AV_NOPTS_VALUE)
      pts = frame->pts;
   if (pts == AV_NOPTS_VALUE)
      return mCurTime;
   return (pts - mStartPts) * mTimeBase;
}

void VideoDecoder::Advance(double t)
{
   while (mHaveNext && mNextTime <= t + kEpsilon) {
      av_frame_unref(mCur);
      av_frame_move_ref(mCur, mNext);
      mCurTime = mNextTime;
      mHaveNext = DecodeInto(mNext);
      if (mHaveNext)
         mNextTime = TimeOf(mNext);
   }
}

void VideoDecoder::HardSeek(double t)
{
   // Seeking goes by decode order, so with B-frames the keyframe found can be
   // shown slightly after t. If so, seek further back and decode forward.
   double back = 0;
   for (int attempt = 0; attempt < 8; ++attempt) {
      const double seekTime = std::max(0.0, t - back);
      av_seek_frame(mFormat, mStream,
         mStartPts + int64_t(seekTime / mTimeBase), AVSEEK_FLAG_BACKWARD);
      avcodec_flush_buffers(mCodec);
      mDraining = false;

      mHaveCur = DecodeInto(mCur);
      mHaveNext = false;
      if (!mHaveCur)
         return;
      mCurTime = TimeOf(mCur);
      mHaveNext = DecodeInto(mNext);
      if (mHaveNext)
         mNextTime = TimeOf(mNext);

      if (mCurTime <= t + kEpsilon || seekTime <= 0)
         break;
      back = back == 0 ? 1.0 : back * 2;
   }
   Advance(t);
}
