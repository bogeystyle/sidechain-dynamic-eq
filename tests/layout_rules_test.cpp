#include "plugin/LayoutRules.h"

#include <catch2/catch_test_macros.hpp>

// HOST-06: the main bus is mono or stereo with the same width in and out, and
// the sidechain is disabled (0), mono (1) or stereo (2) whatever the main width.

// The predicate has to be usable in constant expressions.
static_assert(sdeq::isSupportedLayout(1, 1, 2), "isSupportedLayout must be usable at compile time");

TEST_CASE("layout rules: supported matrix")
{
    // Every main width crossed with every sidechain width: the sidechain is
    // independent of the main bus, including mono main with a stereo sidechain.
    CHECK(sdeq::isSupportedLayout(1, 1, 0));
    CHECK(sdeq::isSupportedLayout(1, 1, 1));
    CHECK(sdeq::isSupportedLayout(1, 1, 2));
    CHECK(sdeq::isSupportedLayout(2, 2, 0));
    CHECK(sdeq::isSupportedLayout(2, 2, 1));
    CHECK(sdeq::isSupportedLayout(2, 2, 2));
}

TEST_CASE("layout rules: rejected layouts")
{
    // Main input and output widths differ.
    CHECK_FALSE(sdeq::isSupportedLayout(1, 2, 0));
    CHECK_FALSE(sdeq::isSupportedLayout(2, 1, 2));

    // Unsupported main width.
    CHECK_FALSE(sdeq::isSupportedLayout(0, 0, 0));
    CHECK_FALSE(sdeq::isSupportedLayout(6, 6, 0));
    CHECK_FALSE(sdeq::isSupportedLayout(-1, -1, 0));

    // Unsupported sidechain width.
    CHECK_FALSE(sdeq::isSupportedLayout(2, 2, 3));
    CHECK_FALSE(sdeq::isSupportedLayout(1, 1, 6));
    CHECK_FALSE(sdeq::isSupportedLayout(2, 2, -1));
}
