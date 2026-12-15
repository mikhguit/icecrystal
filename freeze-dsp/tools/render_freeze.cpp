#include "freeze/FreezeEngine.h"
#include "wav_io.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace
{
constexpr double kPi = 3.14159265358979323846;

icecrystal::Mode parseMode (const std::string& s)
{
  if (s == "classic-fast")
    return icecrystal::Mode::ClassicFast;
  if (s == "classic-slow")
    return icecrystal::Mode::ClassicSlow;
  if (s == "classic-latch")
    return icecrystal::Mode::ClassicLatch;
  if (s == "pico-moment")
    return icecrystal::Mode::PicoMoment;
  if (s == "pico-auto")
    return icecrystal::Mode::PicoAuto;
  return icecrystal::Mode::PicoLatch;
}

void addChord (std::vector<float>& l, std::vector<float>& r, int sr, double startSec, double durSec,
               double f0, double f1, double f2, float amp)
{
  const int start = (int) std::lround (startSec * sr);
  const int n = (int) std::lround (durSec * sr);
  for (int i = 0; i < n && start + i < (int) l.size(); ++i)
  {
    const double t = (double) i / sr;
    const double fadeIn = std::min (1.0, (double) i / (0.010 * sr));
    const double fadeOut = std::min (1.0, (double) (n - i) / (0.050 * sr));
    const double env = std::exp (-0.20 * t) * fadeIn * fadeOut;
    double v = std::sin (2.0 * kPi * f0 * t) + std::sin (2.0 * kPi * f1 * t) + std::sin (2.0 * kPi * f2 * t);
    v *= amp * env / 3.0;
    l[(size_t) (start + i)] += (float) v;
    r[(size_t) (start + i)] += (float) v;
  }
}

} // namespace

int main (int argc, char** argv)
{
  std::string modeName = "pico-latch";
  std::string outPath = "freeze_demo.wav";
  double freezeAt = 1.8;
  double releaseAt = 7.0;
  float speed = 0.6f;
  float gliss = 0.0f;
  float dry = 0.0f;
  float effect = 1.0f;
  float loopLen = 1.0f;
  float attack = 0.0f;
  float diffusion = 0.0f;
  float motion = 0.15f;
  std::string characterName = "note";
  double toneHz = 0.0;

  for (int i = 1; i < argc; ++i)
  {
    const std::string a = argv[i];
    auto next = [&]() -> const char* { return i + 1 < argc ? argv[++i] : ""; };
    if (a == "--mode") modeName = next();
    else if (a == "--out") outPath = next();
    else if (a == "--freeze") freezeAt = std::atof (next());
    else if (a == "--release") releaseAt = std::atof (next());
    else if (a == "--speed") speed = (float) std::atof (next());
    else if (a == "--gliss") gliss = (float) std::atof (next());
    else if (a == "--dry") dry = (float) std::atof (next());
    else if (a == "--effect") effect = (float) std::atof (next());
    else if (a == "--loop") loopLen = (float) std::atof (next());
    else if (a == "--attack") attack = (float) std::atof (next());
    else if (a == "--diffusion") diffusion = (float) std::atof (next());
    else if (a == "--motion") motion = (float) std::atof (next());
    else if (a == "--character") characterName = next();
    else if (a == "--tone") toneHz = std::atof (next());
  }

  const int sr = 48000;
  const double seconds = 8.0;
  const int total = (int) (seconds * sr);
  std::vector<float> left ((size_t) total, 0.0f);
  std::vector<float> right ((size_t) total, 0.0f);

  // A long sustained chord plus short attacks on top: the sustained part is
  // what a freeze normally captures; the attacks exercise Auto mode.
  if (toneHz > 0.0)
  {
    // Monophonic tone with harmonics, for the Synth engine.
    addChord (left, right, sr, 0.8, 5.2, toneHz, toneHz * 2.0, toneHz * 3.0, 0.45f);
  }
  else
  {
    addChord (left, right, sr, 0.8, 5.2, 220.0, 277.18, 329.63, 0.45f);
    addChord (left, right, sr, 2.2, 0.25, 440.0, 554.37, 659.25, 0.30f);
    addChord (left, right, sr, 3.2, 0.25, 392.0, 493.88, 587.33, 0.30f);
    addChord (left, right, sr, 4.2, 0.25, 349.23, 440.0, 523.25, 0.30f);
  }

  icecrystal::FreezeEngine engine;
  icecrystal::FreezeParams p;
  p.dry = dry;
  p.effect = effect;
  p.speedLayer = speed;
  p.gliss = gliss;
  p.loopLengthSec = loopLen;
  p.attack = attack;
  p.diffusion = diffusion;
  p.motion = motion;
  if (characterName == "diffuse")
    p.character = icecrystal::Character::Diffuse;
  else if (characterName == "synth")
    p.character = icecrystal::Character::Synth;
  else if (characterName == "spectral")
    p.character = icecrystal::Character::Spectral;
  p.bypass = icecrystal::BypassMode::Digital;
  engine.prepare (sr, 512, 2);
  engine.setMode (parseMode (modeName));
  engine.setParams (p);

  const bool autoMode = (modeName == "pico-auto");
  const double effectiveRelease = autoMode ? 1.9 : releaseAt;
  int maxActive = 0;
  bool pressed = false;
  bool released = false;
  for (int pos = 0; pos < total; pos += 64)
  {
    const int n = std::min (64, total - pos);
    const double t = (double) pos / sr;

    if (! pressed && t >= freezeAt)
    {
      engine.setFootswitch (true);
      pressed = true;
      std::printf ("freeze at %.3f s, mode %s\n", t, modeName.c_str());
    }
    if (! released && t >= effectiveRelease)
    {
      engine.setFootswitch (false);
      released = true;
      std::printf ("release at %.3f s\n", t);
    }

    float* ch[2] = { left.data() + pos, right.data() + pos };
    engine.process (ch, n);
    maxActive = std::max (maxActive, engine.activeVoices());
  }

  double peak = 0.0;
  double rms = 0.0;
  for (int i = 0; i < total; ++i)
  {
    peak = std::max (peak, (double) std::fabs (left[(size_t) i]));
    rms += (double) left[(size_t) i] * left[(size_t) i];
  }
  rms = std::sqrt (rms / total);

  if (! wav::write16 (outPath, { left, right }, sr))
  {
    std::fprintf (stderr, "failed to write %s\n", outPath.c_str());
    return 1;
  }

  std::printf ("wrote %s: %.2f s, peak %.3f, rms %.3f, active voices %d, max active %d\n",
               outPath.c_str(), seconds, peak, rms, engine.activeVoices(), maxActive);
  return 0;
}
