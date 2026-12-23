#include <catch2/catch_test_macros.hpp>

#include "gigaedge/placeholder.h"

TEST_CASE("scaffold sanity is wired", "[scaffold]") {
    REQUIRE(gigaedge::scaffold_sanity() == 42);
}
