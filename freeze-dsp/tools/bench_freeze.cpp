// Real-time safety benchmark: measures per-block processing time and reports
// spikes. A dropout on a 128-sample buffer at 48 kHz happens when one block
// takes longer than ~2.67 ms.

#include "freeze/FreezeEngine.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace
{
constexpr double kPi = 3.14159265358979323846;

icecrystal::Mode parseMode (const std::string& s)
{
  if (s == "classic-latch") return icecrystal::Mode::ClassicLatch;
  if (s == "pico-moment") return icecrystal::Mode::PicoMoment;
  if (s == "pico-auto") return icecrystal::Mode::PicoAuto;
  return icecrystal::Mode::PicoLatch;
}

icecrystal::Character parseCharacter (const std::string& s)
{
  if (s == "diffuse") return icecrystal::Character::Diffuse;
  if (s == "synth") return icecrystal::Character::Synth;
  if (s == "spectral") return icecrystal::Character::Spectral;
  return icecrystal::Character::Note;
}
} // namespace

int main (int argc, char** argv)
{
  std::string modeName = "pico-latch";
  std::string characterName = "note";
  float loopLen = 0.35f;
  double seconds = 20.0;
  bool autoTrigger = false;

  for (int i = 1; i < argc; ++i)
  {
    const std::string a = argv[i];
    auto next = [&] () -> const char* { return i + 1 < argc ? argv[++i] : ""; };
    if (a == "--mode") modeName = next();
    else if (a == "--character") characterName = next();
    else if (a == "--loop") loopLen = (float) std::atof (next());
    else if (a == "--seconds") seconds = std::atof (next());
    else if (a == "--auto") autoTrigger = true;
  }

  constexpr double sr = 48000.0;
  constexpr int block = 128;
  const int total = (int) (seconds * sr);

  icecrystal::FreezeEngine engine;
  icecrystal::FreezeParams p;
  p.dry = 1.0f;
  p.effect = 0.8f;
  p.speedLayer = 0.5f;
  p.loopLengthSec = loopLen;
  p.diffusion = 0.25f;
  p.motion = 0.15f;
  p.character = parseCharacter (characterName);
  engine.prepare (sr, block, 2);
  engine.setMode (parseMode (modeName));
  engine.setParams (p);
  engine.reserveLoopCapacity (std::max (2.0, (double) loopLen + 0.5));

  std::vector<float> l ((size_t) block, 0.0f);
  std::vector<float> r ((size_t) block, 0.0f);
  float* ch[2] = { l.data(), r.data() };

  std::vector<double> times;
  times.reserve ((size_t) (total / block) + 4);
  double worst = 0.0;
  double worstAt = 0.0;
  int worstBlock = -1;

  int sample = 0;
  int blockIndex = 0;
  bool frozen = false;
  while (sample < total)
  {
    // A sustained tone with a small vibrato; the freeze captures a stable
    // window in the middle.
    for (int i = 0; i < block; ++i)
    {
      const double t = (double) (sample + i) / sr;
      const double vib = 1.0 + 0.004 * std::sin (2.0 * kPi * 5.0 * t);
      const float v = 0.20f * (float) (std::sin (2.0 * kPi * 220.0 * vib * t)
                                       + 0.4 * std::sin (2.0 * kPi * 440.0 * vib * t));
      l[(size_t) i] = v;
      r[(size_t) i] = v;
    }

    if (! frozen && sample > (int) (2.0 * sr))
    {
      engine.setFootswitch (true);
      frozen = true;
    }

    const auto t0 = std::chrono::steady_clock::now();
    engine.process (ch, block);
    const auto t1 = std::chrono::steady_clock::now();
    const double ms = std::chrono::duration<double, std::milli> (t1 - t0).count();
    times.push_back (ms);
    if (ms > worst)
    {
      worst = ms;
      worstAt = (double) sample / sr;
      worstBlock = blockIndex;
    }

    sample += block;
    ++blockIndex;

    if (autoTrigger && sample % (int) (0.5 * sr) == 0)
    {
      engine.setFootswitch (! engine.isActive());
    }
  }

  std::sort (times.begin(), times.end());
  auto pct = [&] (double q) {
    const size_t i = std::min (times.size() - 1, (size_t) (q * (double) times.size()));
    return times[i];
  };

  std::printf ("mode=%s character=%s loop=%.3fs blocks=%zu\n",
               modeName.c_str(), characterName.c_str(), loopLen, times.size());
  std::printf ("  p50=%.4f ms  p99=%.4f ms  p99.9=%.4f ms  max=%.4f ms @ %.2fs (block %d)\n",
               pct (0.50), pct (0.99), pct (0.999), worst, worstAt, worstBlock);
  std::printf ("  blocks over 2.67 ms (dropout threshold): %d\n",
               (int) std::count_if (times.begin(), times.end(),
                                    [] (double t) { return t > 2.67; }));
  return 0;
}
