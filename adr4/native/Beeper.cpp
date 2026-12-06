#include "Beeper.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>

namespace adr {
namespace {
constexpr int kRate = 48000;
constexpr double kFrequency = 1000.0;
constexpr double kLevel = 0.5;   // -6 dBFS
constexpr double kFade = 0.003;  // seconds, avoids clicks

void Put32(uint8_t *p, uint32_t v) { std::memcpy(p, &v, 4); }
void Put16(uint8_t *p, uint16_t v) { std::memcpy(p, &v, 2); }
} // namespace

Beeper::~Beeper()
{
   Stop();
}

void Beeper::Stop()
{
   PlaySoundW(nullptr, nullptr, 0);
}

void Beeper::Play(const std::vector<double> &starts, double length)
{
   Stop(); // before touching the buffer it may be playing from
   double end = 0;
   for (double s : starts)
      end = std::max(end, s + length);
   if (end <= 0)
      return;

   const size_t count = size_t(std::ceil(end * kRate));
   mWav.assign(44 + count * 2, 0);
   uint8_t *h = mWav.data();
   std::memcpy(h, "RIFF", 4);
   Put32(h + 4, uint32_t(36 + count * 2));
   std::memcpy(h + 8, "WAVEfmt ", 8);
   Put32(h + 16, 16);
   Put16(h + 20, 1);              // PCM
   Put16(h + 22, 1);              // mono
   Put32(h + 24, kRate);
   Put32(h + 28, kRate * 2);
   Put16(h + 32, 2);
   Put16(h + 34, 16);
   std::memcpy(h + 36, "data", 4);
   Put32(h + 40, uint32_t(count * 2));

   auto *samples = reinterpret_cast<int16_t *>(h + 44);
   for (double start : starts) {
      const double first = std::max(0.0, std::ceil(start * kRate));
      const double last = std::min(double(count), (start + length) * kRate);
      for (size_t i = size_t(first); i < size_t(std::max(first, last)); ++i) {
         const double t = i / double(kRate) - start; // time within this beep
         const double envelope = std::min({ 1.0, t / kFade, (length - t) / kFade });
         const double value = kLevel * std::max(0.0, envelope) *
                              std::sin(2 * 3.14159265358979 * kFrequency * t);
         samples[i] = int16_t(std::lround(value * 32767));
      }
   }
   PlaySoundW(reinterpret_cast<LPCWSTR>(mWav.data()), nullptr,
              SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
}

} // namespace adr
