#pragma once

#include <cstdint>
#include <memory>

namespace icecrystal
{

/// Operating modes. The Classic ones mirror the 2010 EHX Freeze; the Pico ones
/// mirror the 2023 Pico Deep Freeze.
/// Sound character of a frozen capture. Note is the period-locked loop; the
/// other two are the v0.2 engines.
enum class Character
{
  Note = 0,     ///< period-locked time-domain loop (default)
  Diffuse = 1,  ///< loop fed through a modulated diffuse feedback network
  Synth = 2,    ///< additive resynthesis of the captured harmonics
  Spectral = 3  ///< STFT magnitude hold: frozen spectrum for chords/noise
};

enum class Mode
{
  ClassicFast,
  ClassicSlow,
  ClassicLatch,
  PicoLatch,
  PicoMoment,
  PicoAuto
};

enum class BypassMode
{
  Digital,
  Analog,
  Hybrid
};

struct FreezeParams
{
  /// Dry level (Pico). Classic modes force this to 1.0 (the original Freeze
  /// always passes dry at unity).
  float dry = 1.0f;
  /// Effect (wet) level.
  float effect = 0.8f;
  /// SPEED/LAYER: mode dependent, 0..1.
  ///  - ClassicSlow: selects one of the three fade presets (0..1/3, 1/3..2/3, 2/3..1)
  ///  - PicoLatch: volume of the previous layers at the moment of capture
  ///  - PicoMoment: attack/decay time (5 ms .. 2 s, log)
  ///  - PicoAuto: decay time (50 ms .. infinite) or attack time
  float speedLayer = 0.5f;
  /// GLISS: 0..1 mapped to 0..2 s morph time between frozen sounds.
  float gliss = 0.0f;
  /// ATTACK/SMOOTH: 0 = keep the captured attack, 1 = fade it into a pad.
  /// Increases the seam crossfade and adds a per-loop fade-in, so a sharp
  /// pick attack stops repeating while the sustain stays.
  float attack = 0.0f;
  /// DIFFUSION: 0..1 allpass diffusion after the loop, for the reverb-ish
  /// "infinite reverb" character of the original Freeze.
  float diffusion = 0.0f;
  /// MOTION: 0..1 slow read-rate modulation (up to +-4 cents) that keeps a
  /// frozen note from sounding like a static loop.
  float motion = 0.15f;
  /// Slow wet AGC (on by default). Tests/tools can disable it to inspect the
  /// raw envelope of the loop.
  bool agc = true;
  /// v0.2 sound character (see Character).
  Character character = Character::Note;

  /// Trim the most recent attack from the captured window (on by default), so
  /// a short note does not loop its silence/attack. Disable for a raw looper.
  bool autoTrim = true;
  /// PicoAuto: true = SPEED controls attack, false = decay.
  bool autoAttack = false;
  BypassMode bypass = BypassMode::Digital;
  /// ClassicSlow fade preset: 0 = 200/400 ms, 1 = 200/1000 ms, 2 = 800/3200 ms.
  /// Ignored unless a ClassicSlow is active (speedLayer is used if this is out
  /// of range).
  int classicFadePreset = 0;
  /// Loop buffer length in seconds (audible period is slightly shorter because
  /// of the seam crossfade).
  float loopLengthSec = 0.35f;
};

/// A dependency-free freeze/sustain engine.
///
/// Threading: all setters and process() are expected to be called from the
/// audio thread (or while the audio thread is stopped). The JUCE integration
/// updates parameters once per block before process().
class FreezeEngine
{
public:
  FreezeEngine();
  ~FreezeEngine();

  FreezeEngine (const FreezeEngine&) = delete;
  FreezeEngine& operator= (const FreezeEngine&) = delete;

  void prepare (double sampleRate, int maxBlockSize, int numChannels);
  void reset();

  void setMode (Mode mode);
  Mode getMode() const;

  void setParams (const FreezeParams& params);
  const FreezeParams& getParams() const;

  /// Edge-triggered footswitch. Call with the current physical state; the
  /// engine debounces and implements double-tap/latch behaviour internally.
  void setFootswitch (bool down);

  /// Remove the newest layer (Pico Latch/Auto) and restore the previous
  /// layers' gains. Returns false when there is nothing to pop.
  bool popLayer();

  /// Host/plugin bypass. Digital keeps the freeze state, Analog drops it,
  /// Hybrid drops it after a short tail.
  void setBypass (bool bypassed);
  bool isBypassed() const;

  /// In-place processing. `channels` must contain getNumChannels() pointers to
  /// at least numSamples floats. Mono engines may pass one pointer.
  void process (float* const* channels, int numSamples);

  /// Reserves the per-voice loop buffers for `seconds` of audio. Call from
  /// the message thread when the LOOP control changes; the audio thread then
  /// never allocates during a capture.
  /// Returns false when a freeze is sounding and the buffers were not
  /// resized (call again later).
  bool reserveLoopCapacity (double seconds);

  bool isActive() const;
  int activeVoices() const;

  /// Result of the most recent capture's pitch analysis: true when the loop
  /// was snapped to whole periods, and the detected fundamental (0 = none).
  bool lastCaptureNoteLocked() const;
  float lastCapturePitchHz() const;
  float wetLevel() const;
  double getSampleRate() const;
  int getNumChannels() const;

private:
  struct Impl;
  std::unique_ptr<Impl> impl;
};

} // namespace icecrystal
