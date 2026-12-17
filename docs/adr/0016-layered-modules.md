# 0016：遊戲程式分層，模組單向相依

- **狀態：** 採用（2026-12-17）
- **詳細：** [architecture.md 的「分層與模組」](../architecture.md#分層與模組)、[設計文件](../superpowers/specs/2026-12-17-layered-modules-design.md)

## 背景

`game/` 原本是一個靜態函式庫，任何檔案都能 include 任何檔案。內容越加越多後出現三組循環（`event ↔ sandbox ↔ replay`、`bot ↔ sim ↔ match`、根目錄 ↔ `view` ↔ `app`），`match.cpp`、`rig_systems.cpp`、`events.cpp` 各約 900 到 1,400 行，一個 tick 的系統順序散在三個地方。引擎函式庫對外帶著 SDL，所以「模擬不碰 SDL」只是約定。

## 決定

- 遊戲分成 `data → simulation → flow → fx → view → app`，每層一個 CMake target，層的資料夾就是 include 的根。`batch` 在 `flow` 之上，給命令列工具用。
- SDL 從引擎拆成 `nuts_bolts_platform`，只有 `app` 連結它；`view` 自己連 SDL 畫圖。
- 模擬層的模組排成一條線（`level → rig → event → replay、bot → arena → sandbox`）。`arena` 是傘層，唯一知道全部元件與完整系統順序的地方；其他模組只操作 `ecs::World`。
- 一個系統、一個項目、一個比賽階段各一個檔。
- CMake 擋不住同一層裡的循環，所以 `tests/architecture/test_module_dependencies.cpp` 掃描 include 檢查方向。

做法參考 majo 專案的 Core → SimulationModules → Simulation → View。

## 考慮過的做法

- **事件也變成實體（Request → System → Event）：** majo 是這樣做的。這裡每個事件都會多一次結構變更，遍歷順序和 hash 會跟著變，舊的紀錄檔全部失效；每 tick 清空的 `GameEvents` 緩衝目前夠用。
- **每個模組一個 target：** 邊界更硬，但十幾個小函式庫要維護相依清單，測試已經能抓到同樣的錯。
- **只搬資料夾：** 改動最小，但沒有東西阻止循環再長回來。

## 後果

- 玩法完全沒變：同一個種子的 hash、`nb_sim` 的輸出、錄下的畫面與聲音都和改動前相同，`kInputLogVersion` 不用升。
- `nb_sim` 和 `balance_report` 不再連結 SDL。
- 跨檔共用的小函式要放進模組的內部標頭（`rig/rig_util.hpp`、`bot/bot_think.hpp`、`match/match_access.hpp`），名稱在 `nuts_bolts::game` 裡不能重複。
- 檔案變多：要找一個系統時看檔名，要看順序時看 `simulation_startup.cpp`。
