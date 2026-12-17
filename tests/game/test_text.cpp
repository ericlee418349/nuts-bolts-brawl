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

std::vector<u32> decodeText(std::string_view s) {
    std::vector<u32> out;
    while (!s.empty()) {
        out.push_back(static_cast<u32>(readNextCodepoint(s)));
    }
    return out;
}

} // namespace

TEST_CASE("utf8: decodes ascii and two-, three- and four-byte sequences") {
    REQUIRE(decodeText("A") == std::vector<u32>{0x41});
    REQUIRE(decodeText("\xC3\xA9") == std::vector<u32>{0xE9});
    REQUIRE(decodeText("\xE5\xAD\x97") == std::vector<u32>{0x5B57});
    REQUIRE(decodeText("\xF0\x9F\x98\x80") == std::vector<u32>{0x1F600});
    REQUIRE(decodeText("A\xE5\xAD\x97"
                       "B") == std::vector<u32>{0x41, 0x5B57, 0x42});
}

TEST_CASE("utf8: a broken byte becomes U+FFFD and advances one") {
    REQUIRE(decodeText("\xFF"
                       "A") == std::vector<u32>{0xFFFD, 0x41});
    REQUIRE(decodeText("\xE5\xAD") == std::vector<u32>{0xFFFD, 0xFFFD});
    REQUIRE(decodeText("\xE5"
                       "AB") == std::vector<u32>{0xFFFD, 0x41, 0x42});
}

TEST_CASE("font: sizes round to a few steps") {
    REQUIRE(getFontSizeStep(15.0f) == 16u);
    REQUIRE(getFontSizeStep(16.0f) == 16u);
    REQUIRE(getFontSizeStep(33.0f) == 40u);
    REQUIRE(getFontSizeStep(2.0f) == 8u);
    REQUIRE(getFontSizeStep(1000.0f) == 192u);
}

TEST_CASE("text: with no font the debug font measures 8x8 glyphs scaled to the size") {
    REQUIRE(measureTextWidth("AB", 16.0f) == 32.0f);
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
    REQUIRE(formatDriveLegend(bp) == "A D 移動　空白鍵 跳　J 輪子　L 噴射　碰到自己掉的零件會接回");
    REQUIRE(formatDriveLegend(Blueprint{}) == "A D 移動　空白鍵 跳　碰到自己掉的零件會接回");
    Blueprint arm;
    REQUIRE(addPart(arm, kCoreParent, 1, PartType::Arm, &n) == EditResult::Ok);
    arm.nodes[static_cast<u32>(n)].bind[1] = 1;
    arm.nodes[static_cast<u32>(n)].bind[2] = -1;
    REQUIRE(formatDriveLegend(arm) == "A D 移動　空白鍵 跳　K 手臂　L 手臂反向　碰到自己掉的零件會接回");
}

TEST_CASE("labels: every part, contest and key has words") {
    for (u32 i = 0; i < kPartTypeCount; ++i) {
        REQUIRE(std::string(getPartName(static_cast<PartType>(i))).size() > 0);
        REQUIRE(std::string(getPartBlurb(static_cast<PartType>(i))).size() > 0);
    }
    for (u32 i = 0; i < kContestCount; ++i) {
        REQUIRE(std::string(getContestText(static_cast<ContestType>(i)).title).size() > 0);
    }
    REQUIRE(formatKeySticker(1, -1) == "K反");
    REQUIRE(formatKeySticker(3, 1) == ";");
    REQUIRE(formatKeySticker(0, 0).empty());
    REQUIRE(std::string(getTemplateTitle("speedster")) == "快車");
    REQUIRE(std::string(getSeatLabel(false, 0)) == "阿呆");
    REQUIRE(std::string(getSeatLabel(false, 1)) == "大鐵牛");
    REQUIRE(std::string(getSeatLabel(false, 2)) == "小慌張");
    REQUIRE(std::string(getSeatLabel(false, 3)) == "皮蛋");
    REQUIRE(std::string(getSeatLabel(true, 0)) == "你");
}

TEST_CASE("transition: covers the screen, then slides away and ends") {
    REQUIRE(getTransitionSlide(0.0f) == 0.0f);
    REQUIRE(getTransitionSlide(kTransitionHold) == 0.0f);
    REQUIRE(std::abs(getTransitionSlide(kTransitionHold + kTransitionSlide * 0.5f) - 0.5f) < 1e-4f);
    REQUIRE(getTransitionSlide(kTransitionHold + kTransitionSlide + 0.01f) == 1.0f);
    Transition t;
    REQUIRE_FALSE(t.isActive());
    t.start("第 1 輪");
    REQUIRE(t.isActive());
    REQUIRE(t.title == "第 1 輪");
}
