// Setting bands by hand on the curve: what the mouse does, and what the host records.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <memory>

#include <CoreFoundation/CoreFoundation.h>

#include "plugin/editor/BandCard.h"
#include "plugin/editor/BandMeter.h"
#include "plugin/editor/PluginEditor.h"
#include "plugin_mouse.h"
#include "plugin_test_helpers.h"

namespace {

using namespace sdeq::test;
using Pos = juce::Point<float>;

void runFor (double seconds) { CFRunLoopRunInMode (kCFRunLoopDefaultMode, seconds, false); }

// A window on a fresh plugin, with a mouse and a host watching.
struct Bench
{
    PluginFixture fixture;
    SidechainEQAudioProcessor proc;
    HostRecorder host { proc };
    std::unique_ptr<SidechainEQEditor> editor;
    std::unique_ptr<TestMouse> mouse;

    void open()
    {
        editor = std::make_unique<SidechainEQEditor> (proc);
        mouse = std::make_unique<TestMouse> (*editor);
        host.clear();
    }

    // Where a frequency and a height on the graph lie in the window: 20 Hz to 20 kHz, +-30 dB, 1 px border.
    Pos at (double hz, double db) const
    {
        const auto area = editor->findChildWithID ("curve")->getBounds().toDouble().reduced (1.0);
        return juce::Point<double> (area.getX() + area.getWidth() * std::log10 (hz / 20.0) / 3.0,
                                    area.getY() + area.getHeight() * (30.0 - db) / 60.0).toFloat();
    }
    // The white mark at a threshold on a band's Key bar, which lies between its name and its value.
    Pos mark (int band, double db) const
    {
        auto* card = editor->findChildWithID ("b" + juce::String (band) + "_card");
        auto* meter = card->findChildWithID ("b" + juce::String (band) + "_meter");
        const auto bar = editor->getLocalArea (meter, meter->getLocalBounds().withTrimmedLeft (26).withTrimmedRight (50)).toDouble();
        return juce::Point<double> (bar.getX() + bar.getWidth() * (1.0 + db / 80.0), bar.getY() + 6.0).toFloat();
    }
    void drag (Pos from, Pos to)
    {
        mouse->press (from);
        mouse->dragTo (from + (to - from) * 0.5f);
        mouse->dragTo (to);
        mouse->release();
    }
    float value (const char* id) { return getParam (proc, id); }
    int selected() const
    {
        int band = 0;
        for (int b = 1; b <= 4; ++b)
            if (dynamic_cast<BandCard*> (editor->findChildWithID ("b" + juce::String (b) + "_card"))->isSelected())
                band = 10 * band + b;
        return band;
    }
};

const HostRecorder::Lane kOneCleanChange { 1, 1, 1, 0 };

bool oneCleanGesture (const HostRecorder::Lane& lane)
{
    return lane.begins == 1 && lane.ends == 1 && lane.changes > 0 && lane.changesOutside == 0;
}

} // namespace

TEST_CASE ("plugin_curve_drag: dragging a point sets that band's frequency and gain, and nothing else")
{
    Bench b;
    setParam (b.proc, "b2_on", 1.0f);
    setParam (b.proc, "b2_freq", 300.0f);
    b.open();
    b.drag (b.at (300.0, 0.0), b.at (2000.0, -9.0));

    REQUIRE (b.value ("b2_freq") == Catch::Approx (2000.0).epsilon (0.001));
    REQUIRE (b.value ("b2_gain") == Catch::Approx (-9.0).margin (0.051));
    REQUIRE (b.host.touched() == "b2_freq b2_gain");
    REQUIRE (oneCleanGesture (b.host.lane ("b2_freq")));
    REQUIRE (oneCleanGesture (b.host.lane ("b2_gain")));
    // The window follows at once.
    auto* readout = dynamic_cast<juce::Label*> (b.editor->findChildWithID ("curve")->findChildWithID ("curve_readout"));
    REQUIRE (readout != nullptr);
    REQUIRE (readout->getText().contains ("-9.0 dB"));
}

TEST_CASE ("plugin_curve_drag: every band's point can be dragged, and a press selects it")
{
    Bench b;
    b.open();
    const double start[] { 100.0, 400.0, 2500.0, 8000.0 };
    for (int band = 4; band >= 1; --band)
    {
        const auto id = "b" + juce::String (band);
        b.mouse->press (b.at (start[band - 1], 0.0));
        REQUIRE (b.selected() == band);
        b.mouse->dragTo (b.at (start[band - 1] * 1.5, 6.0));
        b.mouse->release();
        REQUIRE (getParam (b.proc, id + "_gain") == Catch::Approx (6.0).margin (0.051));
        REQUIRE (getParam (b.proc, id + "_freq") == Catch::Approx (start[band - 1] * 1.5).epsilon (0.001));
        REQUIRE (getParam (b.proc, id + "_on") == 0.0f);  // moving a band that is off leaves it off
    }
}

TEST_CASE ("plugin_curve_drag: a point grabbed off centre does not jump, and an axis that did not move keeps its value")
{
    Bench b;
    setParam (b.proc, "b3_freq", 1234.5f);
    setParam (b.proc, "b3_gain", 4.3f);
    b.open();
    const float freq = b.value ("b3_freq");
    const auto grab = b.at (1234.5, 4.3) + Pos (6.0f, -5.0f);
    const float pxPerDb = b.at (1000.0, 0.0).y - b.at (1000.0, 1.0).y;

    b.mouse->press (grab);
    b.mouse->dragTo (grab - Pos (0.0f, 5.0f * pxPerDb));
    REQUIRE (b.value ("b3_gain") == Catch::Approx (9.3).margin (0.051));
    REQUIRE (b.value ("b3_freq") == Catch::Approx (freq).epsilon (1e-6));
    b.mouse->dragTo (grab);  // back to where it started
    b.mouse->release();
    REQUIRE (b.value ("b3_gain") == Catch::Approx (4.3).margin (0.001));
    REQUIRE (b.value ("b3_freq") == Catch::Approx (freq).epsilon (1e-6));
}

TEST_CASE ("plugin_curve_drag: a click or a movement under 3 px writes nothing")
{
    Bench b;
    b.open();
    const auto point = b.at (2500.0, 0.0);
    b.mouse->click (point + Pos (5.0f, 5.0f));
    REQUIRE (b.selected() == 3);
    b.drag (point, point + Pos (2.0f, 2.0f));
    REQUIRE (b.host.touched() == "");
    b.drag (point, point + Pos (3.0f, 1.0f));
    REQUIRE (b.host.touched() == "b3_freq b3_gain");
}

TEST_CASE ("plugin_curve_drag: a press on the empty graph selects nothing and drags nothing")
{
    Bench b;
    b.open();
    b.drag (b.at (2500.0, 12.0), b.at (4000.0, -12.0));
    REQUIRE (b.selected() == 1);
    REQUIRE (b.host.touched() == "");
}

TEST_CASE ("plugin_curve_drag: a shelf's point stays under the pointer, at half its gain")
{
    Bench b;
    setParam (b.proc, "b1_type", 1.0f);
    b.open();
    b.drag (b.at (100.0, 0.0), b.at (150.0, -7.0));
    REQUIRE (b.value ("b1_gain") == Catch::Approx (-14.0).margin (0.051));
    b.host.clear();
    b.drag (b.at (150.0, -7.0), b.at (150.0, 3.0));
    REQUIRE (b.value ("b1_gain") == Catch::Approx (6.0).margin (0.051));
}

TEST_CASE ("plugin_curve_drag: values stop at their limits and pick the pointer up again on the way back")
{
    Bench b;
    b.open();
    b.mouse->press (b.at (400.0, 0.0));
    b.mouse->dragTo ({ -500.0f, -500.0f });
    REQUIRE (b.value ("b2_freq") == 20.0f);
    REQUIRE (b.value ("b2_gain") == 24.0f);
    b.mouse->dragTo ({ 5000.0f, 5000.0f });
    REQUIRE (b.value ("b2_freq") == 20000.0f);
    REQUIRE (b.value ("b2_gain") == -24.0f);
    b.mouse->dragTo (b.at (800.0, -6.0));
    b.mouse->release();
    REQUIRE (b.value ("b2_freq") == Catch::Approx (800.0).epsilon (0.001));
    REQUIRE (b.value ("b2_gain") == Catch::Approx (-6.0).margin (0.051));
}

TEST_CASE ("plugin_curve_drag: holding still keeps the gesture open until the release")
{
    Bench b;
    b.open();
    b.mouse->press (b.at (400.0, 0.0));
    b.mouse->dragTo (b.at (500.0, 5.0));
    runFor (0.5);
    REQUIRE (b.host.lane ("b2_freq").ends == 0);
    REQUIRE (b.host.lane ("b2_gain").ends == 0);
    b.mouse->release();
    REQUIRE (oneCleanGesture (b.host.lane ("b2_freq")));
    REQUIRE (oneCleanGesture (b.host.lane ("b2_gain")));
}

TEST_CASE ("plugin_curve_drag: scrolling on a point changes only Q, in one gesture that ends by itself")
{
    Bench b;
    b.open();
    const auto point = b.at (400.0, 0.0);
    b.mouse->scroll (point, 0.05f);
    b.mouse->scroll (point, 0.05f);
    REQUIRE (b.value ("b2_q") > 1.05f);
    REQUIRE (b.value ("b2_q") < 2.0f);
    REQUIRE (b.host.lane ("b2_q").ends == 0);
    runFor (0.5);
    REQUIRE (b.host.touched() == "b2_q");
    REQUIRE (oneCleanGesture (b.host.lane ("b2_q")));

    const float narrow = b.value ("b2_q");
    b.mouse->scroll (point, -0.05f);
    REQUIRE (b.value ("b2_q") < narrow);
    b.mouse->scroll (point, -0.05f, true);  // "natural" scrolling reports the opposite sign
    REQUIRE (b.value ("b2_q") == Catch::Approx (narrow));
    const float before = b.value ("b2_q");
    b.mouse->scroll (point, 0.5f, false, true);  // coasting after the fingers left
    REQUIRE (b.value ("b2_q") == before);
    for (int i = 0; i < 50; ++i)
        b.mouse->scroll (point, 0.5f);
    REQUIRE (b.value ("b2_q") == Catch::Approx (18.0));
    for (int i = 0; i < 50; ++i)
        b.mouse->scroll (point, -0.5f);
    REQUIRE (b.value ("b2_q") == Catch::Approx (0.1));
}

TEST_CASE ("plugin_curve_drag: scrolling off the points changes nothing, and moving to another point ends the first gesture")
{
    Bench b;
    b.open();
    b.mouse->scroll (b.at (400.0, 15.0), 0.2f);
    b.mouse->scroll (b.at (400.0, 0.0), 0.2f, false, true);
    REQUIRE (b.host.touched() == "");
    b.mouse->scroll (b.at (400.0, 0.0), 0.2f);
    b.mouse->scroll (b.at (2500.0, 0.0), 0.2f);
    REQUIRE (oneCleanGesture (b.host.lane ("b2_q")));
    REQUIRE (b.host.lane ("b3_q").begins == 1);
    REQUIRE (b.host.lane ("b3_q").ends == 0);
    REQUIRE (b.selected() == 3);
}

TEST_CASE ("plugin_curve_drag: a double-click turns only that band on or off")
{
    Bench b;
    b.open();
    b.mouse->doubleClick (b.at (2500.0, 0.0));
    REQUIRE (b.value ("b3_on") == 1.0f);
    REQUIRE (b.host.touched() == "b3_on");
    REQUIRE (b.host.lane ("b3_on") == kOneCleanChange);
    b.mouse->doubleClick (b.at (2500.0, 0.0));
    REQUIRE (b.value ("b3_on") == 0.0f);
    b.host.clear();
    b.mouse->doubleClick (b.at (2500.0, 15.0));
    REQUIRE (b.host.touched() == "");
    b.mouse->doubleClick (b.at (2500.0, 0.0), { 0.0f, 3.5f });  // the second press moved the point
    REQUIRE (b.host.touched() == "b3_freq b3_gain");
}

TEST_CASE ("plugin_curve_drag: of two points in one place the selected one moves, otherwise the nearest")
{
    Bench b;
    setParam (b.proc, "b2_freq", 1000.0f);
    setParam (b.proc, "b3_freq", 1000.0f);
    b.open();
    for (const int band : { 3, 2 })
    {
        b.mouse->click (b.editor->findChildWithID ("b" + juce::String (band) + "_card")->getBounds().getBottomLeft().toFloat() + Pos (12.0f, -4.0f));
        REQUIRE (b.selected() == band);
        b.host.clear();
        b.drag (b.at (1000.0, 0.0), b.at (1000.0, 5.0));
        REQUIRE (b.host.touched() == "b" + juce::String (band) + "_freq b" + juce::String (band) + "_gain");
        setParam (b.proc, "b" + juce::String (band) + "_gain", 0.0f);
    }

    // Side by side, 12 px apart: the other point can still be picked although the selected one is near.
    REQUIRE (b.selected() == 2);
    const auto beside = b.at (1000.0, 0.0) + Pos (12.0f, 0.0f);
    setParam (b.proc, "b3_freq", static_cast<float> (1000.0 * std::pow (1000.0, 12.0 / 942.0)));
    b.mouse->click (beside);
    REQUIRE (b.selected() == 3);
}

TEST_CASE ("plugin_curve_drag: closing the window in the middle of a drag or a scroll ends every gesture")
{
    Bench b;
    b.open();
    b.mouse->press (b.at (400.0, 0.0));
    b.mouse->dragTo (b.at (500.0, 5.0));
    b.mouse->scroll (b.at (2500.0, 0.0), 0.2f);
    b.editor.reset();
    for (const char* id : { "b2_freq", "b2_gain", "b3_q" })
    {
        INFO (id);
        REQUIRE (oneCleanGesture (b.host.lane (id)));
    }
}

TEST_CASE ("plugin_curve_drag: a press after a release that never arrived closes the old gesture")
{
    Bench b;
    b.open();
    b.mouse->press (b.at (400.0, 0.0));
    b.mouse->dragTo (b.at (500.0, 5.0));
    b.mouse->click (b.at (2500.0, 0.0));
    REQUIRE (oneCleanGesture (b.host.lane ("b2_freq")));
    REQUIRE (oneCleanGesture (b.host.lane ("b2_gain")));
    REQUIRE (b.host.touched() == "b2_freq b2_gain");
}

TEST_CASE ("plugin_threshold_drag: dragging the mark on a Key bar sets that band's threshold, and nothing else")
{
    Bench b;
    b.open();
    const auto grab = b.mark (2, -30.0) + Pos (3.0f, 0.0f);  // off centre: it must not jump
    b.mouse->press (grab);
    b.mouse->dragTo (grab + (b.mark (2, -45.0) - b.mark (2, -30.0)));
    REQUIRE (b.value ("b2_thresh") == Catch::Approx (-45.0).margin (0.051));
    runFor (0.5);
    REQUIRE (b.host.lane ("b2_thresh").ends == 0);  // still held
    b.mouse->dragTo (grab + (b.mark (2, -60.0) - b.mark (2, -30.0)) + Pos (0.0f, 80.0f));  // leaving the bar is fine
    b.mouse->release();
    REQUIRE (b.value ("b2_thresh") == Catch::Approx (-60.0).margin (0.051));
    REQUIRE (b.host.touched() == "b2_thresh");
    REQUIRE (oneCleanGesture (b.host.lane ("b2_thresh")));
    REQUIRE (b.selected() == 2);
    auto* knob = dynamic_cast<juce::Slider*> (b.editor->findChildWithID ("b2_panel")->findChildWithID ("b2_thresh"));
    REQUIRE (knob != nullptr);
    REQUIRE (knob->getValue() == Catch::Approx (-60.0).margin (0.051));
}

TEST_CASE ("plugin_threshold_drag: the threshold stops at its limits")
{
    Bench b;
    b.open();
    b.mouse->press (b.mark (4, -30.0));
    b.mouse->dragTo (b.mark (4, 30.0));
    REQUIRE (b.value ("b4_thresh") == 0.0f);
    b.mouse->dragTo (b.mark (4, -200.0));
    REQUIRE (b.value ("b4_thresh") == -80.0f);
    b.mouse->release();
    b.drag (b.mark (4, -80.0), b.mark (4, -70.0));  // a mark at the end can still be picked up
    REQUIRE (b.value ("b4_thresh") == Catch::Approx (-70.0).margin (0.051));
}

TEST_CASE ("plugin_threshold_drag: a click, or a drag that starts off the mark, only selects the band")
{
    Bench b;
    b.open();
    b.mouse->click (b.mark (3, -30.0));
    REQUIRE (b.selected() == 3);
    b.drag (b.mark (2, -30.0), b.mark (2, -30.0) + Pos (2.0f, 0.0f));
    REQUIRE (b.selected() == 2);
    b.drag (b.mark (4, -60.0), b.mark (4, -10.0));  // on the bar, away from the mark
    REQUIRE (b.selected() == 4);
    b.drag (b.mark (1, -30.0) + Pos (0.0f, 14.0f), b.mark (1, -10.0));  // on the Cut bar
    REQUIRE (b.selected() == 1);
    REQUIRE (b.host.touched() == "");
}

TEST_CASE ("plugin_threshold_drag: the meters keep moving during a drag")
{
    Bench b;
    setLayout (b.proc, juce::AudioChannelSet::stereo(), juce::AudioChannelSet::disabled());
    setParam (b.proc, "b3_on", 1.0f);
    prepareProcessor (b.proc, 48000.0, 480);
    b.open();
    b.mouse->press (b.mark (3, -30.0));
    b.mouse->dragTo (b.mark (3, -50.0));
    Planar loud (2, std::vector<float> (4800));
    for (auto& ch : loud)
        for (std::size_t i = 0; i < ch.size(); ++i)
            ch[i] = 0.5f * std::sin (0.327f * static_cast<float> (i));  // band 3's frequency
    processInBlocks (b.proc, loud, 480);
    runFor (0.1);
    auto* meter = dynamic_cast<BandMeter*> (b.editor->findChildWithID ("b3_card")->findChildWithID ("b3_meter"));
    REQUIRE (meter != nullptr);
    REQUIRE (meter->keyLevelDb() > -30.0f);
    b.mouse->release();
}

TEST_CASE ("plugin_threshold_drag: closing the window in the middle of a drag ends the gesture")
{
    Bench b;
    b.open();
    b.mouse->press (b.mark (2, -30.0));
    b.mouse->dragTo (b.mark (2, -50.0));
    b.editor.reset();
    REQUIRE (oneCleanGesture (b.host.lane ("b2_thresh")));
}
