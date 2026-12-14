#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <string>
#include <string_view>
#include <vector>

#include "view/draw2d.hpp"
#include "view/font.hpp"
#include "view/labels.hpp"
#include "view/transition.hpp"
#include "view/utf8.hpp"

using namespace nuts_bolts;
using namespace nuts_bolts::game;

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

TEST_CASE("text: wrapping breaks lines that run too wide") {
    REQUIRE(wrapText("ABCD", 16.0f, 32.0f) == "AB\nCD"); // the debug font: 16 px per letter
    REQUIRE(wrapText("AB\nC", 16.0f, 100.0f) == "AB\nC");
    REQUIRE(wrapText("A", 16.0f, 1.0f) == "A"); // one glyph always fits on its own
}

TEST_CASE("legend: lists each used key once with the parts on it") {
    Blueprint bp;
    i32 n = kNoNode;
    REQUIRE(addPart(bp, kCoreParent, 5, PartType::Wheel, &n) == EditResult::Ok);
    bp.nodes[static_cast<u32>(n)].bind[0] = 1;
    REQUIRE(addPart(bp, kCoreParent, 7, PartType::Wheel, &n) == EditResult::Ok);
    bp.nodes[static_cast<u32>(n)].bind[0] = -1;
    REQUIRE(addPart(bp, kCoreParent, 4, PartType::Thruster, &n) == EditResult::Ok);
    bp.nodes[static_cast<u32>(n)].bind[2] = 1;
    REQUIRE(driveLegend(bp) == "A D 移動　空白鍵 跳　J 輪子　L 噴射　碰到自己掉的零件會接回");
    REQUIRE(driveLegend(Blueprint{}) == "A D 移動　空白鍵 跳　碰到自己掉的零件會接回");
    Blueprint arm;
    REQUIRE(addPart(arm, kCoreParent, 1, PartType::Arm, &n) == EditResult::Ok);
    arm.nodes[static_cast<u32>(n)].bind[1] = 1;
    arm.nodes[static_cast<u32>(n)].bind[2] = -1;
    REQUIRE(driveLegend(arm) == "A D 移動　空白鍵 跳　K 手臂　L 手臂反向　碰到自己掉的零件會接回");
}

TEST_CASE("labels: every part, event and key has words") {
    for (u32 i = 0; i < kPartTypeCount; ++i) {
        REQUIRE(std::string(partName(static_cast<PartType>(i))).size() > 0);
        REQUIRE(std::string(partBlurb(static_cast<PartType>(i))).size() > 0);
    }
    for (u32 i = 0; i < kEventCount; ++i) {
        REQUIRE(std::string(eventText(static_cast<EventId>(i)).title).size() > 0);
    }
    REQUIRE(keySticker(1, -1) == "K反");
    REQUIRE(keySticker(3, 1) == ";");
    REQUIRE(keySticker(0, 0).empty());
    REQUIRE(std::string(templateTitle("speedster")) == "快車");
    REQUIRE(std::string(seatLabel(false, 0)) == "阿呆");
    REQUIRE(std::string(seatLabel(false, 1)) == "大鐵牛");
    REQUIRE(std::string(seatLabel(false, 2)) == "小慌張");
    REQUIRE(std::string(seatLabel(false, 3)) == "皮蛋");
    REQUIRE(std::string(seatLabel(true, 0)) == "你");
}

TEST_CASE("transition: covers the screen, then slides away and ends") {
    REQUIRE(transitionSlide(0.0f) == 0.0f);
    REQUIRE(transitionSlide(kTransitionHold) == 0.0f);
    REQUIRE(std::abs(transitionSlide(kTransitionHold + kTransitionSlide * 0.5f) - 0.5f) < 1e-4f);
    REQUIRE(transitionSlide(kTransitionHold + kTransitionSlide + 0.01f) == 1.0f);
    Transition t;
    REQUIRE_FALSE(t.active());
    t.start("第 1 輪");
    REQUIRE(t.active());
    REQUIRE(t.title == "第 1 輪");
}
