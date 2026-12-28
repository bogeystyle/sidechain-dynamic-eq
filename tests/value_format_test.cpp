// Display text for editor knobs: units and sensible rounding instead of seven decimals.

#include "plugin/editor/ValueFormat.h"

#include <catch2/catch_test_macros.hpp>

using sdeq::ui::Unit;
using sdeq::ui::formatValue;
using sdeq::ui::parseValue;

TEST_CASE ("value format: frequencies switch to kHz at 1 kHz and hide float noise")
{
    REQUIRE (formatValue (Unit::Hz, 89.9999390) == "90 Hz");
    REQUIRE (formatValue (Unit::Hz, 20.0) == "20 Hz");
    REQUIRE (formatValue (Unit::Hz, 999.9999390) == "1.00 kHz");
    REQUIRE (formatValue (Unit::Hz, 2999.9995) == "3.00 kHz");
    REQUIRE (formatValue (Unit::Hz, 12500.0) == "12.5 kHz");
    REQUIRE (formatValue (Unit::Hz, 20000.0) == "20.0 kHz");
}

TEST_CASE ("value format: dB, ms, ratio and Q")
{
    REQUIRE (formatValue (Unit::Db, -6.0) == "-6.0 dB");
    REQUIRE (formatValue (Unit::Db, 0.0) == "0.0 dB");
    REQUIRE (formatValue (Unit::Db, 4.0) == "+4.0 dB");
    REQUIRE (formatValue (Unit::DbAmount, 6.0) == "6.0 dB");   // max cut: an amount, never "+"
    REQUIRE (formatValue (Unit::DbAmount, 0.0) == "0.0 dB");
    REQUIRE (parseValue (Unit::DbAmount, "12 dB") == 12.0);
    REQUIRE (formatValue (Unit::Ms, 10.0) == "10.0 ms");
    REQUIRE (formatValue (Unit::Ms, 0.4) == "0.4 ms");
    REQUIRE (formatValue (Unit::Ms, 150.0) == "150 ms");
    REQUIRE (formatValue (Unit::Ms, 2500.0) == "2.50 s");
    REQUIRE (formatValue (Unit::Ratio, 3.9999998) == "4.0:1");
    REQUIRE (formatValue (Unit::Ratio, 100.0) == "100:1");
    REQUIRE (formatValue (Unit::Plain, 1.0000001) == "1.00");
    REQUIRE (formatValue (Unit::Plain, 0.7071) == "0.71");
}

TEST_CASE ("value format: typed text is parsed back, with or without units")
{
    REQUIRE (parseValue (Unit::Hz, "3k") == 3000.0);
    REQUIRE (parseValue (Unit::Hz, "3 kHz") == 3000.0);
    REQUIRE (parseValue (Unit::Hz, "90") == 90.0);
    REQUIRE (parseValue (Unit::Hz, "90 Hz") == 90.0);
    REQUIRE (parseValue (Unit::Db, "-6 dB") == -6.0);
    REQUIRE (parseValue (Unit::Db, "+4") == 4.0);
    REQUIRE (parseValue (Unit::Ratio, "4:1") == 4.0);
    REQUIRE (parseValue (Unit::Ms, "2.5 s") == 2500.0);
    REQUIRE (parseValue (Unit::Ms, "20 ms") == 20.0);
}

TEST_CASE ("value format: what it prints, it parses back to the same display")
{
    for (const double v : { 20.0, 89.99994, 999.99994, 2999.9995, 20000.0 })
        REQUIRE (formatValue (Unit::Hz, parseValue (Unit::Hz, formatValue (Unit::Hz, v))) == formatValue (Unit::Hz, v));
    for (const double v : { 0.0, 10.0, 150.0, 2500.0 })
        REQUIRE (formatValue (Unit::Ms, parseValue (Unit::Ms, formatValue (Unit::Ms, v))) == formatValue (Unit::Ms, v));
}

TEST_CASE ("value format: commas group thousands in Hz and are decimals elsewhere")
{
    REQUIRE (parseValue (Unit::Hz, "12,000") == 12000.0);
    REQUIRE (parseValue (Unit::Hz, "1,000 Hz") == 1000.0);
    REQUIRE (parseValue (Unit::Hz, "1,234.5") == 1234.5);
    REQUIRE (parseValue (Unit::Hz, "2,5k") == 2500.0);
    REQUIRE (parseValue (Unit::Hz, "2,500k") == 2500.0);
    REQUIRE (parseValue (Unit::Db, "-6,5") == -6.5);
    REQUIRE (parseValue (Unit::Plain, "0,125") == 0.125);
}

TEST_CASE ("value format: spelled-out seconds")
{
    REQUIRE (parseValue (Unit::Ms, "1.5 sec") == 1500.0);
    REQUIRE (parseValue (Unit::Ms, "2 seconds") == 2000.0);
    REQUIRE (parseValue (Unit::Ms, "20 msec") == 20.0);
}
