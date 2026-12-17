# 加一個系統或元件

**什麼時候讀：** 要讓模擬在每個 tick 多做一件事，或要多記一種狀態時。

寫法的規則（一個系統一件事、元件只放資料）在 [coding-standards.md 第 3 節](../coding-standards.md#3-ecs-規範)，這裡只寫要動哪些檔案。

## 先想能不能不加系統

| 情況 | 做法 |
|---|---|
| 某種零件被按下時要做的事 | 在 `DrivePartSystem` 加一個 `case`，見[零件](parts.md) |
| 只有一個項目需要 | 寫在那個項目的 `tick` 函式，見[項目](contests.md) |
| 只有某種變異需要 | 加系統，但只在那種變異時註冊，見[變異](contests.md#加一種變異) |
| 要看所有機體或物體，而且和按鍵無關 | 加系統 |

## 步驟

以機體的系統為例。項目的系統把 `Rig` 換成 `Contest`。

| # | 檔案 | 做什麼 | 漏掉時 |
|---|---|---|---|
| 1 | `Simulation/Rig/Systems/XxxSystem.cpp` | 一個系統一個檔，內部用的小函式放匿名 namespace | |
| 2 | `Simulation/Rig/RigSystems.hpp` | 加宣告，註解寫屬於哪個階段、排在誰後面、做什麼 | 編譯失敗 |
| 3 | `game/CMakeLists.txt` | 加檔名 | 連結失敗 |
| 4 | `Simulation/Arena/SimulationStartup.cpp` | `AddSimulationSystems` 加一行 | **系統永遠不會跑，沒有人提醒** |
| 5 | `tests/Game/SimulationStartupTests.cpp` | 兩份名稱清單都加上 | 測試失敗 |
| 6 | `Simulation/Replay/InputLog.hpp` | 升 `INPUT_LOG_VERSION` | 舊紀錄讀得進來，但對不上 |

有新元件時再加：

| # | 檔案 | 做什麼 | 漏掉時 |
|---|---|---|---|
| 7 | `Simulation/Rig/RigComponents.hpp` | 加 struct，註解寫清楚每個欄位 | |
| 8 | `Simulation/Rig/RigComponents.cpp` | 在註冊函式的**最後一行**註冊 | 第一次用到就觸發 assert |
| 9 | `Simulation/Rig/RigHash.cpp` | 會影響之後 tick 的欄位加進 hash | 沒有人會發現，見[確定性](../determinism.md#會影響下一個-tick-的狀態要算進-hash) |

## 放在哪個階段、第幾個

一個 tick 的順序就是 `AddSimulationSystems` 從上到下。用這個問題決定位置：它需要的資料在哪一行之後才是新的？

| 需要什麼 | 放哪裡 |
|---|---|
| 這個 tick 的按鍵，要推動物體 | `PreSim`，在 `MoveRig` 之後。力要在物理推進之前加 |
| 這個 tick 誰碰到誰、撞多大力 | `PostSim`，在 `AccumulateHit` 之後 |
| 斷掉或接上零件 | `PostSim`，在 `BreakPart` 附近，這樣規則看到的是最終的機體 |
| 分數、命、誰掉下去 | `Rules` |

## 系統的骨架

```cpp
void UpdateXxxSystem(ecs::World& w, const ecs::TickContext& ctx) {
    const Tuning& t = GetActiveTuning(w);
    FixedVector<ecs::Entity, 16> gone;
    w.Query<Xxx, Pose>().Each([&](ecs::Entity e, Xxx& x, const Pose& pose) {
        // 只改元件的值；要新增或刪除的先記下來
    });
    for (const ecs::Entity e : gone) {
        // 走訪完才改 World
    }
}
```

- 只讀的元件寫 `const T&`。
- 暫存用 `FixedVector` 或 `std::array`，上限寫成常數。滿了以後要做什麼要先想好，不能寫超過。
- 整個場地只有一份的狀態用單例：一個實體帶一個元件，用 `ecs::GetSingleton<T>(w)` 拿。建立場地時就要生成，否則會觸發 assert。

## 建造台和比賽都會跑到

建造台的試走道也是一個 `Arena`，但是沒有項目：`ContestClock`、`Contestant` 都不存在。用到它們的系統要放在 `if (options.hasContest)` 裡面，不然玩家一進組裝台就會觸發 assert。

## 驗證

- 直接測行為：建一個場地、跑幾秒、看結果。照 `RigPhysicsTests.cpp` 或 `ContestTests.cpp` 的寫法。
- `ReplayTests.cpp` 的「contest ticks allocate only while a World grows」確認系統在暖機後沒有配置記憶體。
- 跑一次 `nuts_bolts --profile-match 1`，看新系統花多少時間。
