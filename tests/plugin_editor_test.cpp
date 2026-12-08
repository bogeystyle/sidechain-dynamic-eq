#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>

#include <CoreFoundation/CoreFoundation.h>

#include <algorithm>
#include <array>

#include "plugin/editor/BandStrip.h"
#include "plugin/editor/CurveView.h"
#include "plugin/editor/PluginEditor.h"
#include "plugin/CurveModel.h"
#include "plugin_test_helpers.h"

namespace ids = sdeq::params;

namespace {
void pumpRunLoop() { CFRunLoopRunInMode (kCFRunLoopDefaultMode, 0.2, false); }

// Component::findChildWithID looks at direct children only; the knobs live inside band strips.
juce::Component* findDescendantWithID (juce::Component& root, const juce::String& id)
{
    for (auto* child : root.getChildren())
    {
        if (child->getComponentID() == id)
            return child;
        if (auto* found = findDescendantWithID (*child, id))
            return found;
    }
    return nullptr;
}

std::array<sdeq::CurveBand, 4> bandsFromParams (SidechainEQAudioProcessor& p)
{
    std::array<sdeq::CurveBand, 4> bands {};
    for (int i = 0; i < 4; ++i)
        bands[static_cast<std::size_t> (i)] = sdeq::toCurveBand (sdeq::test::readBandValues (p, i));
    return bands;
}
} // namespace

TEST_CASE ("plugin_editor: band strip attaches its 13 parameter ids once each")
{
    sdeq::test::PluginFixture fixture;
    SidechainEQAudioProcessor proc;
    BandStrip strip (proc.getAPVTS(), 2);

    auto got = strip.attachedParameterIds();
    REQUIRE (got.size() == 13);
    got.sort (false);
    juce::StringArray expected;
    for (const auto suffix : { ids::kOn, ids::kType, ids::kFreq, ids::kQ, ids::kGain, ids::kThresh, ids::kRatio,
                               ids::kMaxCut, ids::kAttack, ids::kRelease, ids::kKey, ids::kDetFollow, ids::kDetFreq })
        expected.add (ids::bandParamId (2, suffix));
    expected.sort (false);
    REQUIRE (got == expected);
    auto unique = got;
    unique.removeDuplicates (false);
    REQUIRE (unique.size() == got.size());
}

TEST_CASE ("plugin_editor: detector freq follows the detector-follows-band toggle")
{
    sdeq::test::PluginFixture fixture;
    SidechainEQAudioProcessor proc;
    sdeq::test::setParam (proc, "b2_detfollow", 1.0f);
    BandStrip strip (proc.getAPVTS(), 1);
    pumpRunLoop();
    REQUIRE (! strip.isDetectorFreqEnabled());

    sdeq::test::setParam (proc, "b2_detfollow", 0.0f);
    pumpRunLoop();
    REQUIRE (strip.isDetectorFreqEnabled());
}

TEST_CASE ("plugin_editor: curve view matches the model")
{
    sdeq::test::PluginFixture fixture;
    SidechainEQAudioProcessor proc;
    sdeq::test::setParam (proc, "b1_on", 1.0f);
    sdeq::test::setParam (proc, "b1_type", 0.0f);
    sdeq::test::setParam (proc, "b1_freq", 1000.0f);
    sdeq::test::setParam (proc, "b1_gain", -12.0f);

    CurveView view (proc.getAPVTS(), [] { return 48000.0; });
    const auto expected = sdeq::combinedResponseDb (bandsFromParams (proc), 48000.0, 1000.0);
    REQUIRE (view.responseDbAt (1000.0) == Catch::Approx (expected).margin (0.01));
    REQUIRE (view.responseDbAt (1000.0) < -6.0);
}

TEST_CASE ("plugin_editor: curve view treats sample rate 0 as 48 kHz")
{
    sdeq::test::PluginFixture fixture;
    SidechainEQAudioProcessor proc;
    sdeq::test::setParam (proc, "b1_on", 1.0f);
    sdeq::test::setParam (proc, "b1_gain", -12.0f);

    CurveView zero (proc.getAPVTS(), [] { return 0.0; });
    CurveView ref (proc.getAPVTS(), [] { return 48000.0; });
    for (const double f : { 50.0, 1000.0, 15000.0 })
    {
        REQUIRE (std::isfinite (zero.responseDbAt (f)));
        REQUIRE (zero.responseDbAt (f) == ref.responseDbAt (f));
    }
}

TEST_CASE ("plugin_editor: createEditor returns a 960 x 600 SidechainEQEditor")
{
    sdeq::test::PluginFixture fixture;
    SidechainEQAudioProcessor proc;
    std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
    auto* editor = dynamic_cast<SidechainEQEditor*> (ed.get());
    REQUIRE (editor != nullptr);
    REQUIRE (editor->getWidth() == 960);
    REQUIRE (editor->getHeight() == 600);
    REQUIRE (! editor->isResizable());
}

TEST_CASE ("plugin_editor: every parameter has exactly one control attached")
{
    sdeq::test::PluginFixture fixture;
    SidechainEQAudioProcessor proc;
    SidechainEQEditor editor (proc);

    juce::StringArray all;
    for (auto* p : proc.getParameters())
        if (auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*> (p))
            all.add (withId->paramID);
    all.sort (false);

    auto attached = editor.attachedParameterIds();
    attached.sort (false);
    REQUIRE (all.size() == 55);
    REQUIRE (attached == all);
}

TEST_CASE ("plugin_editor: creating and destroying the editor 20 times while processing is clean")
{
    sdeq::test::PluginFixture fixture;
    SidechainEQAudioProcessor proc;
    sdeq::test::setLayout (proc, juce::AudioChannelSet::stereo(), juce::AudioChannelSet::disabled());
    sdeq::test::prepareProcessor (proc, 48000.0, 256);

    const sdeq::test::Planar block (2, std::vector<float> (256, 0.1f));
    for (int i = 0; i < 20; ++i)
    {
        std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
        REQUIRE (ed != nullptr);
        CFRunLoopRunInMode (kCFRunLoopDefaultMode, 0.02, false);
        sdeq::test::processInBlocks (proc, block, 256);
        ed.reset();
        sdeq::test::processInBlocks (proc, block, 256);
    }
}

TEST_CASE ("plugin_editor: controls follow host automation while the editor is open")
{
    sdeq::test::PluginFixture fixture;
    SidechainEQAudioProcessor proc;
    std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());

    auto* gain = dynamic_cast<juce::Slider*> (findDescendantWithID (*ed, "b1_gain"));
    REQUIRE (gain != nullptr);
    sdeq::test::setParam (proc, "b1_gain", -6.0f);
    pumpRunLoop();
    REQUIRE (gain->getValue() == Catch::Approx (-6.0).margin (0.01));
}

TEST_CASE ("plugin_editor: knobs show units with sensible rounding and accept typed units")
{
    using namespace sdeq::test;
    PluginFixture fx;
    SidechainEQAudioProcessor proc;
    prepareProcessor (proc, 48000.0, 512);
    setParam (proc, "b1_freq", 90.0f);
    setParam (proc, "b1_ratio", 4.0f);
    std::unique_ptr<juce::AudioProcessorEditor> editor (proc.createEditor());
    for (int i = 0; i < 3; ++i)
        CFRunLoopRunInMode (kCFRunLoopDefaultMode, 0.1, false);

    auto* freq = dynamic_cast<juce::Slider*> (findDescendantWithID (*editor, "b1_freq"));
    auto* ratio = dynamic_cast<juce::Slider*> (findDescendantWithID (*editor, "b1_ratio"));
    auto* gain = dynamic_cast<juce::Slider*> (findDescendantWithID (*editor, "output_gain"));
    REQUIRE (freq != nullptr);
    REQUIRE (ratio != nullptr);
    REQUIRE (gain != nullptr);
    REQUIRE (freq->getTextFromValue (freq->getValue()) == "90 Hz");
    REQUIRE (ratio->getTextFromValue (ratio->getValue()) == "4.0:1");
    REQUIRE (gain->getTextFromValue (gain->getValue()) == "0.0 dB");
    REQUIRE (std::abs (freq->getValueFromText ("3k") - 3000.0) < 1e-6);
    REQUIRE (std::abs (freq->getValueFromText ("nonsense") - freq->getValue()) < 1e-6);  // unreadable text keeps the value
}
