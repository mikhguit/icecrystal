#include "freeze/FreezeEngine.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace
{
int failures = 0;

#define CHECK(cond)                                                                 \
  do                                                                                \
  {                                                                                 \
    if (! (cond))                                                                   \
    {                                                                               \
      std::fprintf (stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);         \
      ++failures;                                                                   \
    }                                                                               \
  } while (0)

constexpr double kPi = 3.14159265358979323846;

struct Rig
{
  icecrystal::FreezeEngine engine;
  std::vector<float> left;
  std::vector<float> right;
  int sr = 48000;
  int pos = 0;

  Rig (int sampleRate, int seconds)
      : sr (sampleRate),
        left ((size_t) (sampleRate * seconds), 0.0f),
        right ((size_t) (sampleRate * seconds), 0.0f)
  {
    icecrystal::FreezeParams p;
    p.effect = 1.0f;
    p.dry = 0.0f;
    p.loopLengthSec = 0.5f;
    engine.prepare ((double) sampleRate, 512, 2);
    engine.setParams (p);
  }

  void fill (int start, int n, double freq, float amp)
  {
    for (int i = 0; i < n && start + i < (int) left.size(); ++i)
    {
      const float v = amp * (float) std::sin (2.0 * kPi * freq * (double) (start + i) / (double) sr);
      left[(size_t) (start + i)] = v;
      right[(size_t) (start + i)] = v;
    }
  }

  void fillSilence (int start, int n)
  {
    for (int i = 0; i < n && start + i < (int) left.size(); ++i)
    {
      left[(size_t) (start + i)] = 0.0f;
      right[(size_t) (start + i)] = 0.0f;
    }
  }

  void process (int n)
  {
    int done = 0;
    while (done < n)
    {
      const int block = std::min (64, n - done);
      float* ch[2] = { left.data() + pos + done, right.data() + pos + done };
      engine.process (ch, block);
      done += block;
    }
    pos += n;
  }

  float rms (int start, int n) const
  {
    double sum = 0.0;
    int count = 0;
    for (int i = 0; i < n && start + i < (int) left.size(); ++i)
    {
      const double l = left[(size_t) (start + i)];
      const double r = right[(size_t) (start + i)];
      sum += 0.5 * (l * l + r * r);
      ++count;
    }
    return count > 0 ? (float) std::sqrt (sum / count) : 0.0f;
  }

  float maxDelta (int start, int n) const
  {
    float m = 0.0f;
    for (int i = 1; i < n && start + i < (int) left.size(); ++i)
      m = std::max (m, std::fabs (left[(size_t) (start + i)] - left[(size_t) (start + i - 1)]));
    return m;
  }

  bool finite() const
  {
    for (size_t i = 0; i < left.size(); ++i)
      if (! std::isfinite (left[i]) || ! std::isfinite (right[i]))
        return false;
    return true;
  }
};

void testClassicLatch()
{
  Rig rig (48000, 6);
  rig.engine.setMode (icecrystal::Mode::ClassicLatch);
  rig.fill (0, 48000, 440.0, 0.3f);
  rig.process (48000); // fill the ring / live sound

  rig.engine.setFootswitch (true);
  rig.process (48000);
  CHECK (rig.engine.activeVoices() == 1);
  CHECK (rig.engine.isActive());
  CHECK (rig.finite());
  CHECK (rig.maxDelta (48000, 48000) < 0.5f);

  rig.process (2 * 48000);
  CHECK (rig.engine.activeVoices() == 1);
  CHECK (rig.rms (3 * 48000, 48000) > 0.05f);

  rig.engine.setFootswitch (false);
  rig.process (4800);
  CHECK (rig.engine.activeVoices() == 1); // latch keeps it

  // Double tap: second press within 350 ms.
  rig.engine.setFootswitch (true);
  rig.process (2400);
  rig.engine.setFootswitch (false);
  rig.process (2400);
  rig.engine.setFootswitch (true);
  rig.process (4800);
  CHECK (rig.engine.activeVoices() == 0);
}

void testClassicFast()
{
  Rig rig (48000, 4);
  rig.engine.setMode (icecrystal::Mode::ClassicFast);
  rig.fill (0, 48000, 330.0, 0.3f);
  rig.process (48000);

  rig.engine.setFootswitch (true);
  rig.process (24000);
  CHECK (rig.engine.activeVoices() == 1);
  const float held = rig.rms (24000, 12000);
  CHECK (held > 0.05f);

  rig.engine.setFootswitch (false);
  rig.process (2400);
  CHECK (rig.engine.activeVoices() == 0);
}

void testClassicSlow()
{
  Rig rig (48000, 5);
  rig.engine.setMode (icecrystal::Mode::ClassicSlow);
  icecrystal::FreezeParams p = rig.engine.getParams();
  p.classicFadePreset = 0; // 200 / 400 ms
  rig.engine.setParams (p);

  rig.fill (0, 48000, 220.0, 0.3f);
  rig.process (48000);

  rig.engine.setFootswitch (true);
  // Kill the dry input so the measurement hears only the wet envelope.
  rig.fillSilence (48000, 48000);
  rig.process (4800); // 100 ms: halfway through the 200 ms fade-in
  const float half = rig.rms (48000, 2400);
  rig.process (7200); // 250 ms total: fully faded in
  const float full = rig.rms (55200, 2400);
  CHECK (full > half);

  rig.engine.setFootswitch (false);
  rig.process (24000); // 500 ms: past the 400 ms fade-out
  CHECK (rig.engine.activeVoices() == 0);
  CHECK (rig.finite());
}

void testPicoLayers()
{
  Rig rig (48000, 8);
  rig.engine.setMode (icecrystal::Mode::PicoLatch);
  icecrystal::FreezeParams p = rig.engine.getParams();
  p.speedLayer = 1.0f;
  p.gliss = 0.0f;
  rig.engine.setParams (p);

  rig.fill (0, 48000, 300.0, 0.2f);
  rig.process (48000);

  for (int i = 0; i < 3; ++i)
  {
    rig.engine.setFootswitch (true);
    rig.process (4800);
    rig.engine.setFootswitch (false);
    rig.process (19200); // 400 ms: outside the 350 ms double-tap window
  }

  CHECK (rig.engine.activeVoices() == 3);
  CHECK (rig.finite());

  // Layer = 0 replaces previous layers.
  p.speedLayer = 0.0f;
  rig.engine.setParams (p);
  rig.engine.setFootswitch (true);
  rig.process (4800);
  rig.engine.setFootswitch (false);
  rig.process (48000);
  CHECK (rig.engine.activeVoices() == 1);
}

void testPicoMoment()
{
  Rig rig (48000, 4);
  rig.engine.setMode (icecrystal::Mode::PicoMoment);
  icecrystal::FreezeParams p = rig.engine.getParams();
  p.speedLayer = 0.5f;
  rig.engine.setParams (p);

  rig.fill (0, 48000, 440.0, 0.2f);
  rig.process (48000);

  rig.engine.setFootswitch (true);
  rig.process (12000);
  CHECK (rig.engine.activeVoices() == 1);

  rig.engine.setFootswitch (false);
  rig.process (48000);
  CHECK (rig.engine.activeVoices() == 0);
  CHECK (rig.finite());
}

void testPicoAuto()
{
  Rig rig (48000, 8);
  rig.engine.setMode (icecrystal::Mode::PicoAuto);
  icecrystal::FreezeParams p = rig.engine.getParams();
  p.speedLayer = 0.5f;
  rig.engine.setParams (p);

  rig.fillSilence (0, 48000);
  rig.process (48000);

  rig.engine.setFootswitch (true);
  rig.process (2400);
  rig.engine.setFootswitch (false);

  rig.fillSilence (48000, 48000);
  rig.process (48000);

  // A new note after silence must trigger an automatic freeze.
  rig.fill (96000, 24000, 440.0, 0.4f);
  rig.process (48000);
  CHECK (rig.engine.activeVoices() >= 1);
  CHECK (rig.finite());

  rig.process (96000);
  CHECK (rig.finite());
}


void testPicoSustain()
{
  Rig rig (48000, 5);
  rig.engine.setMode (icecrystal::Mode::PicoLatch);
  icecrystal::FreezeParams p = rig.engine.getParams();
  p.dry = 0.0f;
  p.effect = 1.0f;
  p.speedLayer = 1.0f;
  rig.engine.setParams (p);

  rig.fill (0, 48000, 440.0, 0.3f);
  rig.process (48000);
  rig.engine.setFootswitch (true);
  rig.process (4800);

  // Remove the input: only the frozen loop may remain.
  rig.fillSilence (52800, 3 * 48000);
  rig.process (3 * 48000);

  CHECK (rig.engine.activeVoices() == 1);
  CHECK (rig.rms (120000, 48000) > 0.01f);
  CHECK (rig.finite());
}


void testAttackSmoothing()
{
  Rig rig (48000, 5);
  rig.engine.setMode (icecrystal::Mode::PicoLatch);
  icecrystal::FreezeParams p = rig.engine.getParams();
  p.speedLayer = 1.0f;
  p.attack = 1.0f;
  p.agc = false;
  rig.engine.setParams (p);

  rig.fill (0, 2 * 48000, 440.0, 0.3f);
  rig.process (2 * 48000);
  rig.engine.setFootswitch (true);
  rig.fillSilence (2 * 48000, 2 * 48000);
  rig.process (2400); // first 50 ms after capture
  const float early = rig.rms (2 * 48000, 2400);
  rig.process (21600); // up to 500 ms after capture
  const float late = rig.rms (117600, 2400);
  CHECK (late > early * 1.5f);
  CHECK (rig.finite());
}

void testDiffusion()
{
  Rig rig (48000, 5);
  rig.engine.setMode (icecrystal::Mode::PicoLatch);
  icecrystal::FreezeParams p = rig.engine.getParams();
  p.diffusion = 0.7f;
  rig.engine.setParams (p);

  rig.fill (0, 48000, 330.0, 0.3f);
  rig.process (48000);
  rig.engine.setFootswitch (true);
  rig.process (24000);
  rig.engine.setFootswitch (false);
  rig.process (48000);
  CHECK (rig.engine.activeVoices() == 1);
  CHECK (rig.rms (96000, 4800) > 0.01f);
  CHECK (rig.finite());
}

void testPopLayer()
{
  Rig rig (48000, 8);
  rig.engine.setMode (icecrystal::Mode::PicoLatch);
  icecrystal::FreezeParams p = rig.engine.getParams();
  p.speedLayer = 1.0f;
  rig.engine.setParams (p);

  rig.fill (0, 48000, 300.0, 0.2f);
  rig.process (48000);

  for (int i = 0; i < 3; ++i)
  {
    rig.engine.setFootswitch (true);
    rig.process (4800);
    rig.engine.setFootswitch (false);
    rig.process (19200);
  }
  CHECK (rig.engine.activeVoices() == 3);

  CHECK (rig.engine.popLayer());
  rig.process (4800);
  CHECK (rig.engine.activeVoices() == 2);

  CHECK (rig.engine.popLayer());
  rig.process (4800);
  CHECK (rig.engine.activeVoices() == 1);

  CHECK (rig.engine.popLayer());
  rig.process (4800);
  CHECK (rig.engine.activeVoices() == 0);
  CHECK (rig.finite());
}


void testLoopLengths()
{
  for (const float len : { 0.05f, 2.0f, 60.0f })
  {
    Rig rig (48000, 5);
    rig.engine.setMode (icecrystal::Mode::ClassicLatch);
    icecrystal::FreezeParams p = rig.engine.getParams();
    p.loopLengthSec = len;
    rig.engine.setParams (p);

    rig.fill (0, 2 * 48000, 440.0, 0.25f);
    rig.process (2 * 48000);
    rig.engine.setFootswitch (true);
    rig.process (4800);
    CHECK (rig.engine.activeVoices() == 1);
    CHECK (rig.finite());
  }
}

void testLongCaptureIsChunked()
{
  // 6 s loop: the copy must be spread over blocks and the voice must stay
  // silent until it is complete, then sound.
  Rig rig (48000, 10);
  rig.engine.setMode (icecrystal::Mode::PicoLatch);
  icecrystal::FreezeParams p = rig.engine.getParams();
  p.loopLengthSec = 6.0f;
  p.autoTrim = false;
  p.attack = 0.0f;
  rig.engine.setParams (p);
  CHECK (rig.engine.reserveLoopCapacity (6.5));

  rig.fill (0, 6 * 48000, 220.0, 0.25f);
  rig.process (6 * 48000);
  rig.engine.setFootswitch (true);

  CHECK (rig.engine.activeVoices() == 1);
  CHECK (! rig.engine.isActive());  // silent while copying

  // 512 blocks of 64 samples = 0.68 s, far more than the copy needs.
  rig.fillSilence (6 * 48000, 2 * 48000);
  rig.process (2 * 48000);
  CHECK (rig.engine.isActive());
  CHECK (rig.rms (7 * 48000, 4800) > 0.01f);
  CHECK (rig.finite());
}

void testReserveShrinksAndGrows()
{
  Rig rig (48000, 10);
  rig.engine.setMode (icecrystal::Mode::PicoLatch);
  icecrystal::FreezeParams p = rig.engine.getParams();
  p.loopLengthSec = 6.0f;
  p.autoTrim = false;
  rig.engine.setParams (p);
  CHECK (rig.engine.reserveLoopCapacity (6.5));

  // A shorter reservation afterwards (a LOOP knob move) is accepted while
  // nothing is sounding, and the ring keeps working.
  CHECK (rig.engine.reserveLoopCapacity (2.5));
  p.loopLengthSec = 2.0f;
  rig.engine.setParams (p);
  rig.fill (0, 2 * 48000, 330.0, 0.25f);
  rig.process (2 * 48000);
  rig.engine.setFootswitch (true);
  rig.fillSilence (2 * 48000, 48000);
  rig.process (48000);
  CHECK (rig.engine.activeVoices() == 1);
  CHECK (rig.engine.isActive());
  CHECK (rig.finite());
}

void testGlissPortamento()
{
  Rig rig (48000, 6);
  rig.engine.setMode (icecrystal::Mode::PicoMoment);
  icecrystal::FreezeParams p = rig.engine.getParams();
  p.speedLayer = 0.3f;
  p.gliss = 1.0f;
  rig.engine.setParams (p);

  rig.fill (0, 48000, 220.0, 0.25f);
  rig.process (48000);
  rig.engine.setFootswitch (true);
  rig.process (4800);

  rig.fill (48000, 48000, 330.0, 0.25f);
  rig.process (48000);
  rig.engine.setFootswitch (true);
  rig.process (24000);

  CHECK (rig.engine.activeVoices() >= 1);
  CHECK (rig.finite());
}


void testDiffuseCharacter()
{
  Rig rig (48000, 6);
  rig.engine.setMode (icecrystal::Mode::PicoLatch);
  icecrystal::FreezeParams p = rig.engine.getParams();
  p.character = icecrystal::Character::Diffuse;
  p.speedLayer = 0.0f;
  rig.engine.setParams (p);

  rig.fill (0, 2 * 48000, 220.0, 0.25f);
  rig.process (2 * 48000);
  rig.engine.setFootswitch (true);
  rig.fillSilence (2 * 48000, 2 * 48000);
  rig.process (48000);

  CHECK (rig.engine.activeVoices() == 1);
  CHECK (rig.finite());
  CHECK (rig.rms (96000, 2400) > 0.01f);  // the network sustains

  rig.engine.setFootswitch (false);
  rig.process (24000);
  CHECK (rig.rms (120000, 2400) > 0.002f);  // and keeps a tail
  CHECK (rig.finite());
}

void testSynthCharacter()
{
  Rig rig (48000, 6);
  rig.engine.setMode (icecrystal::Mode::PicoLatch);
  icecrystal::FreezeParams p = rig.engine.getParams();
  p.character = icecrystal::Character::Synth;
  p.speedLayer = 0.0f;
  p.motion = 0.0f;
  rig.engine.setParams (p);

  rig.fill (0, 2 * 48000, 220.0, 0.25f);
  rig.process (2 * 48000);
  rig.engine.setFootswitch (true);
  rig.fillSilence (2 * 48000, 2 * 48000);
  rig.process (48000);

  CHECK (rig.engine.activeVoices() == 1);
  CHECK (rig.finite());

  // Resynthesis should be much steadier than a loop: compare the envelope of
  // two consecutive 50 ms windows 0.35 s apart.
  const float a = rig.rms (96000, 2400);
  const float b = rig.rms (96000 + 16800, 2400);
  CHECK (a > 0.01f);
  CHECK (std::fabs (a - b) < a * 0.35f);
}

void testSpectralCharacter()
{
  Rig rig (48000, 6);
  rig.engine.setMode (icecrystal::Mode::PicoLatch);
  icecrystal::FreezeParams p = rig.engine.getParams();
  p.character = icecrystal::Character::Spectral;
  p.speedLayer = 0.0f;
  rig.engine.setParams (p);

  rig.fill (0, 2 * 48000, 220.0, 0.25f);
  rig.process (2 * 48000);
  rig.engine.setFootswitch (true);
  rig.fillSilence (2 * 48000, 2 * 48000);
  rig.process (48000);

  CHECK (rig.engine.activeVoices() == 1);
  CHECK (rig.finite());
  CHECK (rig.rms (96000, 4800) > 0.01f);

  // Frozen spectrum: steady level, no loop-length periodicity.
  const float a = rig.rms (96000, 2400);
  const float b = rig.rms (96000 + 16800, 2400);
  CHECK (std::fabs (a - b) < std::max (a, b) * 0.5f);
}

void testSpectralOnChord()
{
  // The spectral character does not need a pitch: a chord must work.
  Rig rig (48000, 6);
  rig.engine.setMode (icecrystal::Mode::PicoLatch);
  icecrystal::FreezeParams p = rig.engine.getParams();
  p.character = icecrystal::Character::Spectral;
  p.speedLayer = 0.0f;
  rig.engine.setParams (p);

  for (int i = 0; i < 2 * 48000; ++i)
  {
    const double t = (double) i / 48000.0;
    const float v = 0.12f * (float) (std::sin (2.0 * kPi * 220.0 * t)
                                     + std::sin (2.0 * kPi * 277.18 * t)
                                     + std::sin (2.0 * kPi * 329.63 * t));
    rig.left[(size_t) i] = v;
    rig.right[(size_t) i] = v;
  }
  rig.process (2 * 48000);
  rig.engine.setFootswitch (true);
  rig.fillSilence (2 * 48000, 48000);
  rig.process (48000);

  CHECK (rig.engine.activeVoices() == 1);
  CHECK (rig.rms (96000, 4800) > 0.01f);
  CHECK (rig.finite());
}

void testSynthFallsBackOnChord()
{
  Rig rig (48000, 5);
  rig.engine.setMode (icecrystal::Mode::PicoLatch);
  icecrystal::FreezeParams p = rig.engine.getParams();
  p.character = icecrystal::Character::Synth;
  rig.engine.setParams (p);

  // Three unrelated partials: no stable fundamental, so the engine must keep
  // the loop instead of going silent.
  for (int i = 0; i < 2 * 48000; ++i)
  {
    const double t = (double) i / 48000.0;
    const float v = 0.12f * (float) (std::sin (2.0 * kPi * 220.0 * t)
                                     + std::sin (2.0 * kPi * 277.18 * t)
                                     + std::sin (2.0 * kPi * 329.63 * t));
    rig.left[(size_t) i] = v;
    rig.right[(size_t) i] = v;
  }
  rig.process (2 * 48000);
  rig.engine.setFootswitch (true);
  rig.fillSilence (2 * 48000, 48000);
  rig.process (48000);

  CHECK (rig.engine.activeVoices() == 1);
  CHECK (rig.rms (96000, 2400) > 0.01f);
  CHECK (rig.finite());
}

void testBypass()
{
  Rig rig (48000, 4);
  rig.engine.setMode (icecrystal::Mode::PicoLatch);
  icecrystal::FreezeParams p = rig.engine.getParams();
  p.dry = 0.0f;
  p.effect = 1.0f;
  p.speedLayer = 1.0f;
  rig.engine.setParams (p);

  rig.fill (0, 48000, 440.0, 0.3f);
  rig.process (48000);
  rig.engine.setFootswitch (true);
  rig.process (24000);
  CHECK (rig.rms (48000, 12000) > 0.05f);

  rig.engine.setBypass (true);
  rig.process (9600);
  CHECK (rig.rms (76800, 2400) < 0.01f);

  rig.engine.setBypass (false);
  rig.process (9600);
  CHECK (rig.rms (86400, 2400) > 0.01f);
}

void testSampleRates()
{
  for (const int sr : { 44100, 48000, 96000 })
  {
    Rig rig (sr, 4);
    rig.engine.setMode (icecrystal::Mode::ClassicLatch);
    rig.fill (0, sr, 440.0, 0.2f);
    rig.process (sr);
    rig.engine.setFootswitch (true);
    rig.process (sr);
    CHECK (rig.engine.activeVoices() == 1);
    CHECK (rig.finite());
  }
}

void testSilenceAndReset()
{
  Rig rig (48000, 2);
  rig.engine.setMode (icecrystal::Mode::PicoAuto);
  rig.process (48000);
  CHECK (rig.engine.activeVoices() == 0);
  CHECK (rig.rms (0, 48000) < 0.0001f);

  rig.engine.setBypass (true);
  rig.engine.setBypass (false);
  rig.engine.reset();
  rig.process (4800);
  CHECK (rig.finite());
}

} // namespace

int main()
{
  testClassicLatch();
  testClassicFast();
  testClassicSlow();
  testPicoLayers();
  testPicoMoment();
  testPicoSustain();
  testPicoAuto();
  testAttackSmoothing();
  testDiffusion();
  testPopLayer();
  testLoopLengths();
  testLongCaptureIsChunked();
  testReserveShrinksAndGrows();
  testGlissPortamento();
  testDiffuseCharacter();
  testSynthCharacter();
  testSynthFallsBackOnChord();
  testSpectralCharacter();
  testSpectralOnChord();
  testBypass();
  testSampleRates();
  testSilenceAndReset();

  if (failures == 0)
  {
    std::printf ("All FreezeDSP tests passed.\n");
    return 0;
  }
  std::fprintf (stderr, "%d FreezeDSP test(s) failed.\n", failures);
  return 1;
}
