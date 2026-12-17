#include "view/labels.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>

namespace nuts_bolts::game {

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
    {"磁鐵", "按住就把附近的零件和機體吸過來"},
    {"吸盤腳", "按住就黏在碰到的地面或牆上，最多 3 秒"},
    {"膠帶捲", "碰到的殘骸會黏上來，最多 3 塊，不用按鍵"},
}};

constexpr std::array<ContestText, kContestCount> kContestTexts{{
    {"窄橋競速", "最先衝過終點旗的贏", "小心擺錘、推板和倒著走的輸送帶；掉下去會回到上一面旗子",
     "輪子、噴射、氣球"},
    {"旋轉擂台", "把別人撞下擂台，留到最後的贏",
     "旋臂越轉越快，擂台越縮越小；先比誰撐得久，命一樣多再比撞下幾人", "秤砣、旋刀、槳板"},
    {"搶皇冠", "把皇冠推進球門，最後碰到皇冠的人得分；先進 3 球的贏，同分時拿著皇冠比較久的贏",
     "重力很低，跳起來會飄很久", "夾子、噴射、輪子"},
    {"相撲", "把別人推出圈外", "兩條命，用完出局；10 秒後圈子開始縮小，縮到最小再過 10 秒，地板會整個消失",
     "秤砣、手臂、推桿"},
    {"爬坡賽", "最先爬上坡頂、衝過終點旗的贏", "坡一段比一段陡，坡頂會一直滾下大石頭；被撞下去就從下面再爬",
     "輪子、吸盤腳、噴射"},
}};

constexpr std::array<const char*, kMutatorCount> kMutators{"", "低重力", "冰面", "強風"};

constexpr std::array<const char*, kAwardTypeCount> kAwards{"最常散架", "飛行常客", "最佳配角", "搗蛋鬼魂",
                                                           "不怕死"};

constexpr std::array<const char*, 5> kSeats{"阿呆", "大鐵牛", "小慌張", "皮蛋", "電腦"};

using QuipLines = std::array<std::array<const char*, kQuipVariants>, kQuipCount>;
// One table per talking persona, in Quip order.
constexpr std::array<QuipLines, 3> kQuips{{
    {{
        // Brute: loud, simple, never wrong.
        {"誰敢擋我？", "今天輪到我發威！", "肌肉準備好了！"},
        {"下去吧你！", "太輕了啦！", "哈！一撞就飛！"},
        {"又一個！", "擋路的都滾！", "爽啦！"},
        {"你給我記住！", "這不算！", "我腳滑啦！"},
        {"報仇成功！", "這下扯平了！", "記仇是我的專長！"},
        {"我的手！", "沒差，還有很多！", "什麼東西掉了？"},
        {"不可能……", "我……還能打……", "這場地有問題！"},
        {"力量就是一切！", "進啦！", "看到沒！"},
        {"第一名是我的！", "跑贏了！", "肌肉也會跑！"},
        {"早說了誰敢擋我！", "冠軍肌肉！", "太簡單了！"},
        {"下一場我認真！", "運氣好而已！", "哼，不服！"},
        {"我回來了！", "再來！", "這次不會輸！"},
        {"飄著也要揍你！", "接招！", "從天而降！"},
    }},
    {{
        // Coward: nervous, apologetic, surprised by its own luck.
        {"我、我會加油的……", "可以不要撞我嗎？", "我站角落就好……"},
        {"對、對不起！", "我不是故意的！", "啊！你飛走了！"},
        {"我做了什麼？！", "哇，成功了？", "抱歉抱歉！"},
        {"嗚哇——！", "為什麼是我！", "好可怕！"},
        {"我、我贏了一次！", "嘿嘿……扯平？", "這次換你了……抱歉！"},
        {"零件掉了啦！", "救命！", "我在散架！"},
        {"我早就知道……", "我先去休息了……", "好險，結束了……"},
        {"咦？進了？", "我得分了？！", "真的假的！"},
        {"我、我先到了？", "大家都去哪了？", "好像跑太快了……"},
        {"我贏了？真的嗎？", "媽媽你看！", "不敢相信……"},
        {"你好厲害……", "下次手下留情好嗎？", "恭、恭喜……"},
        {"又要上場了……", "我回來了……吧？", "這次小心一點……"},
        {"嚇、嚇到你了嗎？", "對不起！手滑！", "不是我丟的！"},
    }},
    {{
        // Prankster: cheeky, picks on the person, loves being a ghost.
        {"嘿嘿，盯上你了～", "今天要整誰呢～", "準備好被整了嗎？"},
        {"掰掰～", "噗，飛好遠！", "就是你啦～"},
        {"又整到一個！", "嘻嘻～", "好玩好玩！"},
        {"哎呀被抓包！", "不好玩！", "你偷襲！"},
        {"整回來啦～", "你以為我會忘？", "嘿嘿，報仇！"},
        {"零件送你啦～", "哎唷！", "沒關係，用撿的！"},
        {"我去當鬼了～", "鬼魂比較好玩！", "等著被嚇吧！"},
        {"偷偷進球～", "誰說我只會搗蛋？", "嘻，得分！"},
        {"抄捷徑啦～", "我先到囉～", "追不到～"},
        {"整完收工～", "皮蛋第一！", "太好玩啦！"},
        {"下一場整死你～", "不算不算！", "哼～讓你的！"},
        {"皮蛋又來了～", "我回來搗蛋了！", "想我嗎？"},
        {"香蕉皮送你～", "踩到沒？", "驚喜！"},
    }},
}};

constexpr std::array<const char*, 4> kKeys{"J", "K", "L", ";"};

struct TemplateText {
    const char* name;
    const char* title;
    const char* blurb;
};

constexpr std::array<TemplateText, 11> kTemplates{{
    {"speedster", "快車", "三個輪子加一具噴射，跑得最快"},
    {"bruiser", "大力士", "有秤砣壓著，手臂末端的槳板會拍人"},
    {"rocket", "火箭", "兩具噴射加一顆氣球，可以飛過坑洞"},
    {"pogo", "彈跳", "兩根推桿撐著輪子，一按就跳起來"},
    {"grabber", "夾夾手", "兩隻手臂各有夾子，抓住東西就不放"},
    {"blender", "果汁機", "兩把旋刀一起轉，靠近的人都被甩開"},
    {"crawler", "爬爬蟲", "三隻手臂輪流划，慢但很穩"},
    {"prankster", "搗蛋鬼", "拳套、槳板加喇叭，專門整人"},
    {"magneto", "磁鐵怪", "磁鐵把人吸過來再出拳，吸盤腳站穩，膠帶捲黏殘骸"},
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

const char* getPartName(PartType type) {
    return kParts[static_cast<u32>(type) % kPartTypeCount].name;
}

const char* getPartBlurb(PartType type) {
    return kParts[static_cast<u32>(type) % kPartTypeCount].blurb;
}

std::string formatDesignNote(const DesignNote& note) {
    const char* part = note.slot == kCoreSlot ? "" : getPartName(static_cast<PartType>(note.slot));
    char line[64];
    switch (note.type) {
    case NoteType::Knockouts:
        if (note.slot == kCoreSlot) {
            std::snprintf(line, sizeof line, "用機身撞落 %u 台", static_cast<unsigned>(note.count));
        } else {
            std::snprintf(line, sizeof line, "%s擊落 %u 台", part, static_cast<unsigned>(note.count));
        }
        break;
    case NoteType::Hits:
        if (note.slot == kCoreSlot) {
            std::snprintf(line, sizeof line, "用機身撞中 %u 次", static_cast<unsigned>(note.count));
        } else {
            std::snprintf(line, sizeof line, "%s打中 %u 次", part, static_cast<unsigned>(note.count));
        }
        break;
    case NoteType::Flight:
        std::snprintf(line, sizeof line, "靠%s飛了 %.1f 秒", part, static_cast<double>(note.seconds));
        break;
    case NoteType::Carried:
        if (note.slot == kCoreSlot) {
            std::snprintf(line, sizeof line, "光靠機身滾了 %.0f 公尺", static_cast<double>(note.metres));
        } else {
            std::snprintf(line, sizeof line, "靠%s前進 %.0f 公尺", part, static_cast<double>(note.metres));
        }
        break;
    case NoteType::Picks:
        std::snprintf(line, sizeof line, "撿回 %u 個零件裝上", static_cast<unsigned>(note.count));
        break;
    case NoteType::Battered:
        std::snprintf(line, sizeof line, "掉了 %u 個零件還撐到最後", static_cast<unsigned>(note.count));
        break;
    case NoteType::None:
        return {};
    }
    return line;
}

const ContestText& getContestText(ContestType contest) {
    return kContestTexts[static_cast<u32>(contest) % kContestCount];
}

const char* getMutatorName(Mutator m) {
    return kMutators[static_cast<u32>(m) % kMutatorCount];
}

const char* getMutatorBlurb(Mutator m) {
    constexpr std::array<const char*, kMutatorCount> kBlurbs{"", "跳得更高、飛得更遠，掉下去也比較慢。",
                                                             "地面很滑，停不下來，轉彎要提早。",
                                                             "一陣一陣的風把機體往一邊吹，每隔幾秒換邊。"};
    return kBlurbs[static_cast<u32>(m) % kMutatorCount];
}

const char* getAwardTitle(AwardType type) {
    return kAwards[static_cast<u32>(type) % kAwardTypeCount];
}

void formatAwardDetail(AwardType type, f32 value, char* out, std::size_t size) {
    const double v = static_cast<double>(value);
    switch (type) {
    case AwardType::MostBroken:
        std::snprintf(out, size, "掉了 %.0f 個零件", v);
        break;
    case AwardType::FrequentFlyer:
        std::snprintf(out, size, "在空中 %.1f 秒", v);
        break;
    case AwardType::BestSupporting:
        std::snprintf(out, size, "撞下 %.0f 個人，但沒拿過第一", v);
        break;
    case AwardType::Poltergeist:
        std::snprintf(out, size, "當鬼的時候丟了 %.0f 次東西", v);
        break;
    case AwardType::Daredevil:
    case AwardType::Count:
        std::snprintf(out, size, "掉下去 %.0f 次", v);
        break;
    }
}

const char* getSeatLabel(bool isHuman, u32 seat, u32 peopleCount) {
    static constexpr std::array<const char*, 4> kPeople{"1P", "2P", "3P", "4P"};
    if (isHuman) {
        return peopleCount > 1 ? kPeople[std::min<u32>(seat, 3u)] : "你";
    }
    return kSeats[std::min<u32>(seat, static_cast<u32>(kSeats.size()) - 1u)];
}

const char* getQuipLine(Persona persona, Quip quip, u32 variant) {
    const u32 p = static_cast<u32>(persona);
    if (p == 0 || p > kQuips.size() || quip == Quip::Count) {
        return "";
    }
    return kQuips[p - 1][static_cast<u32>(quip)][variant % kQuipVariants];
}

std::string formatHighlightCaption(GameEventType type, const char* player, const char* other,
                                   bool isTrapFall) {
    const std::string p = player;
    const std::string o = other;
    switch (type) {
    case GameEventType::Fall:
        if (o.empty()) {
            return p + " 自己掉下去了！";
        }
        return isTrapFall ? o + " 的陷阱讓 " + p + " 摔下去了！" : o + " 把 " + p + " 撞飛了！";
    case GameEventType::Eliminated:
        return p + " 出局！";
    case GameEventType::Goal:
        return p + " 進球！";
    case GameEventType::OwnGoal:
        return "烏龍球！";
    case GameEventType::Finish:
        return p + " 第一個衝線！";
    case GameEventType::Break:
        return p + " 散架了！";
    default:
        return "精彩的一刻";
    }
}

const char* getKeyName(u32 k) {
    return kKeys[k % kKeys.size()];
}

std::string formatKeySticker(u32 k, i8 bind) {
    if (bind == 0) {
        return {};
    }
    std::string out = getKeyName(k);
    if (bind < 0) {
        out += "反";
    }
    return out;
}

const char* getTemplateTitle(const char* name) {
    const TemplateText* t = findTemplate(name);
    return t != nullptr ? t->title : "我的機體";
}

const char* getTemplateBlurb(const char* name) {
    const TemplateText* t = findTemplate(name);
    return t != nullptr ? t->blurb : "上一輪用的機體：項目結束時沒撿回的零件就沒了";
}

const char* getBenchMessageText(BenchMessage m) {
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
    case BenchMessage::Loaded:
        return "照代碼裝好了！";
    case BenchMessage::Copied:
        return "代碼複製好了，貼給朋友吧";
    case BenchMessage::BadCode:
        return "剪貼簿裡不是機體代碼";
    case BenchMessage::None:
    case BenchMessage::Count:
        break;
    }
    return "";
}

std::string formatDriveLegend(const Blueprint& design) {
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
            parts += getPartName(static_cast<PartType>(order[i]));
            parts += sign[order[i]] < 0 ? "反向" : "";
        }
        if (!parts.empty()) {
            out += "　";
            out += getKeyName(k);
            out += " ";
            out += parts;
        }
    }
    out += "　碰到自己掉的零件會接回"; // your own, on touch (holding Shift grabs anyone's)
    return out;
}

void formatStatusLine(ContestType contest, const Contestant& c, char* out, std::size_t size) {
    const unsigned kos = c.ringKnockouts;
    switch (contest) {
    case ContestType::Bridge:
    case ContestType::Hill: {
        if (c.isFinished != 0) {
            std::snprintf(out, size, "第 %u 個到", static_cast<unsigned>(c.finishPlace));
            return;
        }
        const RaceCourse course = getRaceCourse(contest);
        const f32 start = course.checkpoints[0].x;
        const f32 done = std::clamp((c.progress - start) / (course.finishX - start), 0.0f, 1.0f);
        std::snprintf(out, size, "%.0f%%", static_cast<double>(done * 100.0f));
        return;
    }
    case ContestType::Ring:
    case ContestType::Sumo:
        if (c.isEliminated != 0) {
            std::snprintf(out, size, "出局　撞下 %u", kos);
        } else {
            std::snprintf(out, size, "%u 條命　撞下 %u", static_cast<unsigned>(c.lives), kos);
        }
        return;
    case ContestType::Heist:
        std::snprintf(out, size, "進球 %u", static_cast<unsigned>(c.goals));
        return;
    case ContestType::Count:
        break;
    }
    out[0] = '\0';
}

void formatAnnouncementLine(GameEventType type, const char* who, const char* other, u32 place, char* out,
                            std::size_t size, bool isTrapFall) {
    switch (type) {
    case GameEventType::Finish:
        std::snprintf(out, size, "%s 第 %u 個到終點！", who, place);
        break;
    case GameEventType::Fall:
        if (other[0] != '\0' && isTrapFall) {
            std::snprintf(out, size, "%s 的陷阱讓 %s 摔下去了！", other, who);
        } else if (other[0] != '\0') {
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

} // namespace nuts_bolts::game
