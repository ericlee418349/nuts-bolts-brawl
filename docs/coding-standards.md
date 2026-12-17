# 程式規範：ECS、C++ 與記憶體策略

本文件是寫 `engine/` 與 `game/` 程式時要遵守的規範。[architecture.md](architecture.md) 說明引擎「是怎麼做的」，本文件說明使用這個引擎「應該怎麼寫」。
每條規則都附上理由。違反規則時，必須在程式碼註解裡寫明原因。

文件語言規則：本文件與 `docs/` 用中文；**commit 訊息、程式碼、程式碼註解一律英文**。給玩家看的字串（例如視窗標題）不受此限。

---

## 1. `struct` 與 `class`：先澄清一個常見誤解

> 誤解：「`class` 會配置堆積記憶體，`struct` 不會，所以盡量用 `struct`。」

這是 C# 或 Java 的觀念，C++ 不是這樣：

- C# 的 `class` 是參考型別，`new` 一律放在 GC 堆積上；`struct` 是值型別。
- **C++ 的 `struct` 和 `class` 只差預設存取權限**：`struct` 預設 `public`，`class` 預設 `private`。兩者的記憶體配置、大小、效能完全相同。
- 物件放在哪裡，取決於**怎麼建立它**，跟用哪個關鍵字無關：

| 寫法 | 位置 | 有沒有配置堆積 |
|---|---|---|
| `Pos p{1, 2};`（區域變數） | 堆疊 | 無 |
| `std::vector<Pos> v; v.reserve(n);` | 堆積，一次配置 n 個 | 只在 reserve 時配置一次 |
| `auto p = std::make_unique<Pos>();` / `new Pos` | 堆積 | **每個物件各配置一次** |
| `std::function<void()> f = bigLambda;` | 捕獲內容太大時放到堆積 | 可能有 |
| 虛擬函式繼承體系，用 `Base*` 存放 | 通常需要 `new` 出每個衍生物件 | **每個物件各配置一次** |

所以真正要避免的是兩件事：**每個物件都各自 `new` 一次**，以及**透過指標存取物件**（快取不友善）。關鍵字用 `class` 或 `struct` 都無所謂。

### 本專案的規則

1. **純資料用 `struct`**：ECS 元件、事件、設定、回傳的多個值、`TickContext` 這類參數包。欄位全部 public，沒有需要維護的不變量（invariant），最好是 aggregate，可以用 `Pos{1, 2}` 直接初始化。
2. **有不變量的型別用 `class`**：容器、配置器、`World`、`FixedStepClock`。資料設為 private，只能透過成員函式修改，保證狀態一致。
3. **預設使用值語意**：物件直接當成員或放進連續容器，不要放 `unique_ptr<T>`；只有在需要多型、型別不完整，或物件很大又需要穩定位址時才用指標。
4. **熱路徑不用執行期多型**（`virtual`）。需要在編譯期分派時用 template 或 concept；需要在執行期分派時用 `enum` 加 `switch`，或用函式指標表。
   - 引擎裡唯一的 `virtual` 是 `ISparseStorage`，每個元件型別只有一個實例，而且熱路徑走的是具體型別 `SparseSet<T>`，不經過虛擬函式。

範例（目前程式碼已經這樣做）：

```cpp
struct Vel { nuts_bolts::f32 x, y; };            // 元件：純資料 struct
class FixedStepClock { /* private 狀態 + 有不變量 */ };
```

---

## 2. 記憶體策略

### 2.1 配置的優先順序

需要記憶體時，依序選擇第一個可行的方案：

1. **堆疊或值成員**：生命週期和作用域相同的資料。
2. **固定容量容器**：`FixedVector<T, N>`、`RingBuffer<T, N>`，適合在編譯期就知道上限的資料（例如一場比賽最多 8 位玩家）。
3. **每幀重置的 `FrameArena`**：只在這一幀內有效的暫存資料（排序用的暫存、碰撞配對清單）。幀結束時 `Reset()`，不需要個別釋放。
4. **`PoolAllocator<T>`**：數量有上限、會頻繁建立和刪除、而且需要穩定位址的物件。
5. **ECS 元件儲存**：遊戲物件的資料一律變成元件，交給 archetype chunk 或 sparse set 管理。
6. **一般堆積**（`std::vector`、`unique_ptr`）：只能在載入或初始化階段使用，或是會成長但事先 `reserve` 過的容器。

### 2.2 熱路徑的規則（模擬的 `Scheduler::Tick` 內）

- **暖機後不配置堆積記憶體。** 測試會用自訂的 `operator new` 計數器驗證這點（見 architecture.md「記憶體規則」）。新增系統時，若會用到容器，在初始化階段先 `reserve`。
- **不用 `std::string` 組字串**：除錯文字用 `FrameArena` 或固定緩衝區配合 `std::snprintf`。
- **不用 `std::function` 存系統或回呼**：改用函式指標（`SystemFn`），或用 template 參數接收 lambda（例如 `query.Each(lambda)`），讓 lambda 可以被 inline。
- **不用 `std::map` 或 `std::unordered_map` 做每幀查詢**：改用 `Entity` handle 直接查，或用排序過的 `std::vector` 搭配二分搜尋，或用 `SlotMap`。
- **不用 `shared_ptr`**：擁有權只有兩種，`unique_ptr` 或值。借用用參考、`std::span` 或 handle。

### 2.3 資料布局

- **元件要小而且只放必要的資料。** 一個元件超過 64 bytes（一條 cache line）時，先考慮能不能拆開。遍歷時只會讀取用到的欄位，拆小可以減少讀進快取的無用資料。
- **欄位依大小由大到小排列**，減少 padding。可以用 `static_assert(sizeof(T) == N)` 鎖住大小，避免日後不小心變大。
- **元件不要放指標或參考。** 參照其他 entity 時存 `Entity` handle，因為元件會被搬移（archetype 轉移、swap-remove）。
- **元件最好是 trivially copyable**：搬移時可以直接 `memcpy`。如果需要 `std::vector` 這類非 trivial 的成員，改用 `Storage::Sparse`，或把資料移到資源表，用索引引用。
- **熱資料和冷資料分開**：每 tick 都會讀的資料（位置、速度）和偶爾才讀的資料（名稱、統計數字）放在不同元件。

### 2.4 擁有權與生命週期

| 情境 | 用什麼 |
|---|---|
| 獨占擁有 | 值成員；需要多型或穩定位址時才用 `std::unique_ptr` |
| 暫時借用（不超過這次呼叫） | `T&`、`const T&`、`std::span<T>` |
| 跨幀參照 | `Entity` / `Handle`，用的時候再查並檢查是否還有效 |
| 只在一幀內有效 | `FrameArena` 配置的資料 |

絕對不要跨過結構變更保留元件指標或參考，例如把 `world.Get<T>(e)` 回傳的指標留到下一個 tick。

**明列的例外**（新增前先在這裡寫下理由）：

- `MatchStage` 是持有 `std::unique_ptr` 的元件（`BuildBench`、`Arena`、`InputLog`）。比賽 World 要擁有「目前這個階段的 World」，而子 World 不能放進 chunk 搬來搬去，所以用指標固定位址。它是 singleton，只有比賽階段函式會換掉它。
- `gArenaSerial`（`game/Simulation/Arena/Arena.cpp`）是唯一的可寫全域：一個 `std::atomic` 計數器，給每個新建的 `Arena` 一個序號，讓畫面端認出「這是另一個 Arena」而重新綁定。它不進 hash、不影響模擬，多執行緒的 `nb_sim` 同時建 Arena 也安全。
- `gUiFont`（`game/View/Font`）是畫面端的唯讀字型指標，由視窗迴圈設定一次；模擬端看不到它。

---

## 3. ECS 規範

### 3.1 元件（Component）

- **只放資料，不放邏輯。** 可以有 `constexpr` 的小工具函式，例如 `ContestClock` 旁的 `IsContestLive(clock)`，但不能有會碰到其他元件或 World 的行為。
- **一個元件代表一個概念**：用 `Pos`、`Vel`、`Health`，不要做出 `PlayerData` 這種大雜燴。
- **Tag 元件是空 `struct`**，例如 `struct Grounded {};`，只用來篩選查詢。
- **儲存方式用型別內的 trait 宣告**：
  ```cpp
  struct Stunned {
      static constexpr nuts_bolts::ecs::Storage STORAGE = nuts_bolts::ecs::Storage::Sparse;
      nuts_bolts::f32 remaining;
  };
  ```
  - **Table**（預設）：數量多、很少新增或移除，每 tick 大量遍歷（位置、速度、碰撞體）。
  - **Sparse**：經常加上或拿掉（狀態效果、計時器、「本 tick 被擊中」這類標記），或是不容易搬移的資料。Benchmark 顯示，在 Table 元件之間切換比 Sparse 慢 13–19 倍。
- **元件型別在 World 建立時統一註冊**，並集中在同一個函式（`RegisterSimulationComponents(World&)`），保證 ID 順序固定，不受翻譯單元的初始化順序影響。

### 3.2 系統（System）

- **系統是自由函式**，名稱是「動詞＋名詞＋`System`」，說出它對什麼做什麼（`MoveRigSystem`、`UpdateContestClockSystem`）。簽章固定為 `void MoveRigSystem(nuts_bolts::ecs::World&, const nuts_bolts::ecs::TickContext&)`，用 `Scheduler::Add(phase, "MoveRig", &MoveRigSystem)` 註冊，註冊名省略 `System`。模擬的系統只在 `Arena/SimulationStartup.cpp` 註冊，模組不自己加。一個系統一個檔，放在模組的 `Systems/`，檔名就是系統名。
- **系統不保存狀態。** 需要跨 tick 的資料時，放到元件，或放到單例資源（singleton entity：一個只帶有該資源元件的 entity）。這讓存檔、重播和確定性驗證都只需要看 World。
- **一個系統只做一件事**，而且只屬於一個 phase：

| Phase | 做什麼 |
|---|---|
| `Input` | 把輸入轉成意圖元件，不直接改位置 |
| `PreSim` | 套用意圖、計時器倒數 |
| `Physics` | 積分、碰撞 |
| `PostSim` | 根據碰撞結果更新狀態（受傷、斷肢） |
| `Rules` | 計分、回合判定 |
| `Record` | 寫入重播或狀態 hash |

- **遍歷中不做結構變更**：在 `Each` 裡面需要 spawn、destroy、add 或 remove 時，不能直接做，會觸發 `IterationGuard` 的 assert。模擬系統先記到固定大小的陣列，走訪完立刻改；其他 World 可以寫進 `CommandBuffer`。兩者的差別見 [determinism.md](determinism.md#走訪途中不新增也不刪除)。
- **只修改元件的值不算結構變更**，直接透過參考修改即可。
- **系統之間不互相呼叫。** 要共用的邏輯抽成 utility 函式（見第 4 節）。

### 3.3 查詢（Query）

- 用 `world.Query<A, B>()` 取得快取的查詢；用 `Without<C>` 排除帶有某元件的 entity。
- 只要 `const` 存取時，lambda 參數寫成 `const A&`，讓讀者一眼看出這個系統不會修改 A。
- 需要整塊資料時（例如 SIMD），用 `EachChunk` 拿到 `std::span`。

### 3.4 確定性

模擬結果必須能用同一個種子完全重現，這是重播、線上對戰和自動化難度測試的基礎。以下是寫程式時的要點；改 `game/Simulation/` 之前先讀完整的 [determinism.md](determinism.md)，裡面有順序、平手、hash 和紀錄檔版本的規則。

- **時間只從 `TickContext` 取**（`tick` 與固定的 `dt`），模擬內不能讀系統時鐘。
- **亂數只用 `Pcg32`**，每個用途使用各自的 stream（例如部件掉落和 AI 用不同 stream），避免新增一個亂數呼叫就改變其他系統的結果。
- **不依賴無序容器的遍歷順序，也不依指標位址排序。** 需要排序時用 entity 索引等確定的 key。
- **不依賴「第一個遍歷到的 entity」**：swap-remove 會改變順序。
- **浮點設定**：禁止 `/fp:fast` 和 `-ffast-math`（建置系統已經設定好）。
- 新增模擬系統後，執行 `ctest -R headless_determinism` 確認 hash 仍然穩定。

---

## 4. 共用邏輯：用 utility 函式，不用「Manager」類別

C++ 沒有 C# 的 extension method，對應的做法是 **namespace 裡的非成員函式**：

```cpp
// engine/Core/Math.hpp（實際檔案）
namespace nuts_bolts {

struct Vec2 { f32 x = 0.0f; f32 y = 0.0f; };   // 純資料 aggregate

constexpr Vec2 operator+(Vec2 a, Vec2 b) { return {a.x + b.x, a.y + b.y}; }
constexpr f32 LengthSq(Vec2 v) { return Dot(v, v); }
constexpr f32 Wrap(f32 v, f32 lo, f32 hi);     // 讓值落在 [lo, hi)

} // namespace nuts_bolts
```

呼叫時寫 `LengthSq(v)`，因為 ADL（引數相依查找）會自動在 `nuts_bolts` 裡找到這個函式，寫起來和 extension method 一樣自然。

### 規則

1. **能用非成員函式完成的，就不要寫成成員函式。** 只用到公開介面的工具函式寫在類別外面，類別本身保持小。這也減少了需要維護不變量的程式碼量（Scott Meyers，*Effective C++* 第 23 條）。
2. **不要寫 `XxxManager`、`XxxHelper` 類別**，這類類別通常是一個上帝物件加上一堆不相關的函式。改成：資料放元件，行為寫成系統，共用運算寫成 utility 自由函式。
3. **utility 函式要是純函式**：輸入是參數，輸出是回傳值，不碰全域狀態，也不碰 `World`。這樣容易測試，也容易在多個系統之間共用。
4. **需要 `World` 的共用操作**（例如「讓某個肢體斷開並產生掉落物」）寫成接受 `World&` 或 `CommandBuffer&` 的自由函式，放在該功能的模組裡，不要塞進 `World` 類別。
5. **小而頻繁呼叫的函式寫在標頭檔**（`constexpr` 或 `inline`），讓編譯器能 inline；較大的放在 `.cpp`。

### 放在哪裡

| 內容 | 位置 | 例子 |
|---|---|---|
| 跟遊戲無關、引擎也會用到 | `engine/Core/` | 雜湊、亂數、容器、配置器 |
| 數學（向量、角度、插值） | `engine/Core/Math.hpp` | `Vec2`、`Dot`、`Wrap` |
| ECS 通用操作 | `engine/Ecs/` 的自由函式 | 「對 entity 及其子物件做某件事」 |
| 遊戲數值與設計的運算 | `game/Data/<模組>/` | 部件價格、藍圖編輯 |
| 模擬模組內部的共用運算 | `game/Simulation/<模組>/<模組>Util.hpp` | `ForEachTouching`、`CreateWeldAt` |

規則：低層不能 include 高層（CMake target 邊界會擋住），同一層的模組不能互相循環（`tests/Architecture` 會擋住）。各層的順序見 [architecture.md](architecture.md#分層與模組)。

---

## 5. 一般 C++ 規範

### 5.1 命名與格式

規則的理由見決策紀錄（[ADR 0017](adr/0017-naming-rules.md)）。目標是不打開實作就知道一個系統做什麼、一個欄位存什麼。

| 對象 | 寫法 | 例子 |
|---|---|---|
| 系統 | 動詞＋名詞＋`System` | `MoveRigSystem`、`EvaluateContestRulesSystem` |
| 型別、concept、列舉成員 | PascalCase | `ChunkAllocator`、`MatchPhase::Play` |
| 分類用的列舉 | 字尾 `Type`，不用 `Kind` | `DriveType`、`AwardType` |
| 函式與方法 | PascalCase，動詞開頭 | `SpawnWith`、`GetContestRules` |
| 不帶參數的取值方法 | 等同 C# 的屬性，可用名詞 | `world.EntityCount()` |
| 布林值與回答是非題的函式 | `is`、`has`、`can`、`should`、`wants` 開頭；做一件事並回報成敗的仍用動詞 | `isFinished`、`IsLastStanding()`、`LoadInputLog()` |
| 區域變數、參數、公開欄位 | camelCase | `halfWidth`、`remainingSeconds` |
| 私有欄位 | 底線加 camelCase | `_capacity` |
| 常數（`constexpr`，含函式內的） | UPPER_SNAKE_CASE | `MAX_COMPONENTS` |
| 全域變數（2.4 列出的例外） | `g` 開頭 | `gArenaSerial` |
| 檔案 | 主要型別或系統的名稱 | `FixedStepClock.hpp`、`MoveRigSystem.cpp` |
| 程式資料夾 | PascalCase | `game/Simulation/Rig/Systems/` |
| 測試檔 | 受測對象＋`Tests` | `RigPhysicsTests.cpp` |
| namespace、頂層資料夾 | 小寫 | `nuts_bolts::ecs`、`engine/` |

- **名稱要說出存的是什麼**：寫 `halfWidth` 而不是 `half`、`playerCount` 而不是 `players`（如果存的是人數）。時間帶單位：`remainingSeconds`。
- **`Event` 只指剛發生的事**（`FallEvent`、`HitEvent`）；窄橋、擂台這些比賽項目叫 `Contest`。想要某件事發生叫 `Request`（`MatchRequest`）。
- **一種事件一個型別**：欄位的意思不能隨種類改變，也不用特殊數值表示「沒有」，改用 `std::optional` 或列舉。
- **全專案通用的短名可以用**：`w`（World）、`t`（Tuning）、`e`（Entity）、`dt`。縮寫當成一般單字：`Sdl`、`Json`。
- **C++ 的限制**：私有方法不加底線，因為底線加大寫開頭的名稱保留給編譯器；公開欄位用 camelCase，因為成員不能和它的型別同名；範圍 `for` 與標準函式庫會呼叫的方法（`begin`、`end`、`size`、`empty`、`push_back`、`pop_back`、`emplace_back`、`back`）維持小寫。

`.clang-tidy` 會檢查這張表的大小寫部分。只改檔名大小寫時用 `git mv` 分兩步改：Windows 不分大小寫，include 寫錯也編得過，到 Linux 才失敗。

格式交給 `.clang-format`，提交前執行 `clang-format -i`，CI 的 format job 會檢查。

### 5.2 型別與介面

- **整數用 `Core/Types.hpp` 的固定寬度別名**（`u32`、`i64`、`f32`），存檔和網路格式才會在各平台一致。
- **單一參數的建構子加 `explicit`**，避免隱式轉換。
- **不會修改的參數用 `const&`**；小型值型別（不超過 16 bytes，例如 `Entity`、`Vec2`）直接傳值。
- **需要「可能沒有值」時回傳 `std::optional<T>` 或指標**（指標只用於借用，`nullptr` 代表不存在），不要用特殊值（例如 `-1`）表示失敗。
- **`[[nodiscard]]`** 加在忘記檢查會出錯的回傳值上（例如 `World::Get`、`Window::Create`、`FrameArena::Allocate`）。
- **Rule of zero**：能不寫解構子、複製和搬移函式就不寫；有管理資源才寫，而且五個要一起考慮（rule of five）。不應複製的型別明確 `= delete`。

### 5.3 錯誤處理

- **程式設計錯誤**（違反前置條件、索引越界、handle 已失效）用 `NUTS_BOLTS_ASSERT`，開發建置會中止並印出訊息。
- **可預期的執行期失敗**（找不到檔案、SDL 初始化失敗）回傳 `bool`、`std::optional` 或空的 `unique_ptr`，由呼叫端處理。
- **例外**只用於真正無法繼續的情況（例如記憶體不足）；會丟例外的程式碼要提供基本的例外安全保證（不洩漏、不留下壞掉的狀態），像 `CommandBuffer::Flush` 那樣。
- 模擬熱路徑內不 `throw`。

### 5.4 標頭檔

- 一律用 `#pragma once`。
- **include 自己需要的東西**，不依賴別的標頭間接帶進來。
- **能前置宣告就前置宣告**（例如 `class World;`），減少編譯相依。
- template 的實作放在 `.inl`，在 `.hpp` 結尾 include。

---

## 6. Code Review 檢查清單

提交前自我檢查：

- [ ] 新元件是純資料 `struct`，沒有指標，大小合理；需要時宣告了 `STORAGE`。
- [ ] 新系統是自由函式，名稱是動詞＋名詞＋`System`，不保存狀態，只屬於一個 phase。
- [ ] 遍歷中沒有直接做結構變更（先收集，或寫進 `CommandBuffer`）。
- [ ] 模擬的 tick 內沒有新的堆積配置（沒有 `new`、`std::string` 串接、未 `reserve` 的 `push_back`、`std::function`）。
- [ ] 沒有跨過結構變更保存元件指標或參考。
- [ ] 亂數只用 `Pcg32`，時間只用 `TickContext`。
- [ ] 共用邏輯寫成 utility 自由函式，沒有新增 Manager 或 Helper 類別。
- [ ] 新增了對應的單元測試；`ctest` 全部通過，`headless_determinism` 的 hash 穩定。
- [ ] commit 訊息與程式碼註解是英文。
