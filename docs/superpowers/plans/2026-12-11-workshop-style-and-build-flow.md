# 手作工作坊風格與新組裝流程 實作計畫

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 把畫面換成手作工作坊風格（繁體中文、手寫字型、紙張質感、轉場、撞擊星星），並把組裝改成「項目卡＋範本＋不限時＋設計圖／試走道」。

**Architecture:** 模擬端只加最小的東西（`Brief` 階段、`briefOptions()`、組裝台去掉模式、`Hit` 事件、`EffectFeed`），其餘都在畫面層：新的 `font`、`labels`、`craft` 模組，`arena_view`／`bench_overlay`／`match_view` 改用它們。

**Tech Stack:** C++20、SDL3、Box2D v3.2、nlohmann/json、Catch2、stb_truetype（新）、芫荽字型（新，OFL-1.1）。

**Spec:** `docs/superpowers/specs/2026-12-11-workshop-style-and-build-flow-design.md`

## Global Constraints

- 程式碼、註解、commit 用英文；commit 標題 `feat:` / `chore:` / `doc:` / `refactor:` 開頭、只有一行。
- MSVC `/W4 /WX /utf-8`、clang `-Wall -Wextra -Wpedantic -Wshadow -Wconversion -Werror`；stb 的實作檔不套用專案警告。
- 本機不能建置：每個任務的「跑測試」都是推上去看 CI（windows、windows-release、linux-clang、linux-asan、ios、format）。
- 模擬決定性不變：`.porec` 版本與重播測試照舊通過；畫面不寫模擬。
- 視窗邏輯大小 1280×720；介面文字全部繁體中文，集中在 `game/view/labels.cpp`。
- 字型：`https://raw.githubusercontent.com/ButTaiwan/iansui/9d9a8e68bf1e138dd91e562eeff28d95bca33196/fonts/ttf/Iansui-Regular.ttf` 與同 commit 的 `OFL.txt`；stb：`nothings/stb` 固定 commit 的 `stb_truetype.h`；全部用 `EXPECTED_HASH SHA256=` 釘住。

## Review Focus

- 找不到字型檔（例如只拷了 exe）：遊戲照樣啟動，用除錯字型並記錄一行警告 → Task 1 的 `loadFont` 回傳空指標時 `drawText` 走退路（測試：`fontless text measures with the debug font`）。
- 範本都買不起（預算被拆光或範本很貴）：項目卡至少有「繼續改我的機體」，第一回合則補上買得起的任何範本；一張都沒有時直接用核心 → Task 5 測試 `brief offers only affordable designs`。
- 組裝時一直按 Enter：第一次是「準備好了」，在 Build 再按一次是取消準備（現有行為），項目卡的 Enter 只會確定一次 → Task 5 測試 `enter on the brief confirms once`。
- 試走的機體翻倒或卡住：「重來」與改設計都讓它回到起點 → Task 6 測試 `reset puts the test rig back at the start`。
- 撞擊事件太多擠掉規則事件：`Hit` 只在佇列還有一半以上空位時送 → Task 4 測試 `hits never crowd out rule events`。

---

### Task 1: 字型與文字繪製

**Files:**
- Modify: `cmake/Dependencies.cmake`（下載 stb、建 `prosthetic_stb` 目標）、`game/CMakeLists.txt`（下載字型、複製到執行檔旁 `fonts/`、iOS bundle）、`.github/workflows/ci.yml`（Windows 打包帶 `fonts/`）
- Create: `game/view/font.hpp`、`game/view/font.cpp`、`game/view/utf8.hpp`
- Modify: `game/view/draw2d.{hpp,cpp}`（`drawText`／`textWidth` 改走字型）、`game/main.cpp`（啟動時載入字型）
- Test: `tests/game/test_text.cpp`

**Interfaces:**
- Produces:
  - `std::optional<char32_t> nextCodepoint(std::string_view& s)`（`utf8.hpp`，無效位元組回傳 U+FFFD 並前進 1）
  - `class Font { static std::unique_ptr<Font> load(SDL_Renderer*, const std::string& path); f32 width(std::string_view, f32 px); void draw(SDL_Renderer*, Vec2 anchor, f32 px, Color, std::string_view, TextAlign, f32 angle); }`
  - `enum class TextAlign : u8 { Left, Center, Right }`
  - `void setUiFont(Font*)`；`drawText(r, Vec2 topLeft, f32 px, Color, std::string_view)`、`drawTextAt(r, Vec2 anchor, f32 px, Color, std::string_view, TextAlign, f32 angle = 0)`、`f32 textWidth(std::string_view, f32 px)`——`px` 是字高像素（取代舊的「除錯字型倍率」）。

- [ ] **Step 1:** 測試 `utf8: decodes ascii, two-, three- and four-byte sequences`（"A"→0x41、"é"→0xE9、"字"→0x5B57、"😀"→0x1F600）與 `utf8: a broken byte becomes U+FFFD and advances one`；`fontless text measures with the debug font`（未設定字型時 `textWidth("AB", 16) == 32`）。
- [ ] **Step 2:** 實作 `utf8.hpp`、`font.cpp`（stbtt 點陣化、2048² 字形圖集、字級量化：≤32 px 以 2 px 一階、以上 8 px 一階、圖集滿了清空重來、整串一次 `SDL_RenderGeometry`、`\n` 換行行高 1.25 px）。
- [ ] **Step 3:** CMake 下載（先放佔位雜湊，從 CI 錯誤訊息讀真實值再釘上）。
- [ ] **Step 4:** 推上去，CI 全綠；commit `feat: draw text with a bundled Traditional Chinese font`。

### Task 2: 中文字串、主題與手作繪圖工具

**Files:**
- Create: `game/view/labels.{hpp,cpp}`、`game/view/craft.{hpp,cpp}`
- Modify: `game/theme.{hpp,cpp}`、`assets/theme.json`、`game/view/click_zones.{hpp,cpp}`（`drawButton` 改紙卡）
- Test: `tests/game/test_theme.cpp`（若無則加在既有主題測試）

**Interfaces:**
- Produces（`labels.hpp`）：`const char* partName(PartType)`、`const char* partBlurb(PartType)`、`struct EventText { const char* title; const char* goal; const char* tip; const char* parts; }; const EventText& eventText(EventId)`、`const char* mutatorName(Mutator)`、`const char* awardTitle(AwardKind)`、`void awardDetail(AwardKind, f32 value, char*, size_t)`、`const char* seatLabel(bool human, u32 seat)`（「你」／「電腦 N」）、`const char* keyName(u32 k)`（"J" "K" "L" ";"）、`void statusLine(EventId, const Contestant&, char*, size_t)`、`void announcementLine(...)`、`const char* benchMessageLine(BenchMessage)`。
- Produces（`theme.hpp` 新欄位）：`kraft, kraftDot, paper, ink, inkSoft, tape, sticky, mat, matLine, cardboard, cardboardDark, marker, blueprint, blueprintLine, shadow, button`。
- Produces（`craft.hpp`）：`f32 jitterAngle(u32 seed, f32 maxDegrees)`、`void drawKraft(r, SDL_FRect, const Theme&, Vec2 scroll)`、`void drawMat(r, SDL_FRect, const Theme&)`、`void drawCard(r, Vec2 center, Vec2 size, f32 angle, Color fill, const Theme&)`、`void drawTape(r, Vec2 center, Vec2 size, f32 angle, const Theme&)`、`void drawSticky(...)`、`void drawNotebook(r, SDL_FRect, f32 angle, const Theme&)`、`void drawPin(r, Vec2, const Theme&)`、`void drawStar(r, Vec2 center, f32 radius, f32 angle, Color, const Theme&)`、`void fillQuad(r, std::array<Vec2,4>, Color)`。

- [ ] **Step 1:** 測試 `theme: the workshop colours load and missing keys keep defaults`（讀 `assets/theme.json`，`kraft` 不等於舊背景色、只給 `ink` 時其他欄位等於預設）。
- [ ] **Step 2:** 實作；`drawButton` 改成紙卡＋陰影，滑移時陰影加大、往上浮 2 px。
- [ ] **Step 3:** CI 全綠；commit `feat: add the workshop theme, labels and paper drawing kit`。

### Task 3: 場景與機體換成貼紙風格

**Files:** Modify `game/view/arena_view.cpp`（背景、地形、貼紙描邊與陰影、眼睛、危險物、皇冠）、`game/view/match_view.cpp` 的 `drawEventDecor`（旗子、終點線、球門換新顏色）。

- [ ] **Step 1:** `ArenaView::render` 先畫 `drawKraft`（紙點用世界座標、視差 0.5），每個物體依序畫陰影（偏移 3,4 px、`theme.shadow`）、白邊（外擴 2.5 px）、本體；地形四邊形加瓦楞條紋。
- [ ] **Step 2:** 現有測試照舊通過（畫面沒有單元測試）；commit `feat: draw arenas as cardboard and rigs as stickers`。

### Task 4: 撞擊特效

**Files:** Modify `game/rig/rig_components.hpp`（`GameEventType::Hit`）、`game/rig/rig_systems.cpp`（送出 Hit）、`game/match/match.{hpp,cpp}`（`EffectFeed`、`announce()` 抄 Hit／Break）；Create `game/view/bursts.{hpp,cpp}`；Test `tests/game/test_events.cpp`。

**Interfaces:**
- Produces：`struct Effect { GameEventType type; u8 player; Vec2 position; u32 serial; }; struct EffectFeed { std::array<Effect, 32> items{}; u32 serial = 0; }`；`struct Bursts { void take(const EffectFeed&); void draw(SDL_Renderer*, ArenaView&, const Theme&, f32 dt); }`。

- [ ] **Step 1:** 測試 `hits: a rival's hard hit is reported once per 0.2 s`、`hits never crowd out rule events`（把 `GameEvents` 塞到剩不到一半，撞擊不再送 Hit）。
- [ ] **Step 2:** 實作：`impulse >= attackImpulseMin` 且（攻擊者不同或距上次 ≥ 12 tick）且 `events.size() * 2 < events.capacity()` 才送；位置用接觸點。
- [ ] **Step 3:** CI 全綠（含重播 hash 測試）；commit `feat: pop stars where rigs hit each other`。

### Task 5: 項目卡階段、範本與不限時組裝

**Files:** Modify `game/match/match.{hpp,cpp}`、`game/sim/archetypes.{hpp,cpp}`（`title`、`events` 欄位與內建副本）、`assets/archetypes.json`、`assets/tuning.json`（build／rebuild = 0）、`game/tuning/tuning.cpp`（預設 0）、`game/main.cpp`（Enter 在項目卡送 `Ready`）；Test `tests/game/test_match.cpp`、`tests/game/test_sim.cpp`。

**Interfaces:**
- Produces：`MatchPhase::Brief`（在 `Build` 之前）；`MatchCommandKind::Choose`（arg = 選項索引）；`struct BriefOption { Blueprint design; const char* title; bool keep; }; struct BriefOptions { std::array<BriefOption, 3> items; u32 count; }; BriefOptions briefOptions(ecs::World& match, u8 seat)`；`MatchPlayer::choice`（u8）；`Archetype::title`（std::string）與 `Archetype::events`（`std::vector<EventId>`）。

- [ ] **Step 1:** 測試 `brief: round one offers three affordable templates for the event`、`brief: later rounds offer keep plus two templates`、`brief offers only affordable designs`、`brief: choose then ready sets the design and opens the build`、`enter on the brief confirms once`、`brief: a bots-only match passes through in one tick`、`build: with a person the build waits for ready however long it takes`。
- [ ] **Step 2:** 實作；範本表見規格第 5 節；`durations.build == 0` 代表不限時。
- [ ] **Step 3:** CI 全綠；commit `feat: open each round with an event card and template picks`。

### Task 6: 組裝台去掉模式

**Files:** Modify `game/bench/bench.{hpp,cpp}`、`game/main.cpp`（拿掉 Tab）；Test `tests/game/test_bench.cpp`。

**Interfaces:**
- Produces：`BenchPlayer::selected`（u8，0＝還沒選）；`BenchCommandKind::Reset`；`BenchMessage::PickSocketFirst`；拿掉 `BenchMode`、`ToggleDrive`、`applyBenchInput`、`BenchMessage::Driving/Editing`；`setDesign(u32, const Blueprint&)`。

- [ ] **Step 1:** 測試 `bench: a part with no socket chosen asks for a socket first`、`reset puts the test rig back at the start`、`bench: the test rig drives without switching modes`；刪掉測 `applyBenchInput` 的測試。
- [ ] **Step 2:** 實作。
- [ ] **Step 3:** CI 全綠；commit `refactor: let the test rig drive at any time and drop bench modes`。

### Task 7: 項目卡與組裝台畫面

**Files:** Create `game/view/rig_preview.{hpp,cpp}`（零重力預覽場地＋`ArenaView`）、`game/view/brief_view.{hpp,cpp}`；Rewrite `game/view/bench_overlay.{hpp,cpp}`；Modify `game/view/match_view.{hpp,cpp}`（`BenchPane` 改兩個窗格）。

**Interfaces:**
- Produces：`struct RigPreview { RigPreview(SDL_Renderer*, const Tuning&, const Blueprint&, SDL_FRect, f32 ppu); void render(const Theme&); ArenaView& view(); ecs::World& sim(); ecs::Entity rig() const; }`；`std::string driveLegend(const Blueprint&)`（「A D 移動　空白鍵 跳　J 輪子 …」）；`u32 benchStep(const BenchPlayer&)`（1／2／3）。

- [ ] **Step 1:** 測試 `legend: lists each used key once with the parts on it`、`bench step follows the selection`（純函式）。
- [ ] **Step 2:** 依規格第 6 節畫面配置實作。
- [ ] **Step 3:** CI 全綠；commit `feat: split the bench into a blueprint and a test track`。

### Task 8: 其他畫面換風格與轉場

**Files:** Modify `game/view/match_view.{hpp,cpp}`；Create `game/view/transition.{hpp,cpp}`。

**Interfaces:**
- Produces：`struct Transition { void start(const char* title); void draw(SDL_Renderer*, SDL_FRect, const Theme&, f32 dt); bool active() const; }`（蓋住 0.2 s、滑開 0.45 s）。

- [ ] **Step 1:** 依規格第 7、8 節改比賽 HUD、結果、市集、頒獎、總成績與觸控覆蓋層的字。
- [ ] **Step 2:** CI 全綠；commit `feat: restyle the match screens and slide paper between them`。

### Task 9: CI 截圖與文件

**Files:** Modify `.github/workflows/ci.yml`（linux-clang 跑 `--screenshot` 並上傳 `screenshots`）、`game/main.cpp`（必要時加 `--screenshot-phase`）、`README.md`、`docs/architecture.md`、`docs/adr/0010-workshop-style.md`（新）與 `docs/adr/README.md`、`docs/backlog.md`（音效列入待辦）。

- [ ] **Step 1:** CI 產生 4 張截圖（項目卡、組裝台、比賽中、結果）。
- [ ] **Step 2:** 文件更新；CI 全綠；commit `doc: describe the workshop style and the new build flow`。
