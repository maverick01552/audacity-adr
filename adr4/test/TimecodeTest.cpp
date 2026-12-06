#include "../native/Timecode.h"
#include <cstdio>
using namespace adr;
int fails = 0;
void Expect(long long f, int rate, const wchar_t *want) {
   auto got = FramesToTimecode(f, TimecodeRateAt(rate));
   if (got != want) { ++fails; wprintf(L"FAIL %lld @%s: got %s want %s\n", f, TimecodeRateAt(rate).name, got.c_str(), want); }
}
int main() {
   // 29.97 DF (index 4): known reference points
   Expect(0, 4, L"00:00:00;00");
   Expect(1799, 4, L"00:00:59;29");
   Expect(1800, 4, L"00:01:00;02");
   Expect(17982, 4, L"00:10:00;00");
   Expect(107892, 4, L"01:00:00;00");
   // 59.94 DF (index 9)
   Expect(3600, 9, L"00:01:00;04");
   Expect(215784, 9, L"01:00:00;00");
   // NDF
   Expect(86400, 1, L"01:00:00:00");
   Expect(-1, 1, L"-00:00:00:01");
   // Round trips for every rate
   for (int r = 0; r < TimecodeRateCount(); ++r)
      for (long long f = 0; f < 400000; f += 7) {
         long long back = -1;
         if (!TimecodeToFrames(FramesToTimecode(f, TimecodeRateAt(r)), TimecodeRateAt(r), back) || back != f) {
            ++fails; wprintf(L"FAIL roundtrip %lld @%s -> %lld\n", f, TimecodeRateAt(r).name, back); break;
         }
      }
   long long x;
   if (TimecodeToFrames(L"01:00:00", TimecodeRateAt(1), x)) { ++fails; wprintf(L"FAIL accepted 3 fields\n"); }
   if (TimecodeToFrames(L"00:00:00:24", TimecodeRateAt(1), x)) { ++fails; wprintf(L"FAIL accepted ff=24\n"); }
   wprintf(fails ? L"%d failures\n" : L"all passed\n", fails);
   return fails != 0;
}
