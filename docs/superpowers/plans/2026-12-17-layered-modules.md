# 分層與模組切分 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [x]`) syntax for tracking.

**Goal:** 把 `game/` 拆成單向相依的層與模組，玩法一個位元都不變。

**Architecture:** 每層一個 CMake target，層的資料夾就是 include 的根；模擬層的 `arena` 模組是傘層，集中元件註冊與系統順序。大檔依系統、項目、階段拆開。

**Tech Stack:** C++20、自寫 ECS、Box2D 3.2、SDL3、Catch2、CMake 3.28

**Spec:** [docs/superpowers/specs/2026-12-17-layered-modules-design.md](../specs/2026-12-17-layered-modules-design.md)

## Global Constraints

- 同一個種子的 hash、`nb_sim` 輸出、畫面與聲音和改動前完全相同；`kInputLogVersion` 維持 15。
- 既有測試只改 include，不改斷言。
- 元件註冊、系統加入、實體產生、hash 欄位的順序不變。
- 程式碼與註解用英文，`docs/` 用中文；commit 一行，開頭是 `feat:`、`chore:`、`doc:` 或 `refactor:`。
- 警告旗標 `-Wall -Wextra -Wpedantic -Wshadow -Wconversion` 不新增警告；格式用 clang-format 18。

## Review Focus

- 兩個編譯單元在同一個 namespace 定義同名但內容不同的函式（違反 ODR，連結器不會報錯）：從匿名 namespace 移出來的函式要改名或放進內部 namespace。
- 低層 include 高層的標頭：`module_dependencies` 測試要指出是哪一個檔案、哪一行。
- 建造台的試駕場（沒有項目）仍只跑機體系統，不跑項目系統：測試系統清單。
- 有風的項目才跑 `wind`，其他變異不跑：測試系統清單。
- 只用 `nb_sim` 或 `balance_report` 的人不需要 SDL：兩個工具只連結 `nuts_bolts_batch`。

---

### Task 1: 分層搬移與建置目標

**Files:**
- Move: `game/{tuning,parts,blueprint,theme.*}` → `game/data/`；`game/sim/archetypes.*` → `game/data/blueprint/`；`game/{rig,event,replay,bot,sandbox}` → `game/simulation/`；`game/{bench,match}` → `game/flow/`；`game/sim/{trial,balance,random_blueprint}.*` → `game/batch/`；`game/game_assets.*` → `game/app/`；`game/draw.*` → `game/view/touch_overlay.*`
- Create: `game/data/blueprint/starter_blueprint.{hpp,cpp}`、`game/simulation/arena/{arena,simulation_startup,event_arena,replay_arena}.{hpp,cpp}`、`game/simulation/replay/state_hash.{hpp,cpp}`
- Create: `tests/architecture/test_module_dependencies.cpp`
- Modify: `engine/CMakeLists.txt`、`game/CMakeLists.txt`、`tools/CMakeLists.txt`、`tests/CMakeLists.txt`

**Interfaces（Produces）:**
- `struct ArenaOptions { f32 gravity; f32 killY = -30.0f; u32 eventCapacity = 256; bool event = false; Mutator mutator = Mutator::None; }`
- `void registerSimulationComponents(ecs::World&)`、`void addSimulationSystems(ecs::Scheduler&, const ArenaOptions&)`、`void addRecordSystems(ecs::Scheduler&)`（`arena/simulation_startup.hpp`）
- `u64 simulationHash(ecs::World&)`（`replay/state_hash.hpp`）；`void hashRigState(ecs::World&, Fnv1a64&)`；`void hashEventState(ecs::World&, Fnv1a64&)`
- `EventRules::build` 改為 `void (*)(ecs::World&, const Tuning&, u64 seed)`

- [x] **Step 1:** 寫 `module_dependencies` 測試：`REQUIRE` 沒有向上的 include、沒有模組循環、SDL 只在 `engine/platform`、`game/view`、`game/app`、`game/main.cpp`。
- [x] **Step 2:** 在舊結構上執行，預期失敗並列出三組循環。
- [x] **Step 3:** 搬移檔案、拆 target、把 `Arena` 相關的函式移到 `arena/`。
- [x] **Step 4:** 寫系統清單測試：試駕場有 14 個系統；項目多 6 個；有風時再多 `wind`；掛上紀錄後最後一個是 `recordInput`。順序與舊版 `scheduler.stats()` 印出的名稱相同。
- [x] **Step 5:** 全部測試通過、基準比對相同，commit `refactor: split the game into layered targets`。

### Task 2: 機體系統一檔一個

**Files:** Create `game/simulation/rig/rig_util.{hpp,cpp}`、`rig/systems/{rig_ground,rig_move,part_drive,horn_blast,magnet_pull,hit_accumulate,grip,suction,tape,break,pickup,cleanup}.cpp`；刪除 `rig_systems.cpp`

**Interfaces:** `rig_systems.hpp` 的公開函式不變（`addRigSystems` 已移走）；`rig_util.hpp` 提供 `activeTuning`、`forEachTouching`、`weldAt`、`tornLoose`、`releaseGrip`、`setGroup`、`setAssemblyGroup`。

- [x] **Step 1:** 依系統搬移，函式內容不變。
- [x] **Step 2:** 測試通過、基準相同，commit `refactor: give every rig system its own file`。

### Task 3: 項目一檔一個

**Files:** Create `game/simulation/event/{level_builder,event_hash}.{hpp,cpp}`、`event/rules/{bridge,hill,ring,sumo,heist}.cpp`、`event/rules/{race,lives}.{hpp,cpp}`、`event/rules/event_rule_table.hpp`、`event/systems/{hazard_motion,event_rules,event_life,event_clock,wind}.cpp`

**Interfaces:** 每個項目輸出一個 `extern const EventRules kXxxRules`；`eventRules(EventId)` 不變。

- [x] **Step 1:** 依項目與系統搬移。
- [x] **Step 2:** 測試通過、基準相同，commit `refactor: give every event its own file`。

### Task 4: 機器人拆檔

**Files:** Create `game/simulation/bot/{bot_think.hpp,bot_goals.cpp,bot_move.cpp,bot_parts.cpp,bot_claws.cpp,bot_ghost.cpp}`

- [x] **Step 1:** `bot.cpp` 只留個性、三種機器人與分派。
- [x] **Step 2:** 測試通過、基準相同，commit `refactor: split the bot by what it decides`。

### Task 5: 比賽階段與事件消費者

**Files:** Create `game/flow/match/{match_components,match_access,match_systems,commands,feeds}.hpp`、`match/{bot_seats,brief,market,awards,highlight,design_note,standings}.{hpp,cpp}`、`match/phases/*.cpp`、`match/feed_systems.{hpp,cpp}`、`match/match_flow.cpp`、`match/headless_match.cpp`；`match.cpp` 只留 `MatchFlow` 的組裝

**Interfaces:** `match.hpp` include 上面的公開標頭，使用者不用改；`phases.hpp` 宣告每個階段的函式；`feed_systems.hpp` 提供 `void readArenaEvents(ecs::World& match, ecs::World& arena)`。

- [x] **Step 1:** 先拆純函式（市集順序、頒獎、精彩重播、設計評語、名次）。
- [x] **Step 2:** 再拆階段與 `announce()`。
- [x] **Step 3:** 測試通過、基準相同，commit `refactor: give every match phase its own file`。

### Task 6: 文件與總驗證

**Files:** Modify `docs/architecture.md`、`docs/coding-standards.md`、`docs/coordination.md`、`README.md`、`docs/adr/README.md`；Create `docs/adr/0016-layered-modules.md`

- [x] **Step 1:** 更新路徑、相依圖與「放在哪裡」表。
- [x] **Step 2:** 乾淨重建、全部測試、完整基準、clang-format 18，commit `doc: describe the layered modules`。
