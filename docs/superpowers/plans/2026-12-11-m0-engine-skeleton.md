# M0 引擎骨架 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 建好 C++ 專案骨架：
- core 層：記憶體與容器元件。
- archetype 加 sparse-set 混合儲存的 ECS。
- 固定步長主迴圈、SDL3 視窗。
- ECS 效能基準、CI。

完成後，後續里程碑可以直接在上面寫遊戲系統。

**Architecture:** 兩個靜態函式庫：`po_engine`（core、ecs、platform）和 `po_game`（本里程碑只有 `main.cpp`）。`po_engine` 不能 include 任何 `game/` 的東西。測試用 Catch2 v3，效能基準用 nanobench，相依套件一律用 CMake FetchContent 釘版本。

**Tech Stack:** C++20、CMake ≥ 3.28、MSVC 2022（Windows，主要平台）、Clang 18+（Linux/CI）、SDL3、Catch2 v3、nanobench、GitHub Actions。

**Spec:** `docs/superpowers/specs/2026-12-11-cpp-remake-design.md`（第 2.1–2.4、2.8、3.1 節，以及第 4 節的 M0）

## Global Constraints

- C++20；CMake 3.28 以上；MSVC 和 Clang 都要能編譯。
- 相依套件用 `FetchContent` 釘死版本，不使用系統套件。
- 編譯警告：MSVC 用 `/W4 /permissive- /utf-8`，Clang 用 `-Wall -Wextra -Wconversion -Wshadow`。CI 上警告視為錯誤（`PO_WARNINGS_AS_ERRORS=ON`）。
- 不開 `-ffast-math` 或 `/fp:fast`。MSVC 明確使用 `/fp:precise`。
- 模擬相關程式碼禁止 `std::rand`、`<random>` 的分布函式、`std::unordered_map` 的遍歷順序、指標位址排序。
- 所有引擎程式碼放在 `namespace po`（ECS 在 `po::ecs`）。檔名用 snake_case，型別用 PascalCase，函式用 camelCase，成員變數加 `_` 後綴。
- 擁有權只用 `std::unique_ptr` 或值語意；跨幀參照只用 handle。
- 原始碼用 UTF-8，中文註解可以使用。

## Review Focus

1. **同一個 CommandBuffer 裡，先 `destroy(e)` 再 `add<T>(e)`**：flush 時要安全跳過已經死掉的 entity，不能當機，也不能把元件加到重用的槽位上。這個測試在 Task 12。
2. **刪除 chunk 中最後一列，也就是自己和自己交換的情況**：`EntityRecord` 仍要正確，最後一個 chunk 清空時要歸還。這個測試在 Task 9。
3. **在 `each()` 遍歷途中直接呼叫 `world.add/remove/destroy`**：要觸發 `PO_ASSERT`，不能悄悄破壞資料。這個測試在 Task 11。
4. **非 trivial 的元件**（例如含 `std::string`）在 archetype 之間搬移，以及 World 解構時：建構和解構次數要平衡。這個測試在 Task 10，並在 ASan 下跑。
5. **`alignas(64)` 的元件**：每個 chunk 的元件陣列指標都要符合 64 對齊。這個測試在 Task 9。

---

### Task 0: 安裝建置工具（使用者手動執行）

這台 Windows 機器目前沒有 CMake 和 MSVC。下載和安裝要由使用者自己進行，執行者**不要**代為安裝，請把下列指令交給使用者：

- [ ] **Step 1: 使用者執行安裝**

```powershell
winget install --id Microsoft.VisualStudio.2022.BuildTools --override "--add Microsoft.VisualStudio.Workload.VCTools --includeRecommended --passive --wait"
```
```powershell
winget install --id Kitware.CMake
```

- [ ] **Step 2: 重開終端機後驗證**

執行：`cmake --version`
預期：`cmake version 3.28` 或更新版本。

---

### Task 1: 專案骨架、搬移原型、第一個測試

**Files:**
- Move: 根目錄的 `index.html css/ js/ lib/ tools/smoke-test.js README.md` → `prototype/`（用 `git mv`，保留歷史）
- Create: `README.md`（新的根 README：一段專案簡介，加上指向 `prototype/README.md` 和設計文件的連結）
- Create: `CMakeLists.txt`、`CMakePresets.json`、`cmake/CompilerWarnings.cmake`、`cmake/Dependencies.cmake`
- Create: `engine/CMakeLists.txt`、`engine/core/types.hpp`、`engine/core/assert.hpp`、`engine/core/assert.cpp`
- Create: `game/CMakeLists.txt`、`game/main.cpp`（本 task 先只有 `int main() { return 0; }`）
- Create: `tests/CMakeLists.txt`、`tests/unit/test_assert.cpp`
- Create: `.gitignore`（加入 `build/`）、`.clang-format`（以 LLVM 為基礎，`ColumnLimit: 110`、`IndentWidth: 4`）

**Interfaces:**
- Produces:
  - `engine/core/types.hpp`：`po::u8/u16/u32/u64`、`po::i8/i16/i32/i64`、`po::f32/f64`。
  - `engine/core/assert.hpp`：
    - 巨集 `PO_ASSERT(cond, msg)`：在 Debug，以及定義了 `PO_ENABLE_ASSERTS` 時啟用。
    - `using AssertHandler = void (*)(const char* file, int line, const char* expr, const char* msg);`
    - `AssertHandler po::setAssertHandler(AssertHandler)`：回傳舊的 handler。
    - 預設 handler 會印出訊息到 stderr，然後呼叫 `std::abort()`。
  - CMake 選項：`PO_BUILD_TESTS`（預設 ON）、`PO_BUILD_BENCH`（預設 ON）、`PO_ENABLE_ASAN`（預設 OFF）、`PO_WARNINGS_AS_ERRORS`（預設 OFF）。
  - CMake 函式：`po_set_warnings(<target>)`。
  - Targets：`po_engine`（STATIC）、`po_game`（執行檔）、`po_tests`（Catch2WithMain）。
  - Presets（configure、build、test 三種都要）：
    - `windows-msvc-debug`、`windows-msvc-release`：generator 用 `Visual Studio 17 2022`，binaryDir 為 `build/${presetName}`。
    - `linux-clang-debug`、`linux-clang-release`、`linux-clang-asan`：generator 用 Ninja，`CMAKE_CXX_COMPILER=clang++`。
  - `tests/CMakeLists.txt` 的 `po_tests` 一律定義 `PO_ENABLE_ASSERTS`，並用 `catch_discover_tests(po_tests)` 註冊測試。
  - 相依套件：
    - Catch2 `v3.7.1`：在 `cmake/Dependencies.cmake` 用 `FetchContent_Declare(... GIT_TAG v3.7.1 GIT_SHALLOW TRUE)`。
    - SDL3 和 nanobench 在後面的 task 才加入。

- [ ] **Step 1: `git mv` 搬移原型檔案，並新增根目錄 README**

執行：`git status`
預期：所有原型檔案都顯示為 `renamed: ... -> prototype/...`。

- [ ] **Step 2: 寫一個會失敗的測試 `tests/unit/test_assert.cpp`**

```cpp
#include <catch2/catch_test_macros.hpp>
#include "core/assert.hpp"

namespace {
struct AssertFailure { const char* expr; };
void throwingHandler(const char*, int, const char* expr, const char*) { throw AssertFailure{expr}; }
}

TEST_CASE("PO_ASSERT calls installed handler on failure", "[core][assert]") {
    auto old = po::setAssertHandler(&throwingHandler);
    REQUIRE_THROWS_AS([] { PO_ASSERT(1 + 1 == 3, "math"); }(), AssertFailure);
    REQUIRE_NOTHROW([] { PO_ASSERT(true, "fine"); }());
    po::setAssertHandler(old);
}
```

- [ ] **Step 3: 確認測試失敗**

執行：`cmake --preset windows-msvc-debug && cmake --build --preset windows-msvc-debug`
預期：編譯失敗，原因是找不到 `core/assert.hpp` 或 `setAssertHandler` 未定義。

- [ ] **Step 4: 實作 CMake 骨架和 `assert.hpp/.cpp`**

`po_engine` 的 include 根目錄是 `engine/`（`target_include_directories(po_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})`）。

- [ ] **Step 5: 確認測試通過**

執行：`cmake --build --preset windows-msvc-debug && ctest --preset windows-msvc-debug`
預期：`100% tests passed`，共 1 個測試。

- [ ] **Step 6: Commit**

```bash
git add -A
git commit -m "chore: C++ 專案骨架、原型移至 prototype/、assert 與首個測試"
```

---

### Task 2: `Handle<Tag>` 與 `SlotMap<T>`

**Files:**
- Create: `engine/core/handle.hpp`、`engine/core/slot_map.hpp`
- Test: `tests/unit/test_slot_map.cpp`

**Interfaces:**
- Produces: `po::Handle<Tag>`

```cpp
template <class Tag> struct Handle {
    static constexpr u32 kIndexBits = 20, kGenBits = 12;
    static constexpr u32 kMaxIndex = (1u << kIndexBits) - 1;
    u32 bits = 0;                       // 0 = null；世代號從 1 開始
    static constexpr Handle make(u32 index, u32 generation);
    constexpr u32 index() const;
    constexpr u32 generation() const;
    constexpr bool isNull() const;
    friend constexpr bool operator==(Handle, Handle) = default;
};
constexpr u32 nextGeneration(u32 g);    // 1..4095 循環，跳過 0
```

- Produces: `po::SlotMap<T, Tag = T>`
  - `Handle<Tag> insert(T)`
  - `bool remove(Handle<Tag>)`
  - `T* get(Handle<Tag>)`，以及 const 版本
  - `bool contains(Handle<Tag>) const`
  - `u32 size() const`
  - `std::span<T> values()`：稠密陣列，順序就是遍歷順序
  - `Handle<Tag> handleAt(u32 denseIndex) const`
- 實作方式：稠密值陣列，加上「稠密位置 → 槽位」陣列，再加上槽位陣列 `{u32 denseOrNextFree; u32 generation}`。刪除時 swap-and-pop。

- [ ] **Step 1: 寫會失敗的測試**

```cpp
TEST_CASE("Handle packs index and generation", "[core][handle]") {
    auto h = po::Handle<struct T>::make(5, 7);
    REQUIRE(h.index() == 5); REQUIRE(h.generation() == 7); REQUIRE_FALSE(h.isNull());
    REQUIRE(po::Handle<struct T>{}.isNull());
    REQUIRE(po::nextGeneration(4095) == 1);
}
TEST_CASE("SlotMap detects stale handles after reuse", "[core][slotmap]") {
    po::SlotMap<int> m;
    auto a = m.insert(10); m.remove(a);
    auto b = m.insert(20);
    REQUIRE(a.index() == b.index());          // 槽位被重用
    REQUIRE(m.get(a) == nullptr);             // 舊 handle 失效
    REQUIRE(*m.get(b) == 20);
}
TEST_CASE("SlotMap remove keeps dense array packed", "[core][slotmap]") {
    po::SlotMap<int> m;
    auto a = m.insert(1); auto b = m.insert(2); auto c = m.insert(3);
    REQUIRE(m.remove(a)); REQUIRE_FALSE(m.remove(a));
    REQUIRE(m.size() == 2);
    REQUIRE(*m.get(b) == 2); REQUIRE(*m.get(c) == 3);
    REQUIRE(m.values().size() == 2);
}
```

- [ ] **Step 2: 執行，確認失敗**

執行：`cmake --build --preset windows-msvc-debug`
預期：編譯失敗，原因是 `handle.hpp` 不存在。

- [ ] **Step 3: 依上面的 Interfaces 實作 `handle.hpp`、`slot_map.hpp`**

- [ ] **Step 4: 確認測試通過**

執行：`ctest --preset windows-msvc-debug -R "Handle|SlotMap"`
預期：3 個測試全部 PASS。

- [ ] **Step 5: Commit**

```bash
git commit -am "feat(core): 世代式 Handle 與 SlotMap"
```

---

### Task 3: `FixedVector<T, N>`

**Files:**
- Create: `engine/core/fixed_vector.hpp`
- Test: `tests/unit/test_fixed_vector.cpp`、`tests/support/lifetime_tracker.hpp`

**Interfaces:**
- Produces: `po::FixedVector<T, N>`
  - 方法：`push_back(const T&)`、`push_back(T&&)`、`T& emplace_back(Args&&...)`、`pop_back()`、`operator[]`、`size()`、`capacity()`（static constexpr）、`empty()`、`full()`、`clear()`、`begin()/end()`、`eraseSwap(u32 i)`、`erase(u32 i)`（保持順序）。
  - 必須支援複製與移動建構、指派。
  - 儲存方式：`alignas(T) std::byte storage_[sizeof(T) * N]`，用 placement new 建構，手動呼叫解構子。
  - 溢位時觸發 `PO_ASSERT`。
- Produces（測試輔助）：`po::test::LifetimeTracker`
  - 用 static 計數器記錄建構、複製、移動、解構次數，提供 `static void reset()` 和 `static int alive()`。
  - Task 10 會重用這個輔助工具。

- [ ] **Step 1: 寫會失敗的測試**

```cpp
TEST_CASE("FixedVector constructs and destroys exactly once", "[core][fixedvector]") {
    using po::test::LifetimeTracker; LifetimeTracker::reset();
    {
        po::FixedVector<LifetimeTracker, 4> v;
        v.emplace_back(); v.emplace_back(); v.emplace_back();
        v.eraseSwap(0);
        REQUIRE(v.size() == 2); REQUIRE(LifetimeTracker::alive() == 2);
        auto copy = v; REQUIRE(LifetimeTracker::alive() == 4);
    }
    REQUIRE(LifetimeTracker::alive() == 0);
}
TEST_CASE("FixedVector ordered erase keeps order", "[core][fixedvector]") {
    po::FixedVector<int, 8> v; for (int i = 0; i < 5; ++i) v.push_back(i);
    v.erase(1);
    REQUIRE(std::vector<int>(v.begin(), v.end()) == std::vector<int>{0, 2, 3, 4});
}
TEST_CASE("FixedVector overflow asserts", "[core][fixedvector]") {
    // 安裝會丟出例外的 assert handler（同 Task 1）
    po::FixedVector<int, 2> v; v.push_back(1); v.push_back(2);
    REQUIRE(v.full());
    REQUIRE_THROWS(v.push_back(3));
}
```

把 Task 1 的 `throwingHandler` 移到 `tests/support/assert_capture.hpp`，提供 RAII 類別 `po::test::ScopedThrowingAsserts`，之後的測試都用它。

- [ ] **Step 2: 執行，確認失敗**（編譯失敗）
- [ ] **Step 3: 實作**
- [ ] **Step 4: 確認測試通過**

執行：`ctest --preset windows-msvc-debug -R FixedVector`
預期：3 個測試 PASS。

- [ ] **Step 5: Commit** `feat(core): FixedVector 固定容量容器`

---

### Task 4: `RingBuffer<T, N>`

**Files:**
- Create: `engine/core/ring_buffer.hpp`
- Test: `tests/unit/test_ring_buffer.cpp`

**Interfaces:**
- Produces: `po::RingBuffer<T, N>`
  - 用 `static_assert(N > 0 && (N & (N - 1)) == 0)` 限制 N 必須是 2 的次方。
  - 方法：`push(const T&)`（滿了就覆寫最舊的）、`size()`、`full()`、`clear()`、`operator[](u32 i)`（0 = 最舊）、`back()`（最新）。
  - 索引用 `& (N - 1)` 計算。
  - T 必須是 trivially copyable（用 `static_assert` 檢查）。

- [ ] **Step 1: 寫會失敗的測試**

```cpp
TEST_CASE("RingBuffer overwrites oldest when full", "[core][ring]") {
    po::RingBuffer<int, 4> r;
    for (int i = 0; i < 6; ++i) r.push(i);
    REQUIRE(r.size() == 4); REQUIRE(r.full());
    REQUIRE(r[0] == 2); REQUIRE(r[3] == 5); REQUIRE(r.back() == 5);
}
TEST_CASE("RingBuffer push never allocates", "[core][ring][alloc]") {
    po::RingBuffer<int, 1024> r;
    po::test::AllocScope scope;
    for (int i = 0; i < 5000; ++i) r.push(i);
    REQUIRE(scope.count() == 0);
}
```

- Produces（測試輔助，本 task 建立）：`tests/support/alloc_counter.{hpp,cpp}`
  - 在 `alloc_counter.cpp` 取代全域的 `operator new`（包含 sized、aligned、nothrow 版本），每次呼叫就把 thread_local 計數器加 1。
  - `po::test::AllocScope`：建構時記下目前計數，`u64 count() const` 回傳從建構到現在的新增配置次數。

- [ ] **Step 2: 執行，確認失敗**
- [ ] **Step 3: 實作 `ring_buffer.hpp` 和 `alloc_counter`**
- [ ] **Step 4: 確認測試通過**

執行：`ctest --preset windows-msvc-debug -R RingBuffer`
預期：2 個測試 PASS。

- [ ] **Step 5: Commit** `feat(core): RingBuffer 與測試用配置計數器`

---

### Task 5: `FrameArena` 與 `PoolAllocator<T>`

**Files:**
- Create: `engine/core/frame_arena.hpp/.cpp`、`engine/core/pool_allocator.hpp`
- Test: `tests/unit/test_allocators.cpp`

**Interfaces:**
- Produces: `po::FrameArena`
  - 建構：`explicit FrameArena(std::size_t capacityBytes)`，一次配置所需記憶體，用 `std::unique_ptr<std::byte[]>` 持有。
  - `void* allocate(std::size_t size, std::size_t align)`：空間不足時觸發 `PO_ASSERT` 並回傳 `nullptr`。
  - `template <class T, class... A> T* make(A&&...)`：用 `static_assert(std::is_trivially_destructible_v<T>)` 限制只能放不需要解構的型別。
  - `template <class T> std::span<T> makeArray(std::size_t n)`：元素用值初始化（value-initialized）。
  - `void reset()`
  - `std::size_t used() const`、`capacity() const`、`highWater() const`
- Produces: `po::PoolAllocator<T>`
  - 建構：`explicit PoolAllocator(u32 capacity)`。
  - `template <class... A> T* create(A&&...)`：滿了回傳 `nullptr`。
  - `void destroy(T*)`
  - `u32 size() const`、`u32 capacity() const`
  - 實作方式：每個槽位是 `union Slot { Slot* next; alignas(T) std::byte obj[sizeof(T)]; }`，用侵入式自由清單管理空槽位。

- [ ] **Step 1: 寫會失敗的測試**

```cpp
TEST_CASE("FrameArena honours alignment and resets", "[core][arena]") {
    po::FrameArena a(1024);
    a.allocate(3, 1);
    void* p = a.allocate(16, 64);
    REQUIRE(reinterpret_cast<std::uintptr_t>(p) % 64 == 0);
    auto used = a.used(); a.reset();
    REQUIRE(a.used() == 0); REQUIRE(a.highWater() >= used);
}
TEST_CASE("FrameArena overflow asserts", "[core][arena]") {
    po::test::ScopedThrowingAsserts guard;
    po::FrameArena a(64);
    REQUIRE_THROWS(a.allocate(128, 8));
}
TEST_CASE("PoolAllocator reuses freed slots without heap traffic", "[core][pool]") {
    po::PoolAllocator<double> pool(2);
    auto* x = pool.create(1.0); auto* y = pool.create(2.0);
    REQUIRE(pool.create(3.0) == nullptr);
    po::test::AllocScope scope;
    pool.destroy(x);
    auto* z = pool.create(4.0);
    REQUIRE(z == x); REQUIRE(*y == 2.0); REQUIRE(scope.count() == 0);
}
```

- [ ] **Step 2: 執行，確認失敗**
- [ ] **Step 3: 實作**
- [ ] **Step 4: 確認測試通過**

執行：`ctest --preset windows-msvc-debug -R "Arena|Pool"`
預期：3 個測試 PASS。

- [ ] **Step 5: Commit** `feat(core): FrameArena 與 PoolAllocator`

---

### Task 6: `Pcg32` 亂數與 `Fnv1a64` 狀態雜湊

**Files:**
- Create: `engine/core/rng.hpp`、`engine/core/hash.hpp`
- Test: `tests/unit/test_rng_hash.cpp`

**Interfaces:**
- Produces: `po::Pcg32`
  - 建構：`Pcg32(u64 seed, u64 stream)`，採用 PCG 官方的 `pcg32_srandom_r` 初始化流程。
  - `u32 next()`
  - `f32 nextFloat01()`：計算方式為 `(next() >> 8) * 0x1p-24f`。
  - `u32 nextBelow(u32 bound)`：用拒絕取樣（rejection sampling）確保結果沒有偏差。
  - `f32 range(f32 lo, f32 hi)`
- Produces: `po::Fnv1a64`
  - `u64 state = 0xcbf29ce484222325ULL`
  - `void bytes(const void*, std::size_t)`
  - `template <class T> void value(const T&)`：要求 `std::is_trivially_copyable_v<T>`。
  - `u64 digest() const`
  - 浮點數一律用 `std::bit_cast` 取位元表示後再雜湊；寫入前先把 `-0.0f` 正規化成 `0.0f`。

- [ ] **Step 1: 寫會失敗的測試**（期望值取自 PCG 官方 demo 與 FNV 規格）

```cpp
TEST_CASE("Pcg32 matches reference sequence", "[core][rng]") {
    po::Pcg32 r(42u, 54u);
    REQUIRE(r.next() == 0xa15c02b7u); REQUIRE(r.next() == 0x7b47f409u); REQUIRE(r.next() == 0xba1d3330u);
}
TEST_CASE("Pcg32 nextBelow stays in range", "[core][rng]") {
    po::Pcg32 r(1, 1);
    for (int i = 0; i < 10000; ++i) REQUIRE(r.nextBelow(7) < 7u);
}
TEST_CASE("Fnv1a64 matches reference vectors", "[core][hash]") {
    po::Fnv1a64 h; REQUIRE(h.digest() == 0xcbf29ce484222325ULL);
    h.bytes("a", 1); REQUIRE(h.digest() == 0xaf63dc4c8601ec8cULL);
    po::Fnv1a64 p, n; p.value(0.0f); n.value(-0.0f); REQUIRE(p.digest() == n.digest());
}
```

- [ ] **Step 2: 執行，確認失敗**
- [ ] **Step 3: 實作**
- [ ] **Step 4: 確認測試通過**

執行：`ctest --preset windows-msvc-debug -R "Pcg32|Fnv1a64"`
預期：3 個測試 PASS。

- [ ] **Step 5: Commit** `feat(core): PCG32 亂數與 FNV-1a 狀態雜湊`

---

### Task 7: 元件註冊與型別資訊

**Files:**
- Create: `engine/ecs/entity.hpp`、`engine/ecs/component.hpp`、`engine/ecs/component.cpp`
- Test: `tests/ecs/test_component.cpp`

**Interfaces:**
- Produces:

```cpp
namespace po::ecs {
using Entity = Handle<struct EntityTag>;
using ComponentId = u16;
inline constexpr ComponentId kMaxComponents = 64;
inline constexpr ComponentId kInvalidComponent = 0xFFFF;
enum class Storage : u8 { Table, Sparse };
template <class T> inline constexpr Storage kStorageOf = Storage::Table;   // 使用者可特化
struct ComponentInfo {
    const char* name; u32 size; u32 align; Storage storage; bool trivial;
    void (*moveConstruct)(void* dst, void* src);   // 搬移建構後，會解構 src
    void (*destroy)(void* p);
};
struct ComponentMask {
    u64 bits = 0;
    void set(ComponentId); void reset(ComponentId); bool test(ComponentId) const;
    bool containsAll(ComponentMask) const; bool intersects(ComponentMask) const;
    friend bool operator==(ComponentMask, ComponentMask) = default;
};
class ComponentTypes {                 // 每個 World 各自擁有一份
public:
    template <class T> ComponentId registerType(const char* name);   // 依呼叫順序分配 ID
    template <class T> ComponentId id() const;   // 未註冊時觸發 PO_ASSERT
    const ComponentInfo& info(ComponentId) const;
    u32 count() const;
};
}
```

- 實作決定（與規格的差異）：規格寫「元件型別 ID 在編譯期決定」，這裡改為**由 World 明確註冊、依註冊順序分配 ID**。理由：
  - ID 在不同建置之間保持穩定，不受連結順序影響，對確定性和存檔更安全。
  - 仍然不使用 RTTI。
- `id<T>()` 的查表方式：每個型別用一個 template static 的 `TypeKey` 位址當作 key，查 `FixedVector<std::pair<const void*, ComponentId>, 64>`（線性搜尋）。這張表不影響遍歷順序。
- `trivial` 欄位等於 `std::is_trivially_copyable_v<T> && std::is_trivially_destructible_v<T>`。

- [ ] **Step 1: 寫會失敗的測試**

```cpp
struct Pos { float x, y; }; struct Tag {};
struct Stunned { float t; };
template <> inline constexpr po::ecs::Storage po::ecs::kStorageOf<Stunned> = po::ecs::Storage::Sparse;

TEST_CASE("Component ids follow registration order", "[ecs][component]") {
    po::ecs::ComponentTypes types;
    REQUIRE(types.registerType<Pos>("Pos") == 0);
    REQUIRE(types.registerType<Stunned>("Stunned") == 1);
    REQUIRE(types.id<Pos>() == 0);
    REQUIRE(types.info(0).size == sizeof(Pos));
    REQUIRE(types.info(1).storage == po::ecs::Storage::Sparse);
    REQUIRE(types.info(0).trivial);
}
TEST_CASE("Unregistered component asserts", "[ecs][component]") {
    po::test::ScopedThrowingAsserts g; po::ecs::ComponentTypes types;
    REQUIRE_THROWS(types.id<Tag>());
}
TEST_CASE("ComponentMask containment", "[ecs][component]") {
    po::ecs::ComponentMask a, b; a.set(1); a.set(3); b.set(3);
    REQUIRE(a.containsAll(b)); REQUIRE_FALSE(b.containsAll(a)); REQUIRE(a.intersects(b));
}
```

- [ ] **Step 2: 執行，確認失敗**
- [ ] **Step 3: 實作**
- [ ] **Step 4: 確認測試通過**

執行：`ctest --preset windows-msvc-debug -R "Component"`
預期：3 個測試 PASS。

- [ ] **Step 5: Commit** `feat(ecs): 元件註冊、型別資訊與遮罩`

---

### Task 8: `ChunkAllocator`

**Files:**
- Create: `engine/ecs/chunk_allocator.hpp/.cpp`
- Test: `tests/ecs/test_chunk_allocator.cpp`

**Interfaces:**
- Produces: `po::ecs::ChunkAllocator`
  - `static constexpr std::size_t kChunkSize = 16 * 1024, kChunkAlign = 64;`
  - `std::byte* acquire()`：優先從自由清單取用；清單空了才用 `::operator new(kChunkSize, std::align_val_t{kChunkAlign})` 配置。
  - `void release(std::byte*)`：放回自由清單，不歸還給作業系統。
  - `std::size_t liveChunks() const`、`std::size_t pooledChunks() const`
  - 解構子負責釋放所有 chunk。
  - 不能複製，可以移動。

- [ ] **Step 1: 寫會失敗的測試**

```cpp
TEST_CASE("ChunkAllocator recycles chunks", "[ecs][chunk]") {
    po::ecs::ChunkAllocator ca;
    auto* a = ca.acquire();
    REQUIRE(reinterpret_cast<std::uintptr_t>(a) % 64 == 0);
    ca.release(a);
    REQUIRE(ca.liveChunks() == 0); REQUIRE(ca.pooledChunks() == 1);
    po::test::AllocScope s;
    REQUIRE(ca.acquire() == a); REQUIRE(s.count() == 0);
}
```

- [ ] **Step 2–4: 確認失敗 → 實作 → 確認通過**

執行：`ctest --preset windows-msvc-debug -R ChunkAllocator`
預期：PASS。

- [ ] **Step 5: Commit** `feat(ecs): 16KiB 對齊 chunk 配置器`

---

### Task 9: `Archetype`：SoA chunk 佈局與 swap-remove

**Files:**
- Create: `engine/ecs/archetype.hpp/.cpp`
- Test: `tests/ecs/test_archetype.cpp`

**Interfaces:**
- Consumes：
  - Task 7 的 `ComponentTypes`、`ComponentInfo`、`ComponentMask`、`Entity`。
  - Task 8 的 `ChunkAllocator`。
- Produces:

```cpp
namespace po::ecs {
inline constexpr u32 kNoArchetype = 0xFFFFFFFF;
struct RowSlot { u32 chunk; u32 row; };
class Archetype {
public:
    Archetype(u32 id, std::span<const ComponentId> sortedTableIds, const ComponentTypes&, ChunkAllocator&);
    ~Archetype();                                  // 解構所有列，並歸還 chunk
    u32 id() const; ComponentMask mask() const;
    std::span<const ComponentId> componentIds() const;
    u32 capacityPerChunk() const; u32 chunkCount() const; u32 rowsInChunk(u32 chunk) const; u32 size() const;
    RowSlot allocateRow(Entity e);                 // 元件記憶體尚未初始化
    // 用「最後一個 chunk 的最後一列」補到 slot。回傳被搬過來的 Entity；
    // 如果 slot 本身就是最後一列，回傳 null。
    // destroyComponents=false 表示元件已經被搬走（用於 archetype 之間的移轉）。
    Entity removeRow(RowSlot slot, bool destroyComponents);
    Entity* entities(u32 chunk);
    void* column(u32 chunk, ComponentId id);       // 沒有這個元件時回傳 nullptr
    template <class T> std::span<T> span(u32 chunk, ComponentId id);
    int columnIndex(ComponentId id) const;
    u32 addEdge(ComponentId) const;  void setAddEdge(ComponentId, u32);
    u32 removeEdge(ComponentId) const; void setRemoveEdge(ComponentId, u32);
};
}
```

- Archetype 只管理 **Table 類型**的元件，Sparse 元件不進 archetype。
- **Chunk 佈局演算法**（簽章決定不了，必須照這個做）：
  - 先放 `Entity` 陣列，接著依 `sortedTableIds` 的順序放每一欄。
  - 每欄的起點都向上對齊到該元件的 `align`。
  - `capacityPerChunk` 的算法：從 `n = kChunkSize / (sizeof(Entity) + Σsize)` 開始，計算加上對齊填充後的總長度；超過 `kChunkSize` 就 `n--` 重算，直到放得下。
  - 每欄的位移量（offset）在建構時算好，存成 `FixedVector<u32, kMaxComponents>`。
- **removeRow 的規則**：
  - 補洞的資料一律來自最後一個 chunk 的最後一列，讓所有 chunk 保持緊密。
  - 最後一個 chunk 清空時，立即呼叫 `release` 歸還。

- [ ] **Step 1: 寫會失敗的測試**

```cpp
struct alignas(64) Big { float v[16]; };
TEST_CASE("Archetype columns respect component alignment", "[ecs][archetype]") {
    // 註冊 Pos 和 Big，建立 archetype{Pos, Big}，配置 capacityPerChunk()+1 列（佔用 2 個 chunk）
    // 檢查兩個 chunk 中 Big 欄的 column 指標 % 64 == 0
    // 檢查 capacityPerChunk()*(sizeof(Entity)+sizeof(Pos)+sizeof(Big)) <= 16384
}
TEST_CASE("Archetype removeRow fills hole from last row and frees empty chunk", "[ecs][archetype]") {
    // 先配置 capacity+1 列（第 2 個 chunk 只有 1 列，屬於 entity Z）
    // removeRow({0,0}) 必須回傳 Z，且 Z 的元件資料出現在 {0,0}
    // 之後 chunkCount()==1、allocator.liveChunks()==1
}
TEST_CASE("Archetype removing the very last row returns null and keeps state", "[ecs][archetype]") {
    // 配置 1 列後 removeRow({0,0}, true)，回傳值 isNull()；size()==0；chunkCount()==0
}
```

這三個測試照註解寫成完整的斷言。期望值就是註解中寫的那些數字和條件。

- [ ] **Step 2–4: 確認失敗 → 實作 → 確認通過**

執行：`ctest --preset windows-msvc-debug -R Archetype`
預期：3 個測試 PASS。

- [ ] **Step 5: Commit** `feat(ecs): Archetype SoA chunk 佈局與 swap-remove`

---

### Task 10: `World`：實體生命週期、archetype 移轉圖與 Sparse 元件

**Files:**
- Create: `engine/ecs/world.hpp/.cpp`、`engine/ecs/sparse_set.hpp`
- Test: `tests/ecs/test_world.cpp`

**Interfaces:**
- Consumes：Task 7–9。
- Produces:

```cpp
namespace po::ecs {
struct EntityRecord { u32 archetype; u32 chunk; u32 row; u32 generation; };
class ISparseStorage { public: virtual ~ISparseStorage() = default; virtual void remove(Entity) = 0; virtual bool contains(Entity) const = 0; };
template <class T> class SparseSet final : public ISparseStorage {
public:
    static constexpr u32 kPageSize = 4096;
    T& emplace(Entity, T value); T* get(Entity); bool contains(Entity) const override; void remove(Entity) override;
    std::span<Entity> entities(); std::span<T> values(); u32 size() const;
};
class World {
public:
    World(); ~World();
    World(const World&) = delete; World& operator=(const World&) = delete;
    template <class T> ComponentId registerComponent(const char* name);
    Entity spawn();
    template <class... Ts> Entity spawnWith(Ts&&... comps);
    void destroy(Entity e);
    bool alive(Entity e) const;
    template <class T, class... A> T& add(Entity e, A&&... args);   // 元件已存在時覆寫
    template <class T> void remove(Entity e);                       // 元件不存在時不做事
    template <class T> T* get(Entity e);
    template <class T> bool has(Entity e) const;
    u32 entityCount() const; u32 archetypeCount() const;
    const Archetype& archetype(u32 id) const;
    const ComponentTypes& types() const; ChunkAllocator& chunks();
};
}
```

- 新增或移除 Table 元件時的流程：
  1. 查 `addEdge` 或 `removeEdge`。沒有快取就用排序後的 ID 組合，在 `std::map<std::vector<ComponentId>, u32>` 中查找或新建 archetype，再把結果寫回邊快取。這張 map 只在建立 archetype 時使用，不影響遍歷順序。
  2. 在新的 archetype 配置一列，把共同的元件用 `moveConstruct` 搬過去。
  3. 舊的 archetype 呼叫 `removeRow(slot, false)`。
  4. 更新被移動的 entity 和被搬來補洞的 entity 的 `EntityRecord`。
- Sparse 元件只存在 `SparseSet<T>`，不會改變 entity 所在的 archetype。
- `destroy` 會依序：解構 Table 元件、從每個 Sparse 儲存移除、世代號加 1、把索引放進自由清單（FIFO，讓重用順序確定）。
- 空 archetype（沒有任何 Table 元件）的 id 固定為 0。

- [ ] **Step 1: 寫會失敗的測試**

```cpp
TEST_CASE("World add/remove migrates between archetypes", "[ecs][world]") {
    po::ecs::World w; w.registerComponent<Pos>("Pos"); w.registerComponent<Vel>("Vel");
    auto e = w.spawnWith(Pos{1, 2});
    w.add<Vel>(e, Vel{3, 4});
    REQUIRE(w.get<Pos>(e)->x == 1); REQUIRE(w.get<Vel>(e)->y == 4);
    w.remove<Pos>(e);
    REQUIRE_FALSE(w.has<Pos>(e)); REQUIRE(w.get<Vel>(e)->x == 3);
    auto before = w.archetypeCount();
    w.add<Pos>(e, Pos{}); w.remove<Pos>(e);          // 第二次走同一條邊，不新增 archetype
    REQUIRE(w.archetypeCount() == before);
}
TEST_CASE("World keeps records valid after swap-remove", "[ecs][world]") {
    // 生成 1000 個帶 Pos{i,0} 的實體；依固定的 Pcg32(7,7) 順序刪除其中 500 個
    // 剩下的每個實體 get<Pos>(e)->x 仍等於它當初的 i
}
TEST_CASE("Destroyed entity handles become stale", "[ecs][world]") {
    // destroy(e) 之後 alive(e)==false、get<Pos>(e)==nullptr；再 spawn 一個重用同索引，舊 e 仍然 !alive
}
TEST_CASE("Sparse components do not change archetype", "[ecs][world][sparse]") {
    // 註冊 Stunned（Sparse），add<Stunned> 前後 archetype id 相同；has<Stunned> 正確；destroy 後已從 sparse set 移除
}
TEST_CASE("Non-trivial components are constructed and destroyed exactly once", "[ecs][world]") {
    // 用 LifetimeTracker 加一個含 std::string 的元件：spawn、經過 3 次 archetype 移轉、destroy 一半、World 解構
    // 最後 LifetimeTracker::alive()==0
}
```

- [ ] **Step 2–4: 確認失敗 → 實作 → 確認通過**

執行：`ctest --preset windows-msvc-debug -R "World|Sparse"`
預期：5 個測試 PASS。

- [ ] **Step 5: Commit** `feat(ecs): World 生命週期、archetype 移轉圖與 sparse 儲存`

---

### Task 11: 查詢 `Query` 與查詢快取

**Files:**
- Create: `engine/ecs/query.hpp`，並修改 `engine/ecs/world.hpp/.cpp`
- Test: `tests/ecs/test_query.cpp`

**Interfaces:**
- Produces:

```cpp
template <class... Ts> struct Without {};
// World 新增：
template <class... Include, class... Exclude>
QueryView<Include...> query(Without<Exclude...> = {});
struct QueryCacheStats { u64 lookups; u64 archetypesScanned; };
QueryCacheStats queryCacheStats() const;

template <class... Ts> class QueryView {
public:
    template <class Fn> void each(Fn&& fn);        // fn(Entity, Ts&...)
    template <class Fn> void eachChunk(Fn&& fn);   // fn(std::span<Entity>, std::span<Ts>...)；只允許 Table 元件（static_assert）
    u32 count();
};
```

- **查詢快取**：
  - key 是 `(includeTableMask, excludeMask)`，對應的值是 `{ std::vector<u32> archetypes; u32 scannedUpTo; }`。
  - 每次查詢只掃描 `scannedUpTo` 之後新建立的 archetype。
  - 快取存在 `std::vector`，用線性搜尋（查詢種類不多）。
- **include 裡的 Sparse 元件**：
  - 先用所有 Table 元件決定要遍歷的 archetype。
  - 再對每個 entity 檢查 `SparseSet::contains`。
  - 如果 include **全部**都是 Sparse 元件，就直接遍歷其中最小的 SparseSet。
- **遍歷保護**：
  - `World` 持有 `u32 iterationDepth_`，`each` 和 `eachChunk` 期間會遞增。
  - 遍歷期間呼叫 `add`、`remove`、`destroy`、`spawn`，會觸發 `PO_ASSERT("structural change during iteration; use commands()")`。
- 遍歷順序：archetype 的 id 遞增，接著 chunk 遞增，最後 row 遞增。

- [ ] **Step 1: 寫會失敗的測試**

```cpp
TEST_CASE("Query visits matching archetypes only", "[ecs][query]") {
    // 生成 3 個 {Pos}、2 個 {Pos,Vel}、1 個 {Vel}
    // query<Pos>().count()==5；query<Pos,Vel>().count()==2；query<Pos>(Without<Vel>{}).count()==3
}
TEST_CASE("Query cache picks up archetypes created later", "[ecs][query]") {
    // 先執行 query<Pos>().count()；之後才建立新 archetype {Pos,Big} 的實體
    // 同一個查詢再算一次，結果包含新實體；queryCacheStats().archetypesScanned 只增加新建的 archetype 數
}
TEST_CASE("eachChunk yields contiguous spans", "[ecs][query]") {
    // 10000 個 {Pos,Vel}：eachChunk 內 pos[i].x += vel[i].x；所有 span 長度總和 == 10000
    // chunk 數 == ceil(10000 / capacityPerChunk)
}
TEST_CASE("Structural change during iteration asserts", "[ecs][query]") {
    po::test::ScopedThrowingAsserts g;
    // 在 each 的回呼中呼叫 w.add<Vel>(e, {})，REQUIRE_THROWS
}
TEST_CASE("Mixed sparse/table query filters by sparse membership", "[ecs][query][sparse]") {
    // 5 個 {Pos}，其中 2 個 add<Stunned>；query<Pos,Stunned>().count()==2
}
TEST_CASE("Iteration over existing archetypes does not allocate", "[ecs][query][alloc]") {
    // 預熱一次查詢後，AllocScope 包住第二次 each：count()==0
}
```

- [ ] **Step 2–4: 確認失敗 → 實作 → 確認通過**

執行：`ctest --preset windows-msvc-debug -R Query`
預期：6 個測試 PASS。

- [ ] **Step 5: Commit** `feat(ecs): 帶增量快取的查詢與遍歷保護`

---

### Task 12: `CommandBuffer`

**Files:**
- Create: `engine/ecs/command_buffer.hpp/.cpp`，並修改 `world.hpp`（新增 `CommandBuffer& commands();`）
- Test: `tests/ecs/test_command_buffer.cpp`

**Interfaces:**
- Produces: `po::ecs::CommandBuffer`
  - `Entity spawn()`：**立刻**在空 archetype（id 0）建立實體並回傳。空 archetype 不會被任何查詢遍歷，所以在遍歷中呼叫也安全，可以繞過遍歷保護。
  - `template <class T> void add(Entity, T value)`
  - `template <class T> void remove(Entity)`
  - `void destroy(Entity)`
  - `void flush(World&)`
  - `u32 pending() const`
- 儲存方式：`std::vector<Op>` 加上 `std::vector<std::byte>` payload，元件資料依各自的對齊放進 payload。
  - `flush` 依寫入順序執行，之後呼叫 `clear()`，但保留容量。因此穩定狀態下不會再配置記憶體。
- 已經死掉的 entity：對它的操作會**靜默跳過**，但要計入 `skippedOps()`，方便除錯。

- [ ] **Step 1: 寫會失敗的測試**

```cpp
TEST_CASE("CommandBuffer applies ops in recorded order", "[ecs][cmd]") {
    // each 中對每個 {Pos} 呼叫 commands().add<Vel>；遍歷結束前 query<Vel>().count()==0；flush 後 ==N
}
TEST_CASE("CommandBuffer skips ops on entities destroyed earlier in the buffer", "[ecs][cmd]") {
    // cmd.destroy(e); cmd.add<Vel>(e, {}); flush：不當機；alive(e)==false
    // 新 spawn 的實體重用同一個索引時沒有 Vel；skippedOps()==1
}
TEST_CASE("Steady-state flush does not allocate", "[ecs][cmd][alloc]") {
    // 用相同的操作量預熱 1 輪後，第 2 輪錄製加上 flush 的 AllocScope count()==0
    // （archetype 已經存在、chunk 也已經在池中）
}
```

- [ ] **Step 2–4: 確認失敗 → 實作 → 確認通過**

執行：`ctest --preset windows-msvc-debug -R CommandBuffer`
預期：3 個測試 PASS。

- [ ] **Step 5: Commit** `feat(ecs): 延遲結構變更的 CommandBuffer`

---

### Task 13: `Scheduler` 與 `FixedStepClock`

**Files:**
- Create: `engine/ecs/scheduler.hpp/.cpp`、`engine/core/fixed_step_clock.hpp/.cpp`
- Test: `tests/ecs/test_scheduler.cpp`、`tests/unit/test_fixed_step_clock.cpp`

**Interfaces:**
- Produces:

```cpp
namespace po::ecs {
enum class Phase : u8 { Input, PreSim, Physics, PostSim, Rules, Record, Count };
struct TickContext { u64 tick; f32 dt; };
using SystemFn = void (*)(World&, const TickContext&);
struct SystemStat { const char* name; Phase phase; f64 lastMs; f64 avgMs; };
class Scheduler {
public:
    void add(Phase phase, const char* name, SystemFn fn);   // 同一階段內依加入順序執行
    void tick(World& w, const TickContext& ctx);            // 依階段順序執行，最後呼叫 w.commands().flush(w)
    std::span<const SystemStat> stats() const;
};
}
namespace po {
class FixedStepClock {
public:
    explicit FixedStepClock(f64 tickSeconds = 1.0 / 60.0, int maxStepsPerFrame = 5);
    int advance(f64 frameSeconds);   // 回傳本幀要跑幾步；超過上限時丟棄多餘的累積時間
    f64 alpha() const;               // [0, 1)
    u64 tickCount() const;           // 累計已發出的步數
    f64 tickSeconds() const;
};
}
```

- 系統用函式指標，不用 `std::function`，避免配置記憶體與型別抹除。
- 計時用 `std::chrono::steady_clock`；`avgMs` 用 EMA 計算，α=0.1。

- [ ] **Step 1: 寫會失敗的測試**

```cpp
TEST_CASE("Scheduler runs phases in order then flushes commands", "[ecs][scheduler]") {
    // 用 static std::vector<int> trace：分別在 Rules(3)、Input(1)、PreSim(2) 加入 3 個系統
    // tick 後 trace == {1,2,3}；Rules 系統裡錄製的 commands().add 在 tick 結束後已經生效
}
TEST_CASE("FixedStepClock emits whole steps and keeps remainder", "[core][clock]") {
    po::FixedStepClock c(0.01, 5);
    REQUIRE(c.advance(0.025) == 2); REQUIRE(c.alpha() == Catch::Approx(0.5));
    REQUIRE(c.advance(0.005) == 1); REQUIRE(c.tickCount() == 3);
}
TEST_CASE("FixedStepClock caps catch-up after a long stall", "[core][clock]") {
    po::FixedStepClock c(1.0 / 60.0, 5);
    REQUIRE(c.advance(10.0) == 5);
    REQUIRE(c.alpha() < 1.0);
    REQUIRE(c.advance(1.0 / 60.0) == 1);   // 不會繼續補跑前面被丟棄的時間
}
```

- [ ] **Step 2–4: 確認失敗 → 實作 → 確認通過**

執行：`ctest --preset windows-msvc-debug -R "Scheduler|FixedStepClock"`
預期：3 個測試 PASS。

- [ ] **Step 5: Commit** `feat: 分階段 Scheduler 與固定步長時鐘`

---

### Task 14: SDL3 視窗、主迴圈與無畫面模式

**Files:**
- Create: `engine/platform/sdl_context.hpp/.cpp`、`engine/platform/window.hpp/.cpp`
- Modify: `cmake/Dependencies.cmake`（加入 SDL3 `release-3.2.0` 或更新的 3.2.x tag；`SDL_SHARED=OFF SDL_STATIC=ON`；Linux CI 設定 `SDL_UNIX_CONSOLE_BUILD=ON`）
- Modify: `game/main.cpp`、`game/CMakeLists.txt`、`tests/CMakeLists.txt`

**Interfaces:**
- Produces:
  - `po::SdlContext`：RAII，建構時呼叫 `SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD | SDL_INIT_AUDIO)`，解構時呼叫 `SDL_Quit`。只能 move。
  - `po::Window`：
    - `static std::optional<Window> create(const char* title, int w, int h)`
    - `bool pumpEvents()`：收到關閉事件時回傳 false。
    - `SDL_Window* sdl() const`、`SDL_Renderer* renderer() const`
    - 只能 move；解構時依序呼叫 `SDL_DestroyRenderer`、`SDL_DestroyWindow`。
  - `po_game` 的命令列參數：
    - `--headless-ticks N`：不建立視窗，用 `FixedStepClock` 和 `Scheduler` 直接跑 N 個 tick，印出 `ticks=<N> hash=<16 位十六進位>` 後結束，回傳碼 0。
    - 沒有參數時：開啟 1280×720 的視窗，標題為「螺絲大亂鬥」，每秒在標題列更新 tick 數，背景色 `#1b1f2a`。
  - `game/main.cpp` 的示範系統 `demoIntegrate`（Physics 階段）：
    - 啟動時用 `Pcg32(2026, 12)` 生成 256 個 `{Pos, Vel}`。
    - 每個 tick 執行 `pos += vel * dt`。
    - 雜湊方式：每個 tick 結束後，用 `Fnv1a64` 依遍歷順序雜湊所有 Pos。

- [ ] **Step 1: 在 `tests/CMakeLists.txt` 加入命令列測試**

```cmake
add_test(NAME headless_determinism
         COMMAND ${CMAKE_COMMAND} -DEXE=$<TARGET_FILE:po_game> -P ${CMAKE_CURRENT_SOURCE_DIR}/headless_determinism.cmake)
```

`headless_determinism.cmake` 用 `--headless-ticks 600` 執行兩次，比對兩次的輸出是否完全相同，而且符合 `ticks=600 hash=[0-9a-f]{16}` 這個格式。

- [ ] **Step 2: 執行，確認失敗**

執行：`ctest --preset windows-msvc-debug -R headless_determinism`
預期：FAIL，因為目前的 main 什麼都不輸出。

- [ ] **Step 3: 實作 platform 層和 `main.cpp`**

- [ ] **Step 4: 確認測試通過，並手動開啟視窗**

執行：`ctest --preset windows-msvc-debug -R headless_determinism`
預期：PASS。

執行：`build/windows-msvc-debug/game/Debug/po_game.exe`
預期：出現深色視窗，標題的 tick 數每秒增加約 60，關閉視窗後程式正常結束。

- [ ] **Step 5: Commit** `feat(platform): SDL3 視窗、固定步長主迴圈與無畫面確定性檢查`

---

### Task 15: ECS 效能基準

**Files:**
- Create: `bench/CMakeLists.txt`、`bench/ecs_bench.cpp`、`bench/baseline_sparse.hpp`、`bench/baseline_oop.hpp`
- Modify: `cmake/Dependencies.cmake`（加入 nanobench `v4.3.11`）
- Create: `docs/benchmarks.md`（存放結果表，以及測試環境：CPU、編譯器、Release）

**Interfaces:**
- Consumes：`po::ecs::World`、`QueryView::eachChunk`、`each`。
- Produces：執行檔 `po_bench`，執行後輸出 markdown 表格。比較三種實作：
  - `po::ecs`：archetype 儲存，遍歷用 `eachChunk`。
  - `baseline_sparse`：最小的純 sparse-set registry，每種元件一個 `SparseSet`，遍歷時從最小的集合開始，再對其他集合做 `contains` 檢查。
  - `baseline_oop`：`std::vector<std::unique_ptr<GameObject>>`，每個 `GameObject` 持有 `std::vector<std::unique_ptr<Component>>`，元件用虛擬函式 `update()`。
- 情境（實體數 10k 和 100k 都要跑）：
  1. `iterate2`：`pos += vel * dt`
  2. `iterate4`：再加上 `Rot` 和 `AngVel`，執行 `rot += angVel * dt`
  3. `toggle`：用 `Pcg32(1,1)` 隨機選 10% 的實體，加上再拿掉 `Stunned`。分別測 Table 和 Sparse 兩種儲存方式。
  4. `churn`：生成再刪除 100k 個實體。

- [ ] **Step 1: 實作三個版本與 bench 主程式**（基準不寫測試，正確性靠下一步的總和檢查）

每個情境結束時都計算 Pos 總和，三種實作的結果必須相等（容許 1e-3 的誤差），否則程式以回傳碼 1 結束。

- [ ] **Step 2: 執行 Release 版**

執行：`cmake --preset windows-msvc-release && cmake --build --preset windows-msvc-release --target po_bench && build/windows-msvc-release/bench/Release/po_bench.exe`
預期：
- 印出表格，回傳碼 0。
- `iterate2` 在 100k 時，`po::ecs` 比 `baseline_oop` 快。如果沒有更快，代表佈局可能有問題，要先回頭查 Task 9，不能直接寫進文件。

- [ ] **Step 3: 把結果與測試環境寫入 `docs/benchmarks.md`**

文件中要誠實說明兩點：
- 遊戲內實際的實體數只有數百個。
- 在那個規模下三種實作的差異很小。

- [ ] **Step 4: Commit** `perf(bench): archetype / sparse-set / OOP 三方 ECS 效能基準`

---

### Task 16: CI、格式檢查與架構文件

**Files:**
- Create: `.github/workflows/ci.yml`、`.clang-tidy`、`docs/architecture.md`
- Modify: `README.md`（加入建置指令、架構摘要、連到 `docs/architecture.md` 和 `docs/benchmarks.md`）

**Interfaces:**
- CI 的 job：
  - `windows`：在 `windows-latest` 上 configure `windows-msvc-debug`（加上 `-DPO_WARNINGS_AS_ERRORS=ON -DPO_BUILD_BENCH=OFF`），然後 build 並執行 ctest。
  - `linux-clang`：在 `ubuntu-24.04` 上安裝 `clang-18 ninja-build`，用 `linux-clang-debug` 加上 `-DSDL_UNIX_CONSOLE_BUILD=ON`，然後 build 並執行 ctest。
  - `linux-asan`：同上，改用 `linux-clang-asan` preset（`-fsanitize=address,undefined -fno-omit-frame-pointer`），執行 ctest。
  - `format`：執行 `clang-format --dry-run --Werror`，檢查 `engine/ game/ tests/ bench/` 底下所有 `*.hpp *.cpp`。
- `.clang-tidy` 啟用的規則：`bugprone-*`、`performance-*`、`modernize-use-override`、`cppcoreguidelines-pro-type-member-init`、`readability-identifier-naming`（命名規則同 Global Constraints）。M0 只放設定檔，不在 CI 中強制執行。
- `docs/architecture.md` 的內容：
  - 規格 2.3 的 6 條記憶體規則。
  - 規格 2.4 的 ECS 注意事項：結構變更會讓元件指標失效；swap-remove 會改變遍歷順序。
  - 一張模組相依圖（用 mermaid）。
  - Task 7 的「依註冊順序分配 ID」決策，以及理由。

- [ ] **Step 1: 本機確認格式檢查和全部測試**

執行：`ctest --preset windows-msvc-debug`
預期：全部 PASS。

如果有安裝 LLVM，另外執行：`clang-format --dry-run --Werror` 檢查所有原始碼。
預期：沒有任何輸出。

- [ ] **Step 2: 推上 GitHub 後確認 CI 四個 job 都是綠燈**

推送前先徵詢使用者同意，因為目前 repo 沒有設定 remote。

- [ ] **Step 3: Commit** `ci: Windows/Linux/ASan 建置測試、格式檢查與架構文件`

---

## 後續

M1（機體與沙盒）到 M6 各自另寫一份計畫，等 M0 合併後再撰寫，屆時以 M0 實際做出來的介面為準。
