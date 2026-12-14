# ECS 效能基準：archetype vs sparse-set vs OOP

`nuts_bolts_bench`（`bench/ecs_bench.cpp`）用同一份工作量比較三種實作：

| 實作 | 說明 |
|---|---|
| `nuts_bolts::ecs` | 本引擎的 archetype ECS。Table 元件以 SoA 存在 16 KiB chunk 中，遍歷用 `QueryView::eachChunk`（每個 chunk 拿到連續的 `std::span`）。結構變更直接呼叫 `World::add/remove/spawnWith/destroy`（都在遍歷之外，所以沒有經過 `CommandBuffer`）。 |
| `baseline_sparse` | `bench/baseline_sparse.hpp`：最小的純 sparse-set registry。每種元件一個 `SparseSet`（sparse 索引陣列 + 緊密的 dense 陣列），遍歷從最小的集合開始，依 dense 位置直接讀取該集合自己的值，只對其他集合做 `contains` 檢查並經由 sparse 陣列取值（EnTT 不使用 group 時的作法）。元件型別在編譯期固定（`std::tuple<SparseSet<Cs>...>`），沒有型別抹除，這是此類 registry 的最佳情況。 |
| `baseline_oop` | `bench/baseline_oop.hpp`：典型的「GameObject + 虛擬元件」寫法。`Scene` 持有 `std::vector<std::unique_ptr<GameObject>>`，每個 `GameObject` 持有 `std::vector<std::unique_ptr<Component>>`，每幀對所有物件的所有元件呼叫虛擬 `update()`。元件用 `dynamic_cast` 找兄弟元件（類似 `GetComponent`），但只在 `onAttach()` 時找一次並快取指標，不是每幀搜尋。沒有刻意拖慢：沒有 `shared_ptr`、`std::function`、字串查找。 |

## 情境

每個情境都跑 n = 10,000 與 n = 100,000。初始值由 `Pcg32(2026, 15)` 產生，三種實作共用。
setup（生成實體等）一律在計時區之外；計時區內三種實作做的是相同的邏輯工作。

| 情境 | 計時區內容 | 單位 |
|---|---|---|
| `iterate2` | 實體有 `{Pos, Vel}`，執行一次 `pos += vel * dt` | ns / 實體 |
| `iterate4` | 實體有 `{Pos, Vel, Rot, AngVel}`，一次遍歷中同時做 `pos += vel * dt` 和 `rot += angVel * dt` | ns / 實體 |
| `toggle (Table)` | 用 `Pcg32(1, 1)` 以部分 Fisher-Yates 選出 10% 不重複的實體，全部加上 `StunnedTable`，再全部拿掉。`nuts_bolts::ecs` 會在 archetype 之間搬移（migration） | ns / 被切換的實體 |
| `toggle (Sparse)` | 同上，但元件是 `StunnedSparse`（以型別內的 `static constexpr Storage kStorage = Storage::Sparse;` 宣告），`nuts_bolts::ecs` 不會搬移 archetype | ns / 被切換的實體 |
| `churn` | 生成 n 個 `{Pos, Vel}` 實體，再全部刪除 | ns / 實體 |

`baseline_sparse` 的兩種 toggle 都只是 set 的 insert/remove；`baseline_oop` 的兩種 toggle 都是 `push_back` 一個 `StunnedComponent` 再 `erase` 掉，所以這兩個 baseline 在兩列中做的是一樣的事。
`baseline_oop` 的 churn 以 `Scene::clear()` 刪除（每個物件、每個元件各一次 `delete`）；另外兩者逐一 `destroy`。

### 正確性檢查

計時之前，每個情境會先用同樣的工作量（iterate 跑 10 步；toggle 加完後檢查被 stun 的實體數與其 `Pos`，拿掉後檢查數量歸零；churn 跑兩輪以涵蓋 index 重用）在三種實作上各跑一次，並對所有實體的 `Pos`（iterate4 另含 `Rot`）計算一個與遍歷順序無關的「digest」：

- 每個值的 bit pattern 經 splitmix64 混合後做 wrapping 加總（hash），加上實體數；三種實作每個實體做的浮點運算完全相同（同一個運算式、`/fp:precise`），所以 hash 與數量必須**完全相等**；
- 另外以 `double` 累加的總和必須在相對誤差 1e-3 內相等（方便人眼閱讀）。

任何一項不符就印出是哪個情境、哪個實作不一致，並以回傳碼 1 結束。為了確認這個檢查真的抓得到漏算，開發時曾故意讓 `nuts_bolts::ecs` 跳過第一個 chunk、讓 `baseline_sparse` 跳過 10% 的實體、讓 `baseline_oop` 完全不更新，三種情況都以回傳碼 1 結束（其中「跳過 10%」的總和誤差只有 3.4e-4，只靠總和容差是抓不到的）。

## 測試環境

| 項目 | 值 |
|---|---|
| CPU | AMD Ryzen 7 7700 8-Core Processor（8 核 16 緒） |
| 記憶體 | 32 GB |
| OS | Windows 11 Pro（10.0.26300） |
| 編譯器 | MSVC 19.44.35229（Visual Studio 2022 Build Tools，`_MSC_FULL_VER` 194435229），x64 |
| 組態 | Release：`/O2 /Ob2 /DNDEBUG /W4 /permissive- /utf-8 /fp:precise`（沒有 `/fp:fast`） |
| 基準函式庫 | nanobench v4.3.11，warmup 3、11 個 epoch、每個 epoch 至少 40 ms，取中位數 |

注意：本專案預設 `NUTS_BOLTS_ENABLE_ASSERTS=ON`，**連 Release 也會保留 `NUTS_BOLTS_ASSERT`**（這是遊戲本身出貨時的設定）。
所以下面列兩組數字：預設的 `windows-msvc-release`，以及關掉 assert 的 `windows-msvc-bench`（繼承 release，加上 `-DNUTS_BOLTS_ENABLE_ASSERTS=OFF -DNUTS_BOLTS_BUILD_TESTS=OFF`；測試要求 assert 開啟，所以這個組態不建測試）。

## 結果

單位：中位數 ns（iterate / churn 是每個實體，toggle 是每個被切換的實體；一次切換 = 加上 + 拿掉）。數字越小越好。
每個組態完整執行 3 次，表中每格是 3 次結果（各自已是 nanobench 11 個 epoch 的中位數）的中位數。

### 預設 Release（`NUTS_BOLTS_ENABLE_ASSERTS=ON`）

| 情境 | n | nuts_bolts::ecs | baseline_sparse | baseline_oop | sparse / ecs | oop / ecs |
|---|---:|---:|---:|---:|---:|---:|
| iterate2 | 10,000 | 0.52 | 0.91 | 3.13 | 1.8x | 6.0x |
| iterate4 | 10,000 | 0.83 | 1.82 | 5.54 | 2.2x | 6.7x |
| toggle (Table) | 10,000 | 86.77 | 4.66 | 60.27 | 0.05x | 0.69x |
| toggle (Sparse) | 10,000 | 17.30 | 4.68 | 58.84 | 0.27x | 3.4x |
| churn* | 10,000 | 54.71 | 10.55 | 159.51 | 0.19x | 2.9x |
| iterate2 | 100,000 | 0.54 | 0.94 | 3.33 | 1.7x | 6.2x |
| iterate4 | 100,000 | 0.86 | 1.86 | 7.53 | 2.2x | 8.8x |
| toggle (Table) | 100,000 | 90.31 | 5.95 | 100.67 | 0.07x | 1.11x |
| toggle (Sparse) | 100,000 | 22.60 | 5.81 | 102.64 | 0.26x | 4.5x |
| churn* | 100,000 | 54.88 | 10.81 | 175.45 | 0.20x | 3.2x |

### 關閉 assert（`windows-msvc-bench`，`NUTS_BOLTS_ENABLE_ASSERTS=OFF`）

| 情境 | n | nuts_bolts::ecs | baseline_sparse | baseline_oop | sparse / ecs | oop / ecs |
|---|---:|---:|---:|---:|---:|---:|
| iterate2 | 10,000 | 0.51 | 0.92 | 3.11 | 1.8x | 6.1x |
| iterate4 | 10,000 | 0.82 | 1.81 | 5.56 | 2.2x | 6.8x |
| toggle (Table) | 10,000 | 63.55 | 4.74 | 59.80 | 0.07x | 0.94x |
| toggle (Sparse) | 10,000 | 12.79 | 4.73 | 59.77 | 0.37x | 4.7x |
| churn* | 10,000 | 50.15 | 10.61 | 160.81 | 0.21x | 3.2x |
| iterate2 | 100,000 | 0.53 | 0.95 | 3.30 | 1.8x | 6.2x |
| iterate4 | 100,000 | 0.85 | 1.88 | 7.33 | 2.2x | 8.6x |
| toggle (Table) | 100,000 | 77.89 | 5.88 | 102.75 | 0.08x | 1.32x |
| toggle (Sparse) | 100,000 | 18.04 | 5.76 | 103.63 | 0.32x | 5.7x |
| churn* | 100,000 | 51.04 | 10.78 | 166.45 | 0.21x | 3.3x |

\* churn 中 `baseline_oop` 是用 `Scene::clear()` 一次清空，另外兩者是逐一 `destroy`，刪除方式不同，比值只能當參考。

比值大於 1 表示 `nuts_bolts::ecs` 比較快。

**變異：** 以上數字是 M0 最終修正（`spawnWith` 不再配置暫時的 `std::vector`、archetype 索引改以 `u64` mask 為 key、free list 改為侵入式）之後重新量測的 3 次結果。`nuts_bolts::ecs` 各格三次之間的最小值與最大值相差都在約 3% 以內（最大的是 toggle (Table) 100k 關 assert，76.3 到 78.5 ns）。`baseline_oop` 在 100k 的遍歷最受記憶體存取模式影響：先前曾單獨量到 iterate4 12.9 ns，所以 100k 的 OOP 遍歷數字請當作「至少這麼慢」。
和修正前相比，churn 從約 84 到 92 ns 降到約 50 到 55 ns；開啟 assert 時 toggle (Sparse) 略慢（10k 14.8 → 17.3 ns），因為 `ComponentTypes::id<T>()` 多了一個比對儲存方式的 `NUTS_BOLTS_ASSERT`，關閉 assert 時沒有差異。
之後 `ComponentTypes::id<T>()` 從線性搜尋改成以型別索引直接查表（O(1)）。改完後在 `windows-msvc-release` 單次重跑，`nuts_bolts::ecs` 各格與上表相差都在約 6% 以內（toggle (Table) 10k 86.8 → 81.2 ns、toggle (Sparse) 10k 17.3 → 16.4 ns），屬於量測變異範圍，所以上表沒有重新量測。

## 解讀

- **線性遍歷是 archetype 的強項。** `iterate2`/`iterate4` 中 `nuts_bolts::ecs` 比 sparse-set 快約 1.8 到 2.2 倍、比 OOP 快約 6 到 9 倍（兩個組態都是）：每個 chunk 是連續的 SoA 陣列，內層迴圈沒有分支、沒有間接存取。sparse-set 只有驅動的集合是依序讀取，其他元件每個實體都要做 `contains` 檢查並經由 sparse 陣列間接取值；OOP 每個元件一次虛擬呼叫，加上透過快取指標存取另一塊 heap 記憶體。
- **結構變更是 archetype 的代價。** `toggle (Table)` 每次加／拿元件都要把整列資料搬到另一個 archetype，約 64 到 90 ns，比 sparse-set 的 set insert/remove（約 5 到 6 ns）慢 13 到 19 倍。和 OOP 的 `make_unique` + `vector::erase` 相比：**在 10k 時 `nuts_bolts::ecs` 比 OOP 慢**（OOP 只花 `nuts_bolts::ecs` 的 0.69 倍到 0.94 倍時間），在 100k 時才略快（1.1 到 1.3 倍）。這正是引擎提供 `Storage::Sparse` 的原因：同樣的 toggle 改用 Sparse 元件後降到 13 到 23 ns，但仍比純 sparse-set baseline 慢約 2.7 到 3.9 倍（`World::add/remove` 多了存活檢查、元件 id 查找與分頁的 sparse 陣列）。
- **`nuts_bolts::ecs` 的 spawn/destroy 仍比 sparse-set baseline 慢**（churn 約 50 到 55 ns 對 10 到 11 ns，約 5 倍）。主要是設計上的成本：要找 archetype（以 `u64` mask 查 `std::map`）、在 chunk 中配置列、destroy 時 swap-remove 並更新被搬移實體的紀錄、清掉所有 sparse storage。對 OOP 約快 2.9 到 3.3 倍，但如上所述 OOP 用的是一次清空，比較方式不完全對等。
- **OOP baseline 在這裡算是被「善待」了**：所有物件在一個乾淨的 heap 上依序配置，記憶體位置相當連續。真實遊戲中物件會在不同時間生成與銷毀，heap 碎片化後 OOP 的遍歷通常會更慢。

### 對這個遊戲而言

**遊戲內實際的實體數只有數百個**。粗略以 500 個實體、用 10k 的每實體成本估算：`iterate4` 一次在 `nuts_bolts::ecs` 約 0.4 µs、在 OOP 約 3 µs；就算每幀做幾十次最慢的 Table toggle，也只是幾 µs。相對於 60 FPS 的 16.7 ms 預算，**在這個規模下三種實作的差異都很小，不會是效能瓶頸**。

採用 archetype ECS 是刻意的作品集展示（記憶體與資料佈局），不是因為這個遊戲需要它的效能；所以基準才要測到 10 萬個實體，差異才看得出來。這份基準的目的，是證明這個佈局確實達到預期的效果（線性遍歷快），並誠實標出它的代價（結構變更慢）。

## 重現方式

需要 Visual Studio 2022（或 Build Tools）附帶的 CMake 3.28+。

```sh
# 預設 Release（assert 開啟）
cmake --preset windows-msvc-release
cmake --build --preset windows-msvc-release --target nuts_bolts_bench
build/windows-msvc-release/bench/Release/nuts_bolts_bench.exe

# 關閉 assert（不建測試）
cmake --preset windows-msvc-bench
cmake --build --preset windows-msvc-bench --target nuts_bolts_bench
build/windows-msvc-bench/bench/Release/nuts_bolts_bench.exe
```

程式會先印出編譯器與 assert 設定、各情境的 checksum 結果，再印出 nanobench 的逐項表格（含 err%），最後印出摘要表（中位數 ns 與 oop / ecs 比值）。單次執行約 15 秒；上面的表是各組態執行 3 次後逐格取中位數。
Linux 上可用 `linux-clang-release` preset 建置同一個目標。
