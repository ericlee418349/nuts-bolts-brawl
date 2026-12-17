# 架構

本文件描述目前（M0–M6）的實際架構，依里程碑分節。為什麼這樣做見[決策紀錄](adr/README.md)；完整設計見
[設計規格](superpowers/specs/2026-12-11-cpp-remake-design.md)，效能數字見 [benchmarks.md](benchmarks.md)，
撰寫規範見 [coding-standards.md](coding-standards.md)。

## 一張圖看懂

```mermaid
flowchart LR
    subgraph frame["每個繪製幀"]
        dev["鍵盤 / 手把 / 觸控"] --> inw["輸入 World<br/>→ 玩家的 InputFrame"]
        mouse["滑鼠點擊 / 快捷鍵"] --> zones["ClickZones<br/>→ MatchRequest"]
        assets["assets/*.json"] --> aw["資料檔 World<br/>（熱重載）"]
    end
    subgraph tick["固定 60 Hz"]
        mf["比賽 World（MatchFlow）<br/>階段表：組裝 → 項目 → 結果 → 市集 → 頒獎"]
        bots["機器人<br/>ThinkBot → InputFrame"]
        arena["模擬 World（Arena）<br/>ECS + Box2D，唯一算 hash 的 World"]
        log["InputLog<br/>（逐 tick 重播）"]
    end
    inw --> mf
    zones --> mf
    bots --> mf
    aw -- "比賽開始時複製 Tuning" --> mf
    mf -- "InputFrame × 4" --> arena
    arena --> log
    arena -- "唯讀" --> view["畫面 World（ArenaView）<br/>分身 + 內插 → SDL3"]
    aw -- "主題（隨時）" --> view
    subgraph tools["命令列工具（無畫面）"]
        posim["nb_sim<br/>每執行緒一個 Arena"] --> report["balance_report<br/>→ docs/balance/*.md"]
    end
    posim -. "同一個 Arena 與機器人" .-> arena
```

- 模擬 World 不知道畫面、裝置或檔案的存在：它只吃 `InputFrame` 和開場時的 `Tuning`，所以同一份程式碼可以開視窗玩、無畫面跑 CI、在 8 個執行緒上批次模擬，也能逐 tick 重播。
- 機器人和玩家都只產生 `InputFrame`，在比賽 World 合流；鬼魂也用同一條路（[ADR 0008](adr/0008-ghosts-in-the-simulation.md)）。
- 人坐前面的座位（一個人時是 1 號位；多人時 1P 用鍵盤滑鼠、2P–4P 用手把，[ADR 0014](adr/0014-local-multiplayer.md)），電腦坐其他位置（[ADR 0009](adr/0009-single-player.md)）。滑鼠點的是畫面上的按鈕，不是模擬的輸入：點擊變成一個 `MatchRequest` 實體，下一個 tick 由當時的階段處理，只會改到藍圖、準備好與市集，項目開始後就沒有作用，所以輸入紀錄不必記錄它。

### 比賽階段

```mermaid
stateDiagram-v2
    [*] --> Lobby
    Lobby --> Build: 同一個 tick（只重設分數與座位）
    Build --> Countdown: 準備好或時間到
    Countdown --> Play
    Play --> Outro: 項目結束
    Outro --> Highlight
    Highlight --> Results: 播完或按 Enter（沒有人在看就同一個 tick）
    Results --> Market: 還有項目
    Results --> Awards: 最後一個項目
    Market --> Build
    Awards --> Final
    Final --> Lobby: 再玩一次
```

每個狀態是 `UpdateMatchPhaseSystem.cpp` 裡 `PHASES` 表的一列 `{enter, tick, exit}`，函式在 `game/Flow/Match/Phases/`，一個階段一個檔（[ADR 0005](adr/0005-phase-and-rule-tables.md)）。

## 分層與模組

相依只能往下（[ADR 0016](adr/0016-layered-modules.md)）。每一層是一個 CMake target，沒有連結某一層就找不到它的標頭；`tests/Architecture` 另外檢查同一層內的模組沒有循環、SDL 只出現在允許的地方。

| 層 | target | 內容 | include 的寫法 |
|---|---|---|---|
| `engine/` | `nuts_bolts_engine` | Core、Ecs、Input、Asset、Physics；不認識遊戲，也沒有 SDL | `"Ecs/World.hpp"` |
| `engine/Platform/` | `nuts_bolts_platform` | SDL 的視窗與輸入裝置 | `"Platform/Window.hpp"` |
| `game/Data/` | `nuts_bolts_data` | 數值（tuning）、零件目錄、藍圖與原型機體、主題 | `"Tuning/Tuning.hpp"` |
| `game/Simulation/` | `nuts_bolts_simulation` | 一個 tick 裡發生的事：機體、項目、鬼魂、機器人、重播紀錄 | `"Rig/RigComponents.hpp"` |
| `game/Flow/` | `nuts_bolts_flow` | 建造台與比賽階段 | `"Match/MatchFlow.hpp"` |
| `game/Batch/` | `nuts_bolts_batch` | 批次試驗與平衡指標；`nb_sim` 和 `balance_report` 只連到這裡，不需要 SDL | `"Batch/Trial.hpp"` |
| `game/Fx/` | `nuts_bolts_fx` | 音效、打擊感、垃圾話（FX World） | `"Fx/FxContext.hpp"` |
| `game/View/` | `nuts_bolts_view` | 畫面 World 與所有繪圖 | `"View/Craft.hpp"` |
| `game/App/` | `nuts_bolts_app` | 視窗迴圈、命令列模式、截圖錄影、資料檔的載入 | `"App/AppConfig.hpp"` |
| `game/main.cpp` | `nuts_bolts` | 只解析命令列 | |

資料夾、檔案、函式與常數的寫法見[命名表](coding-standards.md#51-命名與格式)。專案前綴一律用全名 `nuts_bolts`（namespace `nuts_bolts::`、巨集 `NUTS_BOLTS_*`、CMake target `nuts_bolts_*`），不用縮寫，讓第一次看程式碼的人不需要對照表。`u8`、`f32` 這類基本型別別名維持簡寫。

```mermaid
graph TD
    main["nuts_bolts（main.cpp）"] --> app
    app["App<br/>視窗迴圈、命令列"] --> view
    app --> platform["Platform<br/>SDL 視窗與裝置"]
    view["View<br/>繪圖"] --> fx["Fx<br/>音效、打擊感"]
    fx --> flow["Flow<br/>Bench、Match"]
    tools["tools/<br/>nb_sim、balance_report"] --> batch["Batch<br/>試驗與平衡指標"]
    batch --> flow
    flow --> simulation["Simulation<br/>（下圖）"]
    simulation --> data["Data<br/>Tuning、Parts、Blueprint"]
    data --> engine["engine<br/>Core、Ecs、Input、Asset、Physics"]
    platform --> engine
    bench["bench/"] --> engine
    view --> sdl["SDL3"]
    platform --> sdl
    engine --> box2d["Box2D"]
    engine --> json["nlohmann/json"]
```

`tests/` 連結 `nuts_bolts_app` 與 `nuts_bolts_batch`，所以每一層都測得到。`engine/` 內部：`Ecs` 只依賴 `Core`；`Input`、`Asset`、`Physics` 建在 `Ecs` 之上、互不依賴。

### 模擬層的模組

```mermaid
graph LR
    level["Level<br/>場地方塊"] --> rig["Rig<br/>機體"] --> contest["Contest<br/>項目、鬼魂"]
    contest --> replay["Replay<br/>輸入紀錄、狀態 hash"] --> arena
    contest --> arena["Arena<br/>組成一個場地"] --> sandbox["Sandbox<br/>試走道"]
    contest --> bot["Bot<br/>機器人"]
```

箭頭是「被誰使用」。`Arena/` 以前的模組只操作 `ecs::World`，不知道有 `Arena` 這個類別；`Arena/` 是把它們組起來的傘層：

- `Arena/SimulationStartup.cpp` 是**一個 tick 的完整清單**：所有元件的註冊順序，以及每個系統屬於哪個階段、排第幾。模組只提供系統函式，不會自己註冊。改動順序會改變每一個 hash，所以 `SimulationStartupTests.cpp` 把名稱與順序都寫死。
- `Arena/ContestArena.hpp` 建立項目場地、開始計時、排名；`Arena/ReplayArena.hpp` 掛上輸入紀錄與重跑紀錄。
- `Replay/StateHash.cpp` 依固定順序呼叫 `HashContestState` 和 `HashRigState`，每個模組自己決定哪些狀態算進 hash。

模組裡的放法：元件在 `<模組>Components.hpp`，系統一個一檔放 `Systems/`（檔名就是系統名），宣告集中在 `<模組>Systems.hpp`；項目的規則一項一檔放 `Contest/Rules/`，比賽階段一階段一檔放 `Match/Phases/`。

| 要加什麼 | 改哪裡 |
|---|---|
| 機體的新系統 | `Rig/Systems/` 加一檔、`RigSystems.hpp` 加宣告、`SimulationStartup.cpp` 加一行 |
| 新項目 | `Contest/Rules/` 加一檔、`ContestRuleTable.hpp` 與 `ContestRules.cpp` 的表各加一行、`ContestType` 加一個值 |
| 新的比賽階段 | `Match/Phases/` 加一檔、`MatchPhases.hpp` 加宣告、`UpdateMatchPhaseSystem.cpp` 的 `PHASES` 加一列 |
| 新的場地事件 | `RigEvents.hpp` 或 `ContestEvents.hpp` 加一個型別並註冊、`Arena/GameEvents.hpp` 的 `GameEvent` 加一項；`FxContext.cpp` 沒有處理它就編譯不過 |
| 比賽要用場地事件 | `Match/ArenaEventReaders.cpp` 加一個讀取函式與清單裡的一行 |

## 輸入

規格 2.2 要求模擬只讀 `InputFrame`。實作分三層，越下層越容易測試：

- `Core/InputFrame.hpp`：`InputFrame`（4 bytes：`moveX`、`moveY` 為 −127～127，+y 向上；`buttons` 為跳、撿、動作 1–4 的位元），以及 `IsHeld`、`IsJustPressed`、`MergeInputFrames` 等工具函式。放在 `Core/` 是因為 `Ecs/` 的 `TickContext` 要帶著它（`TickContext::inputs` 是每位玩家一個 frame 的 `std::span`，`ctx.GetInput(p)` 對不存在的玩家回傳空 frame）。
- 輸入本身也是 ECS：遊戲另開一個**輸入 World**（客戶端專用，不參與模擬），裝置、手指與玩家都是實體，邏輯都是 system，與模擬 World 共用同一套 `World` / `Scheduler`。
  - 元件（`Input/InputComponents.hpp`）：`LocalPlayer` + `PlayerInputState` 是一位本機玩家；`KeyboardBinding{scheme}`、`GamepadBinding{slot}`、`TouchBinding`（標籤）決定他吃哪些裝置，換綁定就是 add / remove 元件。`GamepadDevice` 是一支已連線的手把，`Finger` 是一根正在觸碰螢幕的手指，`TouchStick` 與 `TouchButton` 是畫面上的虛擬搖桿與 6 顆按鈕。
  - 觸控 system（`Input/TouchSystems.*`，不依賴 SDL）：`UpdateTouchStickSystem` 讓左側 45% 區域第一根新落下的手指認領浮動搖桿，基準點是落點，偏移 / 半徑換算成移動軸（15% 死區、超出半徑則截斷）；`UpdateTouchButtonSystem` 在任一非搖桿手指落在圈內（容許 1.2 倍半徑）時按住該按鈕，滑到別顆按鈕上就換成那顆；`MergeTouchInputSystem` 把結果併入有 `TouchBinding` 的玩家。手指最多 10 根，archetype chunk 預熱後不再配置記憶體（有測試）。版面以高度 720 設計，依螢幕高度等比縮放。
  - 裝置 system（`Platform/InputDevices.*`）：`HandleInputEvent` 把 SDL 事件變成實體（手把插拔 → `GamepadDevice`，手指 → `Finger`）；`MergeKeyboardInputSystem`、`MergeGamepadInputSystem` 每幀讀狀態併入綁定的玩家。同一位玩家的多個裝置用 `MergeInputFrames` 合併（按鈕 OR，軸取絕對值大的）。鍵盤 3 組配置、手把依連線順序佔用 slot 0–3，觸控預設綁 P1。鍵盤與手把的對應是純函式（`ReadKeyboardFrame`、`ReadGamepadFrame`），測試不需要真的裝置。
  - `AddInputSystems` 依序註冊 `ClearPlayerInput` → `MergeKeyboardInput` → `MergeGamepadInput` → `UpdateTouchStick` → `UpdateTouchButton` → `MergeTouchInput`，全在 `Phase::Input`。每個繪製幀跑一次輸入 World，`CollectInputFrames` 取出每位玩家的 `InputFrame` 交給模擬。
- 模擬端：受玩家控制的實體掛 `input::PlayerInput{player, current, previous}`，`ReadPlayerInputSystem`（`Phase::Input`）每 tick 從 `TickContext::inputs` 填入。玩法 system 只讀這個元件，按下瞬間用 `IsJustPressed(current, previous, …)` 判斷。兩個 World 分開，所以錄影與重播只需要 `InputFrame` 序列，與裝置無關。
- `Window` 開啟 SDL 的 logical presentation（1280×720，等比加黑邊），`PumpEvents` 先用 `SDL_ConvertEventToRenderCoordinates` 把手指座標換成繪圖座標，再交給 `HandleInputEvent`。因此觸控版面、繪圖與命中判定在任何解析度的手機上都用同一套座標。
- 視窗失焦或 App 進入背景時清空所有手指，因為對應的手指抬起事件可能永遠不會送達。

## 五個 World

遊戲同時跑五個 `World`，共用同一套 `World` / `Scheduler`（`Scheduler` 接受任何 `enum class : u8` 且有 `Count` 成員的階段列舉，所以每個 World 有自己的階段）：

| World | 階段 | 跑的頻率 | 內容 |
|---|---|---|---|
| 模擬 | `Phase`：Input → PreSim → Physics → PostSim → Rules → Record | 固定 60 Hz | 遊戲狀態；唯一參與確定性 hash 與重播的 World |
| 輸入 | `Phase::Input` | 每個繪製幀 | 裝置、手指、本機玩家（見下一節） |
| 畫面 | `ArenaViewPhase::Sync`，之後依序繪製 | 每個繪製幀 | 模擬實體的「畫面分身」與前後兩個姿勢、攝影機 |
| 資料檔 | `AssetPhase`：Watch → Parse | 每個繪製幀（每 30 幀才真的查一次檔案） | 每個資料檔一個實體 |
| FX | `FxPhase`：Banter → Music → Voices → Juice → Mix | 每個繪製幀，在步進之後 | 聲音請求與正在播的聲音、音樂、頓格與震動、電腦的垃圾話（[ADR 0011](adr/0011-sound-and-hit-feel.md)、[0012](adr/0012-bot-personas-and-banter.md)） |

每個 `Arena` 的模擬 World 旁邊另有一個**事件 World**，只裝這個 tick 發生的事，沒有自己的階段與系統。

### 事件與請求

事件和請求都是只活一個 tick 的實體（[ADR 0018](adr/0018-events-as-entities.md)）：

- **事件說發生了什麼。** 每種事件有自己的型別：機體的在 `Rig/RigEvents.hpp`（`BreakEvent`、`RigHitEvent`…），項目的在 `Contest/ContestEvents.hpp`（`FallEvent`、`FinishEvent`…），Box2D 的撞擊是 `physics::HitEvent`。系統用 `ecs::SendEvent(world, event)` 送出，讀取的人用 `ecs::ForEachEvent<FallEvent, BreakEvent>(world, fn)` 只拿需要的種類，順序就是發生的順序。
- **事件不放在模擬 World。** 它們送出時系統常常正在走訪模擬 World，不能新增實體；分開放也保證事件不會占用模擬的實體編號、改變遍歷順序或 hash。
- **存活時間。** `BeginTickSystem` 在每個 tick 開頭刪掉上一個 tick 的事件，`StepPhysicsSystem` 在每次推進物理前刪掉上一次的 `HitEvent`，所以 `Arena::Step` 之後還讀得到。一個 tick 最多留 256 個遊戲事件，多的丟掉；`RigHitEvent` 只用到一半，不會擠掉其他事件。
- **要留更久的人自己保存。** 畫面一幀可能跑好幾個 tick，所以比賽把事件複製進 `SoundFeed`、`MatchFeed` 等環形緩衝。保存時用 `std::variant`（`GameEvent` 是全部種類），讀取用 `std::visit`，漏掉一種就編譯不過。
- **請求說想要什麼。** 點擊變成比賽 World 裡的 `MatchRequest`，由當時的階段處理，tick 結束時刪掉。

### 模擬與畫面分開

模擬 World 不知道畫面存在：沒有顏色、半徑、圖層這類元件；`nuts_bolts_simulation` 沒有連結畫面或 SDL，想 include 也找不到。畫面 World（`game/View/ArenaView.*`）用唯讀指標看模擬 World：

- `ArenaViewSource{arena, syncedTick}` 是畫面 World 的單例。`SyncArenaViewSystem` 依模擬裡有 `RigidBody` 與 `Pose` 的實體，建立或刪除畫面分身（`MirrorOf{id}`）。模擬 tick 前進時，它把姿勢推進 `PoseSnapshot{previous, current}`，同一個 tick 不重複推。索引被回收時會重建分身，所以新物體不會接著舊物體的姿勢內插。
- 繪製時用固定步長時脈的 alpha 在前後兩個姿勢之間內插（`LerpPose`），依 `DRAW_ORDER` 分層畫成紙箱與貼紙。`ArenaCamera` 負責世界座標到螢幕座標（y 軸向上翻成向下）。
- 撞擊星星、「你」的標記、HUD 只讀比賽的 `EffectFeed`、`MatchFeed` 與模擬狀態，不寫回去。FX World 同樣只讀 `SoundFeed` 與比賽階段；它的頓格只讓視窗迴圈少跑幾幀的 tick，不改任何 tick 的內容。
- 好處：模擬可以無畫面執行與重播（`--headless-ticks`、`nb_sim`）；畫面可以隨意加特效而不影響 hash。

## 資料檔（asset）

可調整的數值放在 `assets/*.json`，遊戲執行中修改存檔就會套用，不需要重新編譯：

- 每個資料檔是資料檔 World 裡的一個實體：`AssetFile{path, modified}` 記錄路徑與修改時間，`AssetText{text, version}` 是讀到的原文，`AssetParsed{version}` 記錄已解析到哪一版，`T` 本身（例如 `Theme`、`TuningAsset`）是解析後的值，解析失敗時多掛一個 `AssetError{message}`。
- `PollAssetFilesSystem`（Watch）每 N 幀比對一次修改時間，有變就讀檔、`version + 1`。`ParseChangedAssets<T>`（Parse）把新版本交給該資料檔的解析函式：成功就取代舊值；失敗（JSON 語法錯、欄位型別錯、數值不合理）就**保留上一次成功的值**並印出錯誤，所以存檔存到一半不會讓遊戲壞掉。檔案不存在時使用程式內建的預設值。
- 使用方不直接讀檔，而是保存資料檔實體的 handle，比對 `AssetParsed.version` 決定要不要重新套用。例如 `GameScreen` 記住上次套用的 `Tuning` 版本，變了才把新數值交給比賽，下一回合生效。
- 解析工具（`Asset/JsonFields.*`）：欄位都是選填，沒寫就用預設值；顏色用 `"#rrggbb"` 或 `"#rrggbbaa"`；錯誤訊息帶完整欄位路徑（如 `players.colors[2]`）；允許 `//` 註解。
- **規則：只影響畫面的資料檔（顏色、大小、特效）可以隨時熱重載；會影響模擬的資料檔（零件數值、關卡）只在比賽開始時讀取**，否則同一場比賽的重播會因為中途改了數值而對不上。
- 資料夾位置依序找：`--assets DIR`、原始碼樹裡的 `assets/`（開發時直接改版控裡的檔案）、執行檔旁的 `assets/`（建置時會複製過去；iOS 放在 app bundle 的 `Resources/assets`）。

## 物理、零件與機體（M1）

模擬 World 的資料流（每 tick，依 Scheduler 階段）：

```
InputFrame ──▶ Input:   BeginTick、ReadPlayerInput（PlayerInput{current, previous}）
               PreSim:  UpdateRigGrounded → MoveRig（推、跳、自動扶正）→ DrivePart（4 鍵巨集 → 馬達 / 推力 / 夾爪）
                        → ApplyHornBlast → ApplyMagnetPull → [MoveHazard → MoveSumoLip → ApplyWind]
               Physics: StepPhysics（Box2D 60 Hz × 4 子步）→ SyncPose（Pose）
               PostSim: AccumulateHit → UpdateGrip → UpdateSuction → UpdateTape → BreakPart → AttachDebris
                        → EnforceBodyLimits
               Rules:   [EvaluateContestRules → UpdateContestantLife → UpdateGhost → UpdateContestClock]
               Record:  [RecordInput]
```

方括號裡的只有項目的場地才跑（`ApplyWind` 只在強風變異時，`RecordInput` 只在有紀錄時）；建造台的試走道只跑機體系統。順序寫在 `Arena/SimulationStartup.cpp`。

- **Box2D 只是儲存體。** 物理世界的擁有者是 `PhysicsWorldOwner`（RAII、只能移動），ECS 裡的 `PhysicsWorld` 單例只存 id 與設定。每個剛體實體有 `RigidBody{b2BodyId}` 與 `Pose`；Box2D 的 userData 存回 Entity，接觸事件因此能直接換成實體。睡眠關閉、`workerCount = 1`，確定性由 `ComputeStateHash()`（Pose 加上 `b2World_GetStateHash`）檢查。
- **藍圖是扁平陣列。** `Blueprint{PartNode[16], count}`，父節點索引一定比自己小，所以組裝是一次往前掃，整份藍圖可以直接 memcpy（之後的重播檔案用）。編輯都是純函式（`AddPart`、`RemoveSubtree`、`GraftSubtree`、`ReplacePart`、`CycleBinding`），測試不需要物理。
- **零件 = 實體。** 核心實體帶 `Rig`、`RigDesign`、`PlayerInput`；每個零件一個實體，帶 `RigPart{owner, parent, node}`、`PartJoint`、`PartStress`，依種類多掛 `Thruster` 或 `Grip`。驅動方式是封閉集合（`DriveType`），在 `DrivePartSystem` 用 switch 分派，不用虛擬函式。
- **斷裂。** 關節應力 = 約束力 × dt ÷（較重一側質量 × breakDv）；撞擊應力 = 縮放後的接觸衝量 ÷（質量 × hitDv）。每個機體每 tick 最多斷最受力的一個零件；斷下的子樹變成 `DebrisCluster`（帶自己的藍圖），按住「撿」靠近就用 `GraftSubtree` 接回原機體。
- **建造台是另一個 World。** `BuildBench` 的每位玩家是一個實體：`BenchPlayer`（設計、選取的插槽、預算、訊息）與 `BenchSandbox`（自己的 `Arena` 與機體）。`SimulateBenchSystem` 在設計變了、按了「重來」或機體掉出世界時重建機體，再用玩家當下的輸入推進各自的試走道，所以改裝和試走不用切換。試走道和比賽用同一個 `Arena`。
- **改裝只用指令。** 滑鼠點擊變成 `BenchCommand`（選插槽、選零件、切某個鍵的綁定、拆掉、重來），由 `ApplyBenchCommand` 套用；新零件的預設按鍵由 `SuggestKey` 決定（輪子用 1，其他用 2–4 裡還沒人用的）。全部經過同一個 `CommitDesign`（預算、零件數上限、訊息）。`GetBenchStep` 由選取狀態算出畫面上的步驟（選位置 → 挑零件 → 設按鍵）。鍵盤與手把只負責開（[ADR 0010](adr/0010-workshop-style-and-build-flow.md)）。
- **畫面。** 每個畫面是一個 `ArenaView`（畫面 World）：同步系統為每個有 `Pose` 的模擬剛體建立分身（`MirrorOf`、`PoseSnapshot{previous, current}`、`BodyVisual`），繪製時在兩個快照之間內插位置與角度，形狀直接讀 Box2D 的 shape（唯讀）。組裝台（`BenchPane`）左邊的設計圖是 `RigPreview`：畫面自己的一個無重力小 Arena，只放一台靜止的機體給人點；右邊是試走道的 `ArenaView`。插槽、零件列、按鍵、拆除、重來、準備好都是同時畫出並登記一個 `ClickZone` 的按鈕。手作風格的紙片、膠帶、貼紙在 `View/Craft`，給人看的中文在 `View/Labels`，字由 `View/Font`（stb_truetype）畫。
- **數值。** 全部在 `Tuning`（每個欄位都是 f32，由 `VisitTuning` 一次處理讀檔、覆寫、印出與 hash）。`Arena` 建立時複製一份，之後模擬只讀這份，所以改 `tuning.json` 只影響下一個試駕場或下一場比賽。

## 比賽流程（M2）

```
MatchFlow World（單例：MatchState、MatchStage、MatchSettings、MatchFrames、MatchFeed；每位玩家一個 MatchPlayer 實體）
  Think: WriteBotFramesSystem     機器人讀比賽中的 Arena，寫進 MatchFrames
  Flow:  UpdateMatchPhaseSystem   PHASES[phase].tick → 需要時 exit / enter 換階段
            Brief      → 項目卡與範本（只有電腦時同一個 tick 就經過）
            Build      → BuildBench（每人一個試走道；有人在玩時等他按準備好）
            Countdown / Play / Outro → Arena（項目的 World）
```

- **階段是一張表。** `PHASES[MatchPhase]` 是 `{name, enter, tick, exit}` 的函式指標，沒有 State 類別階層。tick 只設定 `MatchState::nextPhase`，系統在 tick 之後統一做 exit → enter，所以換階段只發生在一個地方。
- **項目也是一張表。** `ContestRules{name, intro, build, spawnPoint, spawnRoom, respawnPoint, tick, onFall, isOver, isAhead, describe}`，五個項目共用同一套系統（`MoveHazardSystem`、`EvaluateContestRulesSystem`、`UpdateContestantLifeSystem`、`UpdateContestClockSystem`），差異只在表格裡的函式與 `levels` 數值。`RankContest` 依項目的 `isAhead` 排出順序，同分時用玩家編號決定先後（保證確定性），但兩人共用同一個名次。
- **項目的狀態都是元件。** `Contestant`（設計、生命、進度、擊倒數、進球）跟著玩家走，機體掉落重生時不變；危險物是帶 `KinematicPath` 的運動學剛體；擂台與皇冠搶奪各有一個單例（`RingState`、`HeistState`）。所有 Arena 都註冊這些元件，元件 ID 因此不受「哪個 Arena 先建立」影響。
- **機器人和玩家走同一條路。** `ThinkBot` 只讀 Arena、輸出 `InputFrame`，和鍵盤輸入在 `MatchFrames` 合流，所以重播（M3）只要錄 `InputFrame`。
- **項目卡與範本。** `CreateBriefOptions` 依項目從原型機體挑三台範本（第一回合）或「我的機體」加兩台範本（之後的回合），只留買得起的；`Choose` 選卡、`Ready` 把選的設計放上組裝台再進 `Build`。組裝時限 0 代表不限時，等玩家按準備好。
- **畫面只讀比賽。** `MatchView` 依階段畫項目卡（`BriefView`）、玩家的組裝台（`BenchPane`，全螢幕）、項目（`ArenaView` 加上 HUD 與撞擊星星）、結果、市集、頒獎與總結算；階段改變時 `Transition` 用一張牛皮紙蓋住再滑開。擊倒、完賽、進球由比賽寫進 `MatchFeed` 環形緩衝（每筆有遞增的序號），畫面記住看過的序號，所以一幀跑好幾個 tick 也不會漏掉橫幅。
- **場地事件的讀者。** `TickPlay` 推進場地後呼叫 `ReadArenaEvents`，依清單執行每個讀取函式，各自只拿需要的[事件型別](#事件與請求)：精彩時刻、音效、零件統計、頒獎統計、公告、撞擊特效、行進距離。每個函式只寫自己的那份資料，彼此不讀對方的結果，場地只被讀取。
- **點擊回到比賽的路。** 畫面每幀重建 `ClickZones`（矩形 + 左鍵的請求 + 可選的右鍵請求），所以能點的永遠是畫面上看得到的東西。主程式在處理事件後、推進模擬前，用上一幀的區域把點擊換成 `MatchRequest`，交給 `MatchFlow::PushRequest` 生成實體；Enter、Delete、左右方向鍵與手把的 Start 是同一批請求的快捷鍵。請求在每個 tick 結束時刪掉，不屬於當時階段的直接作廢；同一個 tick 最多 8 個。
- **無頭比賽。** `RunHeadlessMatch` 跑完整場機器人比賽，回傳分數與每個項目結束時 Arena 狀態 hash 的組合；`--headless-match SEED` 印出來，同一個種子永遠得到相同結果。

## 確定性與重播（M3）

```
項目 Arena 的 Record 階段（只有比賽的項目會掛上，建造台的試駕場不會）
  RecordInput   InputLog：每 tick 四個座位的 InputFrame + 狀態 hash（開始前預留空間）
```

- **重播就是重跑。** 輸入紀錄：`ContestSetup`（項目、人數、藍圖、種子）＋ 當時的 `Tuning` ＋ 每 tick 的輸入，`VerifyInputLog` 重建同一個 Arena 再跑一次，逐 tick 比對 hash，回報第一個不一致的 tick；`--replay` 開視窗看重跑。M3 另有一層 20 Hz 的快照環形緩衝給賽後的精彩片段投票用，單人版連同投票一起移除了（[ADR 0009](adr/0009-single-player.md)）。
- **紀錄檔（.nbrec）。** `"NBREC"`、版本、ContestSetup、Tuning（依 `VisitTuning` 的順序寫出每個欄位，再附上 `HashTuning`）、開始的 tick、每 tick 的輸入與 hash。讀檔時檢查版本、長度、藍圖合法性與數值 hash，任何一項不對就回報錯誤，不會讀超出範圍。欄位數不同的紀錄會被明確拒絕，所以 `Tuning` 不論新增、拿掉或調換欄位，舊紀錄都讀不進來；改動欄位時一併升版本，錯誤訊息才會是「版本不同」而不是「欄位不同」（版本 4 拿掉了重播與投票的數值）。讀檔的 tick 上限取「60 Hz 半小時」和「這份紀錄自己的 Tuning 一個項目最多錄幾 tick」兩者較大的，合法但極端的 Tuning（高 tick 頻率、很長的項目）錄下的檔案也讀得回來。
- **不在比賽中配置記憶體。** 輸入紀錄在掛上時一次配置好，滿了就標記 `isTruncated` 並停止。測試以「這個 tick 有沒有讓 World 長大」區分暖機：archetype、chunk、實體槽位或查詢快取的新增都算暖機，其餘的 tick 必須 0 次配置。
- **外觀在模擬端描述。** `DescribeBody` 與 `CaptureShapes`（`View/BodyVisual`）把剛體的種類、顏色與形狀整理成 `BodyVisual` / `ShapeDesc`，`DrawBody` 依這些資料畫圖。

## 批次模擬與平衡報告（M4）

- **一場試驗 = 一個 Arena。** `RunTrial` 建立項目 Arena、讓四個機器人開到結束（或時間上限），邊跑邊記每個座位的指標；不經過比賽狀態機，所以可以單獨測試。整場比賽的資料則用既有的 `RunHeadlessMatch`。
- **平行化只在最外層。** `nb_sim` 把試驗清單交給 N 個執行緒，每個執行緒自己建 World，彼此只共用唯讀的 Tuning 和原型庫；結果寫進依編號排好的陣列，最後一次寫出，所以輸出與執行緒數無關。唯一的共用狀態是 Box2D 的全域世界表，建立與銷毀世界時要上鎖（`PhysicsSystems.cpp`），step 不用。
- **可疑場次不先錄影。** 錄輸入紀錄要預留記憶體；因為模擬是確定的，只有被標成可疑的場次才帶著紀錄重跑一次再存檔，結果與第一次相同。
- **指標與呈現分開。** `ComputeMetrics` 只吃 JSON 行、輸出數字（樣本數 0 代表無資料），`RenderReport` 才負責 Markdown 與目標比對，所以兩者都能用手算的小資料測試。

## 精簡內容切片（M5）

- **新零件只是目錄多兩列。** 幾何放 `PartCatalog.cpp`，數值放 `Tuning::parts`，行為是 `DrivePartSystem` 的兩個新 `DriveType`（`Punch`、`Buoyant`）。氣球沿用噴射器的 `Thruster` 元件存空氣量；手套多一個 `Punch` 元件記出拳時間與「這一拳已經打中」。
- **相撲沿用擂台的規則函式**（`LoseLife`、`IsLastStanding`、`HasSurvivedLonger`），只換場地與命數：規則表的設計讓新項目大多是組合既有函式。相撲台和擂台一樣會縮（`SumoState` 記目前寬度，`TickSumo` 重建地板形狀並把兩條擋條移進來）。
- **出生不重疊。** 每個項目的 `spawnRoom` 給出生範圍；建場時依每台機體所有剛體的實際寬度，把重疊的機體往兩邊推開（保留左右順序、留 0.3 公尺），超出範圍的再推回來。
- **變異是 `ContestSetup` 的一部分**，所以輸入紀錄能重播（紀錄格式因此升到版本 2）。比賽替每個項目擲一次骰，種子來自比賽種子與回合。
- **市集與頒獎是比賽狀態機的兩列。** 打折用「優惠券」表示：組裝時第一個該種零件打折，組裝結束時把省下的錢加進預算，之後的回合照原價算也不會超支。頒獎的統計（斷肢、摔落、擊倒、滯空、鬼魂丟的次數）在比賽過程中從每 tick 的事件與 `Contestant` 累計：滯空時間由 `UpdateContestantLifeSystem` 依機體是否著地計算（落地時超過 1.2 秒才算一次飛行），擊倒數在任何項目裡「被打後不久掉下去」就記給出手的人。最佳配角是「沒贏過項目、擊倒最多」的人。
- **鬼魂在模擬 World 裡。** 鬼魂的位置用座位的輸入移動，所以輸入紀錄會自動包含鬼魂的行為，重播結果相同；丟出的干擾物是普通的物理物體，最多 6 個，超過時最舊的消失。鬼魂本身不是物理物體，畫面直接讀 `Ghost` 元件畫在剛體上面。

## 項目的結束點

- **結束是模擬狀態，不是比賽流程的判斷。** `UpdateContestClockSystem` 在時間到（`GetContestTimeLimit`：項目時長，或第一個人到終點後再給 `finishRush` 秒）或規則的 `isOver` 成立時把 `ContestClock.isEnded` 設為 1。之後規則不再計分、摔落不扣命也不記錄、鬼魂停手；比賽流程（Outro）、`RunTrial`、重播都讀同一個旗標，所以三者對「何時結束」不會有不同答案。
- **狀態 hash 包含規則狀態**（`ContestClock`、每個 `Contestant`、鬼魂、擂台與皇冠的狀態），不只物理；輸入紀錄因此升到版本 3。
- **同分同名次。** `RankContest` 依規則的 `isAhead` 排序，相鄰兩人誰都不在前面就共用較好的名次（`Ranking::place`），積分與結果畫面都用名次。
- **數值檔有範圍。** `ParseTuning` 拒絕未知的鍵與非有限值，`ValidateTuning` 檢查每個欄位的範圍；輸入紀錄載入時也會檢查。遊戲中熱重載的數值存在 `MatchSettings::pendingTuning`，下一回合組裝時才生效，進行中的項目不受影響。

## 作品集包裝（M6）

- `--profile-match SEED`：無畫面打完整場機器人比賽，逐 tick 計時並依系統分攤；數字在 [performance.md](performance.md)。
- `--bots-only --record DIR --frame N --frames M`：從第 N 幀開始把比賽畫面存成 BMP（一個 tick 一幀，與機器速度無關），展示影片就是用它加 ffmpeg 做的。
- 決策紀錄在 [adr/](adr/README.md)，延後的內容在 [backlog.md](backlog.md)。

## 記憶體規則

全專案共通，面試時可以直接講（來自規格 2.3）：

1. **比賽進行中，模擬的 `Scheduler::Tick` 不配置堆積記憶體（暖機之後的穩定狀態）。** 用自訂的全域 `operator new` 計數器，在測試中驗證：暖機後反覆 `SpawnWith`／`Destroy`、在既有 archetype 之間 add/remove、`CommandBuffer` 的 record/flush 與 `Scheduler::Tick` 都是 0 次配置。第一次出現的 archetype、chunk、sparse 分頁或 buffer 容量仍會配置（屬於暖機）。
2. **擁有權只用 `std::unique_ptr` 或值語意。** 借用用參考、`std::span`，或 handle。
3. **跨幀參照一律用 handle，不能保存元件指標**，因為 archetype 搬移和 swap-remove 都會移動元件。
4. **遍歷容器時不能刪除元素**：刪除一律延後到 `CommandBuffer`，在 tick 結束時統一執行。
5. **模擬程式碼不用 `std::unordered_map` 的遍歷順序，也不用指標位址排序。**
6. **編譯設定不開 `-ffast-math` 或 `/fp:fast`**，避免浮點結果在不同建置之間不一致。實作上 MSVC 明確使用 `/fp:precise`，Clang/GCC 使用 `-ffp-contract=off`（禁止 FMA 合併，否則同一個運算式在不同硬體／編譯器可能得到不同的位元結果）。

確定性的兩道檢查：`headless_determinism` ctest 以固定種子跑 `nuts_bolts --headless-ticks 600` 並比對重複執行的狀態 hash；`nuts_bolts_bench` 在計時之前先驗證三種實作的結果 hash 完全一致。

## ECS 注意事項

ECS 的設計見規格 2.4（archetype + 16 KiB chunk 的 SoA 儲存，加上 `Storage::Sparse` 的 sparse-set 元件）。使用時必須記得：

- **結構變更會讓元件指標失效。** 加上／拿掉 Table 元件會把整列資料搬到另一個 archetype，建立與刪除 entity 也會移動 chunk 內的資料。因此元件指標、參考或 `std::span` 不能跨過任何一次結構變更（包括 `CommandBuffer` 的套用）；需要長期參照時保存 `Entity` handle，用的時候再查。遍歷期間的結構變更一律寫進 `CommandBuffer`，在 `Scheduler::Tick` 全部系統執行完後依寫入順序套用。唯一的例外是 `CommandBuffer::Spawn()`：它會**立即**在空 archetype 建立 entity（查詢不會走訪空 archetype，所以遍歷中也安全），只有它的元件 add 是延後的；如果之後 `Clear()` 或 flush 中途丟出例外，這個 entity 會留下來、沒有任何元件。
- **元件的儲存方式用型別內的 trait 宣告。** 在元件型別裡寫 `static constexpr nuts_bolts::ecs::Storage STORAGE = nuts_bolts::ecs::Storage::Sparse;`，這個宣告跟著型別走，每個翻譯單元看到的都一樣。舊的方式（特化 `nuts_bolts::ecs::STORAGE_OF<T>`）仍然支援，但特化必須在每個使用 `T` 的翻譯單元都看得到，否則那些翻譯單元會默默當成 `Storage::Table`（違反 ODR）；`ComponentTypes::GetId<T>()` 會在執行期以 `NUTS_BOLTS_ASSERT` 比對註冊時的儲存方式，抓出這種不一致。兩者都有時以型別內的 trait 為準。
- **swap-remove 會改變遍歷順序。** 刪除 entity 時，chunk 內最後一列會補到被刪除的位置。遍歷順序 = archetype 建立順序 → chunk 順序 → chunk 內的列順序，只要操作序列是確定的，順序就是確定的；但規則邏輯不能依賴「第一個遍歷到的實體」，也不能假設實體的順序和建立順序一致。需要穩定順序時，要明確排序（用 entity 的索引等確定性的 key，不用指標位址）。

## 決策：元件型別 ID 依註冊順序分配

規格原本寫「元件型別 ID 在編譯期決定」。實作時改為：**由 `World` 明確註冊元件型別（`ComponentTypes::RegisterType<T>(name)`），ID 依註冊順序從 0 開始分配**。

理由：

- **ID 在不同建置之間保持穩定。** 如果依賴編譯期的型別資訊（例如各翻譯單元的初始化順序或連結順序），ID 可能隨連結順序改變；ID 會影響 archetype 的排序與遍歷順序，進而影響確定性測試與（之後的）存檔格式。明確註冊把順序寫在程式碼裡。
- **仍然不使用 RTTI。** 每個型別第一次使用時由 `detail::GetTypeIndex<T>()` 拿到一個整個程式共用的編號，每個 `World` 的 `ComponentTypes` 用它查出自己的 ID。這個編號只用來把型別對應到 ID，不參與遍歷，所以不影響模擬的順序。
- **上限明確。** `MAX_COMPONENTS = 64`，所以 `ComponentMask` 是單一個 `u64`，archetype 比對只要位元運算。

代價：每個 `World` 在使用元件之前都要先註冊，漏掉會在 `GetId<T>()` 觸發 `NUTS_BOLTS_ASSERT`。

## 主迴圈與排程

- 固定步長 60 Hz 模擬（`FixedStepClock`，每個繪製幀最多補跑 5 步）；模擬只寫 ECS 狀態，呈現只讀。
- `Scheduler` 的系統是普通函式指標 `void(World&, const TickContext&)`，依階段 `Input → PreSim → Physics → PostSim → Rules → Record` 執行，同一階段內依加入順序；全部跑完後 flush `World` 的 `CommandBuffer`。暖機後的穩定狀態下 `Tick()` 不配置記憶體；flush 第一次產生新的 archetype 或 chunk 時仍會配置。

## 建置與 CI

- CMake Presets：`windows-msvc-debug/release/bench`、`linux-clang-debug/release/asan`（asan 為 ASan + UBSan）。
- 第三方套件（Catch2、SDL3、Box2D v3.2、nanobench、nlohmann/json）一律用 FetchContent 釘版本。SDL3 以 `SYSTEM` 宣告，標頭不會觸發本專案的 `-Werror`。無頭 Linux 環境需傳 `-DSDL_UNIX_CONSOLE_BUILD=ON`，否則 SDL 會要求 X11/Wayland 開發套件。
- `.github/workflows/ci.yml`：`windows`（MSVC Debug 與 Release）、`linux-clang`、`linux-asan`、`format`（`clang-format --dry-run --Werror`）、`ios`。警告視為錯誤（`NUTS_BOLTS_WARNINGS_AS_ERRORS=ON`）。
- `.clang-tidy` 檢查 bugprone、performance 與命名規則；CI 的 `tidy` 工作只在手動執行 workflow 時跑。
