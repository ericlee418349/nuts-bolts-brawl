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

std::vector<u32> DecodeText(std::string_view s) {
    std::vector<u32> out;
    while (!s.empty()) {
        out.push_back(static_cast<u32>(ReadNextCodepoint(s)));
    }
    return out;
}

} // namespace

TEST_CASE("utf8: decodes ascii and two-, three- and four-byte sequences") {
    REQUIRE(DecodeText("A") == std::vector<u32>{0x41});
    REQUIRE(DecodeText("\xC3\xA9") == std::vector<u32>{0xE9});
    REQUIRE(DecodeText("\xE5\xAD\x97") == std::vector<u32>{0x5B57});
    REQUIRE(DecodeText("\xF0\x9F\x98\x80") == std::vector<u32>{0x1F600});
    REQUIRE(DecodeText("A\xE5\xAD\x97"
                       "B") == std::vector<u32>{0x41, 0x5B57, 0x42});
}

TEST_CASE("utf8: a broken byte becomes U+FFFD and advances one") {
    REQUIRE(DecodeText("\xFF"
                       "A") == std::vector<u32>{0xFFFD, 0x41});
    REQUIRE(DecodeText("\xE5\xAD") == std::vector<u32>{0xFFFD, 0xFFFD});
    REQUIRE(DecodeText("\xE5"
                       "AB") == std::vector<u32>{0xFFFD, 0x41, 0x42});
}

TEST_CASE("font: sizes round to a few steps") {
    REQUIRE(GetFontSizeStep(15.0f) == 16u);
    REQUIRE(GetFontSizeStep(16.0f) == 16u);
    REQUIRE(GetFontSizeStep(33.0f) == 40u);
    REQUIRE(GetFontSizeStep(2.0f) == 8u);
    REQUIRE(GetFontSizeStep(1000.0f) == 192u);
}

TEST_CASE("text: with no font the debug font measures 8x8 glyphs scaled to the size") {
    REQUIRE(MeasureTextWidth("AB", 16.0f) == 32.0f);
}

TEST_CASE("text: wrapping breaks lines that run too wide") {
    REQUIRE(WrapText("ABCD", 16.0f, 32.0f) == "AB\nCD"); // the debug font: 16 px per letter
    REQUIRE(WrapText("AB\nC", 16.0f, 100.0f) == "AB\nC");
    REQUIRE(WrapText("A", 16.0f, 1.0f) == "A"); // one glyph always fits on its own
}

TEST_CASE("legend: lists each used key once with the parts on it") {
    Blueprint bp;
    i32 n = NO_NODE;
    REQUIRE(AddPart(bp, CORE_PARENT, 5, PartType::Wheel, &n) == EditResult::Ok);
    bp.nodes[static_cast<u32>(n)].bind[0] = 1;
    REQUIRE(AddPart(bp, CORE_PARENT, 7, PartType::Wheel, &n) == EditResult::Ok);
    bp.nodes[static_cast<u32>(n)].bind[0] = -1;
    REQUIRE(AddPart(bp, CORE_PARENT, 4, PartType::Thruster, &n) == EditResult::Ok);
    bp.nodes[static_cast<u32>(n)].bind[2] = 1;
    REQUIRE(FormatDriveLegend(bp) == "A D 移動　空白鍵 跳　J 輪子　L 噴射　碰到自己掉的零件會接回");
    REQUIRE(FormatDriveLegend(Blueprint{}) == "A D 移動　空白鍵 跳　碰到自己掉的零件會接回");
    Blueprint arm;
    REQUIRE(AddPart(arm, CORE_PARENT, 1, PartType::Arm, &n) == EditResult::Ok);
    arm.nodes[static_cast<u32>(n)].bind[1] = 1;
    arm.nodes[static_cast<u32>(n)].bind[2] = -1;
    REQUIRE(FormatDriveLegend(arm) == "A D 移動　空白鍵 跳　K 手臂　L 手臂反向　碰到自己掉的零件會接回");
}

TEST_CASE("labels: every part, contest and key has words") {
    for (u32 i = 0; i < PART_TYPE_COUNT; ++i) {
        REQUIRE(std::string(GetPartName(static_cast<PartType>(i))).size() > 0);
        REQUIRE(std::string(GetPartBlurb(static_cast<PartType>(i))).size() > 0);
    }
    for (u32 i = 0; i < CONTEST_COUNT; ++i) {
        REQUIRE(std::string(GetContestText(static_cast<ContestType>(i)).title).size() > 0);
    }
    REQUIRE(FormatKeySticker(1, -1) == "K反");
    REQUIRE(FormatKeySticker(3, 1) == ";");
    REQUIRE(FormatKeySticker(0, 0).empty());
    REQUIRE(std::string(GetTemplateTitle("speedster")) == "快車");
    REQUIRE(std::string(GetSeatLabel(false, 0)) == "阿呆");
    REQUIRE(std::string(GetSeatLabel(false, 1)) == "大鐵牛");
    REQUIRE(std::string(GetSeatLabel(false, 2)) == "小慌張");
    REQUIRE(std::string(GetSeatLabel(false, 3)) == "皮蛋");
    REQUIRE(std::string(GetSeatLabel(true, 0)) == "你");
}

TEST_CASE("transition: covers the screen, then slides away and ends") {
    REQUIRE(GetTransitionSlide(0.0f) == 0.0f);
    REQUIRE(GetTransitionSlide(TRANSITION_HOLD) == 0.0f);
    REQUIRE(std::abs(GetTransitionSlide(TRANSITION_HOLD + TRANSITION_SLIDE * 0.5f) - 0.5f) < 1e-4f);
    REQUIRE(GetTransitionSlide(TRANSITION_HOLD + TRANSITION_SLIDE + 0.01f) == 1.0f);
    Transition t;
    REQUIRE_FALSE(t.IsActive());
    t.Start("第 1 輪");
    REQUIRE(t.IsActive());
    REQUIRE(t.title == "第 1 輪");
}
