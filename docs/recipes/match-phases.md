# 加一個比賽階段

**什麼時候讀：** 要在比賽流程裡多一個畫面或一段時間（例如開場選秀、事件卡）時。

最接近的例子是市集：有自己的狀態、會等玩家選、電腦也要動作、逾時會自動繼續。

## 先想是不是階段

| 情況 | 做法 |
|---|---|
| 玩家要做不同的事，或時間的算法不同 | 加階段 |
| 只是同一個畫面多一塊內容 | 改那個畫面 |
| 蓋在上面、幾秒後消失 | 畫面自己處理，參考 `View/Transition.hpp` |

## 步驟

| # | 檔案 | 做什麼 | 漏掉時 |
|---|---|---|---|
| 1 | `Flow/Match/MatchComponents.hpp` | `MatchPhase` 加一個值，放在流程裡的位置 | |
| 2 | `Flow/Match/Phases/XxxPhase.cpp` | `EnterXxx`、`TickXxx`，離開時要收拾才寫 `ExitXxx` | |
| 3 | `Flow/Match/Phases/MatchPhases.hpp`、`game/CMakeLists.txt` | 宣告與檔名 | 編譯或連結失敗 |
| 4 | `Flow/Match/UpdateMatchPhaseSystem.cpp` | `PHASES` 加一列，**順序和列舉相同**。不用收拾就填 `DoNothingOnExit` | 放錯列時會跑到別的階段 |
| 5 | 前一個階段 | 把 `nextPhase` 指到新階段 | 永遠進不去 |
| 6 | 需要自己的狀態時：`MatchFlow.cpp` | 註冊單例並生成一個 | 觸發 assert |
| 7 | `Flow/Match/Autopilot.cpp` | `--demo` 在這個畫面要做什麼；會自己過去的畫面加進最後那份清單 | 要按鍵才會過的畫面，自動試玩會停在那裡 |
| 8 | `App/GameScreen.cpp` | `HandleInput` 裡 Enter 和 Start 在這個畫面代表什麼請求 | 按 Enter 沒反應 |
| 9 | `Fx/FxContext.cpp` | `GetMusicLevel`、`PlayPhaseSound`，兩個都有 `default` | 這個畫面沒有音樂也沒有聲音 |
| 10 | `View/MatchView.cpp` | `GetTransitionTitle` 的標題、`Render` 的 `switch`（Codex 範圍） | 這個畫面什麼都不會畫 |
| 11 | [architecture.md](../architecture.md#比賽階段) | 更新階段圖 | |

`MatchPhase` 不寫進紀錄檔，所以可以插在中間，和零件、項目不同。

## `enter`、`tick`、`exit` 各做什麼

- **`enter`**：設定這個階段需要的一切，包含自己的狀態單例和 `s.timer`。再玩一次時會重新進來，所以不能假設狀態是乾淨的。
- **`tick`**：每個 tick 處理請求和按鍵、倒數。要換階段時只設 `s.nextPhase`，不要直接呼叫別的階段的函式。
- **`exit`**：放掉這個階段獨有的東西，例如組裝台。

`enter` 裡也可以設 `s.nextPhase`，會在同一個 tick 繼續往下走。`EnterLobby` 就是這樣，重設完直接進項目卡。

## 沒有人在看時不能卡住

`nb_sim` 和 `--headless-match` 沒有真人。每個階段都要有一條不靠真人的路：

- 全是電腦時直接略過（精彩重播），或讓電腦立刻決定（市集）。
- 有真人時可以等，但想清楚要不要有時間上限。組裝台刻意不限時，市集有。

判斷有沒有真人用 `FindHumanSeat(w)` 或 `GetPeopleMask(w)`，不要寫死 0 號位。可能有 1 到 4 個真人；輪流使用同一個畫面時看 `MatchState::screenSeat`。

## 亂數要能從種子算回來

```cpp
Pcg32 rng(s.seed * 1000u + s.round, 0x6d6b74ull); // 市集："mkt"
```

種子加回合數，再加上這個用途自己的 stream。這樣同一個種子每次都得到同一場比賽。

## 測試

寫在 `MatchFlowTests.cpp`：

- 全是電腦時會自己走過去，整場打得完。
- 真人的操作有效；沒有操作時會發生什麼。
- 離開後，上一個階段的東西真的放掉了（`m.Stage().bench == nullptr`）。
- 「the autopilot plays the person's match through」仍然通過。
