# 測試與檢查

**什麼時候讀：** 要寫測試時；或是改完程式，想知道該跑哪些檢查才算完成。

## 改了什麼就跑什麼

| 改了 | 至少要跑 |
|---|---|
| 任何 C++ | 建置、`ctest` 全部、`clang-format` |
| `game/Simulation/` | 上面的，加上 `headless_determinism`、`replay_determinism`（`ctest` 已經包含） |
| 以為只是重構的模擬改動 | 改動前後的 hash 比對，見 [determinism.md](determinism.md#重構之後確認玩法沒變) |
| 數值、規則、零件、電腦的打法 | `nb_sim` 加 `balance_report`，見 [balance/README.md](balance/README.md) |
| 畫面 | 截圖或 `--demo` 實際看過 |
| 效能敏感的地方 | Release 版的 `--profile-match 1`，和 [performance.md](performance.md) 比較 |
| 只改文件 | 連結打得開、提到的名稱還存在 |

建置和執行的指令在[根目錄的 README](../README.md#建置)。只跑一部分測試：

```bash
nuts_bolts_tests "[contest]"          # 依標籤
nuts_bolts_tests "contests: sumo*"    # 依名稱
```

沒有跑的檢查在回報時直接說沒有跑，不要寫成通過。

## 測行為，不測做法

測試描述玩家或呼叫的人看得到的結果，這樣重構時才不用改測試。

```cpp
✅ TEST_CASE("contests: a fall during the countdown respawns without costing a life", "[game][contest]")
❌ TEST_CASE("UpdateContestantLifeSystem sets respawnTimer")
```

- 名稱是一句英文規則：`範圍: 發生什麼事`。只看清單就知道遊戲的規則。
- 也測**不該**發生的事：時間到之後進球不算、喇叭不會推到自己。
- 物理的結果比較方向和範圍，不比較精確的數字（`> 0.5f`，不是 `== 0.5183f`）。精確的結果交給 hash 測試。

## 放在哪裡

| 測什麼 | 檔案 | 標籤 |
|---|---|---|
| 零件、機體、斷裂 | `Game/RigPhysicsTests.cpp` | `[rig][L3]` |
| 項目規則、場地、變異 | `Game/ContestTests.cpp` | `[game][contest]` |
| 比賽流程、市集、頒獎 | `Game/MatchFlowTests.cpp` | `[game][match]` |
| 事件的內容與順序 | `Game/GameEventTests.cpp` | `[game][events]` |
| 重播、hash、記憶體 | `Game/ReplayTests.cpp` | `[game][replay]` |
| 電腦的行為 | `Game/BotTests.cpp` | `[game][bot]` |
| 聲音與打擊感 | `Game/FxTests.cpp` | `[game][fx]` |
| 畫面的計算（鏡頭、星星） | `Game/CameraTests.cpp`、`ImpactTests.cpp` | `[game][view]` |
| 文字 | `Game/TextTests.cpp` | 無 |
| 引擎 | `Ecs/`、`Physics/`、`Input/`、`Asset/`、`Unit/` | |

和座位公平有關的加 `[fairness]`，和確定性有關的加 `[determinism]`。標籤以 `[.]` 開頭的平常不會跑。

新的測試檔要列進 `tests/CMakeLists.txt`，漏掉時不會有錯誤，只是從來沒有跑過。

## 用現成的輔助函式

| 需要 | 用 |
|---|---|
| 一塊平地加一台機體 | `RigPhysicsTests.cpp` 的 `Sandbox`、`MakeCoreWith`、`SpawnTestRig` |
| 按住某個鍵幾秒 | `s.input[0] = MakeFrame(ButtonAction1); s.RunSeconds(0.5f);` |
| 一個真的項目 | `ContestTests.cpp` 的 `MakeSetup`，再 `CreateContestArena`、`StartContest` |
| 把機體放到某個位置 | `Teleport`，比開過去快，也比較穩定 |
| 這個 tick 有沒有發生某件事 | `HasEvent<FallEvent>(arena, 0)`，要在 `Step` 之後馬上看 |
| 這段程式有沒有配置記憶體 | `Support/AllocCounter.hpp` 的 `test::AllocScope` |
| assert 有沒有觸發 | `Support/AssertCapture.hpp` |

在兩個以上的測試檔用到時，搬到 `tests/Support/`。

## 改數值來隔離要測的事

每個 `Arena` 帶著自己的 `Tuning`，測試可以改掉會干擾的規則：

```cpp
Tuning t = CreateDefaultTuning();
t.autoPickupDelay = 1e6f; // 重生的機體不會自動撿回零件
auto arena = CreateContestArena(t, MakeSetup(ContestType::Bridge, 1, true));
```

`CreateDefaultTuning()` 回傳一份新的值，不要留住裡面欄位的參考：

```cpp
✅ const Tuning t = CreateDefaultTuning();
   const PartStats& stats = t.parts[0];
❌ const PartStats& stats = CreateDefaultTuning().parts[0];  // 這一行結束後就失效
```

編譯器只會警告，而且有時候剛好會過。

## 修 bug 先寫會失敗的測試

先確認測試真的因為那個 bug 失敗，再改程式。測試一寫好就通過，代表它沒有測到那件事。

## 測不到的就說明怎麼看

聲音好不好聽、畫面擠不擠，測試判斷不了。在 PR 說明裡寫下怎麼重現（指令加種子），附上截圖。

## 這些測試是在保護什麼

有幾個測試失敗時，原因常常不在你改的那個檔案：

| 失敗的測試 | 多半是因為 |
|---|---|
| `simulation: a tick runs its systems in one fixed order` | 加了系統，或調換了順序 |
| `assets/tuning.json matches the compiled-in defaults` | 數值只改了一邊 |
| `archetypes: the built-in library matches assets/archetypes.json` | 同上，原型機體 |
| `architecture: …` | include 了上層的標頭，或兩個模組互相依賴 |
| `replay: contest ticks allocate only while a World grows` | 每個 tick 都在配置記憶體（字串、`vector`、`std::function`） |
| `headless_determinism`、`replay_determinism` | 同樣的輸入得到不同結果，見 [determinism.md](determinism.md) |

## CI 不會自動跑每個 PR

為了節省額度，PR 要加上 `ci` 標籤才跑。所以合併前要在本機跑過，並在 PR 說明寫清楚跑了什麼、沒跑什麼。CI 把警告當成錯誤，MSVC 和 Clang 的警告不完全相同，本機過了不代表另一個編譯器也過。
