// Checks VideoDecoder lands on the right frame for any time t:
// the shown frame must be floor(t * fps) (the frame on screen at t).
// Build and run: mod-adr\decoder-test\run-decoder-test.cmd
#include "../VideoDecoder.h"

#include <cmath>
#include <cstdio>
#include <vector>

int main(int argc, char **argv)
{
   if (argc < 2) {
      std::printf("usage: DecoderTest <video>\n");
      return 2;
   }
   VideoDecoder decoder;
   std::string error;
   if (!decoder.Open(argv[1], error)) {
      std::printf("open failed: %s\n", error.c_str());
      return 1;
   }
   const double fps = decoder.FrameRate();
   std::printf("fps %.3f  duration %.3f\n", fps, decoder.Duration());

   std::vector<double> times;
   for (double t = 0; t < 3; t += 1.0 / 60) times.push_back(t); // play
   times.insert(times.end(), { 2.5, 0.1, 9.99, 10.0, 4.02, 4.0, 3.99,
                                15.7, 15.65, 1.0 / 24, 0.0, 19.9, 7.5 });
   for (double t = 12; t < 13; t += 0.37) times.push_back(t);        // jumpy

   int failures = 0;
   for (double t : times) {
      decoder.Show(t);
      const long want = long(std::floor(t * fps + 1e-6));
      const long got = std::lround(decoder.FrameTime() * fps);
      // Containers like MKV store times in whole milliseconds, so a frame
      // can start up to 1 ms before its ideal time. That is still correct.
      const bool containerRounding =
         got == want + 1 && (got / fps) - t < 0.001;
      if (want != got && !containerRounding) {
         ++failures;
         std::printf("FAIL t=%.4f want frame %ld got %ld\n", t, want, got);
      }
   }
   std::printf("%zu checks, %d failures\n", times.size(), failures);
   return failures ? 1 : 0;
}
