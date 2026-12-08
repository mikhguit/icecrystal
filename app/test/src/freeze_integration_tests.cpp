// Integration test for the IceCrystal freeze stage inside the real
// TONE3000Processor: enable Pico Latch, mute dry, freeze a sine, then feed
// silence and check the loop keeps sounding.

#include "Processor.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <vector>

namespace {

constexpr int kSr = 48000;
constexpr int kBlock = 512;

void setParam (TONE3000Processor& proc, const char* id, float value)
{
  auto* p = proc.parameters.getParameter (id);
  ASSERT_NE (p, nullptr) << id;
  p->beginChangeGesture();
  p->setValueNotifyingHost (p->convertTo0to1 (value));
  p->endChangeGesture();
}

/// Feeds `in` through the processor in fixed blocks and appends the left
/// output to `out`.
void processThrough (TONE3000Processor& proc, const std::vector<float>& in,
                     std::vector<float>& out)
{
  juce::MidiBuffer midi;
  juce::AudioBuffer<float> buffer (2, kBlock);
  for (size_t off = 0; off < in.size(); off += (size_t) kBlock)
  {
    const int n = (int) std::min ((size_t) kBlock, in.size() - off);
    buffer.clear();
    std::copy (in.begin() + (long) off, in.begin() + (long) off + n, buffer.getWritePointer (0));
    std::copy (in.begin() + (long) off, in.begin() + (long) off + n, buffer.getWritePointer (1));
    proc.processBlock (buffer, midi);
    out.insert (out.end(), buffer.getReadPointer (0), buffer.getReadPointer (0) + n);
  }
}

double rms (const std::vector<float>& x, size_t start, size_t count)
{
  double sum = 0.0;
  for (size_t i = start; i < start + count && i < x.size(); ++i)
    sum += (double) x[i] * x[i];
  return std::sqrt (sum / (double) std::max<size_t> (1, count));
}

/// Feeds `in` through the processor in fixed blocks and appends both output
/// channels to `outL` / `outR`.
void processThroughStereo (TONE3000Processor& proc, const std::vector<float>& in,
                           std::vector<float>& outL, std::vector<float>& outR)
{
  juce::MidiBuffer midi;
  juce::AudioBuffer<float> buffer (2, kBlock);
  for (size_t off = 0; off < in.size(); off += (size_t) kBlock)
  {
    const int n = (int) std::min ((size_t) kBlock, in.size() - off);
    buffer.clear();
    std::copy (in.begin() + (long) off, in.begin() + (long) off + n, buffer.getWritePointer (0));
    std::copy (in.begin() + (long) off, in.begin() + (long) off + n, buffer.getWritePointer (1));
    proc.processBlock (buffer, midi);
    outL.insert (outL.end(), buffer.getReadPointer (0), buffer.getReadPointer (0) + n);
    outR.insert (outR.end(), buffer.getReadPointer (1), buffer.getReadPointer (1) + n);
  }
}

} // namespace

// Regression: in stereo mode the chain stage runs once per lane with a mono
// buffer. The freeze engine used to run inside it, so it advanced its shared
// loop twice per block (and read past the channel array), which produced
// glitches and a right channel delayed by one block. It must run once on the
// full stereo image, keeping L/R identical for a mono input.
TEST (FreezeIntegration, StereoModeFreezesOncePerBlock)
{
  TONE3000Processor proc;
  proc.setPlayConfigDetails (2, 2, kSr, kBlock);
  proc.prepareToPlay (kSr, kBlock);
  proc.setStereoMode (true);

  setParam (proc, "freezeEnabled", 1.0f);
  setParam (proc, "freezeMode", 3.0f); // Pico Latch
  setParam (proc, "freezeDry", 0.0f);
  setParam (proc, "freezeEffect", 1.0f);
  setParam (proc, "freezeSpeed", 0.0f);

  std::vector<float> input ((size_t) (2 * kSr));
  for (int i = 0; i < 2 * kSr; ++i)
    input[(size_t) i] = 0.3f * std::sin (2.0 * 3.141592653589793 * 330.0 * i / kSr);

  std::vector<float> outL, outR;
  processThroughStereo (proc, input, outL, outR);

  setParam (proc, "freezeFootswitch", 1.0f);
  std::vector<float> silence ((size_t) kSr, 0.0f);
  processThroughStereo (proc, silence, outL, outR);
  setParam (proc, "freezeFootswitch", 0.0f);

  ASSERT_GT (outL.size(), (size_t) (2 * kSr + 1000));
  ASSERT_EQ (outL.size(), outR.size());

  // Compare the frozen region after the capture: a mono input through an
  // identity image must produce matching channels.
  const size_t start = (size_t) (2 * kSr);
  double diff = 0.0, energy = 0.0;
  for (size_t i = start; i < outL.size(); ++i)
  {
    diff += (double) (outL[i] - outR[i]) * (double) (outL[i] - outR[i]);
    energy += (double) outL[i] * (double) outL[i];
  }
  ASSERT_GT (energy, 1.0e-6);
  EXPECT_LT (diff / energy, 0.01) << "left/right diverged: freeze ran per lane";

  EXPECT_GT (rms (outL, start, outL.size() - start), 0.02);
}

TEST (FreezeIntegration, PicoLatchSustainsWithDryMuted)
{
  TONE3000Processor proc;
  proc.setPlayConfigDetails (2, 2, kSr, kBlock);
  proc.prepareToPlay (kSr, kBlock);

  setParam (proc, "freezeEnabled", 1.0f);
  setParam (proc, "freezeMode", 3.0f); // Pico Latch
  setParam (proc, "freezeDry", 0.0f);
  setParam (proc, "freezeEffect", 1.0f);
  setParam (proc, "freezeSpeed", 0.8f);

  // Two seconds of steady tone: the capture window (1.2 s) must be full,
  // otherwise the loop would contain the ring's initial silence.
  std::vector<float> input ((size_t) (2 * kSr));
  for (int i = 0; i < 2 * kSr; ++i)
    input[(size_t) i] = 0.3f * std::sin (2.0 * 3.141592653589793 * 440.0 * i / kSr);

  std::vector<float> output;
  processThrough (proc, input, output);

  // Trigger the freeze, hold the footswitch for 100 ms.
  setParam (proc, "freezeFootswitch", 1.0f);
  std::vector<float> more (kSr / 10, 0.0f);
  processThrough (proc, more, output);
  setParam (proc, "freezeFootswitch", 0.0f);

  // Two seconds of silence: only the frozen loop may be heard.
  std::vector<float> silence ((size_t) (2 * kSr), 0.0f);
  processThrough (proc, silence, output);

  ASSERT_GE (output.size(), (size_t) (4 * kSr));
  const double tail = rms (output, output.size() - (size_t) (kSr / 2), (size_t) (kSr / 2));
  EXPECT_GT (tail, 0.01) << "freeze loop should still be sounding after the input stops";
}

TEST (FreezeIntegration, DisabledFreezeIsTransparent)
{
  TONE3000Processor proc;
  proc.setPlayConfigDetails (2, 2, kSr, kBlock);
  proc.prepareToPlay (kSr, kBlock);

  // Turn the stage off explicitly; the dry input must pass untouched.
  setParam (proc, "freezeEnabled", 0.0f);
  std::vector<float> input ((size_t) (kSr / 2), 0.0f);
  for (size_t i = 0; i < input.size(); ++i)
    input[i] = 0.25f * std::sin (2.0 * 3.141592653589793 * 220.0 * (double) i / kSr);

  std::vector<float> output;
  processThrough (proc, input, output);
  ASSERT_EQ (output.size(), input.size());

  for (size_t i = 512; i < input.size(); ++i)
    EXPECT_NEAR (output[i], input[i], 0.02f);
}
