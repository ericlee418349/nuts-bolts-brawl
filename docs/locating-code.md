# 找到某個行為寫在哪裡

**什麼時候讀：** 知道遊戲裡發生了什麼，但不知道是哪個檔案做的；或是想知道一件事在一幀或一個 tick 的哪個時間點發生。

各層的職責和相依規則在 [architecture.md](architecture.md#分層與模組)，這裡只幫你找到檔案。

## 從看得到的東西往回找

| 你手上有 | 這樣搜尋 | 會找到 |
|---|---|---|
| 畫面上的一句中文 | `git grep "準備好了" -- game/View` | 說明文字大多在 `View/Labels.cpp`；標題與按鈕在畫它的那個檔案 |
| `tuning.json` 裡的一個鍵，例如 `sumo.suddenDeath` | `git grep "suddenDeath" -- game/Simulation game/Flow` | 用到它的規則。只搜最後一段，因為前面常被縮寫成 `s.` |
| 一個聲音 | `git grep "Sound::Whistle" -- game/Fx` | 播放的時機在 `FxContext.cpp`，聲音本身在 `Synth.cpp` |
| 一件發生的事（摔落、斷掉、進球） | `git grep "SendEvent(w, FallEvent"` | 送出的地方。誰用它，搜尋 `FallEvent` |
| 一個按鈕 | `git grep "MatchRequestType::Buy"` | 畫按鈕的畫面，和處理它的比賽階段 |
| 一個按鍵 | `App/ScreenInput.cpp` 和 `App/GameScreen.cpp` | 選單的快捷鍵。操作機體的鍵在 `engine/Platform/InputDevices.cpp` |
| 一個系統的名稱 | 同名的檔案 | `Systems/` 底下一個系統一個檔 |

## 某種行為在哪個模組

路徑都從 `game/` 開始。

| 行為 | 檔案 |
|---|---|
| 機體移動、跳、自動扶正 | `Simulation/Rig/Systems/MoveRigSystem.cpp` |
| 按下動作鍵後零件怎麼動 | `Simulation/Rig/Systems/DrivePartSystem.cpp` |
| 撞擊多大力、記在誰頭上 | `Simulation/Rig/Systems/AccumulateHitSystem.cpp` |
| 零件什麼時候斷、怎麼接回去 | `Simulation/Rig/Systems/BreakPartSystem.cpp`、`AttachDebrisSystem.cpp`、`Simulation/Rig/RigAssembly.cpp` |
| 把設計圖變成物理上的機體 | `Simulation/Rig/RigSpawn.cpp` |
| 一個項目的場地、輸贏、名次 | `Simulation/Contest/Rules/` 裡那個項目的檔案 |
| 摔下去、扣命、重生、出局 | `Simulation/Contest/Systems/UpdateContestantLifeSystem.cpp`；代價由項目的 `onFall` 決定 |
| 項目什麼時候結束 | `Simulation/Contest/Systems/UpdateContestClockSystem.cpp` |
| 鬼魂飛行與丟東西 | `Simulation/Contest/Ghosts.cpp` |
| 電腦怎麼打 | `Simulation/Bot/`：`BotGoals` 決定去哪、`BotMove` 怎麼走、`BotParts` 怎麼用零件、`BotDesign` 選哪台機體 |
| 出生位置、重力、命數 | `Simulation/Arena/ContestArena.cpp` |
| 組裝台的點選與試走 | `Flow/Bench/BuildBench.cpp` |
| 一個比賽畫面的流程 | `Flow/Match/Phases/` 裡那個階段的檔案 |
| 抽項目、抽變異、每回合預算 | `Flow/Match/Phases/LobbyPhase.cpp`、`CountdownPhase.cpp`、`BriefPhase.cpp` |
| 公告、撞擊特效、頒獎統計從哪來 | `Flow/Match/ArenaEventReaders.cpp` |
| 頒什麼獎、總排名 | `Flow/Match/Awards.cpp`、`Standings.cpp` |
| 精彩重播挑哪一段 | `Flow/Match/HighlightReel.cpp` |
| 頓格、畫面震動、音樂、電腦說的話 | `Fx/FxContext.cpp`、`Fx/Banter.cpp` |
| 紙箱、膠帶、貼紙的畫法 | `View/Craft.cpp` |
| 鏡頭、平滑移動 | `View/ArenaView.cpp`；每個項目的取景在 `View/MatchView.cpp` 的 `FrameContest` |
| 命令列選項 | `main.cpp`，無畫面的做法在 `App/CliModes.cpp` |

## 一幀裡的順序

`App/WindowLoop.cpp` 的迴圈就是完整的清單：

1. 收鍵盤、滑鼠、手把事件，整理成每位玩家一份 `InputFrame`。
2. `GameScreen::HandleInput`：把點擊換成請求。用的是**上一幀**畫出來的按鈕位置。
3. `GameScreen::Step`：依經過的時間跑 0 到 5 個 tick。頓格時一個都不跑。
4. `FxContext::Update`：聲音、音樂、頓格與震動。
5. 重新讀改過的資料檔。
6. `GameScreen::Render`：在前後兩個 tick 之間內插後畫出來，最後疊上電腦的對話框與觸控按鈕。

所以一幀可能沒有 tick，也可能有好幾個。畫面上一閃就不見的東西，要先懷疑是不是只讀到最後一個 tick。

## 一個 tick 裡的順序

`MatchFlow::Step` 先讓機器人決定按鍵，再跑目前階段的 `tick`。只有 `Countdown`、`Play`、`Outro` 會推進場地。

場地自己的順序就是 `Simulation/Arena/SimulationStartup.cpp` 的 `AddSimulationSystems` 從上到下，分成幾個階段的理由見 [architecture.md](architecture.md#物理零件與機體m1)。`SimulationStartupTests.cpp` 有一份名稱清單，比對順序時最快。

## 改了數值，什麼時候看得到

| 檔案 | 生效時間 |
|---|---|
| `theme.json` | 存檔後立刻 |
| `tuning.json` | 組裝台立刻，比賽從下一回合開始 |
| `tuning.json` 的 `physics.tickHz` | 重新啟動遊戲 |
| `archetypes.json` | 遊戲用編譯進去的那份，要改 `Archetypes.cpp` 重建；`nb_sim` 會讀檔案 |

`--headless-ticks`、`--headless-match` 和測試都用編譯進去的數值，改 `tuning.json` 不會影響它們。

## 名字很像、意思不同

| 名字 | 指的是 |
|---|---|
| `Contest` | 一個比賽項目（窄橋、相撲…） |
| `Event` | 剛剛發生的一件事（`FallEvent`） |
| `Match` | 好幾個項目組成的一整場 |
| `MatchPhase` | 比賽進行到哪個畫面 |
| `Phase` | 一個 tick 裡面的階段（`PreSim`、`Physics`…） |
| `physics::HitEvent` | Box2D 回報的碰撞 |
| `RigHitEvent` | 夠大力、算得上被打的撞擊 |
| `Bench`、`Flow/Bench/` | 玩家的組裝台 |
| 頂層的 `bench/` | ECS 的效能測試 |
| `Contestant` | 項目裡的一個參賽者，重生後還在 |
| `Rig` | 一台機體，摔下去就刪掉，重生是新的一台 |
| `player`、`seat` | 同一個東西：0 到 3 的座位編號 |
| `startSlotIndex` | 洗牌後站的位置，和座位無關 |
