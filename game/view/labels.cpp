#include "view/labels.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>

namespace prosthetic::game {

namespace {

struct PartText {
    const char* name;
    const char* blurb;
};

constexpr std::array<PartText, kPartTypeCount> kParts{{
    {"手臂", "會轉的關節，前端還能再接零件"},
    {"輪子", "按住它的鍵就會轉，載著你跑"},
    {"推桿", "按一下就往外推，可以彈跳或推人"},
    {"噴射", "按住它的鍵就往前噴"},
    {"槳板", "按下去就揮一下，把人拍走"},
    {"夾子", "按住就夾住碰到的東西，放開就鬆手"},
    {"旋刀", "按住就一直轉，碰到的人會被甩開"},
    {"秤砣", "很重，讓你不容易被推走，不用按鍵"},
    {"拳套", "按一下就出拳"},
    {"氣球", "一直往上飄；按住它的鍵會放氣往前衝"},
    {"喇叭", "按一下就叭，把旁邊的人震開"},
}};

constexpr std::array<EventText, kEventCount> kEvents{{
    {"窄橋競速", "最先衝過終點旗的贏", "小心擺錘、推板和倒著走的輸送帶；掉下去會回到上一面旗子",
     "輪子、噴射、氣球"},
    {"旋轉擂台", "把別人撞下擂台，留到最後的贏",
     "旋臂越轉越快，擂台越縮越小；先比誰撐得久，命一樣多再比撞下幾人", "秤砣、旋刀、槳板"},
    {"搶皇冠", "把皇冠推進球門，最後碰到皇冠的人得分；同分時拿著皇冠比較久的贏", "重力很低，跳起來會飄很久",
     "夾子、噴射、輪子"},
    {"相撲", "把別人推出圈外", "兩條命，用完出局；10 秒後圈子開始縮小；時間到時離圈邊遠的前面",
     "秤砣、手臂、推桿"},
}};

constexpr std::array<const char*, kMutatorCount> kMutators{"", "低重力", "冰面", "強風"};

constexpr std::array<const char*, kAwardKinds> kAwards{"最常散架", "飛行常客", "最佳配角", "搗蛋鬼魂",
                                                       "不怕死"};

constexpr std::array<const char*, 5> kSeats{"電腦 4", "電腦 1", "電腦 2", "電腦 3", "電腦"};

constexpr std::array<const char*, 4> kKeys{"J", "K", "L", ";"};

struct TemplateText {
    const char* name;
    const char* title;
    const char* blurb;
};

constexpr std::array<TemplateText, 10> kTemplates{{
    {"speedster", "快車", "三個輪子加一具噴射，跑得最快"},
    {"bruiser", "大力士", "有秤砣壓著，手臂末端的槳板會拍人"},
    {"rocket", "火箭", "兩具噴射加一顆氣球，可以飛過坑洞"},
    {"pogo", "彈跳", "兩根推桿撐著輪子，一按就跳起來"},
    {"grabber", "夾夾手", "兩隻手臂各有夾子，抓住東西就不放"},
    {"blender", "果汁機", "兩把旋刀一起轉，靠近的人都被甩開"},
    {"crawler", "爬爬蟲", "三隻手臂輪流划，慢但很穩"},
    {"prankster", "搗蛋鬼", "拳套、槳板加喇叭，專門整人"},
    {"core-only", "空機體", "什麼都沒裝，從零開始"},
    {"one-key", "一鍵到底", "所有零件都在同一個鍵上"},
}};

const TemplateText* findTemplate(const char* name) {
    for (const TemplateText& t : kTemplates) {
        if (name != nullptr && std::strcmp(t.name, name) == 0) {
            return &t;
        }
    }
    return nullptr;
}

} // namespace

const char* partName(PartType type) {
    return kParts[static_cast<u32>(type) % kPartTypeCount].name;
}

const char* partBlurb(PartType type) {
    return kParts[static_cast<u32>(type) % kPartTypeCount].blurb;
}

const EventText& eventText(EventId id) {
    return kEvents[static_cast<u32>(id) % kEventCount];
}

const char* mutatorName(Mutator m) {
    return kMutators[static_cast<u32>(m) % kMutatorCount];
}

const char* mutatorBlurb(Mutator m) {
    constexpr std::array<const char*, kMutatorCount> kBlurbs{"", "跳得更高、飛得更遠，掉下去也比較慢。",
                                                             "地面很滑，停不下來，轉彎要提早。",
                                                             "一陣一陣的風把機體往一邊吹，每隔幾秒換邊。"};
    return kBlurbs[static_cast<u32>(m) % kMutatorCount];
}

const char* awardTitle(AwardKind kind) {
    return kAwards[static_cast<u32>(kind) % kAwardKinds];
}

void awardDetail(AwardKind kind, f32 value, char* out, std::size_t size) {
    const double v = static_cast<double>(value);
    switch (kind) {
    case AwardKind::MostBroken:
        std::snprintf(out, size, "掉了 %.0f 個零件", v);
        break;
    case AwardKind::FrequentFlyer:
        std::snprintf(out, size, "在空中 %.1f 秒", v);
        break;
    case AwardKind::BestSupporting:
        std::snprintf(out, size, "撞下 %.0f 個人，但沒拿過第一", v);
        break;
    case AwardKind::Poltergeist:
        std::snprintf(out, size, "當鬼的時候丟了 %.0f 次東西", v);
        break;
    case AwardKind::Daredevil:
    case AwardKind::Count:
        std::snprintf(out, size, "掉下去 %.0f 次", v);
        break;
    }
}

const char* seatLabel(bool human, u32 seat) {
    if (human) {
        return "你";
    }
    return kSeats[std::min<u32>(seat, static_cast<u32>(kSeats.size()) - 1u)];
}

const char* keyName(u32 k) {
    return kKeys[k % kKeys.size()];
}

std::string keySticker(u32 k, i8 bind) {
    if (bind == 0) {
        return {};
    }
    std::string out = keyName(k);
    if (bind < 0) {
        out += "反";
    }
    return out;
}

const char* templateTitle(const char* name) {
    const TemplateText* t = findTemplate(name);
    return t != nullptr ? t->title : "我的機體";
}

const char* templateBlurb(const char* name) {
    const TemplateText* t = findTemplate(name);
    return t != nullptr ? t->blurb : "上一輪用的機體：項目結束時沒撿回的零件就沒了";
}

const char* benchMessage(BenchMessage m) {
    switch (m) {
    case BenchMessage::Placed:
        return "貼上去了！";
    case BenchMessage::Removed:
        return "拆掉了";
    case BenchMessage::Rebound:
        return "按鍵改好了";
    case BenchMessage::Replaced:
        return "換好了";
    case BenchMessage::OverBudget:
        return "錢不夠了";
    case BenchMessage::Full:
        return "這裡裝不下";
    case BenchMessage::PickSocketFirst:
        return "先點一個圓圈選位置";
    case BenchMessage::None:
        break;
    }
    return "";
}

std::string driveLegend(const Blueprint& design) {
    std::string out = "A D 移動　空白鍵 跳";
    for (u32 k = 0; k < static_cast<u32>(kActionButtonCount); ++k) {
        // Per part type on this key: 0 not on it, 1 on it forwards somewhere, -1 only reversed.
        std::array<i8, kPartTypeCount> sign{};
        std::array<u32, kPartTypeCount> order{};
        u32 used = 0;
        for (u32 i = 0; i < design.count; ++i) {
            const PartNode& n = design.nodes[i];
            const u32 type = static_cast<u32>(n.type) % kPartTypeCount;
            if (n.bind[k] == 0) {
                continue;
            }
            if (sign[type] == 0) {
                order[used++] = type;
            }
            sign[type] = sign[type] > 0 || n.bind[k] > 0 ? i8{1} : i8{-1};
        }
        std::string parts;
        for (u32 i = 0; i < used; ++i) {
            parts += i == 0 ? "" : "、";
            parts += partName(static_cast<PartType>(order[i]));
            parts += sign[order[i]] < 0 ? "反向" : "";
        }
        if (!parts.empty()) {
            out += "　";
            out += keyName(k);
            out += " ";
            out += parts;
        }
    }
    out += "　碰到自己掉的零件會接回"; // your own, on touch (holding Shift grabs anyone's)
    return out;
}

void statusLine(EventId id, const Contestant& c, char* out, std::size_t size) {
    const unsigned kos = c.kos;
    switch (id) {
    case EventId::Bridge: {
        if (c.finished != 0) {
            std::snprintf(out, size, "第 %u 個到", static_cast<unsigned>(c.finishPlace));
            return;
        }
        const f32 start = kBridgeCheckpoints[0].x;
        const f32 done = std::clamp((c.progress - start) / (kBridgeFinishX - start), 0.0f, 1.0f);
        std::snprintf(out, size, "%.0f%%", static_cast<double>(done * 100.0f));
        return;
    }
    case EventId::Ring:
    case EventId::Sumo:
        if (c.eliminated != 0) {
            std::snprintf(out, size, "出局　撞下 %u", kos);
        } else {
            std::snprintf(out, size, "%u 條命　撞下 %u", static_cast<unsigned>(c.lives), kos);
        }
        return;
    case EventId::Heist:
        std::snprintf(out, size, "進球 %u", static_cast<unsigned>(c.goals));
        return;
    case EventId::Count:
        break;
    }
    out[0] = '\0';
}

void announcementLine(GameEventType type, const char* who, const char* other, u32 place, char* out,
                      std::size_t size) {
    switch (type) {
    case GameEventType::Finish:
        std::snprintf(out, size, "%s 第 %u 個到終點！", who, place);
        break;
    case GameEventType::Fall:
        if (other[0] != '\0') {
            std::snprintf(out, size, "%s 把 %s 撞下去了！", other, who);
        } else {
            std::snprintf(out, size, "%s 掉下去了", who);
        }
        break;
    case GameEventType::Eliminated:
        std::snprintf(out, size, "%s 出局", who);
        break;
    case GameEventType::Goal:
        std::snprintf(out, size, "進球！%s 得分", who);
        break;
    case GameEventType::OwnGoal:
        std::snprintf(out, size, "烏龍球，沒人得分");
        break;
    default:
        out[0] = '\0';
        break;
    }
}

} // namespace prosthetic::game
