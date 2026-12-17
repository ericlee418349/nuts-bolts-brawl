# 加一種事件或請求

**什麼時候讀：** 模擬裡發生了某件事，想讓聲音、公告或統計知道；或是要讓玩家在畫面上多一個可以點的動作。

事件和請求的設計與理由在 [ADR 0018](../adr/0018-events-as-entities.md)。

| | 說的是 | 方向 | 例子 |
|---|---|---|---|
| 事件（`Event`） | 剛剛發生了什麼 | 模擬 → 外面 | `FallEvent` |
| 請求（`Request`） | 有人想要什麼 | 畫面 → 比賽 | `MatchRequest` |

## 加一種事件

先確認真的需要新的一種。現有事件加一個欄位就夠的話，加欄位。想讓另一個模擬系統知道某件事時，用元件而不是事件（[原因](../determinism.md#事件只給外面看)）。

| # | 檔案 | 做什麼 | 漏掉時 |
|---|---|---|---|
| 1 | `Simulation/Rig/RigEvents.hpp` 或 `Simulation/Contest/ContestEvents.hpp` | 加一個 struct，註解一句話說明什麼時候送出 | |
| 2 | 同名的 `.cpp` | 在註冊函式最後加一行 | 第一次送出時觸發 assert |
| 3 | 發生的地方 | `ecs::SendEvent(w, XxxEvent{...})` | |
| 4 | `Simulation/Arena/GameEvents.hpp` | `GameEvent` 最後加一項 | 聲音和重播聽不到它 |
| 5 | `Fx/FxContext.cpp` | `PlayGameEventSound` 加一個處理，沒有聲音就寫空的 | 編譯失敗 |
| 6 | 需要它的讀者，見下表 | | **沒有人會提醒** |

### 欄位怎麼定

```cpp
✅ struct FinishEvent { u8 player; u8 place; Vec2 position; };
❌ struct GameEvent { EventType type; u8 player; u8 other; };  // other 有時是對手，有時是名次
```

- `player` 永遠是**事件發生在誰身上**：被撞的人、斷掉零件的人。是誰造成的另外取名，例如 `attacker`。`GetEventPlayer` 靠這個名字運作。
- 可能沒有的東西用 `std::optional`，不用特殊數字。實際發生過：名次和對手共用一個欄位時，重播把「第 1 名」當成座位 1 的玩家。
- 要知道位置就在送出時記下來。等到有人讀的時候，機體可能已經不在了。

### 誰會讀事件

比賽中的讀者都在 `Flow/Match/ArenaEventReaders.cpp`，一個用途一個函式，登記在 `ARENA_READERS`。

| 想要的效果 | 改哪裡 |
|---|---|
| 聲音、震動、頓格 | `PlayGameEventSound` |
| 電腦說一句話 | `Fx/Banter.cpp` 的 `ReactToGameEvent` |
| 撞擊的星星 | `ReadImpacts` |
| 右上角的公告 | `AnnouncedEvent`（`MatchFeeds.hpp`）加一項，`Labels` 的 `FormatAnnouncementLine` 加文字 |
| 可以成為精彩重播 | `HighlightEvent` 加一項，`GetBaseScore` 給分數，`FormatHighlightCaption` 加字幕 |
| 頒獎 | `ReadAwardCounts` |
| 成績卡上的設計回饋 | `ReadPartTallies` |
| 新的用途 | 加一個函式，在 `ARENA_READERS` 加一行 |

`ReadArenaEvents` 只在 `Play` 階段呼叫，所以倒數和收尾時發生的事不會被讀到。

### 事件什麼時候消失

- 下一個 tick 開頭就刪掉。`Arena::Step` 之後馬上讀還在。
- 畫面一幀可能跑好幾個 tick，所以畫面和聲音不直接讀事件，而是讀比賽複製出來的 `MatchFeed`、`EffectFeed`、`SoundFeed`。
- 一個 tick 最多 256 個，多的丟掉。會大量發生的事（例如碰撞）要像 `ReportHit` 一樣限制頻率，並在用掉一半時停止。
- 走訪事件的函式裡不能再送出事件。

### 測試

在 `GameEventTests.cpp` 或發生地點的測試檔：讓事情發生，檢查送出了正確的事件；也檢查**不該**送出的情況（例如倒數時摔下去不算）。`ContestTests.cpp` 的 `HasEvent<FallEvent>(arena, player)` 可以直接用。

## 加一種請求

玩家點的是畫面上的東西，不是機體的操作，所以不會進紀錄檔。會影響項目過程的操作必須走 `InputFrame`，不能用請求。

| # | 檔案 | 做什麼 | 漏掉時 |
|---|---|---|---|
| 1 | `Flow/Match/MatchRequests.hpp` | `MatchRequestType` 加一個值，註解寫哪個階段會處理 | |
| 2 | `Flow/Match/Phases/XxxPhase.cpp` | 在 `tick` 裡走訪 `GetRequests(w)` 並處理 | 點了沒反應 |
| 3 | 畫面檔 | 畫按鈕的地方用 `DrawButton` 或 `ClickZones::Add` 登記 | 看不到，也點不到 |
| 4 | `App/ScreenInput.*`、`App/GameScreen.cpp` | 要有快捷鍵或手把按鍵時 | 只能用滑鼠 |

處理時的規則：

- **階段自己檢查請求合不合理。** `arg` 可能超出範圍，也可能不是輪到這個人。點擊是依上一幀的畫面算的，到了這個 tick 情況可能已經變了。
- **先處理請求，再看按鍵。** 同一個 tick 點了選項又按 Enter 時，確認的才會是剛點的那一個。
- 沒有階段處理的請求在 tick 結束時就消失，不會留到下一個畫面。一個 tick 最多收 8 個。
- 測試用 `MatchFlow::PushRequest` 直接送，不用模擬滑鼠。參考 `MatchFlowTests.cpp` 的「a request lasts one tick, whatever the phase」。
