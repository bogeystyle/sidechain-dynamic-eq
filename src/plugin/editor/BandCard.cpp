#include "plugin/editor/BandCard.h"

#include "plugin/ParameterLayout.h"
#include "plugin/editor/BandColours.h"

namespace ids = sdeq::params;

BandCard::BandCard (juce::AudioProcessorValueTreeState& apvts, int bandIndex0to3)
    : colour_ (sdeq::ui::bandColour (static_cast<std::size_t> (bandIndex0to3))),
      on_ (*apvts.getRawParameterValue (ids::bandParamId (bandIndex0to3, ids::kOn))),
      threshold_ (*apvts.getRawParameterValue (ids::bandParamId (bandIndex0to3, ids::kThresh))),
      key_ (*apvts.getRawParameterValue (ids::bandParamId (bandIndex0to3, ids::kKey))),
      type_ (dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter (ids::bandParamId (bandIndex0to3, ids::kType)))),
      meter_ (colour_),
      heldThreshold_ (*apvts.getParameter (ids::bandParamId (bandIndex0to3, ids::kThresh)))
{
    const auto id = [bandIndex0to3] (std::string_view suffix) { return ids::bandParamId (bandIndex0to3, suffix); };
    setComponentID (id ("card"));

    onButton_.setComponentID (id (ids::kOn));
    onButton_.setButtonText ("Band " + juce::String (bandIndex0to3 + 1));
    onButton_.setColour (juce::ToggleButton::tickColourId, colour_);
    addAndMakeVisible (onButton_);
    onAttachment_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (apvts, onButton_.getComponentID(), onButton_);

    typeLabel_.setComponentID (id ("typename"));
    typeLabel_.setFont (juce::FontOptions (13.0f));
    typeLabel_.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (typeLabel_);

    listenButton_.setComponentID (id ("listen"));
    listenButton_.setColour (juce::TextButton::buttonOnColourId, colour_);
    listenButton_.setColour (juce::TextButton::textColourOnId, juce::Colours::black);
    listenButton_.onClick = [this] { if (onListenClicked) onListenClicked(); };
    addAndMakeVisible (listenButton_);

    meter_.setComponentID (id ("meter"));
    meter_.onMarkPressed = [this] { select(); };
    meter_.onMarkDragged = [this] (float thresholdDb)
    {
        heldThreshold_.hold();
        heldThreshold_.set (thresholdDb);
        meter_.setThresholdDb (threshold_.load());
    };
    meter_.onMarkReleased = [this] { heldThreshold_.release(); };
    addAndMakeVisible (meter_);

    sourceLabel_.setComponentID (id ("source"));
    sourceLabel_.setFont (juce::FontOptions (12.0f));
    sourceLabel_.setBorderSize ({});
    sourceLabel_.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (sourceLabel_);

    // Pressing either button also selects the band. onClick would not do: it also fires when
    // automation switches the band.
    for (auto* button : { static_cast<juce::Button*> (&onButton_), static_cast<juce::Button*> (&listenButton_) })
        button->onStateChange = [this, button] { if (button->isDown()) select(); };
    showParameters (false);
}

BandCard::~BandCard() = default;

void BandCard::setSelected (bool selected)
{
    if (std::exchange (selected_, selected) != selected)
        repaint();
}

void BandCard::setListening (bool listening)
{
    listenButton_.setToggleState (listening, juce::dontSendNotification);
}

void BandCard::update (const sdeq::BandMeterValues& values, bool hasNewData, double seconds, bool sidechainMissing)
{
    showParameters (sidechainMissing);
    meter_.update (values, hasNewData, seconds);
}

void BandCard::showParameters (bool sidechainMissing)
{
    meter_.setThresholdDb (threshold_.load());
    if (type_ != nullptr)
        typeLabel_.setText (type_->getCurrentChoiceName(), juce::dontSendNotification);

    const bool external = key_.load() >= 0.5f;
    sourceLabel_.setText (! external         ? "Key: own track"
                          : sidechainMissing ? "No sidechain: using own track"
                                             : "Key: sidechain",
                          juce::dontSendNotification);
    needsSidechain_ = external && sidechainMissing && on_.load() >= 0.5f;
    sourceLabel_.setColour (juce::Label::textColourId, needsSidechain_ ? sdeq::ui::warningColour()
                                                                       : juce::Colours::white.withAlpha (0.8f));
}

void BandCard::mouseDown (const juce::MouseEvent&) { select(); }

void BandCard::select()
{
    if (onSelected)
        onSelected();
}

void BandCard::paint (juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (juce::Colours::white.withAlpha (selected_ ? 0.12f : 0.06f));
    g.fillRoundedRectangle (area, 6.0f);
    if (selected_)
    {
        g.setColour (juce::Colours::white.withAlpha (0.75f));
        g.drawRoundedRectangle (area, 6.0f, 1.5f);
    }
}

void BandCard::resized()
{
    auto area = getLocalBounds().reduced (8, 7);
    auto top = area.removeFromTop (22);
    onButton_.setBounds (top.removeFromLeft (80));
    listenButton_.setBounds (top.removeFromRight (58));
    typeLabel_.setBounds (top);
    area.removeFromTop (3);
    meter_.setBounds (area.removeFromTop (26));
    area.removeFromTop (3);
    sourceLabel_.setBounds (area);
}
