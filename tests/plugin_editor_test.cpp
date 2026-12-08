#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <CoreFoundation/CoreFoundation.h>

#include <algorithm>
#include <array>

#include "plugin/editor/BandStrip.h"
#include "plugin/editor/CurveView.h"
#include "plugin/CurveModel.h"
#include "plugin_test_helpers.h"

namespace ids = sdeq::params;

namespace {
void pumpRunLoop() { CFRunLoopRunInMode (kCFRunLoopDefaultMode, 0.2, false); }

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
