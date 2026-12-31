#include "plugin/editor/PluginEditor.h"

#include <algorithm>

#include "plugin/ParameterLayout.h"
#include "plugin/editor/BandColours.h"
#include "plugin/editor/SliderText.h"

namespace ids = sdeq::params;

namespace {
constexpr int kWidth = 960;
constexpr int kHeight = 626;
constexpr int kTopRowHeight = 44;
constexpr int kCardHeight = 84;
constexpr int kPanelHeight = 112;
constexpr int kGap = 6;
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

    sidechainLabel_.setComponentID ("sidechain_status");
    sidechainLabel_.setJustificationType (juce::Justification::centredRight);
    sidechainLabel_.setFont (juce::FontOptions (14.0f));
    addAndMakeVisible (sidechainLabel_);

    curve_.setComponentID ("curve");
    curve_.onBandSelected = [this] (int band) { selectBand (band); };
    addAndMakeVisible (curve_);
    int firstOn = ids::kNumBands;
    for (int b = 0; b < ids::kNumBands; ++b)
    {
        auto& card = cards_[static_cast<std::size_t> (b)];
        card = std::make_unique<BandCard> (apvts, b);
        card->onListenClicked = [this, b] { toggleTarget (static_cast<sdeq::ListenTarget> (b + 1)); };
        card->onSelected = [this, b] { selectBand (b); };
        addAndMakeVisible (*card);
        auto& panel = panels_[static_cast<std::size_t> (b)];
        panel = std::make_unique<BandPanel> (apvts, b);
        addChildComponent (*panel);
        if (apvts.getRawParameterValue (ids::bandParamId (b, ids::kOn))->load() >= 0.5f)
            firstOn = std::min (firstOn, b);
    }
    selectBand (firstOn < ids::kNumBands ? firstOn : 0);

    setResizable (false, false);
    setSize (kWidth, kHeight);
    showListenTarget();
    // Drops the maxima collected while no window was open.
    meteredBlocks_ = p.uiBus().takeMeters().blocks;
    probedBlocks_ = p.keyProbe().snapshot().blocks;
    lastMeterMs_ = juce::Time::getMillisecondCounterHiRes();
    showSidechainStatus();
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
    const double now = juce::Time::getMillisecondCounterHiRes();
    const double seconds = (now - lastMeterMs_) * 0.001;
    lastMeterMs_ = now;

    const auto probe = processor_.keyProbe().snapshot();
    sidechainStatus_.update (probe.state, probe.mainSilent, probe.blocks != probedBlocks_, seconds);
    probedBlocks_ = probe.blocks;

    const auto reading = processor_.uiBus().takeMeters();
    const bool hasNewData = reading.blocks != meteredBlocks_;
    meteredBlocks_ = reading.blocks;
    const bool sidechainMissing = sidechainStatus_.state() == sdeq::SidechainStatus::State::NotConnected;
    for (std::size_t b = 0; b < cards_.size(); ++b)
        cards_[b]->update (reading.bands[b], hasNewData, seconds, sidechainMissing);
    // The cuts as the bars show them, so the bars and the curve hold and stop together.
    std::array<double, ids::kNumBands> cuts {};
    std::transform (cards_.begin(), cards_.end(), cuts.begin(), [] (const auto& card) { return static_cast<double> (card->cutDb()); });
    curve_.setReductions (cuts);
    showSidechainStatus();
}

void SidechainEQEditor::showSidechainStatus()
{
    const auto text = [state = sidechainStatus_.state()]
    {
        using State = sdeq::SidechainStatus::State;
        switch (state)
        {
            case State::Connected: return "Sidechain connected";
            case State::NotConnected: return "No sidechain connected";
            case State::Silent: return "Sidechain silent";
            case State::Waiting: break;
        }
        return "Sidechain: waiting for audio";
    }();
    const bool warn = std::any_of (cards_.begin(), cards_.end(), [] (const auto& card) { return card->needsSidechain(); });
    sidechainLabel_.setText (text, juce::dontSendNotification);
    sidechainLabel_.setColour (juce::Label::textColourId, warn ? sdeq::ui::warningColour() : juce::Colours::white.withAlpha (0.7f));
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
        cards_[static_cast<std::size_t> (b)]->setListening (b == listening);
}

void SidechainEQEditor::selectBand (int band0to3)
{
    for (int b = 0; b < ids::kNumBands; ++b)
    {
        cards_[static_cast<std::size_t> (b)]->setSelected (b == band0to3);
        panels_[static_cast<std::size_t> (b)]->setVisible (b == band0to3);
    }
    curve_.setSelectedBand (band0to3);
}

juce::StringArray SidechainEQEditor::attachedParameterIds() const
{
    juce::StringArray all;
    all.add (ids::toJuceString (ids::kBypass));
    all.add (ids::toJuceString (ids::kOutputGain));
    all.add (ids::toJuceString (ids::kMonitor));
    for (const auto& card : cards_)
        all.addArray (card->attachedParameterIds());
    for (const auto& panel : panels_)
        all.addArray (panel->attachedParameterIds());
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
    sidechainLabel_.setBounds (top);

    area.removeFromTop (4);
    const auto panelArea = area.removeFromBottom (kPanelHeight);
    for (auto& panel : panels_)
        panel->setBounds (panelArea);
    area.removeFromBottom (kGap);
    auto cardArea = area.removeFromBottom (kCardHeight);
    const int cardW = (cardArea.getWidth() - (ids::kNumBands - 1) * kGap) / ids::kNumBands;
    for (auto& card : cards_)
    {
        card->setBounds (cardArea.removeFromLeft (cardW));
        cardArea.removeFromLeft (kGap);
    }
    area.removeFromBottom (kGap);
    curve_.setBounds (area);
}
