#pragma once

// Dumps the live parameter table, one line per parameter, in registration order:
//   id|name|kind|auId|versionHint|min|max|interval|skew|default|numSteps|choices
// auId matches the JUCE AU wrapper's non-legacy ID scheme (String::hashCode, unsigned).

#include <cstdint>
#include <cstdio>
#include <string>

#include <juce_audio_processors/juce_audio_processors.h>

namespace sdeq::test {

inline std::string fmtG (double v)
{
    char buf[48];
    std::snprintf (buf, sizeof buf, "%.9g", v);
    return buf;
}

inline std::string goldenHeader()
{
    return "# FROZEN: never edit or reorder existing lines (saved Logic automation depends on them).\n"
           "# Choice lists are final: do not append or reorder choices. New parameters may only be\n"
           "# appended as new lines with versionHint 2 or higher.\n"
           "# reserved delta_listen versionHint 2 (Phase 5)\n"
           "# reserved det_listen versionHint 2 (Phase 5)\n";
}

inline std::string dumpParameterTable (juce::AudioProcessor& proc)
{
    std::string out;
    for (auto* p : proc.getParameters())
    {
        auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p);
        if (ranged == nullptr)
            continue;

        const char* kind = dynamic_cast<juce::AudioParameterFloat*> (p)    ? "float"
                           : dynamic_cast<juce::AudioParameterBool*> (p)   ? "bool"
                           : dynamic_cast<juce::AudioParameterChoice*> (p) ? "choice"
                                                                           : "other";
        const auto id = ranged->getParameterID();
        const auto range = ranged->getNormalisableRange();
        const auto def = ranged->convertFrom0to1 (ranged->getDefaultValue());

        std::string choices;
        if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (p))
            for (int i = 0; i < c->choices.size(); ++i)
                choices += (i ? ";" : "") + c->choices[i].toStdString();

        out += id.toStdString() + "|" + ranged->getName (256).toStdString() + "|" + kind + "|"
               + std::to_string (static_cast<std::uint32_t> (id.hashCode())) + "|"
               + std::to_string (ranged->getVersionHint()) + "|" + fmtG (range.start) + "|" + fmtG (range.end)
               + "|" + fmtG (range.interval) + "|" + fmtG (range.skew) + "|" + fmtG (def) + "|"
               + std::to_string (ranged->getNumSteps()) + "|" + choices + "\n";
    }
    return out;
}

} // namespace sdeq::test
