# 命名規則：設計

日期：2026-12-17　分支：`refactor/naming-rules`

## 目的

讓人不必打開實作就知道「這個系統做什麼」「這個欄位存什麼」。這次把同一套規則套到整個專案：系統、型別、欄位、函式、常數、檔名與資料夾。只改名稱。

## 不變的東西

玩法、畫面、聲音、`.nbrec` 重播檔、機體代碼、`assets/*.json` 的欄位、命令列參數、`nb_sim` 的輸出、執行檔與 CMake target 名稱、ctest 名稱。每一批改完都要通過全部測試，並和改動前的輸出逐位元比對。

## 做法的選擇

| 做法 | 取捨 | 結果 |
|---|---|---|
| A：只改意思，大小寫照舊 | 改動小，但檔名仍對不上裡面的型別或系統 | |
| B：大小寫、檔名、資料夾也一起統一 | 幾乎每個檔案都會動，開著的舊分支會衝突 | 採用 |
| C：只寫規則，新程式才用 | 新舊長期並存 | |

## 規則

| 對象 | 規則 | 例子 |
|---|---|---|
| 系統 | `動詞＋名詞＋System` | `MoveRigSystem`、`EvaluateContestRulesSystem` |
| 型別、列舉、列舉成員 | `PascalCase` | `BotType::Masher` |
| 分類用的列舉 | 字尾 `Type`，不用 `Kind` | `AwardType` |
| 函式與方法 | `PascalCase`，動詞開頭 | `FindContestant`、`GetContestClock` |
| 不帶參數的取值方法 | 等同 C# 的屬性，可用名詞 | `world.EntityCount()` |
| 布林 | `is`、`has`、`can`、`should` 開頭，想要的事用 `wants` | `isFinished`、`IsRaceOver()` |
| 區域變數、參數、公開欄位 | `camelCase` | `halfWidth` |
| 私有欄位 | `_camelCase` | `_capacity` |
| 常數 | `UPPER_SNAKE_CASE` | `MAX_CONTESTANTS` |
| 全域變數（少數例外） | `gCamelCase` | `gArenaSerial` |
| 檔名 | 主要型別或系統的名稱 | `MoveRigSystem.cpp`、`Scheduler.hpp` |
| 程式資料夾 | `PascalCase` | `game/Simulation/Rig/Systems/` |
| 測試檔 | 受測對象＋`Tests` | `RigPhysicsTests.cpp` |

另外兩條看意思的規則：

- `Event` 只指剛發生的事（`GameEvent`、`HitEvent`、`SoundEvent`）。比賽項目（過橋、擂台、搶皇冠等）一律叫 `Contest`。
- 名稱要說出存的是什麼：`half` 改成 `halfWidth`、`life` 改成 `remainingSeconds`、`players`（人數）改成 `playerCount`。

## C++ 的例外

| 沒採用的寫法 | 本專案 | 原因 |
|---|---|---|
| 私有方法 `_PascalCase` | `PascalCase` | C++ 把底線加大寫開頭的名稱保留給編譯器 |
| 公開欄位 `PascalCase` | `camelCase` | `Mutator Mutator;` 這種與型別同名的成員在 C++ 不合法 |
| 命名空間 `PascalCase` | 維持 `nuts_bolts::game` | 與 `World`、`Arena` 等型別容易混淆，且全部小寫是 C++ 慣例 |
| 容器方法 `PascalCase` | `begin`、`end`、`size`、`empty`、`push_back`、`pop_back`、`emplace_back`、`back` 維持小寫 | 範圍 `for` 與標準函式庫依這些名稱呼叫 |

頂層的 `engine/`、`game/`、`tests/`、`tools/`、`bench/`、`assets/`、`docs/` 維持小寫：建置設定與 CI 都用這些路徑。`u8`、`f32` 等型別別名，以及 `w`（World）、`dt`、`t`（Tuning）等全專案通用的短名也維持原樣。縮寫當成一般單字，寫成 `Sdl`、`Json`、`Wav`。畫字的 `drawText` 改成 `DrawUiText`，因為 Windows 有同名的巨集 `DrawText`。

## 系統對照

| 原名 | 新名（省略 `System`） | 原名 | 新名（省略 `System`） |
|---|---|---|---|
| `rigGround` | `UpdateRigGrounded` | `eventRules` | `EvaluateContestRules` |
| `rigMove` | `MoveRig` | `eventLife` | `UpdateContestantLife` |
| `partDrive` | `DrivePart` | `eventClock` | `UpdateContestClock` |
| `hornBlast` | `ApplyHornBlast` | `ghost` | `UpdateGhost` |
| `magnetPull` | `ApplyMagnetPull` | `keyboardInput` | `MergeKeyboardInput` |
| `hazardMotion` | `MoveHazard` | `gamepadInput` | `MergeGamepadInput` |
| `sumoLip` | `MoveSumoLip` | `touchStick` | `UpdateTouchStick` |
| `wind` | `ApplyWind` | `touchButton` | `UpdateTouchButton` |
| `physicsStep` | `StepPhysics` | `touchToPlayers` | `MergeTouchInput` |
| `poseReadback` | `SyncPose` | `benchEdit` | `UpdateBenchMessage` |
| `hitAccumulate` | `AccumulateHit` | `benchSimulate` | `SimulateBench` |
| `grip` | `UpdateGrip` | `botFrames` | `WriteBotFrames` |
| `suction` | `UpdateSuction` | `matchFlow` | `UpdateMatchPhase` |
| `tape` | `UpdateTape` | `banter` | `UpdateBanter` |
| `break` | `BreakPart` | `music` | `UpdateMusic` |
| `pickup` | `AttachDebris` | `voice` | `SpawnVoice` |
| `cleanup` | `EnforceBodyLimits` | `juice` | `UpdateHitFeel` |
| | | `mix` | `MixVoices` |

`beginTick`、`readPlayerInput`、`recordInput`、`clearPlayerInput`、`pollAssetFiles`、`parseTheme`、`parseTuning`、`syncArenaView` 本來就符合，只改大小寫。

## 主要型別對照

| 原名 | 新名 |
|---|---|
| `EventId`、`EventRules`、`EventClock`、`EventSetup`、`EventText`、`EventBalance` | `ContestType`、`ContestRules`、`ContestClock`、`ContestSetup`、`ContestText`、`ContestBalance` |
| `AwardKind`、`BotKind`、`DriveKind`、`HazardKind`、`JointKind`、`NoteKind`、`PathKind`、`VisualKind`、`BenchCommandKind`、`MatchCommandKind` | 字尾改成 `Type` |
| `Juice` | `HitFeel` |
| `MatchEar`、`ReplayEar` | `MatchSoundCursor`、`ReplaySoundCursor` |
| `Wish` | `BotIntent` |
| `Chatter` | `BanterLine` |

## 主要檔案對照

只改大小寫的不列（`rig_components.hpp` → `RigComponents.hpp`）。系統檔以系統命名（`systems/grip.cpp` → `Systems/UpdateGripSystem.cpp`），項目規則加 `Rules`（`rules/sumo.cpp` → `Rules/SumoRules.cpp`），比賽階段加 `Phase`（`phases/lobby.cpp` → `Phases/LobbyPhase.cpp`）。

| 原名 | 新名 |
|---|---|
| `game/simulation/event/` | `game/Simulation/Contest/` |
| `event/events.*`、`event/event_components.*`、`event/event_hash.*`、`event/event_systems.hpp` | `Contest/ContestRules.*`、`Contest/ContestComponents.*`、`Contest/ContestHash.*`、`Contest/ContestSystems.hpp` |
| `arena/event_arena.*` | `Arena/ContestArena.*` |
| `bot/bot.*` | `Bot/BotBrain.*` |
| `bench/bench.*` | `Bench/BuildBench.*` |
| `match/match.*`、`match/match_flow.cpp` | `Match/MatchFlow.*`、`Match/UpdateMatchPhaseSystem.cpp` |
| `match/brief.*`、`match/commands.hpp`、`match/feeds.hpp`、`match/highlight.*` | `Match/BriefOptions.*`、`Match/MatchCommands.hpp`、`Match/MatchFeeds.hpp`、`Match/HighlightReel.*` |
| `match/feed_systems.*` | `Match/ArenaEventReaders.*` |
| `fx/fx.*` | `Fx/FxContext.*` |
| `tests/game/test_events.cpp`、`test_match.cpp`、`test_sim.cpp` | `tests/Game/ContestTests.cpp`、`MatchFlowTests.cpp`、`BatchTests.cpp` |

## 驗證

1. 改名用 clang-tidy 產生的宣告與使用位置來套用，不用文字搜尋取代。
2. 套用後重新產生一次索引，檢查每個宣告仍對應到原本那些使用位置，確保沒有名稱互相遮蔽。
3. 編譯、全部測試，並比對模擬輸出、重播與畫面是否與改動前逐位元相同。
4. `.clang-tidy` 的命名設定換成新規則，整個專案檢查一次。
