# 分層與模組切分：設計

狀態：採用（2026-12-17）。參考專案是 majo 的 `docs/ecs`（Core → SimulationModules → Simulation → View）。

## 為什麼

- `game/` 是單一靜態函式庫，任何檔案都能 include 任何檔案。實際上已經有三組循環：`event ↔ sandbox ↔ replay`、`bot ↔ sim ↔ match`、根目錄 ↔ `view` ↔ `app`。
- `nuts_bolts_engine` 對外帶著 SDL，所以「模擬不碰 SDL」只是約定，編譯器不會擋。
- `match.cpp`、`rig_systems.cpp`、`events.cpp` 都超過 1,000 行，一個階段、一個系統或一個項目要在大檔裡找。
- 模擬的系統順序散在 `addRigSystems`、`createEventArena`、`attachInputLog` 三處，看不到完整的一個 tick。

## 目標

1. 每一層是一個 CMake target，低層看不到高層的標頭；模擬層連 SDL 標頭都找不到。
2. 模組之間只有單向相依，由測試檢查。
3. 一個系統（或一小組共用內部狀態的系統）一個檔，一個項目一個檔，一個比賽階段一個檔。
4. 一個模擬 tick 的系統順序只寫在一個地方。

## 不做的事

- **不改玩法。** 同一個種子的每 tick hash、`nb_sim` 的逐行輸出、畫面與聲音都要和改動前完全相同；舊的 `.nbrec` 照樣能重播，`kInputLogVersion` 不變。
- 不改既有測試的斷言，只改 include。
- 不加 Request/Event 實體與事件 World（做法 B）。
- 不碰 `feature/practice-round`、`feature/sound-and-feel`。
- 不調整 `view/` 的內容；只有 include 路徑和根目錄兩個檔案的歸位。

## 做法比較

| 做法 | 內容 | 取捨 |
|---|---|---|
| **A（採用）** | 分層、拆 target、拆大檔，系統順序集中 | 邊界由編譯器與測試守住；行為不變，可以逐位元驗證 |
| B | A 再加上 majo 的 Request → System → Event 實體 | 每個事件多一次結構變更，會改變遍歷順序與 hash，舊紀錄失效；目前的 `GameEvents` 緩衝已經夠用 |
| C | 只搬資料夾 | 最快，但沒有東西阻止循環再長回來 |

## 結構

```
engine/      nuts_bolts_engine     core、ecs、input、asset、physics（沒有 SDL）
engine/platform/  nuts_bolts_platform  視窗、裝置（唯一對外帶 SDL 的引擎部分）
game/
  data/        nuts_bolts_data        tuning、parts、blueprint（含範本與原型機體）、theme
  simulation/  nuts_bolts_simulation  level、rig、event、replay、bot、arena、sandbox
  flow/        nuts_bolts_flow        bench、match
  batch/       nuts_bolts_batch       trial、balance、random_blueprint
  fx/          nuts_bolts_fx          音效、打擊感、垃圾話
  view/        nuts_bolts_view        繪圖
  app/         nuts_bolts_app         視窗迴圈、命令列模式、資料檔
  main.cpp     nuts_bolts（執行檔）
```

層的順序（右邊可以用左邊）：engine → data → simulation → flow → fx → view → app；`platform` 只給 `app`；`batch` 在 `flow` 之上，不含 SDL。

`data`、`simulation`、`flow` 各自是 include 的根，所以標頭的寫法仍是 `"rig/rig_components.hpp"`，和原本一樣；沒有連結某一層就找不到它的標頭。

### 模擬層的模組（對應 majo 的 SimulationModules 與 Simulation 傘層）

```
level → rig → event → replay → arena → sandbox
                  └──→ bot
```

- `level`（場地方塊）、`rig`、`event`、`replay`、`bot` 只操作 `ecs::World`，不知道 `Arena`。
- `arena` 是傘層：`Arena`、元件註冊、**一個 tick 的系統清單**（`simulation_startup.cpp`）、建立項目場地、重播場地。
- `replay` 留下輸入紀錄元件、記錄系統、狀態 hash 與檔案格式；用紀錄重建場地（`replayArena` 等）移到 `arena/replay_arena.hpp`。
- `rig` 和 `event` 各自提供自己的 hash 函式，`simulationHash` 依原順序呼叫。

### 比賽流程

- `match.hpp` 仍是對外的入口，內容拆成 `match_components`、`commands`、`feeds`、`brief`、`market`、`awards`、`highlight`、`design_note`、`standings` 幾個標頭。
- `match/phases/`：每個階段一個檔（進入、每 tick、離開），`match_flow.cpp` 只剩階段表與切換。
- `announce()` 拆成每種用途一個函式，清單寫在 `feed_systems.cpp`：精彩時刻、音效、零件統計、頒獎統計、公告、撞擊特效、行進距離。它們互不讀取對方的資料。

## 必須保持不變的順序

元件註冊、系統加入、實體產生、hash 的欄位順序，以及每個亂數 stream 的取用次數。

## 怎麼驗證

改動前先記下基準，之後每個階段都比對：

- 全部單元測試。
- 16 場機器人比賽的輸出、最終 hash 與所有 `.nbrec` 的位元組；新程式重播舊紀錄。
- `nb_sim` 四種變異的 `results.jsonl`。
- 三段 `--demo` 影片的每一幀像素與聲音，加上四張截圖。

新增測試 `tests/architecture/test_module_dependencies.cpp`：掃描原始碼的 include，檢查層的方向、模組沒有循環、模擬層的模組順序、SDL 只出現在允許的地方。`test_simulation_startup.cpp` 則固定系統的名稱與順序。

## 代價

- 既有分支會遇到搬移造成的衝突（兩條本機分支原本就已和 `main` 衝突）。
- 原本在匿名 namespace 的小函式跨檔共用後要放進內部標頭（`rig/rig_util.hpp`、`bot/bot_think.hpp` 等），名稱也要避免重複。
