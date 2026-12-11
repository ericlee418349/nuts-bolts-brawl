# M2 比賽流程 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 可以完整打完一場：原型的 3 個項目（窄橋衝刺、旋轉擂台、皇冠搶奪）、比賽流程狀態機、計分、本機 4 人，空位由機器人補上。

**Architecture:**
- **項目（event）**：每個項目是一張函式指標表 `EventRules{build, spawnPoint, respawnPoint, tick, onFall, isOver, rank}`，依 `EventId` 查表（規格 2.6：全專案唯一刻意的多型）。項目狀態全部是元件：每位參賽者一個 `Contestant` 實體（跨重生保存命數、進度、KO、進球、目前藍圖），項目共用狀態是單例（`EventClock`、`BridgeState`、`RingState`、`HeistState`）。機關是 kinematic 剛體加 `KinematicPath`（擺錘、推板、旋轉臂），由 `hazardMotionSystem` 用 `b2Body_SetTargetTransform` 驅動。
- **場地數值**：`Tuning` 新增 `levels`（bridge / ring / heist，照原型 `tuning.js`），append 在欄位表最後（hash 順序不變）。
- **機器人**：`BotBrain{kind, rng}` 放在比賽流程 World。`botInputSystem` 只讀場地狀態、只寫 `InputFrame`（規格 2.6 公平前提）。M2 做 `Masher`（亂按）與 `Utility`（依項目目標選方向、跳過缺口、靠近對手或球時按動作鍵）；`Scripted` 屬於 M4 的原型機體庫。
- **比賽流程**：`MatchFlow` World。單例 `MatchState{phase, timer, round, order[]}`；每位玩家一個 `MatchPlayer{design, budget, score, human, ready}`。狀態機是 `{enter, tick, exit}` 函式指標表（Lobby → Build → Countdown → Play → Outro → Results → Rebuild → … → Final）。Build / Rebuild 期間持有 `BuildBench`，比賽期間持有 `Arena`（`MatchStage` 單例，unique_ptr）。
- **損傷延續**（規格 1.7）：參賽者的目前藍圖跟著機體的 `RigDesign` 走（斷掉的子樹移除、撿到的接上去）；重生用目前藍圖；項目結束後寫回 `MatchPlayer::design`，重組從它開始。
- **計分**：名次分 `placementPoints`（3/2/1/0）；投票與稱號分在 M3、M5 加上。

**Tech Stack:** C++20、Box2D v3.2、SDL3、Catch2。

**Spec:** `docs/superpowers/specs/2026-12-11-cpp-remake-design.md`（1.2、1.6、1.7、2.6 Event / MatchFlow / Bots，第 4 節 M2）

## Global Constraints

- 模擬只讀 `InputFrame`；機器人也只輸出 `InputFrame`。
- 項目中所有隨機（球重置的踢力）用場地自己的 PCG32，種子由比賽決定；不能用 `std::rand` 或時間。
- 項目規則數值照原型 `prototype/js/tuning.js` 的 `levels`，平台佈局照 `prototype/js/levels.js`。
- 出界 → 依項目規則 `respawn` 或 `out`；重生延遲 `respawnDelay`；擊落歸屬看 `lastHitMemorySeconds` 內最後一個撞到自己的對手。
- 衝線後若剩餘時間大於 `finishRush`，縮短到 `finishRush`。
- 遊戲內文字英文（8×8 除錯字型）；文件中文；程式碼與 commit 英文。

## Review Focus

1. 機器人與真人混合時，機器人的 `InputFrame` 不能覆蓋真人的輸入（玩家編號對應）。
2. 擂台最後兩人同時掉下：比賽要結束，排名依淘汰順序，不能卡在「沒人存活」。
3. 窄橋沒人到終點、時間到：依進度排名；有人到終點後時間縮短。
4. 皇冠搶奪烏龍球（最後碰球的人不明）不給分，球照常重置。
5. 損傷延續：機體斷掉零件後，下一輪重組看到的是殘缺藍圖；撿來的零件不算成本（`kNodeFree`）。

---

### Task 1：項目場地與規則

**Files:** `game/event/event_components.hpp`、`game/event/events.{hpp,cpp}`、`game/event/hazards.{hpp,cpp}`、`game/tuning/*`、`assets/tuning.json`、`game/rig/*`（最後撞擊者）、`tests/game/test_events.cpp`

- [ ] `Tuning::levels`（bridge 擺錘 ×3、推板 ×2、輸送帶；ring；heist）與 JSON。
- [ ] 機關：`KinematicPath{kind, anchor, a, b, period, phase}`，`hazardMotionSystem`（PreSim）。輸送帶用 shape 的 `tangentSpeed`。
- [ ] `Rig::lastHitBy / lastHitTick`：rig 對 rig 的撞擊衝量超過 `attackImpulseMin` 時記錄。
- [ ] `Contestant`、`EventClock`、三個項目的 build / spawn / tick / onFall / isOver / rank；`eventFallSystem`、`eventRespawnSystem`、`eventRulesSystem`。
- [ ] 測試：三個場地都能建立並跑 10 秒不當機；擂台淘汰順序與排名；窄橋排名（到終點優先、再比進度）；進球歸屬與烏龍球；出界歸屬；同一輸入兩次 hash 相同。

### Task 2：機器人

**Files:** `game/bot/bot.{hpp,cpp}`、`tests/game/test_bots.cpp`

- [ ] `BotBrain{kind, rng, stuckTime, lastX}`；`botThink(const Arena&, player, BotBrain&) -> InputFrame`。
- [ ] Utility：窄橋往右、缺口前跳、卡住時倒退再跳；擂台靠近最近的對手、往擂台中央回、靠近時輪流按動作鍵；皇冠搶奪繞到球的外側往對方球門推。
- [ ] 測試：窄橋上 Utility 20 秒的進度大於 Masher 與不動；擂台上 4 個 Utility 最後會分出勝負；機器人只回傳 InputFrame。

### Task 3：比賽流程與計分

**Files:** `game/match/match.{hpp,cpp}`、`tests/game/test_match.cpp`

- [ ] `MatchState`、`MatchPlayer`、`MatchStage`；狀態表 enter / tick / exit。
- [ ] Build / Rebuild 用 `BuildBench`（預算、真人在試駕模式按「上」表示準備好；全員準備好或時間到就開始）；機器人直接用起始設計。
- [ ] Play：真人輸入或機器人輸出 → `Arena::step`；結束條件；finishRush；排名 → 計分；損傷延續。
- [ ] `runHeadlessMatch(seed, events)`：全機器人跑完整場，回傳分數與 hash。
- [ ] 測試：全機器人比賽一定走到 Final、總分 = 各輪名次分之和；同種子兩次結果相同；損傷延續與預算累加。

### Task 4：畫面與主程式

**Files:** `game/view/match_view.{hpp,cpp}`、`game/main.cpp`、`README.md`、`docs/architecture.md`

- [ ] 大廳（按跳加入、按動作 1 開始）、組裝畫面（計時與準備狀態）、比賽畫面（相機框住所有人、計時、每人狀態、橫幅、場地標記）、每輪結果與總結算。
- [ ] `--bots-only`（不經大廳、全機器人）、`--headless-match SEED`、`--screenshot FILE [--frame N]`。
- [ ] 文件更新；全部測試、clang 檢查、格式、截圖確認；commit。
