#include "FreezeView.h"

#include "core/Fonts.h"
#include "core/Theme.h"

#include <cmath>

namespace t3k::ui
{

namespace
{
juce::Colour panelBg() { return theme::kPanelBg; }
juce::Colour accent() { return theme::kBrandBlue; }

void styleKnob (juce::Slider& s)
{
  s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
  s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 64, 18);
  s.setRange (0.0, 1.0, 0.0001);
  s.setNumDecimalPlacesToDisplay (2);
  s.setColour (juce::Slider::rotarySliderFillColourId, accent());
  s.setColour (juce::Slider::rotarySliderOutlineColourId, theme::kBorder);
  s.setColour (juce::Slider::thumbColourId, theme::kWhite);
  s.setColour (juce::Slider::textBoxTextColourId, theme::kWhite);
  s.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
  s.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
}

void styleLabel (juce::Label& l, const juce::String& text, bool bold = false)
{
  l.setText (text, juce::dontSendNotification);
  l.setJustificationType (juce::Justification::centred);
  l.setFont (Fonts::sans (11.0f, bold));
  l.setColour (juce::Label::textColourId, theme::kMuted);
  l.setInterceptsMouseClicks (false, false);
}

void styleCombo (juce::ComboBox& c)
{
  c.setColour (juce::ComboBox::backgroundColourId, theme::kSurfaceRaised);
  c.setColour (juce::ComboBox::textColourId, theme::kWhite);
  c.setColour (juce::ComboBox::outlineColourId, theme::kBorder);
  c.setColour (juce::ComboBox::arrowColourId, theme::kMuted);
}
} // namespace

//==============================================================================
class FreezeView::Stomp : public juce::Component
{
public:
  std::function<void (bool)> onPress;

  void setLit (bool lit)
  {
    if (lit_ == lit)
      return;
    lit_ = lit;
    repaint();
  }

  void mouseDown (const juce::MouseEvent&) override
  {
    pressed_ = true;
    repaint();
    if (onPress)
      onPress (true);
  }

  void mouseUp (const juce::MouseEvent&) override
  {
    if (! pressed_)
      return;
    pressed_ = false;
    repaint();
    if (onPress)
      onPress (false);
  }

  void mouseExit (const juce::MouseEvent&) override
  {
    if (! pressed_)
      return;
    pressed_ = false;
    repaint();
    if (onPress)
      onPress (false);
  }

  void paint (juce::Graphics& g) override
  {
    auto r = getLocalBounds().toFloat().reduced (2.0f);
    const bool lit = pressed_ || lit_;
    const auto fill = pressed_ ? accent().withAlpha (0.85f)
                              : (lit_ ? accent().withAlpha (0.24f) : theme::kSurfaceRaised);
    g.setColour (fill);
    g.fillRoundedRectangle (r, 10.0f);
    g.setColour (lit ? accent() : theme::kBorder);
    g.drawRoundedRectangle (r, 10.0f, 1.5f);

    g.setColour (lit ? theme::kWhite : theme::kWhite.withAlpha (0.92f));
    g.setFont (Fonts::sans (18.0f, true));
    g.drawFittedText ("FREEZE", getLocalBounds().reduced (8), juce::Justification::centred, 1);

    g.setFont (Fonts::sans (10.0f));
    g.setColour (theme::kMuted);
    g.drawFittedText (pressed_ ? "HOLD" : (lit_ ? "ACTIVE" : "PRESS / HOLD"),
                      getLocalBounds().removeFromBottom (22), juce::Justification::centred, 1);
  }

private:
  bool pressed_ = false;
  bool lit_ = false;
};

//==============================================================================
FreezeView::FreezeView (Services& services) : services_ (services)
{
  setOpaque (false);
  setWantsKeyboardFocus (true);

  addAndMakeVisible (title_);
  title_.setText ("ICECRYSTAL FREEZE  v0.3", juce::dontSendNotification);
  title_.setFont (Fonts::sans (18.0f, true));
  title_.setColour (juce::Label::textColourId, theme::kWhite);
  title_.setJustificationType (juce::Justification::centredLeft);

  addAndMakeVisible (subtitle_);
  subtitle_.setText ("Pico Deep Freeze + Classic Freeze  |  SPACE = FREEZE", juce::dontSendNotification);
  subtitle_.setFont (Fonts::sans (11.0f));
  subtitle_.setColour (juce::Label::textColourId, theme::kMuted);
  subtitle_.setJustificationType (juce::Justification::centredLeft);

  addAndMakeVisible (mode_);
  styleCombo (mode_);
  bindChoice (mode_, "freezeMode",
              juce::StringArray {"CLASSIC FAST", "CLASSIC SLOW", "CLASSIC LATCH",
                                 "PICO LATCH", "PICO MOMENT", "PICO AUTO"});

  addAndMakeVisible (classicFade_);
  styleCombo (classicFade_);
  bindChoice (classicFade_, "freezeClassicFade",
              juce::StringArray {"FADE 200/400", "FADE 200/1000", "FADE 800/3200"});

  addAndMakeVisible (bypassMode_);
  styleCombo (bypassMode_);
  bindChoice (bypassMode_, "freezeBypassMode",
              juce::StringArray {"BYPASS DIGITAL", "BYPASS ANALOG", "BYPASS HYBRID"});

  addAndMakeVisible (character_);
  styleCombo (character_);
  bindChoice (character_, "freezeCharacter",
              juce::StringArray {"CHAR NOTE", "CHAR DIFFUSE", "CHAR SYNTH", "CHAR SPECTRAL"});

  for (auto* s : { &dry_, &effect_, &speed_, &gliss_, &attack_, &diffusion_, &loop_, &motion_ })
  {
    styleKnob (*s);
    addAndMakeVisible (*s);
  }
  bindSlider (dry_, "freezeDry");
  bindSlider (effect_, "freezeEffect");
  bindSlider (speed_, "freezeSpeed");
  bindSlider (gliss_, "freezeGliss");
  bindSlider (attack_, "freezeAttack");
  bindSlider (diffusion_, "freezeDiffusion");
  bindSlider (loop_, "freezeLoop");
  bindSlider (motion_, "freezeMotion");
  loop_.textFromValueFunction = [] (double v) {
    const double sec = 0.02 * std::pow (3000.0, v);
    if (sec < 1.0)
      return juce::String (juce::roundToInt (sec * 1000.0)) + " ms";
    return juce::String (sec, sec < 10.0 ? 2 : 1) + " s";
  };
  loop_.updateText();

  addAndMakeVisible (dryLabel_);
  addAndMakeVisible (effectLabel_);
  addAndMakeVisible (speedLabel_);
  addAndMakeVisible (glissLabel_);
  addAndMakeVisible (attackLabel_);
  addAndMakeVisible (diffusionLabel_);
  addAndMakeVisible (loopLabel_);
  addAndMakeVisible (motionLabel_);
  styleLabel (dryLabel_, "DRY", true);
  styleLabel (effectLabel_, "EFFECT", true);
  styleLabel (speedLabel_, "SPEED / LAYER", true);
  styleLabel (glissLabel_, "GLISS", true);
  styleLabel (attackLabel_, "SMOOTH", true);
  styleLabel (diffusionLabel_, "DIFFUSION", true);
  styleLabel (loopLabel_, "LOOP", true);
  styleLabel (motionLabel_, "MOTION", true);

  addAndMakeVisible (enabled_);
  enabled_.setColour (juce::ToggleButton::textColourId, theme::kWhite);
  enabled_.setColour (juce::ToggleButton::tickColourId, accent());
  bindToggle (enabled_, "freezeEnabled");

  addAndMakeVisible (autoAttack_);
  autoAttack_.setColour (juce::ToggleButton::textColourId, theme::kMuted);
  autoAttack_.setColour (juce::ToggleButton::tickColourId, accent());
  bindToggle (autoAttack_, "freezeAutoAttack");

  addAndMakeVisible (pop_);
  pop_.setColour (juce::TextButton::buttonColourId, theme::kSurfaceRaised);
  pop_.setColour (juce::TextButton::textColourOffId, theme::kMuted);
  pop_.onClick = [this] { services_.backend.popFreezeLayer(); };

  addAndMakeVisible (layersLabel_);
  layersLabel_.setJustificationType (juce::Justification::centredLeft);
  layersLabel_.setFont (Fonts::sans (11.0f));
  layersLabel_.setColour (juce::Label::textColourId, theme::kMuted);
  layersLabel_.setText ("LAYERS 0   CMD+DEL", juce::dontSendNotification);

  addAndMakeVisible (pitchLabel_);
  pitchLabel_.setJustificationType (juce::Justification::centredLeft);
  pitchLabel_.setFont (Fonts::sans (11.0f));
  pitchLabel_.setColour (juce::Label::textColourId, theme::kMuted);
  pitchLabel_.setText ("NOTE LOCK --", juce::dontSendNotification);

  stomp_ = std::make_unique<Stomp>();
  stomp_->onPress = [this] (bool down) { onStomp (down); };
  addAndMakeVisible (*stomp_);

  addAndMakeVisible (close_);
  close_.setColour (juce::TextButton::buttonColourId, theme::kSurfaceRaised);
  close_.setColour (juce::TextButton::textColourOffId, theme::kMuted);
  close_.onClick = [this] {
    if (onClose)
      onClose();
  };

  enabledParam_ = services_.backend.parameter ("freezeEnabled");
  footswitchParam_ = services_.backend.parameter ("freezeFootswitch");
  popParam_ = services_.backend.parameter ("freezePopLayer");
  if (enabledParam_ != nullptr)
  {
    enabledAttachment_ = std::make_unique<juce::ParameterAttachment> (
        *enabledParam_, [this] (float v) { enabled_.setToggleState (v > 0.5f, juce::dontSendNotification); });
    enabledAttachment_->sendInitialUpdate();
  }

  startTimerHz(20);
}

FreezeView::~FreezeView() { stopTimer(); }

void FreezeView::timerCallback()
{
  bool lit = services_.backend.isFreezeActive();
  if (! lit && footswitchParam_ != nullptr && footswitchParam_->getValue() > 0.5f)
    lit = true;
  if (lit != freezeLit_)
  {
    freezeLit_ = lit;
    if (stomp_ != nullptr)
      stomp_->setLit(lit);
  }
  layersLabel_.setText ("LAYERS " + juce::String (services_.backend.freezeLayerCount())
                            + "   CMD+DEL",
                        juce::dontSendNotification);

  const bool locked = services_.backend.isFreezeNoteLocked();
  const float hz = services_.backend.freezePitchHz();
  pitchLabel_.setText (locked ? "NOTE LOCK " + juce::String (hz, 1) + " Hz"
                              : "NOTE LOCK free",
                       juce::dontSendNotification);
}

void FreezeView::bindSlider (juce::Slider& slider, const juce::String& id)
{
  auto* p = services_.backend.parameter (id);
  if (p == nullptr)
    return;

  slider.setValue ((double) p->convertFrom0to1 (p->getValue()), juce::dontSendNotification);
  auto attachment = std::make_unique<juce::ParameterAttachment> (
      *p, [&slider] (float v) { slider.setValue ((double) v, juce::dontSendNotification); });
  auto* raw = attachment.get();
  slider.onValueChange = [&slider, raw] { raw->setValueAsCompleteGesture ((float) slider.getValue()); };
  attachment->sendInitialUpdate();
  attachments_.push_back (std::move (attachment));
}

void FreezeView::bindChoice (juce::ComboBox& box, const juce::String& id,
                             const juce::StringArray& items)
{
  box.addItemList (items, 1);
  auto* p = services_.backend.parameter (id);
  if (p == nullptr)
    return;

  box.setSelectedItemIndex ((int) std::lround (p->convertFrom0to1 (p->getValue())),
                            juce::dontSendNotification);
  auto attachment = std::make_unique<juce::ParameterAttachment> (
      *p, [&box] (float v) {
        box.setSelectedItemIndex ((int) std::lround (v), juce::dontSendNotification);
      });
  auto* raw = attachment.get();
  box.onChange = [&box, raw] {
    raw->setValueAsCompleteGesture ((float) box.getSelectedItemIndex());
  };
  attachment->sendInitialUpdate();
  attachments_.push_back (std::move (attachment));
}

void FreezeView::bindToggle (juce::ToggleButton& button, const juce::String& id)
{
  auto* p = services_.backend.parameter (id);
  if (p == nullptr)
    return;

  button.setToggleState (p->getValue() > 0.5f, juce::dontSendNotification);
  auto attachment = std::make_unique<juce::ParameterAttachment> (
      *p, [&button] (float v) { button.setToggleState (v > 0.5f, juce::dontSendNotification); });
  auto* raw = attachment.get();
  button.onClick = [&button, raw] { raw->setValueAsCompleteGesture (button.getToggleState() ? 1.0f : 0.0f); };
  attachment->sendInitialUpdate();
  attachments_.push_back (std::move (attachment));
}

void FreezeView::onStomp (bool down)
{
  if (down && enabledParam_ != nullptr && enabledParam_->getValue() < 0.5f && enabledAttachment_ != nullptr)
    enabledAttachment_->setValueAsCompleteGesture (1.0f);

  if (footswitchParam_ != nullptr)
  {
    footswitchParam_->beginChangeGesture();
    footswitchParam_->setValueNotifyingHost (down ? 1.0f : 0.0f);
    footswitchParam_->endChangeGesture();
  }
}

void FreezeView::paint (juce::Graphics& g)
{
  g.fillAll (juce::Colours::black.withAlpha (0.62f));

  const auto r = panel_.toFloat();
  g.setColour (panelBg());
  g.fillRoundedRectangle (r, theme::kPanelCorner);
  g.setColour (theme::kBorder);
  g.drawRoundedRectangle (r, theme::kPanelCorner, 1.0f);

  // Mode LED strip: green/orange/red like the pedal.
  const int modeIndex = mode_.getSelectedItemIndex();
  juce::Colour led = theme::kBrandBlue;
  if (modeIndex == 2 || modeIndex == 3)
    led = juce::Colour (0xff35d07f);
  else if (modeIndex == 4)
    led = juce::Colour (0xffff9f1c);
  else if (modeIndex == 5)
    led = theme::kBrandRed;

  g.setColour (led);
  g.fillEllipse ((float) panel_.getRight() - 44.0f, (float) panel_.getY() + 28.0f, 8.0f, 8.0f);
}

void FreezeView::resized()
{
  panel_ = getLocalBounds().withSizeKeepingCentre (860, 500);
  auto p = panel_.reduced (26);

  auto header = p.removeFromTop (40);
  title_.setBounds (header.removeFromLeft (300));
  subtitle_.setBounds (header.removeFromLeft (300).withTrimmedTop (18));
  close_.setBounds (header.removeFromRight (72).withSizeKeepingCentre (72, 26));

  p.removeFromTop (12);

  auto modeRow = p.removeFromTop (28);
  mode_.setBounds (modeRow.removeFromLeft (230));
  modeRow.removeFromLeft (10);
  classicFade_.setBounds (modeRow.removeFromLeft (160));
  modeRow.removeFromLeft (10);
  bypassMode_.setBounds (modeRow.removeFromLeft (160));
  modeRow.removeFromLeft (10);
  character_.setBounds (modeRow.removeFromLeft (170));

  p.removeFromTop (24);
  auto knobs = p.removeFromTop (190);
  const int kKnobW = 101;
  auto placeKnob = [&] (juce::Slider& s, juce::Label& l) {
    auto col = knobs.removeFromLeft (kKnobW);
    l.setBounds (col.removeFromTop (16));
    s.setBounds (col.withSizeKeepingCentre (84, 150));
  };
  placeKnob (dry_, dryLabel_);
  placeKnob (effect_, effectLabel_);
  placeKnob (speed_, speedLabel_);
  placeKnob (gliss_, glissLabel_);
  placeKnob (attack_, attackLabel_);
  placeKnob (diffusion_, diffusionLabel_);
  placeKnob (loop_, loopLabel_);
  placeKnob (motion_, motionLabel_);

  p.removeFromTop (8);
  auto bottom = p;
  auto left = bottom.removeFromLeft (360);
  enabled_.setBounds (left.removeFromTop (34));
  left.removeFromTop (8);
  autoAttack_.setBounds (left.removeFromTop (34));
  left.removeFromTop (8);
  pop_.setBounds (left.removeFromTop (30).removeFromLeft (140));
  layersLabel_.setBounds (left.removeFromTop (22).removeFromLeft (200));
  pitchLabel_.setBounds (left.removeFromTop (20).removeFromLeft (220));

  stomp_->setBounds (bottom.removeFromRight (220).withSizeKeepingCentre (200, 120));
}

void FreezeView::mouseDown (const juce::MouseEvent& e)
{
  if (! panel_.contains (e.getPosition()) && onClose)
    onClose();
}

} // namespace t3k::ui
