#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <vector>

#include "services/Services.h"

namespace t3k::ui
{

/// Functional IceCrystal freeze panel. It floats over the editor as a modal
/// sheet; the sound is in FreezeEngine, this is only the control surface.
class FreezeView : public juce::Component, private juce::Timer
{
public:
  explicit FreezeView (Services& services);
  ~FreezeView() override;

  std::function<void()> onClose;

  void paint (juce::Graphics& g) override;
  void resized() override;
  void mouseDown (const juce::MouseEvent& e) override;
  void timerCallback() override;

private:
  class Stomp;

  void bindSlider (juce::Slider& slider, const juce::String& id);
  void bindChoice (juce::ComboBox& box, const juce::String& id, const juce::StringArray& items);
  void bindToggle (juce::ToggleButton& button, const juce::String& id);
  void onStomp (bool down);

  Services& services_;

  juce::Rectangle<int> panel_;

  juce::Label title_, subtitle_, layersLabel_, pitchLabel_;
  juce::Label dryLabel_, effectLabel_, speedLabel_, glissLabel_, attackLabel_, diffusionLabel_, loopLabel_, motionLabel_;
  juce::ComboBox mode_, classicFade_, bypassMode_, character_;
  juce::Slider dry_, effect_, speed_, gliss_, attack_, diffusion_, loop_, motion_;
  juce::ToggleButton enabled_ {"POWER"};
  juce::ToggleButton autoAttack_ {"AUTO ATTACK"};
  juce::TextButton pop_ {"- LAYER"};
  std::unique_ptr<Stomp> stomp_;
  juce::TextButton close_ {"CLOSE"};

  std::vector<std::unique_ptr<juce::ParameterAttachment>> attachments_;
  juce::RangedAudioParameter* enabledParam_ = nullptr;
  juce::RangedAudioParameter* footswitchParam_ = nullptr;
  juce::RangedAudioParameter* popParam_ = nullptr;
  std::unique_ptr<juce::ParameterAttachment> enabledAttachment_;
  bool freezeLit_ = false;

  JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FreezeView)
};

} // namespace t3k::ui
