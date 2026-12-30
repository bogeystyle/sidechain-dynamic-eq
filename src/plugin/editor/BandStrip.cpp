#include "plugin/editor/BandStrip.h"

#include "plugin/ParameterLayout.h"
#include "plugin/editor/BandColours.h"
#include "plugin/editor/SliderText.h"

namespace ids = sdeq::params;

BandStrip::BandStrip (juce::AudioProcessorValueTreeState& apvts, int bandIndex0to3)
    : apvts_ (apvts), meter_ (sdeq::ui::bandColour (static_cast<std::size_t> (bandIndex0to3)))
{
    const auto id = [bandIndex0to3] (std::string_view suffix) { return ids::bandParamId (bandIndex0to3, suffix); };

    title_.setText ("Band " + juce::String (bandIndex0to3 + 1), juce::dontSendNotification);
    title_.setFont (juce::FontOptions (15.0f, juce::Font::bold));
    addAndMakeVisible (title_);
    listenButton_.setComponentID (id ("listen"));
    listenButton_.setColour (juce::TextButton::buttonOnColourId, sdeq::ui::bandColour (static_cast<std::size_t> (bandIndex0to3)));
    listenButton_.setColour (juce::TextButton::textColourOnId, juce::Colours::black);
    listenButton_.onClick = [this] { if (onListenClicked) onListenClicked(); };
    addAndMakeVisible (listenButton_);
    meter_.setComponentID (id ("meter"));
    addAndMakeVisible (meter_);

    addToggle (onButton_, onAttachment_, id (ids::kOn), "On");
    addCombo (typeCombo_, typeAttachment_, id (ids::kType));
    addCombo (keyCombo_, keyAttachment_, id (ids::kKey));
    addToggle (detFollowButton_, detFollowAttachment_, id (ids::kDetFollow), "Det follows band");

    using sdeq::ui::Unit;
    struct KnobDef { std::string_view suffix; const char* text; Unit unit; };
    const std::array<KnobDef, kNumKnobs> knobDefs { {
        { ids::kFreq, "Freq", Unit::Hz }, { ids::kQ, "Q", Unit::Plain }, { ids::kGain, "Gain", Unit::Db },
        { ids::kThresh, "Threshold", Unit::Db }, { ids::kRatio, "Ratio", Unit::Ratio }, { ids::kMaxCut, "Max Cut", Unit::DbAmount },
        { ids::kAttack, "Attack", Unit::Ms }, { ids::kRelease, "Release", Unit::Ms }, { ids::kDetFreq, "Det Freq", Unit::Hz } } };
    for (std::size_t i = 0; i < knobs_.size(); ++i)
    {
        addKnob (knobs_[i], id (knobDefs[i].suffix), knobDefs[i].text);
        auto& slider = knobs_[i].slider;
        const auto unit = knobDefs[i].unit;
        if (unit != Unit::Db && unit != Unit::DbAmount)  // dB is already logarithmic
            sdeq::ui::setLogTravel (slider, slider.getMinimum() > 0.0 ? 0.0 : 1.0);  // attack starts at 0 ms
        sdeq::ui::setUnitText (slider, unit);
    }

    detFollowButton_.onStateChange = [this] { updateDetectorFreqEnabled(); };
    updateDetectorFreqEnabled();
}

BandStrip::~BandStrip() = default;

void BandStrip::addKnob (Knob& knob, const juce::String& paramId, const juce::String& text)
{
    knob.slider.setComponentID (paramId);
    knob.slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    knob.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 74, 16);
    knob.label.setText (text, juce::dontSendNotification);
    knob.label.setJustificationType (juce::Justification::centred);
    knob.label.setFont (juce::FontOptions (12.0f));
    addAndMakeVisible (knob.slider);
    addAndMakeVisible (knob.label);
    knob.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (apvts_, paramId, knob.slider);
    attachedIds_.add (paramId);
}

void BandStrip::addToggle (juce::ToggleButton& button,
                           std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>& attachment,
                           const juce::String& paramId, const juce::String& text)
{
    button.setComponentID (paramId);
    button.setButtonText (text);
    addAndMakeVisible (button);
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (apvts_, paramId, button);
    attachedIds_.add (paramId);
}

void BandStrip::addCombo (juce::ComboBox& combo,
                          std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>& attachment,
                          const juce::String& paramId)
{
    combo.setComponentID (paramId);
    if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (apvts_.getParameter (paramId)))
        combo.addItemList (choice->choices, 1);
    addAndMakeVisible (combo);
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (apvts_, paramId, combo);
    attachedIds_.add (paramId);
}

void BandStrip::setListening (bool listening)
{
    listenButton_.setToggleState (listening, juce::dontSendNotification);
}

void BandStrip::updateMeter (const sdeq::BandMeterValues& values, bool hasNewData, double seconds)
{
    meter_.setThresholdDb (static_cast<float> (knobs_[kThresholdKnob].slider.getValue()));
    meter_.update (values, hasNewData, seconds);
}

void BandStrip::updateDetectorFreqEnabled()
{
    const bool follows = detFollowButton_.getToggleState();
    knobs_[kDetFreqKnob].slider.setEnabled (! follows);
    knobs_[kDetFreqKnob].label.setEnabled (! follows);
}

void BandStrip::paint (juce::Graphics& g)
{
    g.setColour (juce::Colours::white.withAlpha (0.06f));
    g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (2.0f), 6.0f);
}

void BandStrip::resized()
{
    auto area = getLocalBounds().reduced (6);
    auto titleRow = area.removeFromTop (20);
    listenButton_.setBounds (titleRow.removeFromRight (64));
    title_.setBounds (titleRow);
    meter_.setBounds (area.removeFromTop (26).reduced (4, 0));
    auto row1 = area.removeFromTop (26).reduced (0, 1);
    onButton_.setBounds (row1.removeFromLeft (50));
    typeCombo_.setBounds (row1.reduced (2, 0));
    auto row2 = area.removeFromTop (26).reduced (0, 1);
    keyCombo_.setBounds (row2.removeFromLeft (84).reduced (0, 0));
    detFollowButton_.setBounds (row2.reduced (2, 0));

    const int cellW = area.getWidth() / 3;
    const int cellH = area.getHeight() / 3;
    for (int i = 0; i < kNumKnobs; ++i)
    {
        auto cell = juce::Rectangle<int> (area.getX() + (i % 3) * cellW, area.getY() + (i / 3) * cellH, cellW, cellH);
        auto& knob = knobs_[static_cast<std::size_t> (i)];
        knob.label.setBounds (cell.removeFromTop (14));
        knob.slider.setBounds (cell);
    }
}
