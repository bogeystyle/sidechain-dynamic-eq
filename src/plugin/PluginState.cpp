#include "plugin/PluginState.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace sdeq::state {

void migrateState (juce::ValueTree&, int)
{
    // Versions 0 and 1 share one layout. Map renamed parameter ids here when stateVersion 2 exists.
}

namespace {

bool parseFinite (const juce::String& text, double& out)
{
    const auto trimmed = text.trim();
    if (trimmed.isEmpty())
        return false;
    auto ptr = trimmed.getCharPointer();
    out = juce::CharacterFunctions::readDoubleValue (ptr);
    if (ptr == trimmed.getCharPointer() || ! ptr.isEmpty())
        return false;
    return std::isfinite (out);
}

} // namespace

void sanitizeAndResetAbsent (juce::ValueTree& state, juce::AudioProcessorValueTreeState& apvts)
{
    static const juce::Identifier kParam ("PARAM"), kId ("id"), kValue ("value");

    for (int i = state.getNumChildren(); --i >= 0;)
    {
        const auto child = state.getChild (i);
        if (! child.hasType (kParam) || apvts.getParameter (child.getProperty (kId).toString()) == nullptr)
            state.removeChild (i, nullptr);
    }

    for (auto* p : apvts.processor.getParameters())
    {
        auto* r = dynamic_cast<juce::RangedAudioParameter*> (p);
        if (r == nullptr)
            continue;

        const auto id = r->getParameterID();
        juce::ValueTree child;
        for (int i = 0; i < state.getNumChildren(); ++i)
        {
            const auto c = state.getChild (i);
            if (c.hasType (kParam) && c.getProperty (kId).toString() == id)
            {
                child = c;
                break;
            }
        }
        double v = 0.0;
        if (child.isValid() && parseFinite (child.getProperty (kValue).toString(), v))
            continue;

        const auto def = static_cast<double> (r->convertFrom0to1 (r->getDefaultValue()));
        if (! child.isValid())
        {
            child = juce::ValueTree (kParam);
            child.setProperty (kId, id, nullptr);
            state.appendChild (child, nullptr);
        }
        child.setProperty (kValue, def, nullptr);
    }
}

juce::uint32 stateFingerprint (juce::AudioProcessorValueTreeState& apvts)
{
    juce::uint32 h = 2166136261u;
    for (auto* p : apvts.processor.getParameters())
    {
        auto* r = dynamic_cast<juce::RangedAudioParameter*> (p);
        if (r == nullptr)
            continue;
        char buf[96];
        const int n = std::snprintf (buf, sizeof buf, "%s=%.6g;", r->getParameterID().toRawUTF8(),
                                     static_cast<double> (r->convertFrom0to1 (r->getValue())));
        for (int i = 0; i < n && i < static_cast<int> (sizeof buf) - 1; ++i)
            h = (h ^ static_cast<juce::uint8> (buf[i])) * 16777619u;
    }
    return h;
}

void writeState (juce::AudioProcessorValueTreeState& apvts, juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("stateVersion", kStateVersion, nullptr);
    if (auto xml = state.createXml())
        juce::AudioProcessor::copyXmlToBinary (*xml, dest);
}

bool readState (juce::AudioProcessorValueTreeState& apvts, const void* data, int size)
{
    if (data == nullptr || size <= 0)
        return false;
    auto xml = juce::AudioProcessor::getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType().toString()))
        return false;

    auto vt = juce::ValueTree::fromXml (*xml);
    if (! vt.isValid())
        return false;
    migrateState (vt, static_cast<int> (vt.getProperty ("stateVersion", 0)));
    sanitizeAndResetAbsent (vt, apvts);
    apvts.replaceState (vt);
    return true;
}

} // namespace sdeq::state
