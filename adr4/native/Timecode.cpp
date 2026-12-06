#include "Timecode.h"

#include <cmath>
#include <cstdio>
#include <iterator>

namespace adr {
namespace {

const TimecodeRate kRates[] = {
   { L"23.976", 24000.0 / 1001.0, 24, false },
   { L"24", 24.0, 24, false },
   { L"25", 25.0, 25, false },
   { L"29.97 NDF", 30000.0 / 1001.0, 30, false },
   { L"29.97 DF", 30000.0 / 1001.0, 30, true },
   { L"30", 30.0, 30, false },
   { L"48", 48.0, 48, false },
   { L"50", 50.0, 50, false },
   { L"59.94 NDF", 60000.0 / 1001.0, 60, false },
   { L"59.94 DF", 60000.0 / 1001.0, 60, true },
   { L"60", 60.0, 60, false },
};

// Frame numbers skipped at the start of each minute (except every tenth).
int DroppedPerMinute(const TimecodeRate &rate)
{
   return rate.dropFrame ? rate.base / 15 : 0; // 2 at 29.97, 4 at 59.94
}

} // namespace

int TimecodeRateCount()
{
   return int(std::size(kRates));
}

const TimecodeRate &TimecodeRateAt(int index)
{
   return kRates[index];
}

int RateForFps(double fps)
{
   int best = 1;
   double bestDiff = 1e9;
   for (int i = 0; i < TimecodeRateCount(); ++i) {
      if (kRates[i].dropFrame)
         continue;
      const double diff = std::fabs(kRates[i].fps - fps);
      if (diff < bestDiff) {
         bestDiff = diff;
         best = i;
      }
   }
   return best;
}

std::wstring FramesToTimecode(long long frames, const TimecodeRate &rate)
{
   const bool negative = frames < 0;
   long long n = negative ? -frames : frames;
   const int drop = DroppedPerMinute(rate);
   if (drop) {
      const long long per10Minutes = rate.base * 600LL - drop * 9LL;
      const long long perMinute = rate.base * 60LL - drop;
      const long long tens = n / per10Minutes, rest = n % per10Minutes;
      n += drop * 9LL * tens;
      if (rest > drop)
         n += drop * ((rest - drop) / perMinute);
   }
   const long long ff = n % rate.base;
   const long long totalSeconds = n / rate.base;
   wchar_t text[48];
   swprintf(text, 48, L"%s%02lld:%02lld:%02lld%c%02lld", negative ? L"-" : L"",
            totalSeconds / 3600, (totalSeconds / 60) % 60, totalSeconds % 60,
            drop ? L';' : L':', ff);
   return text;
}

bool TimecodeToFrames(const std::wstring &text, const TimecodeRate &rate, long long &frames)
{
   long long parts[4] = {};
   int count = 0;
   bool negative = false, digits = false, started = false;
   for (wchar_t c : text) {
      if (c == L' ' || c == L'\t') {
         continue;
      }
      if (c == L'-' && !started) {
         negative = true;
         started = true;
         continue;
      }
      started = true;
      if (c >= L'0' && c <= L'9') {
         if (count >= 4)
            return false;
         parts[count] = parts[count] * 10 + (c - L'0');
         if (parts[count] > 100000)
            return false;
         digits = true;
      }
      else if (c == L':' || c == L';' || c == L'.' || c == L',') {
         if (!digits || ++count >= 4)
            return false;
         digits = false;
      }
      else
         return false;
   }
   if (!digits || count != 3)
      return false;

   const long long h = parts[0], m = parts[1], s = parts[2], f = parts[3];
   if (m >= 60 || s >= 60 || f >= rate.base)
      return false;
   long long n = (h * 3600 + m * 60 + s) * rate.base + f;
   if (const int drop = DroppedPerMinute(rate)) {
      const long long minutes = h * 60 + m;
      n -= drop * (minutes - minutes / 10);
   }
   frames = negative ? -n : n;
   return true;
}

} // namespace adr
