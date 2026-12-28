#pragma once
// Knob text for the editor: units and sensible rounding. JUCE-free and locale-independent
// (classic "C" locale), so typed values parse the same on every system. Message thread only.

#include <algorithm>
#include <cctype>
#include <cmath>
#include <iomanip>
#include <locale>
#include <sstream>
#include <string>
#include <string_view>

namespace sdeq::ui {

// DbAmount is an amount of dB (max cut): shown without a sign.
enum class Unit { Hz, Db, DbAmount, Ms, Ratio, Plain };

namespace detail {
inline std::string fixed (double v, int decimals, std::string_view suffix)
{
    std::ostringstream os;
    os.imbue (std::locale::classic());
    os << std::fixed << std::setprecision (decimals) << v << suffix;
    return os.str();
}
} // namespace detail

inline std::string formatValue (Unit unit, double v)
{
    switch (unit)
    {
        case Unit::Hz:
            if (v < 999.5)
                return detail::fixed (v, 0, " Hz");
            return detail::fixed (v / 1000.0, v < 9995.0 ? 2 : 1, " kHz");
        case Unit::Db:
            if (std::abs (v) < 0.05)
                return "0.0 dB";
            return (v > 0.0 ? "+" : "") + detail::fixed (v, 1, " dB");
        case Unit::DbAmount:
            return detail::fixed (std::abs (v) < 0.05 ? 0.0 : v, 1, " dB");
        case Unit::Ms:
            if (v < 99.95)
                return detail::fixed (v, 1, " ms");
            if (v < 999.5)
                return detail::fixed (v, 0, " ms");
            return detail::fixed (v / 1000.0, 2, " s");
        case Unit::Ratio:
            return detail::fixed (v, v < 9.95 ? 1 : 0, ":1");
        case Unit::Plain:
            break;
    }
    return detail::fixed (v, 2, "");
}

// Reads a leading number (any locale), then an optional unit: "k"/"kHz" scales Hz by 1000,
// "s"/"sec" (not "ms") scales Ms by 1000. Anything unreadable gives NaN; the slider then keeps its value.
inline double parseValue (Unit unit, std::string_view text)
{
    std::string lower;
    for (const char c : text)
        if (! std::isspace (static_cast<unsigned char> (c)))
            lower += static_cast<char> (std::tolower (static_cast<unsigned char> (c)));

    // Only the numeric prefix goes to the stream: libc++ would also swallow hex-like letters
    // such as the "d" of "dB".
    std::size_t n = 0;
    if (n < lower.size() && (lower[n] == '+' || lower[n] == '-'))
        ++n;
    while (n < lower.size() && (std::isdigit (static_cast<unsigned char> (lower[n])) || lower[n] == '.' || lower[n] == ','))
        ++n;
    std::string number = lower.substr (0, n);
    const std::string rest = lower.substr (n);

    // A comma groups thousands next to a decimal point, or in plain Hz before exactly three digits
    // ("12,000"). Anywhere else it is a decimal comma ("-6,5", "2,5k").
    const auto comma = number.rfind (',');
    const bool grouped = comma != std::string::npos
                         && (number.find ('.') != std::string::npos
                             || (unit == Unit::Hz && rest.rfind ("k", 0) != 0 && number.size() - comma == 4));
    if (grouped)
        number.erase (std::remove (number.begin(), number.end(), ','), number.end());
    else
        std::replace (number.begin(), number.end(), ',', '.');
    std::istringstream is (number);
    is.imbue (std::locale::classic());
    double v = 0.0;
    if (number.empty() || ! (is >> v) || ! std::isfinite (v))
        return std::nan ("");

    if (unit == Unit::Hz && (rest.rfind ("k", 0) == 0))
        v *= 1000.0;
    if (unit == Unit::Ms && rest.rfind ("s", 0) == 0)
        v *= 1000.0;
    return v;
}

} // namespace sdeq::ui
