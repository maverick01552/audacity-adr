#pragma once

// ADR cue beeps: short 1 kHz tones, played as one sound so the gaps between
// beeps are sample-accurate.

#include <cstdint>
#include <vector>

namespace adr {

class Beeper
{
public:
   ~Beeper();
   //! Plays beeps starting at the given times from now (seconds; a beep that
   //! started slightly in the past plays its remainder).
   void Play(const std::vector<double> &starts, double length);
   void Stop();

private:
   std::vector<uint8_t> mWav; // must stay alive while it plays
};

} // namespace adr
