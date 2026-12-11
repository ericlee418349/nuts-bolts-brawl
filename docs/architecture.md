# 架構

本文件描述 M0（引擎骨架）的實際架構。完整設計見
[設計規格](superpowers/specs/2026-12-11-cpp-remake-design.md)，效能數字見 [benchmarks.md](benchmarks.md)，
撰寫規範見 [coding-standards.md](coding-standards.md)。

## 模組相依圖

相依方向只能往下：`po_game` 可以用 `po_engine`，`po_engine` 不能 include 任何 `game/` 的東西（由 CMake target 邊界強制）。
`engine/` 內部：`platform` 與 `ecs` 只依賴 `core`，彼此互不依賴。

```mermaid
graph TD
    game["game/ (po_game 執行檔)"]
    tests["tests/ (po_tests, Catch2)"]
    bench["bench/ (po_bench, nanobench)"]
    subgraph engine["engine/ (靜態函式庫 po_engine)"]
        ecs["ecs/<br/>World, Archetype, Query,<br/>CommandBuffer, Scheduler, SparseSet"]
        input["input/<br/>輸入元件與觸控系統（無 SDL，可單元測試）"]
        platform["platform/<br/>SdlContext, Window, 輸入裝置系統"]
        core["core/<br/>types, assert, math (Vec2), Handle, SlotMap,<br/>FixedVector, RingBuffer, FrameArena,<br/>PoolAllocator, Rng, hash, FixedStepClock"]
    end
    sdl["SDL3 (靜態，FetchContent)"]
    game --> ecs
    game --> platform
    game --> core
    tests --> ecs
    tests --> core
    bench --> ecs
    ecs --> core
    platform --> core
    platform --> input
    input --> ecs
    input --> core
    game --> input
    platform --> sdl
```

## 輸入

規格 2.2 要求模擬只讀 `InputFrame`。實作分三層，越下層越容易測試：

- `core/input_frame.hpp`：`InputFrame`（4 bytes：`moveX`、`moveY` 為 −127～127，+y 向上；`buttons` 為跳、撿、動作 1–4 的位元），以及 `held`、`pressed`、`merge` 等工具函式。放在 `core` 是因為 `ecs` 的 `TickContext` 要帶著它（`TickContext::inputs` 是每位玩家一個 frame 的 `std::span`，`ctx.input(p)` 對不存在的玩家回傳空 frame）。
- 輸入本身也是 ECS：遊戲另開一個**輸入 World**（客戶端專用，不參與模擬），裝置、手指與玩家都是實體，邏輯都是 system，與模擬 World 共用同一套 `World` / `Scheduler`。
  - 元件（`input/input_components.hpp`）：`LocalPlayer` + `PlayerInputState` 是一位本機玩家；`KeyboardBinding{scheme}`、`GamepadBinding{slot}`、`TouchBinding`（標籤）決定他吃哪些裝置，換綁定就是 add / remove 元件。`GamepadDevice` 是一支已連線的手把，`Finger` 是一根正在觸碰螢幕的手指，`TouchStick` 與 `TouchButton` 是畫面上的虛擬搖桿與 6 顆按鈕。
  - 觸控 system（`input/touch_systems.*`，不依賴 SDL）：`touchStickSystem` 讓左側 45% 區域第一根新落下的手指認領浮動搖桿，基準點是落點，偏移 / 半徑換算成移動軸（15% 死區、超出半徑則截斷）；`touchButtonSystem` 在任一非搖桿手指落在圈內（容許 1.2 倍半徑）時按住該按鈕，滑到別顆按鈕上就換成那顆；`touchToPlayersSystem` 把結果併入有 `TouchBinding` 的玩家。手指最多 10 根，archetype chunk 預熱後不再配置記憶體（有測試）。版面以高度 720 設計，依螢幕高度等比縮放。
  - 裝置 system（`platform/input_devices.*`）：`handleInputEvent` 把 SDL 事件變成實體（手把插拔 → `GamepadDevice`，手指 → `Finger`）；`keyboardInputSystem`、`gamepadInputSystem` 每幀讀狀態併入綁定的玩家。同一位玩家的多個裝置用 `merge` 合併（按鈕 OR，軸取絕對值大的）。鍵盤 3 組配置、手把依連線順序佔用 slot 0–3，觸控預設綁 P1。鍵盤與手把的對應是純函式（`keyboardFrame`、`gamepadFrame`），測試不需要真的裝置。
  - `addInputSystems` 依序註冊 clear → keyboard → gamepad → touchStick → touchButtons → touchToPlayers，全在 `Phase::Input`。每個繪製幀跑一次輸入 World，`collectInputFrames` 取出每位玩家的 `InputFrame` 交給模擬。
- 模擬端：受玩家控制的實體掛 `input::PlayerInput{player, now, prev}`，`readPlayerInputSystem`（`Phase::Input`）每 tick 從 `TickContext::inputs` 填入。玩法 system 只讀這個元件，按下瞬間用 `pressed(now, prev, …)` 判斷。兩個 World 分開，所以錄影與重播只需要 `InputFrame` 序列，與裝置無關。
- `Window` 開啟 SDL 的 logical presentation（1280×720，等比加黑邊），`pumpEvents` 先用 `SDL_ConvertEventToRenderCoordinates` 把手指座標換成繪圖座標，再交給 `handleInputEvent`。因此觸控版面、繪圖與命中判定在任何解析度的手機上都用同一套座標。
- 視窗失焦或 App 進入背景時清空所有手指，因為對應的手指抬起事件可能永遠不會送達。

## 記憶體規則

全專案共通，面試時可以直接講（來自規格 2.3）：

1. **比賽進行中，`sim.tick()` 不配置堆積記憶體（暖機之後的穩定狀態）。** 用自訂的全域 `operator new` 計數器，在測試中驗證：暖機後反覆 `spawnWith`／`destroy`、在既有 archetype 之間 add/remove、`CommandBuffer` 的 record/flush 與 `Scheduler::tick` 都是 0 次配置。第一次出現的 archetype、chunk、sparse 分頁或 buffer 容量仍會配置（屬於暖機）。
2. **擁有權只用 `std::unique_ptr` 或值語意。** 借用用參考、`std::span`，或 handle。
3. **跨幀參照一律用 handle，不能保存元件指標**，因為 archetype 搬移和 swap-remove 都會移動元件。
4. **遍歷容器時不能刪除元素**：刪除一律延後到 `CommandBuffer`，在 tick 結束時統一執行。
5. **模擬程式碼不用 `std::unordered_map` 的遍歷順序，也不用指標位址排序。**
6. **編譯設定不開 `-ffast-math` 或 `/fp:fast`**，避免浮點結果在不同建置之間不一致。實作上 MSVC 明確使用 `/fp:precise`，Clang/GCC 使用 `-ffp-contract=off`（禁止 FMA 合併，否則同一個運算式在不同硬體／編譯器可能得到不同的位元結果）。

確定性的兩道檢查：`headless_determinism` ctest 以固定種子跑 `po_game --headless-ticks 600` 並比對重複執行的狀態 hash；`po_bench` 在計時之前先驗證三種實作的結果 hash 完全一致。

## ECS 注意事項

ECS 的設計見規格 2.4（archetype + 16 KiB chunk 的 SoA 儲存，加上 `Storage::Sparse` 的 sparse-set 元件）。使用時必須記得：

- **結構變更會讓元件指標失效。** 加上／拿掉 Table 元件會把整列資料搬到另一個 archetype，建立與刪除 entity 也會移動 chunk 內的資料。因此元件指標、參考或 `std::span` 不能跨過任何一次結構變更（包括 `CommandBuffer` 的套用）；需要長期參照時保存 `Entity` handle，用的時候再查。遍歷期間的結構變更一律寫進 `CommandBuffer`，在 `Scheduler::tick` 全部系統執行完後依寫入順序套用。唯一的例外是 `CommandBuffer::spawn()`：它會**立即**在空 archetype 建立 entity（查詢不會走訪空 archetype，所以遍歷中也安全），只有它的元件 add 是延後的；如果之後 `clear()` 或 flush 中途丟出例外，這個 entity 會留下來、沒有任何元件。
- **元件的儲存方式用型別內的 trait 宣告。** 在元件型別裡寫 `static constexpr po::ecs::Storage kStorage = po::ecs::Storage::Sparse;`，這個宣告跟著型別走，每個翻譯單元看到的都一樣。舊的方式（特化 `po::ecs::kStorageOf<T>`）仍然支援，但特化必須在每個使用 `T` 的翻譯單元都看得到，否則那些翻譯單元會默默當成 `Storage::Table`（違反 ODR）；`ComponentTypes::id<T>()` 會在執行期以 `PO_ASSERT` 比對註冊時的儲存方式，抓出這種不一致。兩者都有時以型別內的 trait 為準。
- **swap-remove 會改變遍歷順序。** 刪除 entity 時，chunk 內最後一列會補到被刪除的位置。遍歷順序 = archetype 建立順序 → chunk 順序 → chunk 內的列順序，只要操作序列是確定的，順序就是確定的；但規則邏輯不能依賴「第一個遍歷到的實體」，也不能假設實體的順序和建立順序一致。需要穩定順序時，要明確排序（用 entity 的索引等確定性的 key，不用指標位址）。

## 決策：元件型別 ID 依註冊順序分配

規格原本寫「元件型別 ID 在編譯期決定」。實作時改為：**由 `World` 明確註冊元件型別（`ComponentTypes::registerType<T>(name)`），ID 依註冊順序從 0 開始分配**。

理由：

- **ID 在不同建置之間保持穩定。** 如果依賴編譯期的型別資訊（例如各翻譯單元的初始化順序或連結順序），ID 可能隨連結順序改變；ID 會影響 archetype 的排序與遍歷順序，進而影響確定性測試與（之後的）存檔格式。明確註冊把順序寫在程式碼裡。
- **仍然不使用 RTTI。** 每個型別用 `detail::TypeKey<T>::value` 這個 template static 變數的位址當作 key（刻意不是 `const`，避免連結器的 ICF 把相同內容的唯讀物件合併成同一個位址），查表是對最多 64 個項目的線性搜尋。這張表只用來把型別對應到 ID，不參與遍歷，所以不影響模擬的順序。
- **上限明確。** `kMaxComponents = 64`，所以 `ComponentMask` 是單一個 `u64`，archetype 比對只要位元運算。

代價：每個 `World` 在使用元件之前都要先註冊，漏掉會在 `id<T>()` 觸發 `PO_ASSERT`。

## 主迴圈與排程

- 固定步長 60 Hz 模擬（`FixedStepClock`，每個繪製幀最多補跑 5 步）；模擬只寫 ECS 狀態，呈現只讀。
- `Scheduler` 的系統是普通函式指標 `void(World&, const TickContext&)`，依階段 `Input → PreSim → Physics → PostSim → Rules → Record` 執行，同一階段內依加入順序；全部跑完後 flush `World` 的 `CommandBuffer`。暖機後的穩定狀態下 `tick()` 不配置記憶體；flush 第一次產生新的 archetype 或 chunk 時仍會配置。

## 建置與 CI

- CMake Presets：`windows-msvc-debug/release/bench`、`linux-clang-debug/release/asan`（asan 為 ASan + UBSan）。
- 第三方套件（Catch2、SDL3、nanobench）一律用 FetchContent 釘版本。SDL3 以 `SYSTEM` 宣告，標頭不會觸發本專案的 `-Werror`。無頭 Linux 環境需傳 `-DSDL_UNIX_CONSOLE_BUILD=ON`，否則 SDL 會要求 X11/Wayland 開發套件。
- `.github/workflows/ci.yml`：`windows`（MSVC Debug）、`linux-clang`、`linux-asan`、`format`（`clang-format --dry-run --Werror`）。警告視為錯誤（`PO_WARNINGS_AS_ERRORS=ON`）。
- `.clang-tidy` 已提供設定（bugprone、performance、命名規則），M0 不在 CI 中強制執行。
