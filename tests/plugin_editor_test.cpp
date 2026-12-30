#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <vector>

#include <CoreFoundation/CoreFoundation.h>

#include <algorithm>
#include <array>

#include "plugin/editor/BandCard.h"
#include "plugin/editor/BandColours.h"
#include "plugin/editor/BandMeter.h"
#include "plugin/editor/BandPanel.h"
#include "plugin/editor/CurveView.h"
#include "plugin/editor/PluginEditor.h"
#include "plugin/CurveModel.h"
#include "plugin_test_helpers.h"

namespace ids = sdeq::params;

namespace {
void pumpRunLoop() { CFRunLoopRunInMode (kCFRunLoopDefaultMode, 0.2, false); }

// Component::findChildWithID looks at direct children only; the knobs live inside band panels.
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

TEST_CASE ("plugin_editor: a band's card attaches its on/off and its panel the other 12")
{
    sdeq::test::PluginFixture fixture;
    SidechainEQAudioProcessor proc;
    const BandCard card (proc.getAPVTS(), 2);
    const BandPanel panel (proc.getAPVTS(), 2);

    REQUIRE (card.attachedParameterIds() == juce::StringArray (ids::bandParamId (2, ids::kOn)));
    auto got = panel.attachedParameterIds();
    got.sort (false);
    juce::StringArray expected;
    for (const auto suffix : { ids::kType, ids::kFreq, ids::kQ, ids::kGain, ids::kThresh, ids::kRatio, ids::kMaxCut,
                               ids::kAttack, ids::kRelease, ids::kKey, ids::kDetFollow, ids::kDetFreq })
        expected.add (ids::bandParamId (2, suffix));
    expected.sort (false);
    REQUIRE (got == expected);
}

TEST_CASE ("plugin_editor: detector freq follows the detector-follows-band toggle")
{
    sdeq::test::PluginFixture fixture;
    SidechainEQAudioProcessor proc;
    sdeq::test::setParam (proc, "b2_detfollow", 1.0f);
    BandPanel panel (proc.getAPVTS(), 1);
    pumpRunLoop();
    REQUIRE (! panel.isDetectorFreqEnabled());

    sdeq::test::setParam (proc, "b2_detfollow", 0.0f);
    pumpRunLoop();
    REQUIRE (panel.isDetectorFreqEnabled());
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

TEST_CASE ("plugin_editor: createEditor returns a 960 x 626 SidechainEQEditor")
{
    sdeq::test::PluginFixture fixture;
    SidechainEQAudioProcessor proc;
    std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
    auto* editor = dynamic_cast<SidechainEQEditor*> (ed.get());
    REQUIRE (editor != nullptr);
    REQUIRE (editor->getWidth() == 960);
    REQUIRE (editor->getHeight() == 626);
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

TEST_CASE ("plugin_editor: knob travel is logarithmic for frequency, Q, ratio and times, even for dB")
{
    using namespace sdeq::test;
    PluginFixture fx;
    SidechainEQAudioProcessor proc;
    prepareProcessor (proc, 48000.0, 512);
    std::unique_ptr<juce::AudioProcessorEditor> editor (proc.createEditor());
    const auto at = [&] (const char* id, double proportion)
    {
        auto* s = dynamic_cast<juce::Slider*> (findDescendantWithID (*editor, id));
        REQUIRE (s != nullptr);
        return s->proportionOfLengthToValue (proportion);
    };
    REQUIRE (std::abs (at ("b1_freq", 1.0 / 3.0) - 200.0) < 0.1);
    REQUIRE (std::abs (at ("b4_detfreq", 2.0 / 3.0) - 2000.0) < 1.0);
    REQUIRE (std::abs (at ("b2_q", 0.5) - std::sqrt (0.1 * 18.0)) < 1e-3);
    REQUIRE (std::abs (at ("b2_ratio", 0.5) - 10.0) < 1e-3);
    REQUIRE (std::abs (at ("b3_release", 0.5) - std::sqrt (5.0 * 5000.0)) < 0.01);
    REQUIRE (std::abs (at ("b3_attack", 0.0)) < 1e-9);
    REQUIRE (std::abs (at ("b3_attack", 0.5) - (std::sqrt (501.0) - 1.0)) < 0.01);
    REQUIRE (std::abs (at ("b1_gain", 0.75) - 12.0) < 1e-3);
    REQUIRE (std::abs (at ("b1_thresh", 0.5) + 40.0) < 1e-3);
}

TEST_CASE ("plugin_editor: opening the editor changes no parameter, and a turned knob writes the shown value")
{
    using namespace sdeq::test;
    PluginFixture fx;
    SidechainEQAudioProcessor proc;
    prepareProcessor (proc, 48000.0, 512);
    std::vector<float> before;
    for (auto* p : proc.getParameters())
        before.push_back (p->getValue());
    std::unique_ptr<juce::AudioProcessorEditor> editor (proc.createEditor());
    for (int i = 0; i < 3; ++i)
        CFRunLoopRunInMode (kCFRunLoopDefaultMode, 0.1, false);
    for (int i = 0; i < proc.getParameters().size(); ++i)
        REQUIRE (juce::exactlyEqual (proc.getParameters()[i]->getValue(), before[static_cast<std::size_t> (i)]));

    auto* freq = dynamic_cast<juce::Slider*> (findDescendantWithID (*editor, "b1_freq"));
    REQUIRE (freq != nullptr);
    freq->setValue (freq->proportionOfLengthToValue (2.0 / 3.0), juce::sendNotificationSync);
    REQUIRE (std::abs (getParam (proc, "b1_freq") - 2000.0f) < 0.1f);
}

namespace {
juce::Button& listenButton (juce::Component& editor, int band1to4)
{
    auto* b = dynamic_cast<juce::Button*> (findDescendantWithID (editor, "b" + juce::String (band1to4) + "_listen"));
    REQUIRE (b != nullptr);
    return *b;
}

// Which Listen buttons are lit, e.g. "0100".
juce::String litButtons (juce::Component& editor)
{
    juce::String lit;
    for (int b = 1; b <= 4; ++b)
        lit << (listenButton (editor, b).getToggleState() ? "1" : "0");
    return lit;
}
} // namespace

TEST_CASE ("plugin_editor: a Listen button turns on its band, moves between bands and turns off")
{
    using sdeq::ListenTarget;
    sdeq::test::PluginFixture fixture;
    SidechainEQAudioProcessor proc;
    SidechainEQEditor editor (proc);
    REQUIRE (litButtons (editor) == "0000");

    listenButton (editor, 2).triggerClick();
    pumpRunLoop();
    REQUIRE (proc.listenTarget() == ListenTarget::Band2);
    REQUIRE (litButtons (editor) == "0100");

    listenButton (editor, 3).triggerClick();
    pumpRunLoop();
    REQUIRE (proc.listenTarget() == ListenTarget::Band3);
    REQUIRE (litButtons (editor) == "0010");

    listenButton (editor, 3).triggerClick();
    pumpRunLoop();
    REQUIRE (proc.listenTarget() == ListenTarget::Off);
    REQUIRE (litButtons (editor) == "0000");
}

TEST_CASE ("plugin_editor: loading a project puts out a lit Listen button")
{
    sdeq::test::PluginFixture fixture;
    SidechainEQAudioProcessor proc;
    SidechainEQEditor editor (proc);
    juce::MemoryBlock state;
    proc.getStateInformation (state);
    listenButton (editor, 1).triggerClick();
    pumpRunLoop();
    REQUIRE (litButtons (editor) == "1000");

    proc.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    pumpRunLoop();
    REQUIRE (litButtons (editor) == "0000");
}

TEST_CASE ("plugin_editor: closing the editor turns Listen and Delta off")
{
    sdeq::test::PluginFixture fixture;
    SidechainEQAudioProcessor proc;
    for (const auto target : { sdeq::ListenTarget::Band4, sdeq::ListenTarget::Delta })
    {
        std::unique_ptr<juce::AudioProcessorEditor> editor (proc.createEditor());
        proc.setListenTarget (target);
        editor.reset();
        REQUIRE (proc.listenTarget() == sdeq::ListenTarget::Off);
    }
}

TEST_CASE ("plugin_editor: Delta and the Listen buttons replace each other")
{
    using sdeq::ListenTarget;
    sdeq::test::PluginFixture fixture;
    SidechainEQAudioProcessor proc;
    SidechainEQEditor editor (proc);
    auto* delta = dynamic_cast<juce::Button*> (findDescendantWithID (editor, "delta"));
    REQUIRE (delta != nullptr);
    REQUIRE_FALSE (delta->getToggleState());

    delta->triggerClick();
    pumpRunLoop();
    REQUIRE (proc.listenTarget() == ListenTarget::Delta);
    REQUIRE (delta->getToggleState());
    REQUIRE (litButtons (editor) == "0000");

    listenButton (editor, 2).triggerClick();
    pumpRunLoop();
    REQUIRE (proc.listenTarget() == ListenTarget::Band2);
    REQUIRE_FALSE (delta->getToggleState());

    delta->triggerClick();
    pumpRunLoop();
    REQUIRE (proc.listenTarget() == ListenTarget::Delta);
    REQUIRE (litButtons (editor) == "0000");

    delta->triggerClick();
    pumpRunLoop();
    REQUIRE (proc.listenTarget() == ListenTarget::Off);
    REQUIRE_FALSE (delta->getToggleState());
}

TEST_CASE ("plugin_editor: Key falls steadily, Cut shows the real cut, and both empty when playback stops")
{
    sdeq::test::PluginFixture fixture;
    BandMeter meter (juce::Colours::white);
    constexpr double frame = 1.0 / 30.0;
    meter.update ({ -12.0f, 6.0f }, true, frame);
    REQUIRE (meter.keyLevelDb() == -12.0f);
    REQUIRE (meter.cutDb() == 6.0f);

    meter.update ({ -60.0f, 0.5f }, true, 0.1);  // Key: 20 dB per second
    REQUIRE (meter.keyLevelDb() == Catch::Approx (-14.0f));
    REQUIRE (meter.cutDb() == 0.5f);  // no second release on top of the band's own
    meter.update ({ -5.0f, 8.0f }, true, frame);
    REQUIRE (meter.keyLevelDb() == -5.0f);
    REQUIRE (meter.cutDb() == 8.0f);

    // A block longer than a screen frame is not a stop: the bars hold.
    meter.update ({}, false, 0.1);
    REQUIRE (meter.cutDb() == 8.0f);
    for (double t = 0.1; t < 0.5; t += frame)
        meter.update ({}, false, frame);
    REQUIRE (meter.keyLevelDb() == -120.0f);
    REQUIRE (meter.cutDb() == 0.0f);
}

TEST_CASE ("plugin_editor: the meters follow the audio")
{
    using namespace sdeq::test;
    PluginFixture fixture;
    SidechainEQAudioProcessor proc;
    setLayout (proc, juce::AudioChannelSet::stereo(), juce::AudioChannelSet::disabled());
    setParam (proc, ids::bandParamId (2, ids::kOn), 1.0f);
    setParam (proc, ids::bandParamId (2, ids::kThresh), -60.0f);
    prepareProcessor (proc, 48000.0, 480);
    const Planar audio (2, std::vector<float> (4800, 0.0f));
    auto loud = audio;
    for (auto& ch : loud)
        for (std::size_t i = 0; i < ch.size(); ++i)
            ch[i] = 0.5f * std::sin (0.327f * static_cast<float> (i));  // 2.5 kHz, band 3's frequency

    processInBlocks (proc, loud, 480);  // before the window opens: must not flash up later
    SidechainEQEditor editor (proc);
    const auto meter = [&] (int band1to4) -> BandMeter&
    {
        auto* m = dynamic_cast<BandMeter*> (findDescendantWithID (editor, "b" + juce::String (band1to4) + "_meter"));
        REQUIRE (m != nullptr);
        return *m;
    };
    pumpRunLoop();
    REQUIRE (meter (3).cutDb() == 0.0f);

    processInBlocks (proc, loud, 480);
    pumpRunLoop();
    REQUIRE (meter (3).keyLevelDb() > -30.0f);
    REQUIRE (meter (3).cutDb() > 1.0f);
    REQUIRE (meter (1).keyLevelDb() == -120.0f);
}

TEST_CASE ("plugin_editor: the meter marks the band's threshold and draws both bars")
{
    sdeq::test::PluginFixture fixture;
    const auto draw = [] (float threshold, sdeq::BandMeterValues values)
    {
        BandMeter meter (juce::Colours::red);
        meter.setSize (228, 26);
        meter.setThresholdDb (threshold);
        meter.update (values, true, 0.03);
        return meter.createComponentSnapshot (meter.getLocalBounds(), true, 1.0f);
    };
    const auto differs = [] (const juce::Image& a, const juce::Image& b, int fromY, int toY)
    {
        for (int y = fromY; y < toY; ++y)
            for (int x = 0; x < a.getWidth(); ++x)
                if (a.getPixelAt (x, y) != b.getPixelAt (x, y))
                    return true;
        return false;
    };
    const auto idle = draw (-30.0f, {});
    const auto moved = draw (-50.0f, {});
    const auto key = draw (-30.0f, { -10.0f, 0.0f });
    const auto cut = draw (-30.0f, { -120.0f, 12.0f });
    REQUIRE (differs (idle, moved, 0, 13));
    REQUIRE_FALSE (differs (idle, moved, 13, 26));
    REQUIRE (differs (idle, key, 0, 13));
    REQUIRE_FALSE (differs (idle, key, 13, 26));
    REQUIRE (differs (idle, cut, 13, 26));
    REQUIRE_FALSE (differs (idle, cut, 0, 13));
}

namespace {
// Presses the mouse in the middle of target: whatever really lies there gets the press.
void click (juce::Component& editor, juce::Component& target)
{
    editor.setVisible (true);  // hit testing skips hidden components
    auto* hit = editor.getComponentAt (editor.getLocalPoint (&target, target.getLocalBounds().getCentre()));
    REQUIRE (hit != nullptr);
    const auto at = hit->getLocalBounds().getCentre().toFloat();
    const auto now = juce::Time::getCurrentTime();
    hit->mouseDown ({ juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys::leftButtonModifier,
                      juce::MouseInputSource::defaultPressure, juce::MouseInputSource::defaultOrientation,
                      juce::MouseInputSource::defaultRotation, juce::MouseInputSource::defaultTiltX,
                      juce::MouseInputSource::defaultTiltY, hit, hit, now, at, now, 1, false });
}

juce::Component& byId (juce::Component& root, const juce::String& id)
{
    auto* c = findDescendantWithID (root, id);
    INFO (id);
    REQUIRE (c != nullptr);
    return *c;
}

// Which bands' cards are marked and which panels are shown, e.g. "0010 0010".
juce::String selection (juce::Component& editor)
{
    juce::String cards, panels;
    for (int b = 1; b <= 4; ++b)
    {
        cards << (dynamic_cast<BandCard&> (byId (editor, "b" + juce::String (b) + "_card")).isSelected() ? "1" : "0");
        panels << (byId (editor, "b" + juce::String (b) + "_panel").isVisible() ? "1" : "0");
    }
    return cards + " " + panels;
}

std::vector<float> allValues (SidechainEQAudioProcessor& proc)
{
    std::vector<float> values;
    for (auto* p : proc.getParameters())
        values.push_back (p->getValue());
    return values;
}

// The controls a user sees, without looking inside a slider or combo box.
void collectVisibleControls (juce::Component& root, std::vector<juce::Component*>& found)
{
    for (auto* child : root.getChildren())
    {
        if (! child->isVisible())
            continue;
        if (dynamic_cast<juce::Slider*> (child) != nullptr || dynamic_cast<juce::Button*> (child) != nullptr
            || dynamic_cast<juce::ComboBox*> (child) != nullptr || dynamic_cast<juce::Label*> (child) != nullptr
            || dynamic_cast<BandMeter*> (child) != nullptr || dynamic_cast<CurveView*> (child) != nullptr)
            found.push_back (child);
        else
            collectVisibleControls (*child, found);
    }
}
} // namespace

TEST_CASE ("plugin_editor: clicking a card selects its band and changes no parameter")
{
    sdeq::test::PluginFixture fixture;
    SidechainEQAudioProcessor proc;
    SidechainEQEditor editor (proc);
    REQUIRE (selection (editor) == "1000 1000");
    const auto before = allValues (proc);

    click (editor, byId (editor, "b3_meter"));
    REQUIRE (selection (editor) == "0010 0010");
    click (editor, byId (editor, "b2_source"));
    REQUIRE (selection (editor) == "0100 0100");
    REQUIRE (allValues (proc) == before);
}

TEST_CASE ("plugin_editor: a card's own buttons select it too")
{
    sdeq::test::PluginFixture fixture;
    SidechainEQAudioProcessor proc;
    SidechainEQEditor editor (proc);

    listenButton (editor, 4).triggerClick();
    pumpRunLoop();
    REQUIRE (selection (editor) == "0001 0001");
    REQUIRE (proc.listenTarget() == sdeq::ListenTarget::Band4);
    dynamic_cast<juce::Button&> (byId (editor, "b2_on")).triggerClick();
    pumpRunLoop();
    REQUIRE (selection (editor) == "0100 0100");
    REQUIRE (sdeq::test::getParam (proc, "b2_on") == 1.0f);
}

TEST_CASE ("plugin_editor: automation that turns a band on does not move the selection")
{
    sdeq::test::PluginFixture fixture;
    SidechainEQAudioProcessor proc;
    SidechainEQEditor editor (proc);
    sdeq::test::setParam (proc, "b3_on", 1.0f);
    pumpRunLoop();
    REQUIRE (dynamic_cast<juce::Button&> (byId (editor, "b3_on")).getToggleState());
    REQUIRE (selection (editor) == "1000 1000");
}

TEST_CASE ("plugin_editor: the window opens on the first band that is on")
{
    sdeq::test::PluginFixture fixture;
    SidechainEQAudioProcessor proc;
    sdeq::test::setParam (proc, "b3_on", 1.0f);
    sdeq::test::setParam (proc, "b4_on", 1.0f);
    SidechainEQEditor editor (proc);
    REQUIRE (selection (editor) == "0010 0010");
}

TEST_CASE ("plugin_editor: a card names the band's type and key source")
{
    sdeq::test::PluginFixture fixture;
    SidechainEQAudioProcessor proc;
    SidechainEQEditor editor (proc);
    const auto text = [&editor] (const char* id) { return dynamic_cast<juce::Label&> (byId (editor, id)).getText(); };
    REQUIRE (text ("b2_typename") == "Bell");
    REQUIRE (text ("b2_source") == "Key: own track");

    sdeq::test::setParam (proc, "b2_type", 2.0f);
    sdeq::test::setParam (proc, "b2_key", 1.0f);
    pumpRunLoop();
    REQUIRE (text ("b2_typename") == "High Shelf");
    REQUIRE (text ("b2_source") == "Key: sidechain");
    REQUIRE (text ("b1_source") == "Key: own track");
}

TEST_CASE ("plugin_editor: the curve is large and no two visible controls overlap")
{
    sdeq::test::PluginFixture fixture;
    SidechainEQAudioProcessor proc;
    for (int band = 1; band <= 4; ++band)
    {
        sdeq::test::setParam (proc, "b" + juce::String (band) + "_on", 1.0f);
        SidechainEQEditor editor (proc);
        std::vector<juce::Component*> controls;
        collectVisibleControls (editor, controls);
        REQUIRE (controls.size() > 40);
        int curves = 0;
        for (std::size_t i = 0; i < controls.size(); ++i)
        {
            const auto a = editor.getLocalArea (controls[i], controls[i]->getLocalBounds());
            CAPTURE (band, controls[i]->getComponentID(), a.toString());
            REQUIRE_FALSE (a.isEmpty());
            REQUIRE (editor.getLocalBounds().contains (a));
            if (dynamic_cast<CurveView*> (controls[i]) != nullptr)
            {
                ++curves;
                REQUIRE (a.getHeight() >= 340);
            }
            for (std::size_t j = i + 1; j < controls.size(); ++j)
            {
                const auto b = editor.getLocalArea (controls[j], controls[j]->getLocalBounds());
                CAPTURE (controls[j]->getComponentID(), b.toString());
                REQUIRE_FALSE (a.intersects (b));
            }
        }
        REQUIRE (curves == 1);
        sdeq::test::setParam (proc, "b" + juce::String (band) + "_on", 0.0f);
    }
}

TEST_CASE ("plugin_editor: the status says whether a sidechain is connected, and warns only when a band needs one")
{
    using namespace sdeq::test;
    PluginFixture fixture;
    SidechainEQAudioProcessor proc;
    setLayout (proc, juce::AudioChannelSet::stereo(), juce::AudioChannelSet::stereo());
    prepareProcessor (proc, 48000.0, 480);
    SidechainEQEditor editor (proc);
    auto& status = dynamic_cast<juce::Label&> (byId (editor, "sidechain_status"));
    auto& source1 = dynamic_cast<juce::Label&> (byId (editor, "b1_source"));
    auto& source2 = dynamic_cast<juce::Label&> (byId (editor, "b2_source"));
    const auto warns = [] (juce::Label& label) { return label.findColour (juce::Label::textColourId) == sdeq::ui::warningColour(); };
    const auto playFor = [&proc] (float track, float key, int frames)
    {
        for (int i = 0; i < frames; ++i)
        {
            Planar in (2, std::vector<float> (480, track));
            in.resize (4, std::vector<float> (480, key));
            processInBlocks (proc, in, 480);
            CFRunLoopRunInMode (kCFRunLoopDefaultMode, 0.04, false);
        }
    };
    pumpRunLoop();
    REQUIRE (status.getText() == "Sidechain: waiting for audio");

    playFor (0.1f, 0.0f, 15);
    REQUIRE (status.getText() == "Sidechain silent");

    // The host sends the track's own audio: no sidechain is chosen.
    playFor (0.1f, 0.1f, 15);
    REQUIRE (status.getText() == "No sidechain connected");
    REQUIRE_FALSE (warns (status));
    REQUIRE (source1.getText() == "Key: own track");

    setParam (proc, "b1_key", 1.0f);  // external, but the band is off
    playFor (0.1f, 0.1f, 2);
    REQUIRE (source1.getText() == "No sidechain: using own track");
    REQUIRE_FALSE (warns (status));
    REQUIRE_FALSE (warns (source1));

    setParam (proc, "b1_on", 1.0f);
    setParam (proc, "b2_on", 1.0f);
    playFor (0.1f, 0.1f, 2);
    REQUIRE (warns (status));
    REQUIRE (warns (source1));
    REQUIRE (source2.getText() == "Key: own track");
    REQUIRE_FALSE (warns (source2));

    playFor (0.1f, 0.05f, 2);
    REQUIRE (status.getText() == "Sidechain connected");
    REQUIRE (source1.getText() == "Key: sidechain");
    REQUIRE_FALSE (warns (status));
    REQUIRE_FALSE (warns (source1));
}

TEST_CASE ("plugin_editor: the curve moves with the Cut bars and returns when playback stops")
{
    using namespace sdeq::test;
    PluginFixture fixture;
    SidechainEQAudioProcessor proc;
    setLayout (proc, juce::AudioChannelSet::stereo(), juce::AudioChannelSet::disabled());
    setParam (proc, "b3_on", 1.0f);
    setParam (proc, "b3_thresh", -60.0f);
    prepareProcessor (proc, 48000.0, 480);
    SidechainEQEditor editor (proc);
    auto& curve = dynamic_cast<CurveView&> (byId (editor, "curve"));
    const auto& meter = dynamic_cast<BandMeter&> (byId (editor, "b3_meter"));
    Planar loud (2, std::vector<float> (4800));
    for (auto& ch : loud)
        for (std::size_t i = 0; i < ch.size(); ++i)
            ch[i] = 0.5f * std::sin (0.327f * static_cast<float> (i));  // 2.5 kHz, band 3's frequency

    processInBlocks (proc, loud, 480);
    pumpRunLoop();
    REQUIRE (meter.cutDb() > 1.0f);
    REQUIRE (curve.responseDbAt (2500.0) - curve.liveResponseDbAt (2500.0) == Catch::Approx (meter.cutDb()).margin (0.03));

    pumpRunLoop();
    pumpRunLoop();
    REQUIRE (meter.cutDb() == 0.0f);
    REQUIRE (curve.liveResponseDbAt (2500.0) == curve.responseDbAt (2500.0));
}

TEST_CASE ("plugin_editor: the curve names the selected band's settings")
{
    using namespace sdeq::test;
    PluginFixture fixture;
    SidechainEQAudioProcessor proc;
    setParam (proc, "b3_on", 1.0f);
    setParam (proc, "b3_freq", 2800.0f);
    setParam (proc, "b3_gain", 2.0f);
    setParam (proc, "b3_q", 1.2f);
    SidechainEQEditor editor (proc);
    auto& readout = dynamic_cast<juce::Label&> (byId (editor, "curve_readout"));
    REQUIRE (readout.getText() == "Band 3   2.80 kHz   +2.0 dB   Q 1.20");

    setParam (proc, "b3_gain", -4.0f);
    pumpRunLoop();
    REQUIRE (readout.getText() == "Band 3   2.80 kHz   -4.0 dB   Q 1.20");
    click (editor, byId (editor, "b1_meter"));
    REQUIRE (readout.getText() == "Band 1 (off)   100 Hz   0.0 dB   Q 1.00");
}
