// The meter feed. The reference is a second engine with the same settings, read at the end of every
// control tick, compared bit for bit.

#include "plugin_signals.h"

#include <algorithm>

#include "plugin/UiBus.h"

namespace {

using namespace sdeq::test;
using sdeq::ListenTarget;
namespace ids = sdeq::params;

constexpr double kFs = 48000.0;
constexpr int kN = 9600;
constexpr float kFloor = -120.0f;

const auto kStereo = juce::AudioChannelSet::stereo();

// Band 1 external at 1 kHz and band 2 internal at 200 Hz, both ducking. Bands 3 and 4 are off.
void configure (SidechainEQAudioProcessor& p)
{
    setLayout (p, kStereo, kStereo);
    for (const int band : { 0, 1 })
    {
        setParam (p, ids::bandParamId (band, ids::kOn), 1.0f);
        setParam (p, ids::bandParamId (band, ids::kKey), band == 0 ? 1.0f : 0.0f);
        setParam (p, ids::bandParamId (band, ids::kFreq), band == 0 ? 1000.0f : 200.0f);
        setParam (p, ids::bandParamId (band, ids::kThresh), -50.0f);
    }
}

// Noise on both tracks; the key plays only in the middle third, so the cut both rises and falls.
Planar keyInTheMiddle()
{
    auto key = noise (2, 32u, kN);
    for (auto& ch : key)
    {
        std::fill (ch.begin(), ch.begin() + kN / 3, 0.0f);
        std::fill (ch.begin() + 2 * kN / 3, ch.end(), 0.0f);
    }
    return join (noise (2, 31u, kN), key);
}

} // namespace

TEST_CASE ("plugin_meters: every block reports the engine's highest level and cut")
{
    PluginFixture fx;
    const auto audio = keyInTheMiddle();
    for (const int blockSize : { 480, 100 })
    {
        CAPTURE (blockSize);
        SidechainEQAudioProcessor p;
        configure (p);
        prepareProcessor (p, kFs, blockSize);
        std::array<sdeq::dsp::BandParams, 4> bands;
        for (int b = 0; b < 4; ++b)
            bands[static_cast<std::size_t> (b)] = sdeq::toBandParams (readBandValues (p, b));
        auto engine = makeOracleEngine (kFs, bands);

        float highestCut = 0.0f;
        std::uint64_t blocks = 0;
        for (int start = 0; start < kN; start += blockSize)
        {
            const int end = std::min (start + blockSize, kN);
            const auto out = processInBlocks (p, slice (audio, start, end), blockSize);

            auto expected = slice (audio, start, end);
            sdeq::MeterValues peaks;
            for (int at = start; at < end;)
            {
                const int len = std::min (end - at, 16 - at % 16);
                float* main[] { expected[0].data() + (at - start), expected[1].data() + (at - start) };
                const float* key[] { expected[2].data() + (at - start), expected[3].data() + (at - start) };
                engine.process (main, 2, key, 2, len);
                for (std::size_t b : { 0u, 1u })
                {
                    const auto& band = engine.band (static_cast<int> (b));
                    peaks[b].keyLevelDb = std::max (peaks[b].keyLevelDb, static_cast<float> (band.levelDb()));
                    peaks[b].reductionDb = std::max (peaks[b].reductionDb, static_cast<float> (band.reductionDb()));
                }
                at += len;
            }
            REQUIRE (out == expected);  // metering changes no sample

            const auto reading = p.uiBus().takeMeters();
            REQUIRE (reading.blocks == ++blocks);
            for (std::size_t b = 0; b < 4; ++b)
            {
                CAPTURE (start, b);
                REQUIRE (reading.bands[b].keyLevelDb == peaks[b].keyLevelDb);
                REQUIRE (reading.bands[b].reductionDb == peaks[b].reductionDb);
            }
            if (end <= kN / 3)
                REQUIRE (reading.bands[0].reductionDb == 0.0f);  // the key has not started
            highestCut = std::max (highestCut, reading.bands[0].reductionDb);
        }
        REQUIRE (highestCut > 3.0f);
    }
}

TEST_CASE ("plugin_meters: a band that is off is live only while it is listened to")
{
    PluginFixture fx;
    SidechainEQAudioProcessor p;
    configure (p);
    prepareProcessor (p, kFs, 480);
    const auto audio = keyInTheMiddle();
    processInBlocks (p, audio, 480);
    auto off = p.uiBus().takeMeters().bands[2];
    REQUIRE (off.keyLevelDb == kFloor);
    REQUIRE (off.reductionDb == 0.0f);

    p.setListenTarget (ListenTarget::Band3);
    processInBlocks (p, audio, 480);
    const auto listened = p.uiBus().takeMeters().bands[2];
    REQUIRE (listened.keyLevelDb > -60.0f);
    REQUIRE (listened.reductionDb == 0.0f);

    // Turning Listen off must not leave the last level standing.
    p.setListenTarget (ListenTarget::Off);
    processInBlocks (p, audio, 480);
    p.uiBus().takeMeters();
    processInBlocks (p, audio, 480);
    off = p.uiBus().takeMeters().bands[2];
    REQUIRE (off.keyLevelDb == kFloor);
}

TEST_CASE ("plugin_meters: a slow reader still sees a short peak, once")
{
    sdeq::UiBus bus;
    sdeq::MeterValues quiet, loud;
    loud[1] = { -6.0f, 9.0f };
    for (const auto& block : { quiet, loud, quiet, quiet })
        bus.publishMeters (block);
    const auto first = bus.takeMeters();
    REQUIRE (first.blocks == 4);
    REQUIRE (first.bands[1].keyLevelDb == -6.0f);
    REQUIRE (first.bands[1].reductionDb == 9.0f);
    REQUIRE (first.bands[0].keyLevelDb == kFloor);

    const auto second = bus.takeMeters();
    REQUIRE (second.blocks == 4);
    REQUIRE (second.bands[1].keyLevelDb == kFloor);
    REQUIRE (second.bands[1].reductionDb == 0.0f);
}
