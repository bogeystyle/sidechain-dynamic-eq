#include "plugin/editor/PluginEditor.h"

#include "plugin/ParameterLayout.h"
#include "plugin/editor/BandColours.h"
#include "plugin/editor/SliderText.h"

namespace ids = sdeq::params;

namespace {
constexpr int kWidth = 960;
constexpr int kHeight = 626;
constexpr int kTopRowHeight = 44;
constexpr int kCurveHeight = 180;
} // namespace

SidechainEQEditor::SidechainEQEditor (SidechainEQAudioProcessor& p)
    : juce::AudioProcessorEditor (&p),
      processor_ (p),
      curve_ (p.getAPVTS(), [&p] { return p.getSampleRate(); })
{
    setLookAndFeel (&lookAndFeel_);

    auto& apvts = p.getAPVTS();
    const auto bypassId = ids::toJuceString (ids::kBypass);
    const auto gainId = ids::toJuceString (ids::kOutputGain);
    const auto monitorId = ids::toJuceString (ids::kMonitor);

    bypassButton_.setButtonText ("Bypass");
    bypassButton_.setComponentID (bypassId);
    addAndMakeVisible (bypassButton_);
    bypassAttachment_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (apvts, bypassId, bypassButton_);

    outputGainLabel_.setText ("Output Gain", juce::dontSendNotification);
    addAndMakeVisible (outputGainLabel_);
    outputGainSlider_.setComponentID (gainId);
    outputGainSlider_.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    outputGainSlider_.setTextBoxStyle (juce::Slider::TextBoxRight, false, 80, 20);
    addAndMakeVisible (outputGainSlider_);
    outputGainAttachment_ = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (apvts, gainId, outputGainSlider_);
    sdeq::ui::setUnitText (outputGainSlider_, sdeq::ui::Unit::Db);

    monitorLabel_.setText ("Monitor", juce::dontSendNotification);
    addAndMakeVisible (monitorLabel_);
    monitorCombo_.setComponentID (monitorId);
    if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter (monitorId)))
        monitorCombo_.addItemList (choice->choices, 1);
    addAndMakeVisible (monitorCombo_);
    monitorAttachment_ = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (apvts, monitorId, monitorCombo_);

    deltaButton_.setComponentID ("delta");
    deltaButton_.setColour (juce::TextButton::buttonOnColourId, sdeq::ui::curveColour());
    deltaButton_.setColour (juce::TextButton::textColourOnId, juce::Colours::black);
    deltaButton_.onClick = [this] { toggleTarget (sdeq::ListenTarget::Delta); };
    addAndMakeVisible (deltaButton_);

    addAndMakeVisible (curve_);
    for (int b = 0; b < ids::kNumBands; ++b)
    {
        auto& strip = strips_[static_cast<std::size_t> (b)];
        strip = std::make_unique<BandStrip> (apvts, b);
        strip->onListenClicked = [this, b] { toggleTarget (static_cast<sdeq::ListenTarget> (b + 1)); };
        addAndMakeVisible (*strip);
    }

    setResizable (false, false);
    setSize (kWidth, kHeight);
    showListenTarget();
    // Drops the maxima collected while no window was open.
    meteredBlocks_ = p.uiBus().takeMeters().blocks;
    lastMeterMs_ = juce::Time::getMillisecondCounterHiRes();
    startTimerHz (30);
}

SidechainEQEditor::~SidechainEQEditor()
{
    processor_.setListenTarget (sdeq::ListenTarget::Off);
    setLookAndFeel (nullptr);
}

void SidechainEQEditor::timerCallback()
{
    showListenTarget();
    showMeters();
}

void SidechainEQEditor::showMeters()
{
    const auto reading = processor_.uiBus().takeMeters();
    const double now = juce::Time::getMillisecondCounterHiRes();
    const bool hasNewData = reading.blocks != meteredBlocks_;
    for (std::size_t b = 0; b < strips_.size(); ++b)
        strips_[b]->updateMeter (reading.bands[b], hasNewData, (now - lastMeterMs_) * 0.001);
    meteredBlocks_ = reading.blocks;
    lastMeterMs_ = now;
}

void SidechainEQEditor::toggleTarget (sdeq::ListenTarget target)
{
    processor_.setListenTarget (processor_.listenTarget() == target ? sdeq::ListenTarget::Off : target);
    showListenTarget();
}

void SidechainEQEditor::showListenTarget()
{
    const auto target = processor_.listenTarget();
    deltaButton_.setToggleState (target == sdeq::ListenTarget::Delta, juce::dontSendNotification);
    const int listening = sdeq::tapBandFor (target);
    for (int b = 0; b < ids::kNumBands; ++b)
        strips_[static_cast<std::size_t> (b)]->setListening (b == listening);
}

juce::StringArray SidechainEQEditor::attachedParameterIds() const
{
    juce::StringArray all;
    all.add (ids::toJuceString (ids::kBypass));
    all.add (ids::toJuceString (ids::kOutputGain));
    all.add (ids::toJuceString (ids::kMonitor));
    for (const auto& strip : strips_)
        all.addArray (strip->attachedParameterIds());
    return all;
}

void SidechainEQEditor::paint (juce::Graphics& g)
{
    g.fillAll (getLookAndFeel().findColour (juce::ResizableWindow::backgroundColourId));
}

void SidechainEQEditor::resized()
{
    auto area = getLocalBounds().reduced (8);
    auto top = area.removeFromTop (kTopRowHeight);
    bypassButton_.setBounds (top.removeFromLeft (100));
    outputGainLabel_.setBounds (top.removeFromLeft (90));
    outputGainSlider_.setBounds (top.removeFromLeft (170));
    top.removeFromLeft (20);
    monitorLabel_.setBounds (top.removeFromLeft (60));
    monitorCombo_.setBounds (top.removeFromLeft (160).reduced (0, 8));
    top.removeFromLeft (20);
    deltaButton_.setBounds (top.removeFromLeft (80).reduced (0, 8));

    area.removeFromTop (4);
    curve_.setBounds (area.removeFromTop (kCurveHeight));
    area.removeFromTop (6);

    const int stripW = area.getWidth() / ids::kNumBands;
    for (auto& strip : strips_)
        strip->setBounds (area.removeFromLeft (stripW));
}
