#include "view/labels.hpp"

#include <algorithm>
#include <array>
#include <cstdio>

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
    {"旋轉擂台", "把別人撞下擂台，留到最後的贏", "中間的旋臂越轉越快，擂台會越縮越小；每個人有幾條命",
     "秤砣、旋刀、槳板"},
    {"搶皇冠", "把皇冠推進球門，最後碰到皇冠的人得分", "重力很低，跳起來會飄很久", "夾子、噴射、輪子"},
    {"相撲", "把別人推出圈外", "每個人只有一條命，掉出去就出局", "秤砣、手臂、推桿"},
}};

constexpr std::array<const char*, kMutatorCount> kMutators{"", "低重力", "冰面", "強風"};

constexpr std::array<const char*, kAwardKinds> kAwards{"最常散架", "飛行常客", "最佳配角", "搗蛋鬼魂",
                                                       "不怕死"};

constexpr std::array<const char*, 5> kSeats{"電腦 4", "電腦 1", "電腦 2", "電腦 3", "電腦"};

constexpr std::array<const char*, 4> kKeys{"J", "K", "L", ";"};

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
        if (c.eliminated != 0) {
            std::snprintf(out, size, "出局　撞下 %u", kos);
        } else {
            std::snprintf(out, size, "%u 條命　撞下 %u", static_cast<unsigned>(c.lives), kos);
        }
        return;
    case EventId::Sumo:
        std::snprintf(out, size, "%s　撞下 %u", c.eliminated != 0 ? "出局" : "還在場上", kos);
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
