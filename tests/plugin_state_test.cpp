// CTRL-02: plugin state save/restore through the processor's get/setStateInformation.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <clocale>
#include <cmath>
#include <memory>
#include <random>
#include <string>
#include <vector>

#include "plugin_test_helpers.h"

using namespace sdeq::test;

namespace {

std::vector<juce::RangedAudioParameter*> allParams (SidechainEQAudioProcessor& p)
{
    std::vector<juce::RangedAudioParameter*> out;
    for (auto* q : p.getParameters())
        out.push_back (dynamic_cast<juce::RangedAudioParameter*> (q));
    return out;
}

// Sets every parameter to a deterministic, non-default normalised position (variant picks the pattern).
void setAll (SidechainEQAudioProcessor& p, int variant)
{
    int i = 0;
    for (auto* r : allParams (p))
    {
        const float n = std::fmod (0.17f + 0.113f * static_cast<float> (i++) + 0.31f * static_cast<float> (variant), 0.9f) + 0.05f;
        r->setValueNotifyingHost (n);
    }
}

std::vector<float> snapshot (SidechainEQAudioProcessor& p)
{
    std::vector<float> v;
    for (auto* r : allParams (p))
        v.push_back (getParam (p, r->getParameterID()));
    return v;
}

float defaultPlain (SidechainEQAudioProcessor& p, const juce::String& id)
{
    auto* r = p.getAPVTS().getParameter (id);
    return r->convertFrom0to1 (r->getDefaultValue());
}

void expectSame (const std::vector<float>& a, const std::vector<float>& b)
{
    REQUIRE (a.size() == b.size());
    for (std::size_t i = 0; i < a.size(); ++i)
    {
        INFO ("param index " << i << ": " << a[i] << " vs " << b[i]);
        CHECK (std::abs (a[i] - b[i]) <= 1e-6f * std::max (1.0f, std::abs (a[i])));
    }
}

juce::MemoryBlock save (SidechainEQAudioProcessor& p)
{
    juce::MemoryBlock mb;
    p.getStateInformation (mb);
    return mb;
}

void load (SidechainEQAudioProcessor& p, const juce::MemoryBlock& mb)
{
    p.setStateInformation (mb.getData(), static_cast<int> (mb.getSize()));
}

juce::MemoryBlock toBlob (const juce::XmlElement& xml)
{
    juce::MemoryBlock mb;
    juce::AudioProcessor::copyXmlToBinary (xml, mb);
    return mb;
}

std::unique_ptr<juce::XmlElement> savedXml (SidechainEQAudioProcessor& p)
{
    auto mb = save (p);
    auto xml = juce::AudioProcessor::getXmlFromBinary (mb.getData(), static_cast<int> (mb.getSize()));
    REQUIRE (xml != nullptr);
    return xml;
}

} // namespace

TEST_CASE ("plugin_state: round trip restores every value")
{
    PluginFixture fx;
    SidechainEQAudioProcessor p;
    setAll (p, 0);
    const auto before = snapshot (p);
    const auto blob = save (p);
    setAll (p, 2);
    REQUIRE (snapshot (p) != before);
    load (p, blob);
    expectSame (before, snapshot (p));
}

TEST_CASE ("plugin_state: root tag and version attribute")
{
    PluginFixture fx;
    SidechainEQAudioProcessor p;
    auto xml = savedXml (p);
    CHECK (xml->hasTagName ("SidechainEQ"));
    CHECK (xml->getIntAttribute ("stateVersion", -1) == 1);
}

TEST_CASE ("plugin_state: absent params restore to defaults, not current values")
{
    PluginFixture fx;
    SidechainEQAudioProcessor p;
    setAll (p, 0);
    const auto saved = snapshot (p);
    auto xml = savedXml (p);
    const std::vector<juce::String> dropped { "output_gain", "b1_freq", "b3_on", "monitor" };
    for (auto* c = xml->getFirstChildElement(); c != nullptr;)
    {
        auto* next = c->getNextElement();
        if (dropped.end() != std::find (dropped.begin(), dropped.end(), c->getStringAttribute ("id")))
            xml->removeChildElement (c, true);
        c = next;
    }

    setAll (p, 3);
    load (p, toBlob (*xml));
    const auto after = snapshot (p);
    const auto ids = allParams (p);
    for (std::size_t i = 0; i < ids.size(); ++i)
    {
        const auto id = ids[i]->getParameterID();
        INFO (id.toStdString());
        if (std::find (dropped.begin(), dropped.end(), id) != dropped.end())
            CHECK (after[i] == defaultPlain (p, id));
        else
            CHECK (std::abs (after[i] - saved[i]) <= 1e-6f * std::max (1.0f, std::abs (saved[i])));
    }
}

TEST_CASE ("plugin_state: unknown ids, non-finite values and reordered children")
{
    PluginFixture fx;
    SidechainEQAudioProcessor p;
    setAll (p, 0);
    const auto saved = snapshot (p);
    auto xml = savedXml (p);

    auto* unknown = xml->createNewChildElement ("PARAM");
    unknown->setAttribute ("id", "no_such_param");
    unknown->setAttribute ("value", "1.0");

    for (auto* c = xml->getFirstChildElement(); c != nullptr; c = c->getNextElement())
    {
        if (c->getStringAttribute ("id") == "b2_q")
            c->setAttribute ("value", "nan");
        if (c->getStringAttribute ("id") == "b2_ratio")
            c->setAttribute ("value", "inf");
        if (c->getStringAttribute ("id") == "b2_gain")
            c->setAttribute ("value", "garbage");
    }
    // Reverse the child order.
    std::vector<juce::XmlElement*> kids;
    for (auto* c = xml->getFirstChildElement(); c != nullptr; c = c->getNextElement())
        kids.push_back (c);
    for (auto* k : kids)
        xml->removeChildElement (k, false);
    for (auto it = kids.rbegin(); it != kids.rend(); ++it)
        xml->addChildElement (*it);

    setAll (p, 3);
    load (p, toBlob (*xml));
    const auto after = snapshot (p);
    const auto params = allParams (p);
    REQUIRE (after.size() == saved.size());
    for (std::size_t i = 0; i < params.size(); ++i)
    {
        const auto id = params[i]->getParameterID();
        INFO (id.toStdString());
        if (id == "b2_q" || id == "b2_ratio" || id == "b2_gain")
            CHECK (after[i] == defaultPlain (p, id));
        else
            CHECK (std::abs (after[i] - saved[i]) <= 1e-6f * std::max (1.0f, std::abs (saved[i])));
    }
}

TEST_CASE ("plugin_state: bad blobs leave every parameter unchanged")
{
    PluginFixture fx;
    SidechainEQAudioProcessor p;
    setAll (p, 1);
    const auto before = snapshot (p);

    SECTION ("0 bytes")
    {
        char dummy = 0;
        p.setStateInformation (&dummy, 0);
    }
    SECTION ("random garbage")
    {
        std::mt19937 rng (99);
        std::vector<unsigned char> junk (4096);
        for (auto& b : junk)
            b = static_cast<unsigned char> (rng());
        p.setStateInformation (junk.data(), static_cast<int> (junk.size()));
    }
    SECTION ("wrong root tag")
    {
        juce::XmlElement other ("SomethingElse");
        other.createNewChildElement ("PARAM")->setAttribute ("id", "output_gain");
        load (p, toBlob (other));
    }
    SECTION ("truncated")
    {
        auto blob = save (p);
        p.setStateInformation (blob.getData(), static_cast<int> (blob.getSize() / 2));
    }
    expectSame (before, snapshot (p));
}

TEST_CASE ("plugin_state: version 0, missing and 99 load known params")
{
    PluginFixture fx;
    SidechainEQAudioProcessor p;
    setAll (p, 0);
    const auto saved = snapshot (p);

    for (int version : { 0, -1, 99 })
    {
        auto xml = savedXml (p);
        if (version < 0)
            xml->removeAttribute ("stateVersion");
        else
            xml->setAttribute ("stateVersion", version);
        xml->createNewChildElement ("FUTURE")->setAttribute ("x", 1);
        setAll (p, 3);
        INFO ("version " << version);
        load (p, toBlob (*xml));
        expectSame (saved, snapshot (p));
    }
}

#include "plugin/PluginState.h"

TEST_CASE ("plugin_state: fingerprint is equal before save and after restore")
{
    PluginFixture fx;
    SidechainEQAudioProcessor p;
    setAll (p, 0);
    const auto fpBefore = sdeq::state::stateFingerprint (p.getAPVTS());
    const auto blob = save (p);
    setAll (p, 2);
    CHECK (sdeq::state::stateFingerprint (p.getAPVTS()) != fpBefore);
    load (p, blob);
    CHECK (sdeq::state::stateFingerprint (p.getAPVTS()) == fpBefore);
}

TEST_CASE ("plugin_state: round trip is locale independent (WR-01)")
{
    const std::string prev = std::setlocale (LC_NUMERIC, nullptr) != nullptr ? std::setlocale (LC_NUMERIC, nullptr) : "C";
    if (std::setlocale (LC_NUMERIC, "de_DE.UTF-8") == nullptr)
    {
        std::setlocale (LC_NUMERIC, prev.c_str());
        SKIP ("de_DE.UTF-8 locale not installed");
    }

    {
        PluginFixture fx;
        SidechainEQAudioProcessor p;
        setParam (p, "b1_freq", 1234.5f);
        const auto before = snapshot (p);
        const auto blob = save (p);
        setAll (p, 2);
        load (p, blob);
        const auto after = snapshot (p);
        std::setlocale (LC_NUMERIC, prev.c_str());
        expectSame (before, after);
    }
    std::setlocale (LC_NUMERIC, prev.c_str());
}

TEST_CASE ("plugin_state: non-PARAM child with a param id does not count as present (WR-03)")
{
    PluginFixture fx;
    SidechainEQAudioProcessor p;
    setAll (p, 0);
    auto xml = savedXml (p);
    for (auto* c = xml->getFirstChildElement(); c != nullptr;)
    {
        auto* next = c->getNextElement();
        if (c->getStringAttribute ("id") == "b1_freq")
            xml->removeChildElement (c, true);
        c = next;
    }
    auto* other = xml->createNewChildElement ("OTHER");
    other->setAttribute ("id", "b1_freq");
    other->setAttribute ("value", "5000");

    setParam (p, "b1_freq", 777.0f);
    load (p, toBlob (*xml));
    CHECK (std::abs (getParam (p, "b1_freq") - defaultPlain (p, "b1_freq")) <= 1e-3f);
    const auto state = p.getAPVTS().copyState();
    for (int i = 0; i < state.getNumChildren(); ++i)
        CHECK (state.getChild (i).hasType ("PARAM"));
}
