#include "GuideTrack.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libswresample/swresample.h>
}

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

namespace adr {
namespace {

std::string ToUtf8(const std::wstring &s)
{
   const int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0, nullptr, nullptr);
   std::string out(n, '\0');
   WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()), out.data(), n, nullptr, nullptr);
   return out;
}

std::wstring AvError(int code)
{
   char text[256] = {};
   av_strerror(code, text, sizeof(text));
   return std::wstring(text, text + std::strlen(text));
}

class WavWriter
{
public:
   ~WavWriter() { if (mFile) fclose(mFile); }
   bool Open(const std::wstring &path, uint32_t rate)
   {
      mFile = _wfopen(path.c_str(), L"wb");
      mRate = rate;
      return mFile && WriteHeader();
   }
   void Write(const int16_t *data, size_t n)
   {
      fwrite(data, 2, n, mFile);
      mSamples += n;
   }
   void Silence(size_t n)
   {
      static const int16_t zeros[4096] = {};
      while (n) {
         const size_t chunk = std::min(n, std::size(zeros));
         Write(zeros, chunk);
         n -= chunk;
      }
   }
   uint64_t Samples() const { return mSamples; }
   bool Close()
   {
      bool ok = fseek(mFile, 0, SEEK_SET) == 0 && WriteHeader() && !ferror(mFile);
      ok = fclose(mFile) == 0 && ok;
      mFile = nullptr;
      return ok;
   }

private:
   bool WriteHeader()
   {
      const uint32_t data = uint32_t(std::min<uint64_t>(mSamples * 2, 0xFFFFFF00ull));
      const uint32_t riff = data + 36, fmtSize = 16, rate = mRate, bytesPerSec = mRate * 2;
      const uint16_t pcm = 1, channels = 1, align = 2, bits = 16;
      return fwrite("RIFF", 1, 4, mFile) == 4 && fwrite(&riff, 4, 1, mFile) &&
             fwrite("WAVEfmt ", 1, 8, mFile) == 8 && fwrite(&fmtSize, 4, 1, mFile) &&
             fwrite(&pcm, 2, 1, mFile) && fwrite(&channels, 2, 1, mFile) &&
             fwrite(&rate, 4, 1, mFile) && fwrite(&bytesPerSec, 4, 1, mFile) &&
             fwrite(&align, 2, 1, mFile) && fwrite(&bits, 2, 1, mFile) &&
             fwrite("data", 1, 4, mFile) == 4 && fwrite(&data, 4, 1, mFile);
   }
   FILE *mFile = nullptr;
   uint32_t mRate = 0;
   uint64_t mSamples = 0;
};

struct Resources {
   AVFormatContext *format = nullptr;
   AVCodecContext *codec = nullptr;
   SwrContext *swr = nullptr;
   AVPacket *packet = av_packet_alloc();
   AVFrame *frame = av_frame_alloc();
   ~Resources()
   {
      av_frame_free(&frame);
      av_packet_free(&packet);
      swr_free(&swr);
      avcodec_free_context(&codec);
      avformat_close_input(&format);
   }
};

} // namespace

bool ExtractGuideAudio(const std::wstring &videoPath, const std::wstring &wavPath,
                       double trimStart, std::wstring &error)
{
   Resources res;
   int r = avformat_open_input(&res.format, ToUtf8(videoPath).c_str(), nullptr, nullptr);
   if (r < 0) {
      error = L"Could not open the video: " + AvError(r);
      return false;
   }
   avformat_find_stream_info(res.format, nullptr);

   const AVCodec *decoder = nullptr;
   const int audio = av_find_best_stream(res.format, AVMEDIA_TYPE_AUDIO, -1, -1, &decoder, 0);
   if (audio < 0 || !decoder) {
      error = L"This video has no audio track.";
      return false;
   }
   // Time 0 of the picture is the video stream's first timestamp.
   double videoStart = 0;
   const int video = av_find_best_stream(res.format, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
   if (video >= 0) {
      const AVStream *vs = res.format->streams[video];
      if (vs->start_time != AV_NOPTS_VALUE)
         videoStart = vs->start_time * av_q2d(vs->time_base);
   }
   const AVStream *as = res.format->streams[audio];
   const double audioTimeBase = av_q2d(as->time_base);
   for (unsigned i = 0; i < res.format->nb_streams; ++i)
      if (int(i) != audio)
         res.format->streams[i]->discard = AVDISCARD_ALL;

   res.codec = avcodec_alloc_context3(decoder);
   avcodec_parameters_to_context(res.codec, as->codecpar);
   if ((r = avcodec_open2(res.codec, decoder, nullptr)) < 0) {
      error = L"Could not decode the audio: " + AvError(r);
      return false;
   }
   const int rate = res.codec->sample_rate;
   AVChannelLayout mono;
   av_channel_layout_default(&mono, 1);
   if (rate <= 0 ||
       swr_alloc_set_opts2(&res.swr, &mono, AV_SAMPLE_FMT_S16, rate, &res.codec->ch_layout,
                           res.codec->sample_fmt, rate, 0, nullptr) < 0 ||
       swr_init(res.swr) < 0) {
      error = L"Unsupported audio format.";
      return false;
   }

   WavWriter wav;
   if (!wav.Open(wavPath, uint32_t(rate))) {
      error = L"Could not create " + wavPath;
      return false;
   }

   // Output sample index (0 = video time trimStart) of the next converted sample.
   long long next = LLONG_MIN;
   std::vector<int16_t> buffer;
   auto convert = [&](const AVFrame *in) {
      if (next == LLONG_MIN) {
         if (!in)
            return;
         const int64_t pts = in->best_effort_timestamp;
         const double t = pts != AV_NOPTS_VALUE ? pts * audioTimeBase
            : (as->start_time != AV_NOPTS_VALUE ? as->start_time * audioTimeBase : 0.0);
         next = std::llround((t - videoStart - trimStart) * rate);
      }
      const int inCount = in ? in->nb_samples : 0;
      const int capacity = swr_get_out_samples(res.swr, inCount);
      if (capacity <= 0)
         return;
      buffer.resize(capacity);
      uint8_t *out = reinterpret_cast<uint8_t *>(buffer.data());
      const int n = swr_convert(res.swr, &out, capacity,
         in ? const_cast<const uint8_t **>(in->extended_data) : nullptr, inCount);
      if (n <= 0)
         return;
      const long long first = next;
      next += n;
      const long long skip = first < 0 ? std::min<long long>(-first, n) : 0;
      if (skip >= n)
         return;
      const long long position = first + skip;
      if (position > (long long)wav.Samples()) // audio starts after the picture
         wav.Silence(size_t(position - wav.Samples()));
      wav.Write(buffer.data() + skip, size_t(n - skip));
   };

   while (av_read_frame(res.format, res.packet) >= 0) {
      if (res.packet->stream_index == audio && avcodec_send_packet(res.codec, res.packet) >= 0)
         while (avcodec_receive_frame(res.codec, res.frame) >= 0) {
            convert(res.frame);
            av_frame_unref(res.frame);
         }
      av_packet_unref(res.packet);
   }
   avcodec_send_packet(res.codec, nullptr);
   while (avcodec_receive_frame(res.codec, res.frame) >= 0) {
      convert(res.frame);
      av_frame_unref(res.frame);
   }
   convert(nullptr); // flush the resampler

   const bool empty = wav.Samples() == 0;
   if (!wav.Close()) {
      error = L"Could not finish writing " + wavPath;
      return false;
   }
   if (empty) {
      error = L"No audio could be decoded from this video.";
      DeleteFileW(wavPath.c_str());
      return false;
   }
   return true;
}

} // namespace adr
