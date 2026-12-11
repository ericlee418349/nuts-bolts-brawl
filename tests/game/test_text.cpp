#include <catch2/catch_test_macros.hpp>

#include <string_view>
#include <vector>

#include "view/draw2d.hpp"
#include "view/font.hpp"
#include "view/utf8.hpp"

using namespace prosthetic;
using namespace prosthetic::game;

namespace {

std::vector<u32> decode(std::string_view s) {
    std::vector<u32> out;
    while (!s.empty()) {
        out.push_back(static_cast<u32>(nextCodepoint(s)));
    }
    return out;
}

} // namespace

TEST_CASE("utf8: decodes ascii and two-, three- and four-byte sequences") {
    REQUIRE(decode("A") == std::vector<u32>{0x41});
    REQUIRE(decode("\xC3\xA9") == std::vector<u32>{0xE9});
    REQUIRE(decode("\xE5\xAD\x97") == std::vector<u32>{0x5B57});
    REQUIRE(decode("\xF0\x9F\x98\x80") == std::vector<u32>{0x1F600});
    REQUIRE(decode("A\xE5\xAD\x97"
                   "B") == std::vector<u32>{0x41, 0x5B57, 0x42});
}

TEST_CASE("utf8: a broken byte becomes U+FFFD and advances one") {
    REQUIRE(decode("\xFF"
                   "A") == std::vector<u32>{0xFFFD, 0x41});
    REQUIRE(decode("\xE5\xAD") == std::vector<u32>{0xFFFD, 0xFFFD});
    REQUIRE(decode("\xE5"
                   "AB") == std::vector<u32>{0xFFFD, 0x41, 0x42});
}

TEST_CASE("font: sizes round to a few steps") {
    REQUIRE(fontSizeStep(15.0f) == 16u);
    REQUIRE(fontSizeStep(16.0f) == 16u);
    REQUIRE(fontSizeStep(33.0f) == 40u);
    REQUIRE(fontSizeStep(2.0f) == 8u);
    REQUIRE(fontSizeStep(1000.0f) == 192u);
}

TEST_CASE("text: with no font the debug font measures 8x8 glyphs scaled to the size") {
    REQUIRE(textWidth("AB", 16.0f) == 32.0f);
}
