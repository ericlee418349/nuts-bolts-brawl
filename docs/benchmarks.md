# ECS 效能基準：archetype vs sparse-set vs OOP

`po_bench`（`bench/ecs_bench.cpp`）用同一份工作量比較三種實作：

| 實作 | 說明 |
|---|---|
| `po::ecs` | 本引擎的 archetype ECS。Table 元件以 SoA 存在 16 KiB chunk 中，遍歷用 `QueryView::eachChunk`（每個 chunk 拿到連續的 `std::span`）。結構變更直接呼叫 `World::add/remove/spawnWith/destroy`（都在遍歷之外，所以沒有經過 `CommandBuffer`）。 |
| `baseline_sparse` | `bench/baseline_sparse.hpp`：最小的純 sparse-set registry。每種元件一個 `SparseSet`（sparse 索引陣列 + 緊密的 dense 陣列），遍歷從最小的集合開始，依 dense 位置直接讀取該集合自己的值，只對其他集合做 `contains` 檢查並經由 sparse 陣列取值（EnTT 不使用 group 時的作法）。元件型別在編譯期固定（`std::tuple<SparseSet<Cs>...>`），沒有型別抹除，這是此類 registry 的最佳情況。 |
| `baseline_oop` | `bench/baseline_oop.hpp`：典型的「GameObject + 虛擬元件」寫法。`Scene` 持有 `std::vector<std::unique_ptr<GameObject>>`，每個 `GameObject` 持有 `std::vector<std::unique_ptr<Component>>`，每幀對所有物件的所有元件呼叫虛擬 `update()`。元件用 `dynamic_cast` 找兄弟元件（類似 `GetComponent`），但只在 `onAttach()` 時找一次並快取指標，不是每幀搜尋。沒有刻意拖慢：沒有 `shared_ptr`、`std::function`、字串查找。 |

## 情境

每個情境都跑 n = 10,000 與 n = 100,000。初始值由 `Pcg32(2026, 15)` 產生，三種實作共用。
setup（生成實體等）一律在計時區之外；計時區內三種實作做的是相同的邏輯工作。

| 情境 | 計時區內容 | 單位 |
|---|---|---|
| `iterate2` | 實體有 `{Pos, Vel}`，執行一次 `pos += vel * dt` | ns / 實體 |
| `iterate4` | 實體有 `{Pos, Vel, Rot, AngVel}`，一次遍歷中同時做 `pos += vel * dt` 和 `rot += angVel * dt` | ns / 實體 |
| `toggle (Table)` | 用 `Pcg32(1, 1)` 以部分 Fisher-Yates 選出 10% 不重複的實體，全部加上 `StunnedTable`，再全部拿掉。`po::ecs` 會在 archetype 之間搬移（migration） | ns / 被切換的實體 |
| `toggle (Sparse)` | 同上，但元件是 `StunnedSparse`（`kStorageOf` 特化為 `Storage::Sparse`），`po::ecs` 不會搬移 archetype | ns / 被切換的實體 |
| `churn` | 生成 n 個 `{Pos, Vel}` 實體，再全部刪除 | ns / 實體 |

`baseline_sparse` 的兩種 toggle 都只是 set 的 insert/remove；`baseline_oop` 的兩種 toggle 都是 `push_back` 一個 `StunnedComponent` 再 `erase` 掉，所以這兩個 baseline 在兩列中做的是一樣的事。
`baseline_oop` 的 churn 以 `Scene::clear()` 刪除（每個物件、每個元件各一次 `delete`）；另外兩者逐一 `destroy`。

### 正確性檢查

計時之前，每個情境會先用同樣的工作量（iterate 跑 10 步；toggle 加完後檢查被 stun 的實體數與其 `Pos`，拿掉後檢查數量歸零；churn 跑兩輪以涵蓋 index 重用）在三種實作上各跑一次，並對所有實體的 `Pos`（iterate4 另含 `Rot`）計算一個與遍歷順序無關的「digest」：

- 每個值的 bit pattern 經 splitmix64 混合後做 wrapping 加總（hash），加上實體數；三種實作每個實體做的浮點運算完全相同（同一個運算式、`/fp:precise`），所以 hash 與數量必須**完全相等**；
- 另外以 `double` 累加的總和必須在相對誤差 1e-3 內相等（方便人眼閱讀）。

任何一項不符就印出是哪個情境、哪個實作不一致，並以回傳碼 1 結束。為了確認這個檢查真的抓得到漏算，開發時曾故意讓 `po::ecs` 跳過第一個 chunk、讓 `baseline_sparse` 跳過 10% 的實體、讓 `baseline_oop` 完全不更新，三種情況都以回傳碼 1 結束（其中「跳過 10%」的總和誤差只有 3.4e-4，只靠總和容差是抓不到的）。

## 測試環境

| 項目 | 值 |
|---|---|
| CPU | AMD Ryzen 7 7700 8-Core Processor（8 核 16 緒） |
| 記憶體 | 32 GB |
| OS | Windows 11 Pro（10.0.26300） |
| 編譯器 | MSVC 19.44.35229（Visual Studio 2022 Build Tools，`_MSC_FULL_VER` 194435229），x64 |
| 組態 | Release：`/O2 /Ob2 /DNDEBUG /W4 /permissive- /utf-8 /fp:precise`（沒有 `/fp:fast`） |
| 基準函式庫 | nanobench v4.3.11，warmup 3、11 個 epoch、每個 epoch 至少 40 ms，取中位數 |

注意：本專案預設 `PO_ENABLE_ASSERTS=ON`，**連 Release 也會保留 `PO_ASSERT`**（這是遊戲本身出貨時的設定）。
所以下面列兩組數字：預設的 `windows-msvc-release`，以及關掉 assert 的 `windows-msvc-bench`（繼承 release，加上 `-DPO_ENABLE_ASSERTS=OFF -DPO_BUILD_TESTS=OFF`；測試要求 assert 開啟，所以這個組態不建測試）。

## 結果

單位：中位數 ns（iterate / churn 是每個實體，toggle 是每個被切換的實體；一次切換 = 加上 + 拿掉）。數字越小越好。
每個組態完整執行 3 次，表中每格是 3 次結果（各自已是 nanobench 11 個 epoch 的中位數）的中位數。

### 預設 Release（`PO_ENABLE_ASSERTS=ON`）

| 情境 | n | po::ecs | baseline_sparse | baseline_oop | sparse / ecs | oop / ecs |
|---|---:|---:|---:|---:|---:|---:|
| iterate2 | 10,000 | 0.52 | 0.93 | 3.18 | 1.8x | 6.1x |
| iterate4 | 10,000 | 0.83 | 1.84 | 6.16 | 2.2x | 7.4x |
| toggle (Table) | 10,000 | 83.93 | 4.73 | 61.36 | 0.06x | 0.73x |
| toggle (Sparse) | 10,000 | 14.83 | 4.65 | 60.83 | 0.31x | 4.1x |
| churn* | 10,000 | 89.28 | 10.61 | 162.09 | 0.12x | 1.8x |
| iterate2 | 100,000 | 0.54 | 0.95 | 3.28 | 1.8x | 6.1x |
| iterate4 | 100,000 | 0.86 | 1.88 | 8.07 | 2.2x | 9.4x |
| toggle (Table) | 100,000 | 90.82 | 5.81 | 102.48 | 0.06x | 1.13x |
| toggle (Sparse) | 100,000 | 21.45 | 5.86 | 103.70 | 0.27x | 4.8x |
| churn* | 100,000 | 92.07 | 10.74 | 171.94 | 0.12x | 1.9x |

### 關閉 assert（`windows-msvc-bench`，`PO_ENABLE_ASSERTS=OFF`）

| 情境 | n | po::ecs | baseline_sparse | baseline_oop | sparse / ecs | oop / ecs |
|---|---:|---:|---:|---:|---:|---:|
| iterate2 | 10,000 | 0.50 | 0.93 | 3.16 | 1.9x | 6.3x |
| iterate4 | 10,000 | 0.82 | 1.80 | 5.49 | 2.2x | 6.7x |
| toggle (Table) | 10,000 | 62.92 | 4.73 | 59.19 | 0.08x | 0.94x |
| toggle (Sparse) | 10,000 | 12.93 | 4.72 | 59.41 | 0.37x | 4.6x |
| churn* | 10,000 | 83.86 | 10.32 | 158.81 | 0.12x | 1.9x |
| iterate2 | 100,000 | 0.53 | 0.94 | 3.28 | 1.8x | 6.2x |
| iterate4 | 100,000 | 0.85 | 1.88 | 7.53 | 2.2x | 8.9x |
| toggle (Table) | 100,000 | 78.59 | 5.91 | 102.26 | 0.08x | 1.30x |
| toggle (Sparse) | 100,000 | 17.80 | 5.78 | 101.97 | 0.32x | 5.7x |
| churn* | 100,000 | 86.67 | 10.66 | 165.52 | 0.12x | 1.9x |

\* churn 中 `baseline_oop` 是用 `Scene::clear()` 一次清空，另外兩者是逐一 `destroy`，刪除方式不同，比值只能當參考。

比值大於 1 表示 `po::ecs` 比較快。

**變異：** 三次執行之間，大多數格子的最小值與最大值相差在 5% 以內。差異較大的有：`baseline_sparse` iterate4 100k 關 assert（1.85 到 2.20 ns，約 19%）、`po::ecs` churn 10k 關 assert（83.3 到 88.7 ns）、`baseline_oop` 的 toggle 與 churn（最多約 5%，其中一次 churn 10k 被 nanobench 標為 unstable，err% 5.5%）。`baseline_oop` 在 100k 的遍歷最受記憶體存取模式影響：這 6 次執行中 iterate4 落在 7.4 到 8.1 ns，但先前一次單獨執行曾量到 12.9 ns，所以 100k 的 OOP 遍歷數字請當作「至少這麼慢」。

## 解讀

- **線性遍歷是 archetype 的強項。** `iterate2`/`iterate4` 中 `po::ecs` 比 sparse-set 快約 1.8 到 2.2 倍、比 OOP 快約 6 到 9 倍（兩個組態都是）：每個 chunk 是連續的 SoA 陣列，內層迴圈沒有分支、沒有間接存取。sparse-set 只有驅動的集合是依序讀取，其他元件每個實體都要做 `contains` 檢查並經由 sparse 陣列間接取值；OOP 每個元件一次虛擬呼叫，加上透過快取指標存取另一塊 heap 記憶體。
- **結構變更是 archetype 的代價。** `toggle (Table)` 每次加／拿元件都要把整列資料搬到另一個 archetype，約 63 到 91 ns，比 sparse-set 的 set insert/remove（約 5 到 6 ns）慢 13 到 18 倍。和 OOP 的 `make_unique` + `vector::erase` 相比：**在 10k 時 `po::ecs` 比 OOP 慢**（OOP 只花 `po::ecs` 的 0.73 倍到 0.94 倍時間），在 100k 時才略快（1.1 到 1.3 倍）。這正是引擎提供 `Storage::Sparse` 的原因：同樣的 toggle 改用 Sparse 元件後降到 13 到 21 ns，但仍比純 sparse-set baseline 慢約 2.7 到 3.7 倍（`World::add/remove` 多了存活檢查、元件 id 查找與分頁的 sparse 陣列）。
- **`po::ecs` 的 spawn/destroy 目前比 sparse-set baseline 慢很多**（churn 約 84 到 92 ns 對 10 到 11 ns，約 8 倍）。部分是設計上的成本（要找 archetype、在 chunk 中配置列、destroy 時 swap-remove 並更新被搬移實體的紀錄），部分是目前實作還沒最佳化（例如 `spawnWith` 每次都建一個暫時的 `std::vector<ComponentId>` 並查 `std::map`）。對 OOP 約快 1.8 到 1.9 倍，但如上所述 OOP 用的是一次清空，比較方式不完全對等。
- **assert 的成本：** 比較兩張表的 `po::ecs` 欄，遍歷的差異在 4% 以內（和執行間的雜訊同級），因為 assert 只在每個 chunk 檢查一次，不在每個實體的內層迴圈裡。結構變更則明顯變慢：churn 約 +6%，toggle 約 +15% 到 +33%（Table 10k +33%、100k +16%；Sparse 10k +15%、100k +21%）。
- **OOP baseline 在這裡算是被「善待」了**：所有物件在一個乾淨的 heap 上依序配置，記憶體位置相當連續。真實遊戲中物件會在不同時間生成與銷毀，heap 碎片化後 OOP 的遍歷通常會更慢。

### 對這個遊戲而言

**遊戲內實際的實體數只有數百個**。粗略以 500 個實體、用 10k 的每實體成本估算：`iterate4` 一次在 `po::ecs` 約 0.4 µs、在 OOP 約 3 µs；就算每幀做幾十次最慢的 Table toggle，也只是幾 µs。相對於 60 FPS 的 16.7 ms 預算，**在這個規模下三種實作的差異都很小，不會是效能瓶頸**。

採用 archetype ECS 是刻意的作品集展示（記憶體與資料佈局），不是因為這個遊戲需要它的效能；所以基準才要測到 10 萬個實體，差異才看得出來。這份基準的目的，是證明這個佈局確實達到預期的效果（線性遍歷快），並誠實標出它的代價（結構變更慢）。

## 重現方式

需要 Visual Studio 2022（或 Build Tools）附帶的 CMake 3.28+。

```sh
# 預設 Release（assert 開啟）
cmake --preset windows-msvc-release
cmake --build --preset windows-msvc-release --target po_bench
build/windows-msvc-release/bench/Release/po_bench.exe

# 關閉 assert（不建測試）
cmake --preset windows-msvc-bench
cmake --build --preset windows-msvc-bench --target po_bench
build/windows-msvc-bench/bench/Release/po_bench.exe
```

程式會先印出編譯器與 assert 設定、各情境的 checksum 結果，再印出 nanobench 的逐項表格（含 err%），最後印出摘要表（中位數 ns 與 oop / ecs 比值）。單次執行約 15 秒；上面的表是各組態執行 3 次後逐格取中位數。
Linux 上可用 `linux-clang-release` preset 建置同一個目標。
