#include "freeze/FreezeEngine.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <atomic>
#include <chrono>
#include <thread>
#include <limits>
#include <vector>

namespace icecrystal
{
namespace
{
constexpr int kMaxVoices = 4;
constexpr double kRingSeconds = 65.0;
constexpr double kMaxLoopSeconds = 60.0;
constexpr double kMinLoopSeconds = 0.02;

// Spectral character (STFT magnitude hold): 2048-point Hann analysis and
// synthesis windows, hop N/4 (sum of w^2 = 1.5), up to 4 analysis frames.
constexpr int kSpecSize = 2048;
constexpr int kSpecHop = kSpecSize / 4;
constexpr int kSpecBins = kSpecSize / 2 + 1;
constexpr int kSpecFrames = 3;
constexpr float kSpecOlaNorm = 1.0f / 1.5f;
constexpr double kPreRollSeconds = 0.02;
constexpr double kDoubleTapSeconds = 0.35;
constexpr double kOnsetRefractorySeconds = 0.25;

inline float clampf (float v, float lo, float hi)
{
  return std::max (lo, std::min (hi, v));
}

inline int clampi (int v, int lo, int hi)
{
  return std::max (lo, std::min (hi, v));
}

inline double clampd (double v, double lo, double hi)
{
  return std::max (lo, std::min (hi, v));
}

/// 0 -> min, 1 -> max, logarithmic. Used for SPEED times.
inline double logMap (double x, double lo, double hi)
{
  x = clampd (x, 0.0, 1.0);
  return lo * std::pow (hi / lo, x);
}

/// Safety limiter for the wet sum: linear below 0.8, soft-knee above. This is
/// not part of the pedal model, it only keeps stacked Auto layers from
/// clipping the host.
inline float softLimit (float x)
{
  const float a = std::fabs (x);
  if (a <= 0.8f)
    return x;
  const float y = 0.8f + 0.2f * std::tanh ((a - 0.8f) / 0.2f);
  return x < 0.0f ? -y : y;
}

constexpr int kFftSize = 512;
constexpr int kFftHop = 256;

/// In-place radix-2 FFT. Size must be a power of two.
void fftRadix2 (std::vector<float>& re, std::vector<float>& im)
{
  const int n = (int) re.size();
  for (int i = 1, j = 0; i < n; ++i)
  {
    int bit = n >> 1;
    for (; j & bit; bit >>= 1)
      j ^= bit;
    j ^= bit;
    if (i < j)
    {
      std::swap (re[(size_t) i], re[(size_t) j]);
      std::swap (im[(size_t) i], im[(size_t) j]);
    }
  }

  for (int len = 2; len <= n; len <<= 1)
  {
    const double ang = -2.0 * M_PI / (double) len;
    const float wlenR = (float) std::cos (ang);
    const float wlenI = (float) std::sin (ang);
    for (int i = 0; i < n; i += len)
    {
      float wr = 1.0f;
      float wi = 0.0f;
      for (int j = 0; j < len / 2; ++j)
      {
        const int u = i + j;
        const int v = i + j + len / 2;
        const float vr = re[(size_t) v] * wr - im[(size_t) v] * wi;
        const float vi = re[(size_t) v] * wi + im[(size_t) v] * wr;
        re[(size_t) v] = re[(size_t) u] - vr;
        im[(size_t) v] = im[(size_t) u] - vi;
        re[(size_t) u] += vr;
        im[(size_t) u] += vi;
        const float nwr = wr * wlenR - wi * wlenI;
        wi = wr * wlenI + wi * wlenR;
        wr = nwr;
      }
    }
  }
}

/// Inverse radix-2 FFT via the conjugate trick (re /= n, im /= n).
void ifftRadix2 (std::vector<float>& re, std::vector<float>& im)
{
  const int n = (int) re.size();
  for (int i = 0; i < n; ++i)
    im[(size_t) i] = -im[(size_t) i];
  fftRadix2 (re, im);
  const float inv = 1.0f / (float) n;
  for (int i = 0; i < n; ++i)
  {
    re[(size_t) i] *= inv;
    im[(size_t) i] = -im[(size_t) i] * inv;
  }
}

struct Voice
{
  int id = 0;
  std::vector<std::vector<float>> buf; // [channel][length]
  int length = 0;
  int xfade = 0;
  double phase = 0.0;
  double rate = 1.0;
  double rateTarget = 1.0;
  double rateStep = 0.0;
  int rateRampRemaining = 0;

  /// Detected fundamental of the captured loop (0 = unknown / chord).
  float pitchHz = 0.0f;

  /// Additive resynthesis state (Character::Synth).
  struct Partial
  {
    double freq = 0.0;
    float amp = 0.0f;
    double phase = 0.0;
    double driftPhase = 0.0;
    double driftHz = 0.13;
  };
  std::vector<Partial> partials;
  bool synth = false;
  double synthDetune = 0.0;

  double modPhase = 0.0;
  double modHz = 0.23;

  float gain = 1.0f;
  float gainTarget = 1.0f;
  float gainStep = 0.0f;

  float env = 1.0f;
  float envTarget = 1.0f;
  float envStep = 0.0f;

  bool useDecay = false;
  float decayCoeff = 1.0f;

  /// Gain target this voice had before the newest layer was added, so
  /// popLayer() can restore the previous layer mix.
  float gainBeforeLayer = 1.0f;

  /// Per-loop fade-in, in samples (attack smoothing).
  int cycleFade = 0;

  bool popping = false;
  bool active = true;

  /// Chunked capture state: a long loop is copied from the ring across
  /// several blocks, so the audio thread never spends milliseconds in one
  /// memcpy. While copying the voice is silent (env stays 0).
  bool copying = false;
  int copySrcStart = 0;   // ring index of sample 0 of the captured window
  int copyDone = 0;
  int copyTotal = 0;
  bool pendingSynth = false;
  bool pendingSpectral = false;
  float pendingFadeIn = 0.0f;

  /// STFT magnitude-hold state (Character::Spectral).
  bool spectral = false;
  std::vector<float> specMag;     // [kSpecBins] frozen magnitudes
  std::vector<double> specPhase;  // [kSpecBins] bin phases
  std::vector<float> specOla;     // [kSpecSize] overlap-add ring
  int specReadPos = 0;
  int specCountdown = 0;

  /// Allocates the loop buffer once, from the message thread.
  void prepare (int channels, int capacity)
  {
    if ((int) buf.size() != channels)
      buf.resize ((size_t) channels);
    for (auto& ch : buf)
      ch.assign ((size_t) std::max (1, capacity), 0.0f);
    partials.clear();
    partials.reserve (32);
    specMag.assign ((size_t) kSpecBins, 0.0f);
    specPhase.assign ((size_t) kSpecBins, 0.0);
    specOla.assign ((size_t) kSpecSize, 0.0f);
  }

  /// Resets the per-capture state without touching the buffer capacity.
  void resetForCapture()
  {
    length = 0;
    xfade = 0;
    cycleFade = 0;
    phase = 0.0;
    rate = 1.0;
    rateTarget = 1.0;
    rateStep = 0.0;
    rateRampRemaining = 0;
    pitchHz = 0.0f;
    synth = false;
    synthDetune = 0.0;
    partials.clear();
    modPhase = 0.0;
    modHz = 0.23;
    gain = 1.0f;
    gainTarget = 1.0f;
    gainStep = 0.0f;
    gainBeforeLayer = 1.0f;
    env = 1.0f;
    envTarget = 1.0f;
    envStep = 0.0f;
    useDecay = false;
    decayCoeff = 1.0f;
    popping = false;
    active = false;
    copying = false;
    copySrcStart = 0;
    copyDone = 0;
    copyTotal = 0;
    pendingSynth = false;
    pendingSpectral = false;
    pendingFadeIn = 0.0f;
    spectral = false;
    specReadPos = 0;
    specCountdown = 0;
    std::fill (specOla.begin(), specOla.end(), 0.0f);
  }
};

/// Schroeder allpass, used by the optional diffusion stage.
struct Allpass
{
  std::vector<float> buf;
  int pos = 0;
  float g = 0.55f;

  void prepare (int length)
  {
    buf.assign ((size_t) std::max (1, length), 0.0f);
    pos = 0;
  }

  void reset()
  {
    std::fill (buf.begin(), buf.end(), 0.0f);
    pos = 0;
  }

  float process (float x)
  {
    if (buf.empty())
      return x;
    const float delayed = buf[(size_t) pos];
    const float y = -g * x + delayed;
    buf[(size_t) pos] = x + g * y;
    pos = (pos + 1) % (int) buf.size();
    return y;
  }
};

/// Modulated diffuse feedback network (Character::Diffuse): four Schroeder
/// allpasses smear the transients, then a 4-line feedback delay network with
/// Hadamard mixing and LFO-modulated taps keeps the tail alive. An FDN has a
/// much denser, less resonant mode set than a single comb, so the freeze
/// sustains smoothly instead of ringing on one pitch. The modulation is what
/// stops the result from sounding like the same sample on repeat.
struct DiffuseNetwork
{
  static constexpr int kLines = 4;

  std::vector<std::vector<Allpass>> ap;                 // [channel][stage]
  std::vector<std::vector<std::vector<float>>> dl;      // [channel][line][len]
  std::vector<std::vector<int>> dlPos;                  // [channel][line]
  std::vector<std::vector<double>> lfo;                 // [channel][line]
  std::vector<std::vector<float>> lp;                   // [channel][line]
  double sr = 48000.0;
  int nch = 2;
  float feedback = 0.84f;

  void prepare (double sampleRate, int channels)
  {
    sr = sampleRate > 0.0 ? sampleRate : 48000.0;
    nch = std::max (1, std::min (2, channels));

    const double apMs[4] = { 7.1, 11.3, 17.9, 23.7 };
    const double lineMs[kLines] = { 29.7, 37.1, 41.1, 43.7 };

    ap.assign ((size_t) nch, {});
    dl.assign ((size_t) nch, {});
    dlPos.assign ((size_t) nch, {});
    lfo.assign ((size_t) nch, {});
    lp.assign ((size_t) nch, {});

    for (int ch = 0; ch < nch; ++ch)
    {
      ap[(size_t) ch].resize (4);
      for (int i = 0; i < 4; ++i)
        ap[(size_t) ch][(size_t) i].prepare (
            std::max (1, (int) std::lround (apMs[i] * 0.001 * sr)));

      dl[(size_t) ch].resize (kLines);
      dlPos[(size_t) ch].assign (kLines, 0);
      lfo[(size_t) ch].assign (kLines, 0.0);
      lp[(size_t) ch].assign (kLines, 0.0f);
      for (int i = 0; i < kLines; ++i)
        dl[(size_t) ch][(size_t) i].assign (
            (size_t) std::max (8, (int) std::lround (lineMs[i] * 0.001 * sr)), 0.0f);
    }
    reset();
  }

  void reset()
  {
    for (auto& ch : ap)
      for (auto& a : ch)
        a.reset();
    for (auto& ch : dl)
      for (auto& line : ch)
        std::fill (line.begin(), line.end(), 0.0f);
    for (auto& ch : dlPos)
      std::fill (ch.begin(), ch.end(), 0);
    for (auto& ch : lfo)
      std::fill (ch.begin(), ch.end(), 0.0);
    for (auto& ch : lp)
      std::fill (ch.begin(), ch.end(), 0.0f);
  }

  void process (float& l, float& r)
  {
    float* out[2] = { &l, &r };
    for (int ch = 0; ch < nch; ++ch)
    {
      float x = *out[ch];
      for (auto& a : ap[(size_t) ch])
      {
        a.g = 0.62f;
        x = a.process (x);
      }

      float s[kLines];
      for (int i = 0; i < kLines; ++i)
      {
        const int len = (int) dl[(size_t) ch][(size_t) i].size();
        const double mod = std::sin (lfo[(size_t) ch][(size_t) i]) * 0.0007 * sr;
        lfo[(size_t) ch][(size_t) i] += 2.0 * M_PI * (0.11 + 0.037 * i) / sr;
        if (lfo[(size_t) ch][(size_t) i] > 2.0 * M_PI)
          lfo[(size_t) ch][(size_t) i] -= 2.0 * M_PI;

        double read = (double) dlPos[(size_t) ch][(size_t) i] - (double) len + mod;
        while (read < 0.0)
          read += (double) len;
        while (read >= (double) len)
          read -= (double) len;
        const int i0 = (int) read;
        const int i1 = (i0 + 1) % len;
        const float f = (float) (read - (double) i0);
        s[i] = dl[(size_t) ch][(size_t) i][(size_t) i0] * (1.0f - f)
               + dl[(size_t) ch][(size_t) i][(size_t) i1] * f;
        lp[(size_t) ch][(size_t) i] += 0.45f * (s[i] - lp[(size_t) ch][(size_t) i]);
      }

      // Normalised 4x4 Hadamard: orthogonal, so it mixes without adding gain.
      const float d0 = lp[(size_t) ch][0], d1 = lp[(size_t) ch][1];
      const float d2 = lp[(size_t) ch][2], d3 = lp[(size_t) ch][3];
      const float m0 = 0.5f * (d0 + d1 + d2 + d3);
      const float m1 = 0.5f * (d0 - d1 + d2 - d3);
      const float m2 = 0.5f * (d0 + d1 - d2 - d3);
      const float m3 = 0.5f * (d0 - d1 - d2 + d3);

      for (int i = 0; i < kLines; ++i)
      {
        const float mix = (i == 0 ? m0 : i == 1 ? m1 : i == 2 ? m2 : m3);
        dl[(size_t) ch][(size_t) i][(size_t) dlPos[(size_t) ch][(size_t) i]] =
            x * 0.5f + feedback * mix;
        dlPos[(size_t) ch][(size_t) i] =
            (dlPos[(size_t) ch][(size_t) i] + 1) % (int) dl[(size_t) ch][(size_t) i].size();
      }

      *out[ch] = 0.5f * (s[0] + s[1] + s[2] + s[3]);
    }
  }
};

} // namespace

struct FreezeEngine::Impl
{
  double sr = 48000.0;
  int nch = 2;
  int maxBlock = 512;
  Mode mode = Mode::ClassicLatch;
  FreezeParams params;

  bool bypassed = false;
  bool engaged = false;
  bool footDown = false;
  int64_t now = 0;
  int64_t lastPress = -1000000000;
  int64_t lastOnset = -1000000000;
  int64_t hybridClearAt = -1;

  std::vector<std::vector<float>> ring; // [channel][ringLen]
  int ringLen = 0;
  int writePos = 0;
  int preRoll = 0;

  std::vector<Voice> voices;  // fixed size (kMaxVoices), slots reused
  int voiceCapacity = 0;
  std::atomic<bool> captureInProgress{false};
  std::atomic<bool> resizing{false};
  std::atomic<bool> processing{false};

  // Per-block copy budget for chunked captures: 262144 samples per channel
  // (~1 MB stereo) is about 0.1 ms of memcpy, and a 60 s loop finishes in
  // ~11 blocks (~30 ms at 128 samples).
  static constexpr int kCopyChunkSamples = 262144;
  static constexpr int kInlineCopySamples = 96000;  // <= 2 s at 48 kHz: one memcpy

  // Scratch memory for capture-time analysis: allocated once, never on the
  // audio thread.
  std::vector<float> yinX;
  std::vector<float> yinDiff;
  std::vector<float> yinCmnd;
  std::vector<float> onsetEnv;
  std::vector<float> partialMono;

  // Spectral scratch (shared by analysis and synthesis: voices render one at
  // a time).
  std::vector<float> specRe;
  std::vector<float> specIm;
  std::vector<float> specWin;

  std::vector<Allpass> diffL;
  std::vector<Allpass> diffR;
  DiffuseNetwork diffuseNet;

  float dryCur = 1.0f;
  float dryTarget = 1.0f;
  float effCur = 0.0f;
  float effTarget = 0.0f;
  float gainCoeff = 0.01f;

  // Slow wet AGC: tames the periodic amplitude of a looped phrase.
  bool lastNoteLocked = false;
  float lastPitchHz = 0.0f;

  float agcEnv = 0.0f;
  float agcGain = 1.0f;
  float agcAttack = 0.01f;
  float agcRelease = 0.0005f;
  float agcGainCoeff = 0.001f;

  // Onset detector (PicoAuto): spectral flux over a 512-point FFT.
  std::vector<float> fftFrame;
  std::vector<float> fftWindow;
  std::vector<float> fftRe;
  std::vector<float> fftIm;
  std::vector<float> prevMag;
  int fftFill = 0;
  float fluxAvg = 0.0f;

  int doubleTapSamples() const
  {
    return (int) std::lround (kDoubleTapSeconds * sr);
  }
  int refractorySamples() const
  {
    return (int) std::lround (kOnsetRefractorySeconds * sr);
  }

  bool anyVoiceCopying() const
  {
    for (const auto& v : voices)
      if (v.active && v.copying)
        return true;
    return false;
  }

  int ringSamplesForSeconds (double loopPlusHeadroom) const
  {
    const double sec = clampd (loopPlusHeadroom + 1.5, 4.0, kRingSeconds);
    return std::max (1024, (int) std::lround (sec * sr));
  }

  int activeVoicesImpl() const
  {
    int n = 0;
    for (const auto& v : voices)
      if (v.active)
        ++n;
    return n;
  }

  bool isClassic() const
  {
    return mode == Mode::ClassicFast || mode == Mode::ClassicSlow || mode == Mode::ClassicLatch;
  }

  void updateTargets()
  {
    dryTarget = isClassic() ? 1.0f : clampf (params.dry, 0.0f, 1.0f);
    effTarget = bypassed ? 0.0f : clampf (params.effect, 0.0f, 1.0f);
  }

  void clearVoices()
  {
    voices.clear();
  }

  void startGain (Voice& v, float target, double seconds)
  {
    v.useDecay = false;
    v.gainTarget = target;
    if (seconds <= 0.0)
    {
      v.gain = target;
      v.gainStep = 0.0f;
    }
    else
    {
      v.gainStep = (target - v.gain) / (float) (seconds * sr);
    }
  }

  void startEnv (Voice& v, float target, double seconds)
  {
    v.envTarget = target;
    if (seconds <= 0.0)
    {
      v.env = target;
      v.envStep = 0.0f;
    }
    else
    {
      v.envStep = (target - v.env) / (float) (seconds * sr);
    }
  }

  float readAt (const Voice& v, int ch, double pos) const
  {
    if (v.length <= 0)
      return 0.0f;

    while (pos < 0.0)
      pos += v.length;
    while (pos >= v.length)
      pos -= v.length;

    const int i0 = (int) pos;
    int i1 = i0 + 1;
    if (i1 >= v.length)
      i1 = 0;
    const float f = (float) (pos - i0);
    return v.buf[(size_t) ch][(size_t) i0] * (1.0f - f)
           + v.buf[(size_t) ch][(size_t) i1] * f;
  }

  double seamSeconds() const
  {
    switch (mode)
    {
      case Mode::ClassicFast:
      case Mode::ClassicLatch:
        return 0.020;
      case Mode::ClassicSlow:
      {
        const int p = clampi (params.classicFadePreset, 0, 2);
        return p == 0 ? 0.10 : (p == 1 ? 0.15 : 0.25);
      }
      case Mode::PicoLatch:
        return 0.020;
      case Mode::PicoMoment:
      case Mode::PicoAuto:
        return 0.030;
    }
    return 0.020;
  }

  void classicFades (double& fadeIn, double& fadeOut) const
  {
    static const double in[3] = { 0.200, 0.200, 0.800 };
    static const double out[3] = { 0.400, 1.000, 3.200 };
    const int p = clampi (params.classicFadePreset, 0, 2);
    fadeIn = in[p];
    fadeOut = out[p];
  }

  double picoMomentSeconds() const
  {
    return logMap (params.speedLayer, 0.005, 2.0);
  }

  double autoAttackSeconds() const
  {
    return logMap (params.speedLayer, 0.005, 2.0);
  }

  /// Auto decay: 50 ms .. 10 s, and "infinite" at the top.
  double autoDecaySeconds() const
  {
    if (params.speedLayer >= 0.995f)
      return 1.0e9;
    return logMap (params.speedLayer, 0.05, 10.0);
  }

  /// Goertzel magnitude at `freq` over `x` (used by the additive synth).
  double goertzel (const std::vector<float>& x, double freq) const
  {
    const double w = 2.0 * M_PI * freq / sr;
    const double coeff = 2.0 * std::cos (w);
    double s1 = 0.0, s2 = 0.0;
    for (float v : x)
    {
      const double s0 = (double) v + coeff * s1 - s2;
      s2 = s1;
      s1 = s0;
    }
    return std::sqrt (std::max (0.0, s1 * s1 + s2 * s2 - coeff * s1 * s2));
  }

  /// Harmonic amplitudes of the captured loop at multiples of `f0`, for the
  /// additive resynthesis engine. Returns an empty vector when the result
  /// would be inaudible.
  void analyzePartialsInto (
      const std::vector<std::vector<float>>& buf, int length, double f0,
      std::vector<Voice::Partial>& out)
  {
    out.clear();
    if (f0 <= 0.0 || length < 512 || buf.empty())
      return;

    const int n = std::min (length, 8192);
    if ((int) partialMono.size() < n)
      return;
    std::vector<float>& mono = partialMono;
    for (int i = 0; i < n; ++i)
      mono[(size_t) i] = buf.size() > 1 ? 0.5f * (buf[0][(size_t) i] + buf[1][(size_t) i])
                                        : buf[0][(size_t) i];

    double mean = 0.0;
    for (float v : mono)
      mean += v;
    mean /= (double) n;
    for (auto& v : mono)
      v -= (float) mean;

    const int maxPartials = 24;
    float peak = 0.0f;
    for (int k = 1; k <= maxPartials; ++k)
    {
      const double f = f0 * (double) k;
      if (f > sr * 0.45)
        break;
      const float amp = (float) (2.0 * goertzel (mono, f) / (double) n);
      if (amp < 1.0e-4f)
        continue;
      Voice::Partial p;
      p.freq = f;
      p.amp = amp;
      p.phase = 0.0;
      p.driftHz = 0.09 + 0.017 * (double) (k % 7);
      out.push_back (p);
      peak = std::max (peak, amp);
    }

    // Drop the very weak upper partials: they only add noise.
    if (! out.empty())
    {
      const auto keep = std::remove_if (out.begin(), out.end(),
                                        [peak] (const Voice::Partial& p) {
                                          return p.amp < peak * 0.01f;
                                        });
      out.erase (keep, out.end());
    }
  }

  struct PitchEstimate
  {
    double hz = 0.0;
    float confidence = 0.0f;
  };

  /// Finds the most recent significant onset in the last `maxLen` samples
  /// before `endPos`. Returns 0 when there is no clear attack (steady tone,
  /// chord already ringing, noise). Used to start the loop after the pick
  /// transient instead of looping it.
  int findLastOnset (int endPos, int maxLen)
  {
    const int len = std::min (maxLen, (int) (2.0 * sr));
    if (len < 1024 || ringLen <= 0 || ring.empty())
      return 0;

    constexpr int frame = 256;
    const int hop = 128;
    const int start = endPos - len;
    const int expected = len / hop + 2;
    if ((int) onsetEnv.size() < expected)
      return 0;
    onsetEnv.clear();
    std::vector<float>& env = onsetEnv;
    for (int pos = start; pos + frame <= endPos; pos += hop)
    {
      double sum = 0.0;
      for (int i = 0; i < frame; ++i)
      {
        int idx = (pos + i) % ringLen;
        if (idx < 0)
          idx += ringLen;
        const double x = ring[0][(size_t) idx];
        sum += x * x;
      }
      env.push_back ((float) std::sqrt (sum / frame));
    }

    if (env.size() < 3)
      return 0;

    int best = -1;
    for (int i = 1; i < (int) env.size(); ++i)
    {
      const float prev = env[(size_t) (i - 1)];
      const float cur = env[(size_t) i];
      if (cur > 0.02f && cur > prev * 1.6f && cur > prev + 0.005f)
        best = i;
    }
    if (best < 0)
      return 0;

    const int onset = start + best * hop;
    if (endPos - onset < (int) (0.04 * sr))
      return 0;  // not enough sustain after the attack
    return onset;
  }

  /// YIN pitch estimate on the last `length` samples ending at `endPos`
  /// (exclusive). Reads the ring, so it can run before the loop is copied and
  /// can choose a period-aligned loop length.
  PitchEstimate estimatePitchFromRing (int endPos, int length)
  {
    const int n = std::min (length, 1024);
    if (n < 256 || ringLen <= 0 || ring.empty())
      return {};

    if ((int) yinX.size() < n)
      return {};
    std::vector<float>& x = yinX;
    double mean = 0.0;
    int idx = endPos - n;
    while (idx < 0)
      idx += ringLen;
    for (int i = 0; i < n; ++i)
    {
      x[(size_t) i] = ring[0][(size_t) ((idx + i) % ringLen)];
      mean += x[(size_t) i];
    }
    mean /= (double) n;
    for (int i = 0; i < n; ++i)
      x[(size_t) i] -= (float) mean;

    double energy = 0.0;
    for (int i = 0; i < n; ++i)
      energy += (double) x[(size_t) i] * (double) x[(size_t) i];
    const double rms = std::sqrt (energy / (double) n);
    if (rms < 3.0e-4)  // ~ -70 dBFS: silence has no pitch
      return {};

    const int minLag = std::max (2, (int) (sr / 1200.0));
    const int maxLag = std::min (n / 2, (int) (sr / 70.0));
    if (maxLag <= minLag)
      return {};

    if ((int) yinDiff.size() < maxLag + 2 || (int) yinCmnd.size() < maxLag + 2)
      return {};
    std::vector<float>& diff = yinDiff;
    std::vector<float>& cmnd = yinCmnd;
    // Stride 2: the difference function is smooth enough that half the
    // samples give the same fundamental, and the capture stays cheap.
    for (int tau = 1; tau <= maxLag; ++tau)
    {
      double sum = 0.0;
      for (int i = 0; i + tau < n; i += 2)
      {
        const double d = (double) x[(size_t) i] - (double) x[(size_t) (i + tau)];
        sum += d * d;
      }
      diff[(size_t) tau] = (float) (2.0 * sum);
    }

    // Cumulative mean normalised difference (YIN).
    double running = 0.0;
    for (int tau = 1; tau <= maxLag; ++tau)
    {
      running += (double) diff[(size_t) tau];
      cmnd[(size_t) tau] = (float) ((double) diff[(size_t) tau] * tau / (running + 1.0e-12));
    }

    // Prefer the first clear local minimum below the YIN threshold; that is
    // the fundamental rather than an arbitrary early dip. Fall back to the
    // global minimum, and reject a flat/ambiguous curve.
    int best = -1;
    for (int tau = std::max (2, minLag); tau < maxLag; ++tau)
    {
      const float c = cmnd[(size_t) tau];
      if (c < 0.20f && c <= cmnd[(size_t) (tau - 1)] && c <= cmnd[(size_t) (tau + 1)])
      {
        best = tau;
        break;
      }
    }
    if (best < 0)
    {
      float lowest = 1.0e9f;
      for (int tau = minLag; tau <= maxLag; ++tau)
        if (cmnd[(size_t) tau] < lowest)
        {
          lowest = cmnd[(size_t) tau];
          best = tau;
        }
      if (lowest > 0.35f)  // no credible periodicity
        return {};
    }
    if (best < 0)
      return {};

    double period = best;
    if (best > minLag && best < maxLag)
    {
      const double s0 = cmnd[(size_t) (best - 1)];
      const double s1 = cmnd[(size_t) best];
      const double s2 = cmnd[(size_t) (best + 1)];
      const double denom = s0 - 2.0 * s1 + s2;
      if (std::fabs (denom) > 1.0e-12)
        period += clampd (0.5 * (s0 - s2) / denom, -0.5, 0.5);
    }

    const double hz = sr / std::max (1.0, period);
    if (hz < 50.0 || hz > 1200.0)
      return {};
    return { hz, clampf (1.0f - cmnd[(size_t) best], 0.0f, 1.0f) };
  }

  struct CaptureGuard
  {
    std::atomic<bool>& flag;
    explicit CaptureGuard (std::atomic<bool>& f) : flag (f) { flag.store (true, std::memory_order_seq_cst); }
    ~CaptureGuard() { flag.store (false, std::memory_order_seq_cst); }
  };

  void capture (double fadeInSec, double gainRampSec, bool replace, float layerAmount,
                bool decayOld, double decaySec, double glissSec = 0.0)
  {
    if (resizing.load (std::memory_order_seq_cst))
      return;  // buffers are being reallocated; skip this trigger
    CaptureGuard guard (captureInProgress);
    if (resizing.load (std::memory_order_seq_cst))
      return;

    int requestedLength =
        (int) std::lround (clampd (params.loopLengthSec, kMinLoopSeconds, kMaxLoopSeconds) * sr);
    // Never allocate here: the voice buffer is reserved up front by
    // reserveLoopCapacity() (message thread).
    requestedLength = std::min (requestedLength, voiceCapacity);
    const int captureEnd = writePos - preRoll;
    if (params.autoTrim)
    {
      const int onset = findLastOnset (captureEnd, requestedLength + (int) (0.10 * sr));
      if (onset > 0)
      {
        const int sust = captureEnd - (onset + (int) (0.015 * sr));
        if (sust >= (int) (0.05 * sr))
          requestedLength = std::min (requestedLength, sust);
      }
    }

    int targetLength = clampi (requestedLength, 256,
                               std::max (256, ringLen - preRoll - 1));
    const float attack = clampf (params.attack, 0.0f, 1.0f);

    // Note Freeze: estimate the fundamental before copying and round the loop
    // to a whole number of periods. The seam crossfade is then one to three
    // periods, so the loop is phase-coherent and does not beat against itself.
    const PitchEstimate pitch = estimatePitchFromRing (captureEnd,
                                                       std::min (requestedLength, 4096));
    const bool noteLock = pitch.confidence > 0.45f && pitch.hz >= 50.0;
    lastNoteLocked = noteLock;
    lastPitchHz = noteLock ? (float) pitch.hz : 0.0f;
    const double period = noteLock ? sr / pitch.hz : 0.0;

    int targetX = 0;
    if (noteLock)
    {
      const int periods = std::max (1, (int) std::lround ((double) requestedLength / period));
      const int snapped = (int) std::lround ((double) periods * period);
      if (snapped >= 256 && snapped <= ringLen - preRoll - 1)
        targetLength = snapped;

      const double periodMultiple = 1.0 + std::floor ((double) attack * 2.0);
      targetX = clampi ((int) std::lround (period * periodMultiple), 1,
                        std::max (1, targetLength / 3));
    }
    else
    {
      const double seam = seamSeconds() + (double) attack * 0.30;
      targetX = clampi ((int) std::lround (seam * sr), 1, std::max (1, targetLength / 3));
    }

    // With a period-snapped, phase-coherent loop the seam already matches, so
    // a per-cycle fade only adds a "breathing" pulse. Keep it for unpitched
    // captures, where the seam is arbitrary.
    const int cycleFade = noteLock
                              ? 0
                              : clampi ((int) std::lround ((double) attack * 0.15 * sr), 0,
                                        std::max (0, targetLength / 2));

    float oldPitch = 0.0f;
    for (const auto& old : voices)
      if (old.active && ! old.popping && old.pitchHz > 0.0f)
        oldPitch = old.pitchHz;  // voices are newest-last; last pitch wins

    // Reuse a slot: the voices array is fixed size, so this never allocates.
    Voice* slot = nullptr;
    for (auto& candidate : voices)
      if (! candidate.active)
      {
        slot = &candidate;
        break;
      }
    if (slot == nullptr && ! voices.empty())
    {
      slot = &*std::min_element (voices.begin(), voices.end(),
                                 [] (const Voice& a, const Voice& b) {
                                   return a.gain < b.gain;
                                 });
    }
    if (slot == nullptr)
      return;
    slot->resetForCapture();

    Voice& v = *slot;
    v.active = true;
    v.id = (int) now;
    v.length = targetLength;
    v.xfade = targetX;
    v.cycleFade = cycleFade;
    for (int ch = 0; ch < nch; ++ch)
    {
      if ((int) v.buf[(size_t) ch].size() < targetLength)
        return;  // capacity should have been reserved
      v.buf[(size_t) ch].resize ((size_t) targetLength);
    }

    int start = (captureEnd - targetLength) % ringLen;
    if (start < 0)
      start += ringLen;

    v.pitchHz = pitch.confidence > 0.30f ? (float) pitch.hz : 0.0f;

    // Short loops (the common freeze case) copy in one go. Long loops are
    // copied in chunks from process(): a 60 s stereo window is 23 MB, which
    // is ~1.6 ms in a single memcpy and can miss the audio deadline at small
    // block sizes. The ring keeps the window's source samples for at least
    // 1.5 s, so a ~30 ms copy spread over blocks is safe.
    const bool deferred = targetLength > kInlineCopySamples;
    if (! deferred)
    {
      for (int ch = 0; ch < nch; ++ch)
      {
        const int first = std::min (targetLength, ringLen - start);
        std::memcpy (v.buf[(size_t) ch].data(), ring[(size_t) ch].data() + start,
                     sizeof (float) * (size_t) first);
        if (targetLength > first)
          std::memcpy (v.buf[(size_t) ch].data() + first, ring[(size_t) ch].data(),
                       sizeof (float) * (size_t) (targetLength - first));
      }

      // Character::Synth resynthesises the captured harmonics instead of
      // looping the buffer. A chord or an unpitched capture falls back to the
      // loop, so the freeze never goes silent.
      if (params.character == Character::Synth && v.pitchHz > 0.0f)
      {
        analyzePartialsInto (v.buf, targetLength, (double) v.pitchHz, v.partials);
        v.synth = ! v.partials.empty();
      }
      else if (params.character == Character::Spectral)
      {
        analyzeSpectralInto (v.buf, targetLength, v);
      }
    }
    else
    {
      v.copying = true;
      v.copySrcStart = start;
      v.copyDone = 0;
      v.copyTotal = targetLength;
      v.pendingSynth = params.character == Character::Synth && v.pitchHz > 0.0f;
      v.pendingSpectral = params.character == Character::Spectral;
    }

    if (glissSec > 0.0 && oldPitch > 0.0f && v.pitchHz > 0.0f)
    {
      const double ratio = (double) oldPitch / (double) v.pitchHz;
      const double startRate = clampd (ratio, 0.5, 2.0);
      v.rate = startRate;
      v.rateTarget = 1.0;
      v.rateRampRemaining = std::max (1, (int) std::lround (glissSec * sr));
      v.rateStep = (v.rateTarget - v.rate) / (double) v.rateRampRemaining;
    }

    // Start in the seam crossfade: the first samples are the most recent part
    // of the captured window, fading into the older head. This makes the
    // transition from live input into the loop click-free.
    v.phase = (double) (targetLength - targetX);

    // The captured attack is softened both at engage and once per loop.
    const double effectiveFadeIn = fadeInSec + (double) attack * 0.15;
    if (deferred)
    {
      // Silent until the copy finishes; then finalizeCopy starts the fade.
      v.env = 0.0f;
      v.envTarget = 1.0f;
      v.envStep = 0.0f;
      v.pendingFadeIn = (float) effectiveFadeIn;
    }
    else if (effectiveFadeIn > 0.0)
    {
      v.env = 0.0f;
      v.envTarget = 1.0f;
      v.envStep = 1.0f / (float) (effectiveFadeIn * sr);
    }
    else
    {
      v.env = 1.0f;
      v.envTarget = 1.0f;
      v.envStep = 0.0f;
    }

    v.gain = 1.0f;
    v.gainTarget = 1.0f;
    v.gainStep = 0.0f;

    // Decorrelated per-voice motion phase/rate.
    const double seed = (double) now + (double) activeVoicesImpl() * 137.0;
    v.modPhase = 2.0 * M_PI * std::fmod (std::sin (seed * 12.9898) * 43758.5453, 1.0);
    v.modHz = 0.11 + 0.26 * std::fabs (std::fmod (std::sin (seed * 78.233) * 43758.5453, 1.0));
    v.synthDetune = (std::fmod (std::sin (seed * 31.7) * 43758.5453, 1.0)) * 0.0006;

    for (auto& old : voices)
    {
      if (! old.active || &old == &v)
        continue;

      old.gainBeforeLayer = old.gainTarget;

      if (decayOld)
      {
        old.useDecay = true;
        old.gainTarget = 1.0f;
        old.gainStep = 0.0f;
        if (decaySec >= 1.0e8)
          old.decayCoeff = 1.0f;
        else
          old.decayCoeff = (float) std::exp (-1.0 / std::max (1.0, decaySec * sr));
      }
      else
      {
        const float target = replace ? 0.0f : clampf (layerAmount, 0.0f, 1.0f);
        startGain (old, target, gainRampSec);
      }
    }

  }

  /// STFT magnitude hold analysis: average the magnitude spectrum over a few
  /// Hann-windowed frames of the loop, keep the phases of the first frame.
  /// Returns false when the capture is silent (caller falls back to the loop).
  bool analyzeSpectralInto (const std::vector<std::vector<float>>& buf, int length, Voice& v)
  {
    if (length < 512 || buf.empty() || (int) specRe.size() < kSpecSize)
      return false;

    std::fill (v.specMag.begin(), v.specMag.end(), 0.0f);
    const int frames = std::max (1, std::min (kSpecFrames, length >= kSpecSize
                                                                 ? kSpecFrames
                                                                 : 1));
    for (int f = 0; f < frames; ++f)
    {
      const int start = length >= kSpecSize && frames > 1
                            ? (int) ((long long) f * (long long) (length - kSpecSize) / (frames - 1))
                            : 0;
      for (int i = 0; i < kSpecSize; ++i)
      {
        const int idx = start + i;
        float x = 0.0f;
        if (idx < length)
          x = buf.size() > 1 ? 0.5f * (buf[0][(size_t) idx] + buf[1][(size_t) idx])
                             : buf[0][(size_t) idx];
        specRe[(size_t) i] = x * specWin[(size_t) i];
        specIm[(size_t) i] = 0.0f;
      }
      fftRadix2 (specRe, specIm);

      for (int k = 0; k < kSpecBins; ++k)
      {
        const float re = specRe[(size_t) k];
        const float im = specIm[(size_t) k];
        const float mag = std::sqrt (re * re + im * im);
        v.specMag[(size_t) k] += mag;
        if (f == 0)
          v.specPhase[(size_t) k] = (k == 0 || k == kSpecBins - 1) ? 0.0
                                                                    : (double) std::atan2 (im, re);
      }
    }

    double energy = 0.0;
    for (int k = 0; k < kSpecBins; ++k)
    {
      v.specMag[(size_t) k] /= (float) frames;
      energy += (double) v.specMag[(size_t) k] * (double) v.specMag[(size_t) k];
    }
    if (energy < 1.0e-8)
      return false;

    std::fill (v.specOla.begin(), v.specOla.end(), 0.0f);
    v.specReadPos = 0;
    v.specCountdown = 0;
    v.spectral = true;
    return true;
  }

  /// Produces the next Hann-windowed, inverse-FFT frame of the frozen
  /// spectrum and overlap-adds it into the voice's OLA ring. Bin phases
  /// advance at the bin centre frequency (phase vocoder).
  void synthesizeSpectralFrame (Voice& v)
  {
    const int half = kSpecSize / 2;
    for (int k = 0; k <= half; ++k)
    {
      const float mag = v.specMag[(size_t) k];
      float re, im;
      if (k == 0 || k == half)
      {
        re = mag;
        im = 0.0f;
      }
      else
      {
        re = mag * (float) std::cos (v.specPhase[(size_t) k]);
        im = mag * (float) std::sin (v.specPhase[(size_t) k]);
      }
      specRe[(size_t) k] = re;
      specIm[(size_t) k] = im;
      if (k > 0 && k < half)
      {
        specRe[(size_t) (kSpecSize - k)] = re;
        specIm[(size_t) (kSpecSize - k)] = -im;
      }
    }

    ifftRadix2 (specRe, specIm);

    for (int n = 0; n < kSpecSize; ++n)
    {
      const float y = specRe[(size_t) n] * specWin[(size_t) n] * kSpecOlaNorm;
      const int idx = v.specReadPos + n;
      v.specOla[(size_t) (idx >= kSpecSize ? idx - kSpecSize : idx)] += y;
    }

    for (int k = 1; k < half; ++k)
    {
      double ph = v.specPhase[(size_t) k] + 2.0 * M_PI * (double) k * (double) kSpecHop / (double) kSpecSize;
      if (ph > 2.0 * M_PI)
        ph -= 2.0 * M_PI * std::floor (ph / (2.0 * M_PI));
      v.specPhase[(size_t) k] = ph;
    }
  }

  float readSpectral (Voice& v)
  {
    if (v.specCountdown <= 0)
    {
      synthesizeSpectralFrame (v);
      v.specCountdown = kSpecHop;
    }
    --v.specCountdown;
    const float y = v.specOla[(size_t) v.specReadPos];
    v.specOla[(size_t) v.specReadPos] = 0.0f;
    v.specReadPos = (v.specReadPos + 1) % kSpecSize;
    return y;
  }

  void finalizeCopy (Voice& v)
  {
    v.copying = false;
    if (v.pendingSynth)
    {
      analyzePartialsInto (v.buf, v.length, (double) v.pitchHz, v.partials);
      v.synth = ! v.partials.empty();
      v.pendingSynth = false;
    }
    if (v.pendingSpectral)
    {
      v.pendingSpectral = false;
      analyzeSpectralInto (v.buf, v.length, v);
    }
    if (v.pendingFadeIn > 0.0f)
    {
      v.env = 0.0f;
      v.envTarget = 1.0f;
      v.envStep = 1.0f / (v.pendingFadeIn * (float) sr);
    }
    else
    {
      v.env = 1.0f;
      v.envTarget = 1.0f;
      v.envStep = 0.0f;
    }
    v.pendingFadeIn = 0.0f;
  }

  /// Audio thread: copies the next chunk of every deferred capture. Called
  /// once per process() block before rendering, never while `resizing`.
  void serviceCopies()
  {
    for (auto& v : voices)
    {
      if (! v.active || ! v.copying)
        continue;

      const int remain = v.copyTotal - v.copyDone;
      const int chunk = std::min (remain, kCopyChunkSamples);
      const int srcBase = (v.copySrcStart + v.copyDone) % ringLen;
      for (int ch = 0; ch < nch; ++ch)
      {
        const int first = std::min (chunk, ringLen - srcBase);
        std::memcpy (v.buf[(size_t) ch].data() + v.copyDone,
                     ring[(size_t) ch].data() + srcBase,
                     sizeof (float) * (size_t) first);
        if (chunk > first)
          std::memcpy (v.buf[(size_t) ch].data() + v.copyDone + first,
                       ring[(size_t) ch].data(),
                       sizeof (float) * (size_t) (chunk - first));
      }
      v.copyDone += chunk;
      if (v.copyDone >= v.copyTotal)
        finalizeCopy (v);
    }
  }

  /// Allocates the per-voice loop buffers and sizes the ring for `seconds` of
  /// loop. Message thread only. Returns false when a freeze is sounding or a
  /// capture is in flight (retry later).
  bool reserveVoiceCapacity (double seconds)
  {
    if (activeVoicesImpl() > 0 || anyVoiceCopying())
      return false;

    const double loopSec = clampd (seconds, 0.1, kMaxLoopSeconds + 1.0);
    const int desiredRing = ringSamplesForSeconds (loopSec);
    const int loopSamples = (int) std::lround (loopSec * sr);
    const int safety = (int) std::lround (0.5 * sr);
    const int desiredCapacity = clampi (loopSamples, 1024,
                                        std::max (1024, desiredRing - preRoll - 1 - safety));
    if (desiredRing == ringLen && desiredCapacity == voiceCapacity && ! voices.empty()
        && voices[0].buf.size() == (size_t) nch)
      return true;

    // Handshake: a capture that started before `resizing` bails out, and we
    // wait for one already running (or a block touching the ring) to finish
    // before reallocating. The audio thread sees `resizing` and skips the ring
    // for the few blocks this takes.
    resizing.store (true, std::memory_order_seq_cst);
    while (captureInProgress.load (std::memory_order_seq_cst)
           || processing.load (std::memory_order_seq_cst))
      std::this_thread::sleep_for (std::chrono::milliseconds (1));

    if (desiredRing != ringLen)
    {
      ringLen = desiredRing;
      ring.assign ((size_t) nch, std::vector<float> ((size_t) ringLen, 0.0f));
      writePos = 0;
    }
    voiceCapacity = desiredCapacity;
    for (auto& v : voices)
      v.prepare (nch, desiredCapacity);

    resizing.store (false, std::memory_order_seq_cst);
    return true;
  }

  void captureForPress()
  {
    switch (mode)
    {
      case Mode::ClassicFast:
        capture (0.005, 0.010, true, 0.0f, false, 0.0);
        break;
      case Mode::ClassicSlow:
      {
        double in = 0.2, out = 0.4;
        classicFades (in, out);
        capture (in, 0.010, true, 0.0f, false, 0.0);
        break;
      }
      case Mode::ClassicLatch:
        capture (0.005, 0.010, true, 0.0f, false, 0.0);
        break;
      case Mode::PicoLatch:
      {
        const float layer = clampf (params.speedLayer, 0.0f, 1.0f);
        const double gliss = clampd (params.gliss, 0.0, 1.0) * 2.0;
        capture (gliss > 0.0 ? gliss : 0.005, gliss > 0.0 ? gliss : 0.010,
                 layer <= 0.0f, layer, false, 0.0, gliss);
        break;
      }
      case Mode::PicoMoment:
      {
        const double t = picoMomentSeconds();
        capture (t, t, true, 0.0f, false, 0.0, clampd (params.gliss, 0.0, 1.0) * 2.0);
        break;
      }
      case Mode::PicoAuto:
        if (! engaged)
        {
          engaged = true;
          capture (params.autoAttack ? autoAttackSeconds() : 0.005, 0.010, true, 0.0f, false, 0.0,
                   clampd (params.gliss, 0.0, 1.0) * 2.0);
        }
        break;
    }
  }

  void releaseFootswitch()
  {
    switch (mode)
    {
      case Mode::ClassicFast:
        for (auto& v : voices)
          startEnv (v, 0.0f, 0.002);
        break;
      case Mode::ClassicSlow:
      {
        double in = 0.2, out = 0.4;
        classicFades (in, out);
        for (auto& v : voices)
          startEnv (v, 0.0f, out);
        break;
      }
      case Mode::PicoMoment:
      {
        const double t = picoMomentSeconds();
        for (auto& v : voices)
          startEnv (v, 0.0f, t);
        break;
      }
      case Mode::ClassicLatch:
      case Mode::PicoLatch:
        break;
      case Mode::PicoAuto:
        break;
    }
  }

  void fadeAllOut (double seconds)
  {
    for (auto& v : voices)
    {
      startEnv (v, 0.0f, seconds);
      startGain (v, 0.0f, seconds);
    }
  }

  bool popLayer()
  {
    Voice* newest = nullptr;
    for (auto& v : voices)
    {
      if (! v.active || v.popping)
        continue;
      if (newest == nullptr || v.id > newest->id)
        newest = &v;
    }
    if (newest == nullptr)
      return false;

    newest->popping = true;
    startEnv (*newest, 0.0f, 0.020);
    for (auto& v : voices)
      if (&v != newest && v.active && ! v.popping)
        startGain (v, v.gainBeforeLayer, 0.020);
    return true;
  }

  void detectOnset (float x)
  {
    if (mode != Mode::PicoAuto || ! engaged || footDown)
    {
      fftFill = 0;
      return;
    }

    if (fftFill < 0 || fftFill >= kFftSize)
      fftFill = 0;
    fftFrame[(size_t) fftFill++] = x;
    if (fftFill < kFftSize)
      return;

    float rms = 0.0f;
    for (int i = 0; i < kFftSize; ++i)
    {
      const float w = fftFrame[(size_t) i] * fftWindow[(size_t) i];
      rms += w * w;
      fftRe[(size_t) i] = w;
      fftIm[(size_t) i] = 0.0f;
    }
    rms = std::sqrt (rms / (float) kFftSize);

    fftRadix2 (fftRe, fftIm);

    float flux = 0.0f;
    float magSum = 0.0f;
    for (int k = 1; k < kFftSize / 2; ++k)
    {
      const float mag = std::sqrt (fftRe[(size_t) k] * fftRe[(size_t) k]
                                   + fftIm[(size_t) k] * fftIm[(size_t) k]);
      flux += std::max (0.0f, mag - prevMag[(size_t) k]);
      magSum += mag;
      prevMag[(size_t) k] = mag;
    }

    const float normFlux = flux / (magSum + 1.0e-6f);
    fluxAvg = 0.95f * fluxAvg + 0.05f * normFlux;

    if (rms > 0.004f && normFlux > fluxAvg * 1.8f + 0.010f && normFlux > 0.020f
        && now - lastOnset > refractorySamples())
    {
      lastOnset = now;
      fluxAvg = std::max (fluxAvg, normFlux);
      const double attackTime = params.autoAttack ? autoAttackSeconds() : 0.005;
      const double decay = autoDecaySeconds();
      capture (attackTime, 0.010, false, 1.0f, true, decay,
               clampd (params.gliss, 0.0, 1.0) * 2.0);
    }

    fftFill = kFftSize - kFftHop;
    std::memmove (fftFrame.data(), fftFrame.data() + kFftHop,
                  sizeof (float) * (size_t) fftFill);
  }

  double sampleAt (const Voice& v, int ch, double p) const
  {
    if (v.xfade > 0 && p >= (double) (v.length - v.xfade))
    {
      const double t = (p - (double) (v.length - v.xfade)) / (double) v.xfade;
      const double a = readAt (v, ch, p);
      const double b = readAt (v, ch, p - (double) (v.length - v.xfade));
      return a * (1.0 - t) + b * t;
    }
    return readAt (v, ch, p);
  }

  void renderVoiceSample (Voice& v, float& outL, float& outR)
  {
    if (! v.active || v.copying)
      return;

    if (v.useDecay)
    {
      v.gain *= v.decayCoeff;
      if (v.gain < 1.0e-5f)
        v.gain = 0.0f;
    }
    else if (v.gainStep != 0.0f)
    {
      v.gain += v.gainStep;
      if ((v.gainStep > 0.0f && v.gain >= v.gainTarget)
          || (v.gainStep < 0.0f && v.gain <= v.gainTarget))
      {
        v.gain = v.gainTarget;
        v.gainStep = 0.0f;
      }
    }

    if (v.envStep != 0.0f)
    {
      v.env += v.envStep;
      if ((v.envStep > 0.0f && v.env >= v.envTarget)
          || (v.envStep < 0.0f && v.env <= v.envTarget))
      {
        v.env = v.envTarget;
        v.envStep = 0.0f;
      }
    }

    float cycleGain = 1.0f;
    if (! v.synth && ! v.spectral && v.cycleFade > 0 && v.length > v.xfade)
    {
      double rel = v.phase - (double) (v.length - v.xfade);
      if (rel < 0.0)
        rel += (double) v.length;
      if (rel < (double) v.cycleFade)
        cycleGain = (float) (rel / (double) v.cycleFade);
    }

    if (v.rateRampRemaining > 0)
    {
      v.rate += v.rateStep;
      --v.rateRampRemaining;
      if (v.rateRampRemaining == 0)
        v.rate = v.rateTarget;
    }

    const float level = v.gain * v.env * cycleGain;
    if (level > 0.0f && v.spectral)
    {
      // Frozen spectrum: no loop periodicity, works for chords and noise.
      const float s = readSpectral (v);
      outL += s * level;
      if (nch > 1)
        outR += s * level;
    }
    else if (level > 0.0f && v.synth)
    {
      // Additive resynthesis: stable oscillators at the captured harmonic
      // frequencies. MOTION adds a slow per-partial amplitude drift and a
      // small detune so the note breathes instead of sounding static.
      const double motion = clampd (params.motion, 0.0, 1.0);
      double s = 0.0;
      for (auto& p : v.partials)
      {
        double amp = (double) p.amp;
        if (motion > 0.0)
        {
          amp *= 1.0 + motion * 0.12 * std::sin (p.driftPhase);
          p.driftPhase += 2.0 * M_PI * p.driftHz / sr;
          if (p.driftPhase > 2.0 * M_PI)
            p.driftPhase -= 2.0 * M_PI;
        }
        s += amp * std::sin (p.phase);
        p.phase += 2.0 * M_PI * p.freq * (1.0 + v.synthDetune) / sr;
        if (p.phase > 2.0 * M_PI)
          p.phase -= 2.0 * M_PI;
      }
      const float mono = (float) (s * 0.5);
      outL += mono * level;
      if (nch > 1)
      {
        // A quarter-cycle phase offset on the right channel widens the
        // resynthesis without adding a second oscillator bank.
        double sr2 = 0.0;
        for (const auto& p : v.partials)
          sr2 += (double) p.amp * std::sin (p.phase + 0.5);
        outR += (float) (sr2 * 0.5) * level;
      }
    }
    else if (level > 0.0f)
    {
      const double p = v.phase;
      outL += (float) sampleAt (v, 0, p) * level;
      if (nch > 1)
        outR += (float) sampleAt (v, 1, p) * level;
    }

    const double motion = clampd (params.motion, 0.0, 1.0);
    double effectiveRate = v.rate;
    if (motion > 0.0)
    {
      const double cents = motion * 4.0 * std::sin (v.modPhase);
      effectiveRate *= 1.0 + cents * 0.0005776;  // 2^(cents/1200)-1, linearized
      v.modPhase += 2.0 * M_PI * v.modHz / sr;
      if (v.modPhase > 2.0 * M_PI)
        v.modPhase -= 2.0 * M_PI;
    }

    if (! v.synth && ! v.spectral)
    {
      v.phase += effectiveRate;
      while (v.phase >= (double) v.length)
        v.phase -= (double) (v.length - v.xfade);
      if (v.phase < 0.0)
        v.phase = 0.0;
    }

    const bool deadGain = v.gain <= 1.0e-5f && v.gainTarget <= 1.0e-5f;
    const bool deadEnv = v.env <= 1.0e-5f && v.envTarget <= 1.0e-5f;
    if (deadGain || deadEnv)
      v.active = false;
  }
};

FreezeEngine::FreezeEngine() : impl (new Impl()) {}
FreezeEngine::~FreezeEngine() = default;

void FreezeEngine::prepare (double sampleRate, int maxBlockSize, int numChannels)
{
  auto& d = *impl;
  d.sr = sampleRate > 0.0 ? sampleRate : 48000.0;
  d.nch = std::max (1, std::min (2, numChannels));
  d.maxBlock = std::max (1, maxBlockSize);
  d.ringLen = 0;  // sized by reserveVoiceCapacity() below
  d.ring.clear();
  d.preRoll = std::max (1, (int) std::lround (kPreRollSeconds * d.sr));
  d.gainCoeff = (float) (1.0 - std::exp (-1.0 / (0.005 * d.sr)));
  d.agcAttack = (float) (1.0 - std::exp (-1.0 / (0.010 * d.sr)));
  d.agcRelease = (float) (1.0 - std::exp (-1.0 / (0.200 * d.sr)));
  d.agcGainCoeff = (float) (1.0 - std::exp (-1.0 / (0.120 * d.sr)));
  d.diffuseNet.prepare (d.sr, d.nch);
  d.fftFrame.assign (kFftSize, 0.0f);
  d.fftWindow.resize (kFftSize);
  for (int i = 0; i < kFftSize; ++i)
    d.fftWindow[(size_t) i] = 0.5f - 0.5f * (float) std::cos (2.0 * M_PI * i / (double) (kFftSize - 1));
  d.fftRe.assign (kFftSize, 0.0f);
  d.fftIm.assign (kFftSize, 0.0f);
  d.prevMag.assign (kFftSize / 2, 0.0f);
  d.diffL.assign (3, Allpass());
  d.diffR.assign (3, Allpass());
  const double diffDelays[3] = { 0.007, 0.013, 0.023 };
  for (int i = 0; i < 3; ++i)
  {
    const int len = std::max (1, (int) std::lround (diffDelays[i] * d.sr));
    d.diffL[(size_t) i].prepare (len);
    d.diffR[(size_t) i].prepare (len);
  }
  d.voices.assign ((size_t) kMaxVoices, Voice());
  for (auto& v : d.voices)
    v.resetForCapture();

  d.yinX.assign (1024, 0.0f);
  const int maxLag = std::min (512, (int) (d.sr / 70.0) + 2);
  d.yinDiff.assign ((size_t) maxLag + 2, 0.0f);
  d.yinCmnd.assign ((size_t) maxLag + 2, 0.0f);
  d.onsetEnv.assign (4096, 0.0f);
  d.partialMono.assign (8192, 0.0f);
  d.specRe.assign (kSpecSize, 0.0f);
  d.specIm.assign (kSpecSize, 0.0f);
  d.specWin.assign (kSpecSize, 0.0f);
  for (int i = 0; i < kSpecSize; ++i)  // periodic Hann (OLA sum = 1.5)
    d.specWin[(size_t) i] = 0.5f - 0.5f * (float) std::cos (2.0 * M_PI * (double) i / (double) kSpecSize);

  // Default reserve: enough for the current LOOP plus headroom.
  d.reserveVoiceCapacity (std::max (2.0, (double) d.params.loopLengthSec + 0.5));
  reset();
}

void FreezeEngine::reset()
{
  auto& d = *impl;
  for (auto& ch : d.ring)
    std::fill (ch.begin(), ch.end(), 0.0f);
  d.writePos = 0;
  for (auto& v : d.voices)
    v.resetForCapture();
  d.now = 0;
  d.lastPress = -1000000000;
  d.lastOnset = -1000000000;
  d.engaged = false;
  d.footDown = false;
  d.bypassed = false;
  d.hybridClearAt = -1;
  d.dryCur = d.dryTarget;
  d.effCur = 0.0f;
  d.effTarget = 0.0f;
  d.agcEnv = 0.0f;
  d.agcGain = 1.0f;
  d.diffuseNet.reset();
  d.fftFill = 0;
  d.fluxAvg = 0.0f;
  std::fill (d.prevMag.begin(), d.prevMag.end(), 0.0f);
  for (auto& a : d.diffL)
    a.reset();
  for (auto& a : d.diffR)
    a.reset();
  d.updateTargets();
}

void FreezeEngine::setMode (Mode m)
{
  auto& d = *impl;
  d.mode = m;
  d.engaged = false;
  d.footDown = false;
  for (auto& v : d.voices)
    v.resetForCapture();
  d.updateTargets();
}

Mode FreezeEngine::getMode() const
{
  return impl->mode;
}

void FreezeEngine::setParams (const FreezeParams& p)
{
  auto& d = *impl;
  d.params = p;
  d.params.dry = clampf (d.params.dry, 0.0f, 1.0f);
  d.params.effect = clampf (d.params.effect, 0.0f, 1.0f);
  d.params.speedLayer = clampf (d.params.speedLayer, 0.0f, 1.0f);
  d.params.gliss = clampf (d.params.gliss, 0.0f, 1.0f);
  d.params.attack = clampf (d.params.attack, 0.0f, 1.0f);
  d.params.diffusion = clampf (d.params.diffusion, 0.0f, 1.0f);
  d.params.motion = clampf (d.params.motion, 0.0f, 1.0f);
  d.params.loopLengthSec = clampf (d.params.loopLengthSec, (float) kMinLoopSeconds, (float) kMaxLoopSeconds);
  d.updateTargets();
}

const FreezeParams& FreezeEngine::getParams() const
{
  return impl->params;
}

bool FreezeEngine::popLayer()
{
  return impl->popLayer();
}

void FreezeEngine::setFootswitch (bool down)
{
  auto& d = *impl;
  if (down == d.footDown)
    return;

  d.footDown = down;

  if (down)
  {
    const bool doubleTap = d.now - d.lastPress <= d.doubleTapSamples();
    const bool latched = d.mode == Mode::ClassicLatch || d.mode == Mode::PicoLatch || d.mode == Mode::PicoAuto;

    if (latched && doubleTap && d.engaged)
    {
      d.engaged = false;
      d.fadeAllOut (0.010);
      d.lastPress = d.now;
      return;
    }

    if (d.mode == Mode::PicoAuto)
    {
      if (! d.engaged)
      {
        d.engaged = true;
        d.capture (d.params.autoAttack ? d.autoAttackSeconds() : 0.005, 0.010, true, 0.0f, false, 0.0,
                   clampd (d.params.gliss, 0.0, 1.0) * 2.0);
      }
      // While held, Auto stops accepting new notes (footDown is checked in
      // detectOnset()); release resumes.
    }
    else
    {
      d.captureForPress();
      d.engaged = true;
    }

    d.lastPress = d.now;
  }
  else
  {
    d.releaseFootswitch();
  }
}

void FreezeEngine::setBypass (bool bypassed)
{
  auto& d = *impl;
  if (d.bypassed == bypassed)
    return;

  d.bypassed = bypassed;
  d.updateTargets();

  if (bypassed)
  {
    if (d.params.bypass == BypassMode::Analog)
    {
      d.fadeAllOut (0.005);
      d.hybridClearAt = d.now + (int64_t) (0.02 * d.sr);
    }
    else if (d.params.bypass == BypassMode::Hybrid)
    {
      d.hybridClearAt = d.now + (int64_t) (1.0 * d.sr);
    }
    else
    {
      d.hybridClearAt = -1;
    }
  }
  else
  {
    d.hybridClearAt = -1;
  }
}

bool FreezeEngine::isBypassed() const
{
  return impl->bypassed;
}

void FreezeEngine::process (float* const* channels, int numSamples)
{
  auto& d = *impl;
  if (channels == nullptr || numSamples <= 0 || d.ringLen <= 0)
    return;

  // `processing` is the ring handshake for reserveVoiceCapacity(): the reserve
  // waits for this block to end, and while `resizing` is set a new block
  // leaves the ring alone.
  d.processing.store (true, std::memory_order_seq_cst);
  const bool resizePending = d.resizing.load (std::memory_order_seq_cst);
  if (! resizePending)
    d.serviceCopies();

  for (int i = 0; i < numSamples; ++i)
  {
    const float inL = channels[0][i];
    const float inR = d.nch > 1 && channels[1] != nullptr ? channels[1][i] : inL;

    if (! resizePending)
    {
      d.ring[0][(size_t) d.writePos] = inL;
      if (d.nch > 1)
        d.ring[1][(size_t) d.writePos] = inR;
      d.writePos = (d.writePos + 1) % d.ringLen;
    }

    d.dryCur += (d.dryTarget - d.dryCur) * d.gainCoeff;
    d.effCur += (d.effTarget - d.effCur) * d.gainCoeff;

    if (! resizePending)
      d.detectOnset (0.5f * (inL + inR));

    float wetL = 0.0f;
    float wetR = 0.0f;
    for (auto& v : d.voices)
      d.renderVoiceSample (v, wetL, wetR);

    if (d.params.character == Character::Diffuse)
    {
      // Keep a little of the direct loop under the diffuse tail: a pure FDN
      // can null on a sustained tone (modal beating), and the direct signal
      // keeps the level steady while the tail supplies the smear.
      const float directL = wetL;
      const float directR = wetR;
      d.diffuseNet.process (wetL, wetR);
      wetL = 0.75f * wetL + 0.25f * directL;
      wetR = 0.75f * wetR + 0.25f * directR;
    }

    if (d.params.agc)
    {
      const float mono = 0.5f * (wetL + wetR);
      const float rect = std::fabs (mono);
      d.agcEnv += (rect > d.agcEnv ? d.agcAttack : d.agcRelease) * (rect - d.agcEnv);
      const float agcTarget = d.agcEnv > 0.003f
                                  ? clampf (0.18f / d.agcEnv, 0.35f, 3.0f)
                                  : 1.0f;
      d.agcGain += (agcTarget - d.agcGain) * d.agcGainCoeff;
      wetL *= d.agcGain;
      wetR *= d.agcGain;
    }

    const float diffusion = clampf (d.params.diffusion, 0.0f, 1.0f);
    if (diffusion > 0.0f)
    {
      // Series allpasses: magnitude-preserving, so the diffusion control
      // changes the phase/character without a dry/wet level dip.
      const float g = 0.30f + 0.40f * diffusion;
      for (auto& a : d.diffL)
      {
        a.g = g;
        wetL = a.process (wetL);
      }
      for (auto& a : d.diffR)
      {
        a.g = g;
        wetR = a.process (wetR);
      }
    }

    const float dry = d.dryCur;
    const float eff = d.effCur;
    channels[0][i] = inL * dry + softLimit (wetL) * eff;
    if (d.nch > 1 && channels[1] != nullptr)
      channels[1][i] = inR * dry + softLimit (wetR) * eff;

    ++d.now;
  }

  if (d.bypassed && d.hybridClearAt >= 0 && d.now >= d.hybridClearAt)
  {
    for (auto& v : d.voices)
      v.resetForCapture();
    d.hybridClearAt = -1;
  }

  d.processing.store (false, std::memory_order_seq_cst);
}

bool FreezeEngine::isActive() const
{
  const auto& d = *impl;
  if (d.bypassed)
    return false;
  for (const auto& v : d.voices)
    if (v.active && (v.gain * v.env) > 1.0e-4f)
      return true;
  return false;
}

bool FreezeEngine::reserveLoopCapacity (double seconds)
{
  return impl->reserveVoiceCapacity (seconds);
}

bool FreezeEngine::lastCaptureNoteLocked() const { return impl->lastNoteLocked; }

float FreezeEngine::lastCapturePitchHz() const { return impl->lastPitchHz; }

int FreezeEngine::activeVoices() const { return impl->activeVoicesImpl(); }

float FreezeEngine::wetLevel() const
{
  return impl->effCur;
}

double FreezeEngine::getSampleRate() const
{
  return impl->sr;
}

int FreezeEngine::getNumChannels() const
{
  return impl->nch;
}

} // namespace icecrystal
