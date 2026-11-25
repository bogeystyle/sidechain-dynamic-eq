// Parameter contract tests (CTRL-01): the golden table, AU-ID literals and collisions, extreme
// values and round-trip precision. Saved Logic automation depends on all of it.

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "plugin_param_dump.h"
#include "plugin_test_helpers.h"

#if defined(JUCE_FORCE_USE_LEGACY_PARAM_IDS) && JUCE_FORCE_USE_LEGACY_PARAM_IDS
#error "JUCE_FORCE_USE_LEGACY_PARAM_IDS changes every AU parameter ID; never define it."
#endif
#if defined(JUCE_USE_STUDIO_ONE_COMPATIBLE_PARAMETERS) && JUCE_USE_STUDIO_ONE_COMPATIBLE_PARAMETERS
#error "JUCE_USE_STUDIO_ONE_COMPATIBLE_PARAMETERS changes AU parameter IDs; never define it."
#endif

using namespace sdeq::test;

namespace {

std::vector<std::string> splitLines (const std::string& s, bool dropComments)
{
    std::vector<std::string> lines;
    std::istringstream in (s);
    for (std::string line; std::getline (in, line);)
        if (! line.empty() && ! (dropComments && line[0] == '#'))
            lines.push_back (line);
    return lines;
}

std::uint32_t auId (const juce::String& id) { return static_cast<std::uint32_t> (id.hashCode()); }

juce::RangedAudioParameter* findParam (SidechainEQAudioProcessor& p, const juce::String& id)
{
    auto* r = p.getAPVTS().getParameter (id);
    REQUIRE (r != nullptr);
    return r;
}

std::vector<juce::AudioParameterFloat*> floatParams (SidechainEQAudioProcessor& p)
{
    std::vector<juce::AudioParameterFloat*> out;
    for (auto* q : p.getParameters())
        if (auto* f = dynamic_cast<juce::AudioParameterFloat*> (q))
            out.push_back (f);
    return out;
}

Planar noise (int channels, int n, float amp, unsigned seed)
{
    std::mt19937 rng (seed);
    std::uniform_real_distribution<float> d (-amp, amp);
    Planar x (static_cast<std::size_t> (channels), std::vector<float> (static_cast<std::size_t> (n), 0.0f));
    for (auto& ch : x)
        for (auto& s : ch)
            s = d (rng);
    return x;
}

} // namespace

TEST_CASE ("plugin_params_golden: dump equals the frozen golden file")
{
    PluginFixture fx;
    SidechainEQAudioProcessor proc;
    const auto dump = dumpParameterTable (proc);

    const juce::File golden (SDEQ_GOLDEN_DIR "/params.golden");
    if (const char* w = std::getenv ("SDEQ_GOLDEN_WRITE"); w != nullptr && std::string (w) == "1")
    {
        REQUIRE (golden.replaceWithText (juce::String (goldenHeader() + dump), false, false, "\n"));
        FAIL ("golden written; rerun without SDEQ_GOLDEN_WRITE");
    }

    REQUIRE (golden.existsAsFile());
    const auto want = splitLines (golden.loadFileAsString().toStdString(), true);
    const auto got = splitLines (dump, true);
    const auto n = std::min (want.size(), got.size());
    for (std::size_t i = 0; i < n; ++i)
        if (want[i] != got[i])
            FAIL ("line " << i + 1 << " differs\n  golden: " << want[i] << "\n  live:   " << got[i]);
    REQUIRE (want.size() == got.size());
}

TEST_CASE ("plugin_params_golden: AU IDs, collisions, automatable, count")
{
    PluginFixture fx;
    SidechainEQAudioProcessor proc;

    CHECK (auId ("monitor") == 1236319578u);
    CHECK (auId ("bypass") == 2920836328u);
    CHECK (auId ("output_gain") == 3470156797u);
    CHECK (auId ("b1_freq") == 2569729192u);

    const auto& params = proc.getParameters();
    CHECK (params.size() == 55);

    std::set<std::uint32_t> seen;
    for (auto* q : params)
    {
        CHECK (q->isAutomatable());
        auto* r = dynamic_cast<juce::RangedAudioParameter*> (q);
        REQUIRE (r != nullptr);
        CHECK (seen.insert (auId (r->getParameterID())).second);
    }
    for (const char* reserved : { "delta_listen", "det_listen" })
    {
        CHECK (proc.getAPVTS().getParameter (reserved) == nullptr);
        CHECK (seen.insert (auId (reserved)).second);
    }
}

TEST_CASE ("plugin_params_extremes: every float at its extremes processes to finite output")
{
    PluginFixture fx;
    SidechainEQAudioProcessor proc;
    const auto stereo = juce::AudioChannelSet::stereo();
    setLayout (proc, stereo, stereo);
    prepareProcessor (proc, 48000.0, 512);
    for (int b = 0; b < 4; ++b)
    {
        setParam (proc, sdeq::params::bandParamId (b, sdeq::params::kOn), 1.0f);
        setParam (proc, sdeq::params::bandParamId (b, sdeq::params::kKey), 1.0f);
    }

    const auto in = noise (4, 48000, 0.5f, 7u);
    for (auto* f : floatParams (proc))
    {
        const auto r = f->getNormalisableRange();
        const float step = r.interval > 0.0f ? r.interval : 0.01f * (r.end - r.start);
        auto* rp = findParam (proc, f->getParameterID());
        const float def = rp->convertFrom0to1 (rp->getDefaultValue());
        for (float v : { r.start, r.start + step, r.end - step, r.end })
        {
            setParam (proc, f->getParameterID(), v);
            const auto out = processInBlocks (proc, in, 512);
            bool finite = true;
            for (auto& ch : out)
                for (float s : ch)
                    finite = finite && std::isfinite (s);
            INFO (f->getParameterID().toStdString() << " = " << v);
            CHECK (finite);
        }
        setParam (proc, f->getParameterID(), def);
    }
}

TEST_CASE ("plugin_params_precision: normalised round trip stays within 1e-4 of span")
{
    PluginFixture fx;
    SidechainEQAudioProcessor proc;
    for (auto* f : floatParams (proc))
    {
        const auto r = f->getNormalisableRange();
        const float span = r.end - r.start;
        for (int i = 0; i <= 10; ++i)
        {
            const float v = r.start + span * static_cast<float> (i) / 10.0f;
            const float back = f->convertFrom0to1 (f->convertTo0to1 (v));
            INFO (f->getParameterID().toStdString() << " v=" << v << " back=" << back);
            CHECK (std::abs (back - v) <= 1e-4f * span);
        }
    }
}

TEST_CASE ("plugin_params_precision: every tenth of a dB is exact")
{
    PluginFixture fx;
    SidechainEQAudioProcessor proc;

    struct Row { juce::String id; int lo, hi; };
    std::vector<Row> rows { { "output_gain", -240, 240 } };
    for (int b = 0; b < 4; ++b)
    {
        rows.push_back ({ sdeq::params::bandParamId (b, sdeq::params::kGain), -240, 240 });
        rows.push_back ({ sdeq::params::bandParamId (b, sdeq::params::kThresh), -800, 0 });
        rows.push_back ({ sdeq::params::bandParamId (b, sdeq::params::kMaxCut), 0, 240 });
    }

    int inexact = 0;
    std::string first;
    for (const auto& row : rows)
    {
        auto* p = findParam (proc, row.id);
        for (int k = row.lo; k <= row.hi; ++k)
        {
            const float want = static_cast<float> (k) / 10.0f;
            const float got = p->convertFrom0to1 (p->convertTo0to1 (want));
            if (got != want || (got == 0.0f && std::signbit (got)))
            {
                if (inexact++ == 0)
                    first = row.id.toStdString() + " k=" + std::to_string (k) + " got=" + fmtG (got);
            }
        }
    }
    INFO ("inexact tenths: " << inexact << ", first: " << first);
    CHECK (inexact == 0);

    for (const char* id : { "output_gain", "b1_gain", "b2_gain", "b3_gain", "b4_gain" })
    {
        const float live = getParam (proc, id);
        INFO (id << " live=" << fmtG (live));
        CHECK (live == 0.0f);
        CHECK_FALSE (std::signbit (live));
        auto* p = findParam (proc, id);
        const float def = p->convertFrom0to1 (p->getDefaultValue());
        CHECK (def == 0.0f);
        CHECK_FALSE (std::signbit (def));
    }
}

TEST_CASE ("plugin_params_precision: idle bands null exactly")
{
    PluginFixture fx;
    SidechainEQAudioProcessor proc;
    const auto stereo = juce::AudioChannelSet::stereo();
    setLayout (proc, stereo, stereo);
    prepareProcessor (proc, 48000.0, 512);
    for (int b = 0; b < 4; ++b)
    {
        setParam (proc, sdeq::params::bandParamId (b, sdeq::params::kOn), 1.0f);
        setParam (proc, sdeq::params::bandParamId (b, sdeq::params::kKey), 1.0f);
    }

    auto in = noise (4, 48000, 0.5f, 12345u);
    in[2].assign (in[2].size(), 0.0f);
    in[3].assign (in[3].size(), 0.0f);
    const auto out = processInBlocks (proc, in, 512);

    std::size_t differing = 0;
    for (std::size_t c = 0; c < 2; ++c)
        for (std::size_t i = 0; i < in[c].size(); ++i)
            if (out[c][i] != in[c][i])
                ++differing;
    INFO ("samples differing from input: " << differing);
    CHECK (differing == 0);
}
