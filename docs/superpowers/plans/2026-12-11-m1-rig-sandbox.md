# M1 機體與沙盒 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 把原型的組裝與試駕搬到 C++：8 種零件、藍圖、RigBuilder、按鍵巨集、斷肢、撿零件、組裝介面與試駕沙盒，並通過 L3 物理穩定測試。

**Architecture:**
- `engine/physics`：Box2D v3 的薄包裝，不認識遊戲概念。`PhysicsWorldOwner`（只能 move 的 RAII 擁有者）、`RigidBody{b2BodyId}`、`Pose`（每步讀回的位置與角度）、`PhysicsEvents`（本步的 hit 事件，Entity 對 Entity）。Box2D 的 userData 存 Entity 的位元，不存指標。
- `game/`：
  - `tuning`：所有玩法數值，一個 `Tuning` struct，從 `assets/tuning.json` 讀取（數值照原型 `prototype/js/tuning.js` 移植）。`applyOverrides("a.b=1,c=2")` 對應原型的 `PO_TUNE`。
  - `parts`：零件形狀與插槽的編譯期表格（`PartType` enum + `switch` 分派驅動，不用 virtual）。
  - `blueprint`：扁平陣列的樹（`std::array<PartNode,16>` + 數量，trivially copyable）。父節點索引一定小於子節點，所以建構只要一次正向走訪。合法性檢查、增刪子樹、取出子樹、嫁接都是純函式。
  - `rig`：元件與系統。核心 entity 帶 `Rig`、`RigDesign`、`input::PlayerInput`；每個零件一個 entity，帶 `RigidBody`、`Pose`、`RigPart`、`PartJoint`、`PartStress`，依驅動種類再加 `Thruster` 或 `Grip`。殘骸是 `DebrisCluster` entity，零件改帶 `Debris`。
  - `sandbox`：一個「場地」＝一個 ecs::World + Scheduler + PhysicsWorldOwner。組裝階段每位玩家各有一個試駕沙盒。
  - `build`：組裝介面的狀態也是元件（`BuildCursor`，放在流程 World），由系統處理按鍵。
- 呈現：view World 的快照加上角度，新增 `PolygonSprite`（SDL_RenderGeometry 畫旋轉多邊形）。文字用 SDL 內建的 8×8 除錯字型，所以遊戲內介面文字用英文（中文需要另外的字型函式庫，列入 backlog）。

**Tech Stack:** C++20、Box2D v3.2.0（FetchContent）、SDL3、nlohmann/json、Catch2。

**Spec:** `docs/superpowers/specs/2026-12-11-cpp-remake-design.md`（1.5、1.7、2.5、2.6、3.1 L3，第 4 節 M1）

## Global Constraints

- 模擬 60 Hz，Box2D 每步 4 個子步（規格 2.2）。原型是 120 Hz；衝量門檻與時間無關，所以 `breakDv` / `hitDv` 照搬，數值在 M4 用批次模擬重新校正。
- 模擬只讀 `InputFrame`。呈現只讀模擬。系統是自由函式，跨 tick 狀態只放元件或單例 entity。
- 斷肢門檻是「等效速度變化」：關節受力 × dt ÷ 較重一側質量 > `breakDv`；被打中時 接近速度 × 對方有效質量比 × 來源倍率 ÷ 自身 > `hitDv`。碰靜態物體不算。
- 同一台機體共用負的 group index（`-(player+1)`），殘骸群用 `-(100+id)`。
- 每台機體每次最多斷 1 個零件，冷卻 `breakCooldownSeconds`；剛生成的零件有 `breakGraceSeconds` 保護。
- 子節點質量不超過父節點 × `massRatioLimit`；零件上限 16；殘骸群上限 24。
- 程式碼與註解英文；文件中文。

## Review Focus

1. 斷掉的子樹要從藍圖移除，剩下的節點索引重新對應到零件 entity（測試：斷第 0 個節點後，其他零件仍驅動正確的關節）。
2. 抓取爪抓住的物體被刪除（殘骸清掉）時，`Grip` 不能留著失效的 joint id。
3. 撿起殘骸時零件數超過 16，或沒有空插槽：不撿、殘骸留著。
4. 機體整台掉出場外、座標變成 NaN：不能當機，標記為需要重生。
5. 同一個藍圖生成兩次、輸入相同：每 tick 的 Pose 雜湊相同（M3 的確定性基礎）。

---

### Task 1: engine/physics 與 Box2D

- [ ] `cmake/Dependencies.cmake` 加 Box2D v3.2.0；`engine/physics/physics_components.hpp`、`physics_systems.{hpp,cpp}`。
- [ ] `PhysicsWorldOwner::create(gravity, subSteps)`、`toUserData(Entity)` / `entityFromUserData`、`physicsStepSystem`（步進＋收集 hit 事件）、`poseReadbackSystem`。
- [ ] 測試 `tests/physics/test_physics.cpp`：箱子落地停住、hit 事件帶回兩個 Entity、同樣設定兩次的 Pose 雜湊相同。

### Task 2: Tuning 與零件表

- [ ] `game/tuning/tuning.{hpp,cpp}`、`assets/tuning.json`；`parseTuning(json, Tuning&, error)`、`applyOverrides(text, json&, error)`（路徑不存在就報錯）。
- [ ] `game/parts/part_catalog.{hpp,cpp}`：形狀、插槽、offset、polar、名稱，數值與原型 `parts.js` 相同。
- [ ] 測試：預設檔讀得進來且和內建預設相同；打錯路徑報錯；每個零件的插槽數與原型相同。

### Task 3: 藍圖

- [ ] `game/blueprint/blueprint.{hpp,cpp}`：`childAt`、`addPart`、`replacePart`、`removeSubtree`（回傳舊→新索引表）、`extractSubtree`、`graft`、`cycleBinding`、`leastUsedKey`、`partCount`、`totalCost`、`listSlots`、`validate`。
- [ ] 測試：插槽占用、上限 16、移除中間節點後父索引正確、取出再嫁接後結構相同、listSlots 的深度優先順序。

### Task 4: 生成機體與驅動

- [ ] `game/rig/rig_components.hpp`、`rig_spawn.cpp`（`spawnRig`、`spawnSubtree`、質量比限制、放到地面）、`rig_systems.cpp`（`rigMoveSystem`、`partDriveSystem`、`thrusterSystem`、`velocityClampSystem`）。
- [ ] `game/sandbox/arena.{hpp,cpp}`：`Arena`（World + Scheduler + PhysicsWorldOwner + Tuning 單例），`addFlatGround`。

### Task 5: 斷肢、殘骸、抓取、撿零件

- [ ] `hitAccumulateSystem`、`gripSystem`、`breakSystem`（選壓力最大的一個、`detachPart`）、`debrisCleanupSystem`、`pickupSystem`（按住下 1 秒、半徑內最近的殘骸、接到最近的空插槽、沒綁鍵就給最少用的鍵）。
- [ ] 測試 `tests/game/test_rig_physics.cpp`（L3，移植 smoke-test）：每種零件靜置 10 秒不爆炸也不斷；按住驅動 5 秒不自斷；5 公尺落地不斷；高速撞擊會斷；斷掉後藍圖少一個節點；撿零件後藍圖多一個節點且標為 free；零件數滿時不撿；保底移動與跳躍有位移；同藍圖同輸入的雜湊相同。

### Task 6: 畫面、組裝介面、試駕

- [ ] view：快照加角度、`PolygonSprite`；`game/view/arena_view.{hpp,cpp}` 把零件畫成多邊形、核心畫成圓加眼睛。
- [ ] `game/build/build_systems.{hpp,cpp}`：`BuildCursor`、左右選插槽、上換零件、動作鍵放零件或循環綁定、下切換試駕；點數上限。
- [ ] `main.cpp`：預設進入組裝＋試駕（每位玩家一格分割畫面），`--headless-ticks` 改跑機體模擬的雜湊。
- [ ] 截圖驗證：`--screenshot` 出圖並檢查。

### Task 7: 文件

- [ ] `docs/architecture.md` 加物理層與機體的資料流；README 的里程碑狀態。
