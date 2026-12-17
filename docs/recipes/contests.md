# 加一個項目或變異

**什麼時候讀：** 要新增一種比賽項目（像窄橋、相撲），或一種變異（像低重力）時。

可以參考的提交：`0a20130`（爬坡賽）、`56ed676`（冰面與強風）。當時的檔名後來改過，以下表為準。

## 先看能重用什麼

| 項目的勝負方式 | 重用 | 現有項目 |
|---|---|---|
| 先到終點，沒到的比距離 | `Rules/RaceRules.hpp` | 窄橋、爬坡賽 |
| 幾條命，留到最後 | `Rules/LivesRules.hpp` | 旋轉擂台、相撲 |
| 得分 | 自己寫，參考 `HeistRules.cpp` | 搶皇冠 |

新項目是 `ContestRules` 的一張函式表，填上每一格就能玩。不用類別繼承，理由在 [ADR 0005](../adr/0005-phase-and-rule-tables.md)。

| 欄位 | 要回答的問題 |
|---|---|
| `build` | 場地長怎樣？機體掉到多低算摔落（`killY`）？ |
| `spawnPoint`、`spawnRoom` | 第幾格站哪裡？可以站的範圍？參數是洗牌後的格子，不是座位 |
| `respawnPoint` | 摔下去後從哪裡回來？ |
| `tick` | 場地每個 tick 怎麼變？倒數時也會呼叫，要看 `ContestClock::isStarted` |
| `onFall` | 摔下去要付出什麼？回傳 `false` 表示出局 |
| `isOver` | 什麼時候提早結束？時間到不用管，已經有人處理 |
| `isAhead` | 誰排前面？完全一樣就兩邊都回傳 `false`，會共用名次 |
| `describe` | 給工具和測試看的一行英文狀態 |

## 步驟

### 模擬

| # | 檔案 | 做什麼 | 漏掉時 |
|---|---|---|---|
| 1 | `Simulation/Contest/ContestComponents.hpp` | `ContestType` 加在 `Count` 前面；場地的常數；需要時加狀態單例 | |
| 2 | `Simulation/Contest/ContestComponents.cpp` | 註冊新元件，加在最後一行 | 觸發 assert |
| 3 | `Simulation/Contest/Rules/XxxRules.cpp` | 規則與場地；`game/CMakeLists.txt` 加檔名 | 連結失敗 |
| 4 | `Simulation/Contest/Rules/ContestRuleTable.hpp`、`ContestRules.cpp` | 各加一行，`RULES` 的順序和列舉相同 | 一開始這個項目就當掉 |
| 5 | `Simulation/Contest/ContestHash.cpp` | 狀態單例加進 hash | 沒有人會發現 |
| 6 | `Simulation/Contest/ContestComponents.hpp` | 競速項目改 `IsRace` 和 `GetRaceCourse` | 沒有檢查點，也不算前進距離 |
| 7 | `Simulation/Arena/ContestArena.cpp` | 重力或命數和別的項目不同時 | 用一般重力和擂台的命數 |
| 8 | `Simulation/Contest/Ghosts.cpp` | `GetGhostArea`：鬼魂可以飛的範圍 | 用相撲的範圍，大場地會飛不到 |

### 電腦與比賽

| # | 檔案 | 做什麼 | 漏掉時 |
|---|---|---|---|
| 9 | `Simulation/Bot/BotBrain.cpp` | `switch` 加一個 `case`，想法寫在 `BotGoals.cpp` | 電腦沒有目標，不會往前走也不會找人打 |
| 10 | `Simulation/Bot/BotDesign.cpp` | 勝率表每一列多一個數字，用 `nb_sim` 量 | 勝率當成 0，電腦亂選機體 |
| 11 | `Simulation/Bot/BotClaws.cpp` | 夾子在這個項目有用時 | 電腦不會用夾子 |
| 12 | `Flow/Match/Phases/LobbyPhase.cpp` | `pool` 加上新項目 | **新項目永遠抽不到，窄橋變成出現兩次** |
| 13 | `Flow/Match/BriefOptions.cpp` | `CONTEST_TEMPLATES` 加三台適合的範本，都要買得起 | 打開這個項目的項目卡就當掉 |
| 14 | `Flow/Match/ArenaEventReaders.cpp` | 摔一次就有損失的項目加進 `IsAnnounced` | 自己摔下去時沒有公告 |

### 工具

| # | 檔案 | 做什麼 | 漏掉時 |
|---|---|---|---|
| 15 | `Batch/Trial.hpp` | `CONTEST_KEYS` 加名字 | `nb_sim` 當掉 |
| 16 | `tools/nb_sim/main.cpp` | `SimOptions::contests` 的預設清單 | 每週的平衡報告沒有這個項目 |

### 畫面（Codex 範圍，先交接）

| # | 檔案 | 做什麼 | 漏掉時 |
|---|---|---|---|
| 17 | `View/Labels.cpp` | `CONTEST_TEXTS` 的四段文字、`FormatStatusLine` | `TextTests` 失敗 |
| 18 | `View/BriefView.cpp` | 項目卡上的場地示意圖 | 圖是空的 |
| 19 | `View/MatchView.cpp` | `GetRankingRule`、`DrawContestDecor`、`FrameContest` 的鏡頭範圍；成績卡要多寫一行時看 `RenderResults` | 鏡頭像競速一樣跟著機體跑 |
| 20 | `View/HighlightView.cpp` | 精彩重播的鏡頭：固定場地才要加 | 鏡頭跟著主角 |

## 項目有沒有結束，不要自己判斷

項目的結束是模擬的狀態：時間到或 `isOver` 成立時，`UpdateContestClockSystem` 把 `ContestClock::isEnded` 設成 1，之後不再計分也不扣命。規則裡要判斷「現在算不算數」時用 `IsContestLive(clock)`，不要另外寫一個。

## 測試

| 測什麼 | 放哪裡 |
|---|---|
| 滿四台機體跑十秒不出錯 | 不用寫，「every contest builds and runs ten seconds with full rigs」會跑每個項目 |
| 同樣輸入得到同樣結果 | 不用寫，「the same inputs replay to the same state」會跑每個項目 |
| 怎樣算贏、怎樣排名、摔下去的代價 | `ContestTests.cpp`，用 `MakeSetup`、`Teleport`、`RunTicks` |
| 場地機關會動、會清掉 | 同上，參考爬坡賽的石頭 |
| 暖機後不配置記憶體 | `ReplayTests.cpp` 的 `GENERATE` 清單手動加上新項目 |
| 範本買得起 | `MatchFlowTests.cpp` 的 `EXPECTED` 加一列 |

然後跑 `nb_sim --events 新項目` 看勝率。項目選項叫 `--events`，是改名前留下來的名字。

## 加一種變異

變異是一條改變規則的設定，同一個場地都能套用。

| # | 檔案 | 做什麼 | 漏掉時 |
|---|---|---|---|
| 1 | `Simulation/Contest/ContestComponents.hpp` | `Mutator` 加在 `Count` 前面，`MUTATOR_NAMES` 加英文名 | 工具顯示不出名字 |
| 2 | [`Tuning`](tuning.md) 的 `MutatorTuning` | 強度 | |
| 3 | 生效的地方，見下表 | | 抽到了但沒有感覺 |
| 4 | `Batch/Trial.hpp` | `MUTATOR_KEYS` | `nb_sim` 當掉 |
| 5 | `Batch/Balance.cpp` | `RenderMutatorSection` 的 `LABELS` | 產生報告時當掉 |
| 6 | `View/Labels.cpp` | `MUTATORS` 和 `GetMutatorBlurb` 的 `BLURBS`（Codex 範圍） | 項目卡上沒有說明 |

| 變異改的是 | 寫在哪裡 | 例子 |
|---|---|---|
| 建立場地時的一個數字 | `Arena/ContestArena.cpp` | 低重力 |
| 場地的材質 | `Contest/LevelBuilder.cpp` | 冰面 |
| 每個 tick 都要做的事 | 一個新系統，在 `SimulationStartup.cpp` 裡只有這種變異時才註冊 | 強風 |

不用改抽籤：`GetRoundMutator` 從所有變異裡抽，第一回合固定沒有。它的亂數結果會因為種類變多而改變，所以同一個種子的比賽會抽到不同的變異，這是正常的。

在每個項目都要量過一次（`nb_sim --mutators 新變異`）。冰面的經驗是：改了設定不代表玩起來有差別，要看數字。
