# 義肢奧運會 (Prosthetic Olympics)

2D 物理派對遊戲。本分支 (`cpp-remake`) 是以 C++20 重製的作品集專案。

- 網頁玩法驗證原型：見 [prototype/README.md](prototype/README.md)
- 設計文件：[docs/superpowers/specs/2026-12-11-cpp-remake-design.md](docs/superpowers/specs/2026-12-11-cpp-remake-design.md)
- 實作計畫：[docs/superpowers/plans/](docs/superpowers/plans/)
- 架構說明：[docs/architecture.md](docs/architecture.md)
- ECS 效能基準：[docs/benchmarks.md](docs/benchmarks.md)

## 目前進度（M0：引擎骨架）

已完成：`core`（Handle、SlotMap、FixedVector、RingBuffer、FrameArena、PoolAllocator、PCG32、hash、固定步長時脈）、
archetype + sparse-set 混合儲存的 ECS（World、Query、CommandBuffer、分階段 Scheduler）、SDL3 視窗與無頭確定性檢查、
Catch2 單元測試、基準測試、CI。遊戲玩法尚未開始（M1 起）。

## 建置

需要 CMake 3.28+ 與支援 C++20 的編譯器（Windows 用 MSVC，Linux 用 Clang）。相依套件（Catch2、SDL3、nanobench）由 FetchContent 自動下載。

Windows / MSVC：

```
cmake --preset windows-msvc-debug
cmake --build --preset windows-msvc-debug
ctest --preset windows-msvc-debug
```

Linux / Clang（無頭環境需加 `-DSDL_UNIX_CONSOLE_BUILD=ON`）：

```
cmake --preset linux-clang-debug -DSDL_UNIX_CONSOLE_BUILD=ON
cmake --build --preset linux-clang-debug
ctest --preset linux-clang-debug
```

執行 demo（256 個實體在場地內移動並環繞邊界，`Esc` 關閉）：

```
build/windows-msvc-debug/game/Debug/po_game.exe                       # 視窗模式
build/windows-msvc-debug/game/Debug/po_game.exe --headless-ticks 600  # 無畫面，印出狀態 hash
build/windows-msvc-debug/game/Debug/po_game.exe --screenshot out.bmp  # 跑 120 幀後存成 BMP 並結束
```

其他 preset：`windows-msvc-release`、`windows-msvc-bench`（關閉 assert，量測用）、`linux-clang-release`、`linux-clang-asan`（ASan + UBSan）。
常用選項：`PO_BUILD_TESTS`、`PO_BUILD_BENCH`、`PO_WARNINGS_AS_ERRORS`、`PO_ENABLE_ASSERTS`、`PO_ENABLE_ASAN`。

## 架構摘要

- `engine/`（靜態函式庫 `po_engine`，不認識任何遊戲概念）：`core/` 基礎型別與容器、`ecs/` 實體元件系統、`platform/` SDL3 包裝。
- `game/`：執行檔 `po_game`；`po_engine` 不能 include 任何 `game/` 的東西。
- 固定步長 60 Hz 模擬，模擬與呈現分離；模擬使用明確種子的 PCG32，不開 fast-math，目標是可重播、可無畫面批次模擬。
- ECS：預設把元件以 SoA 存在 16 KiB 的 chunk（archetype），常常加上／拿掉的元件可標成 `Storage::Sparse`。結構變更在遍歷期間寫進 `CommandBuffer`，tick 結束時統一套用。

細節（記憶體規則、ECS 注意事項、ID 分配決策、模組相依圖）見 [docs/architecture.md](docs/architecture.md)。
寫程式時要遵守的規範（struct/class、記憶體配置順序、ECS 元件與系統寫法、utility 函式）見 [docs/coding-standards.md](docs/coding-standards.md)。

## ECS 效能（摘要）

`po_bench` 以同一份工作量比較本引擎的 archetype ECS、純 sparse-set baseline 與 OOP（GameObject + 虛擬元件）。
以下為 Windows 11 / MSVC 19.44 / Ryzen 7 7700、Release 的結果（3 次執行的中位數，完整條件與變異見 [docs/benchmarks.md](docs/benchmarks.md)）：

- **線性遍歷較快：** 遍歷 2～4 種元件時，比 sparse-set baseline 快約 1.7～2.2 倍，比 OOP 快約 6～9 倍（每個實體約 0.5～0.9 ns）。
- **結構變更較慢（這是 archetype 的代價）：** 加上／拿掉 Table 元件（需搬移 archetype）比 sparse-set baseline 慢約 13～19 倍，在 10k 實體時甚至比 OOP 慢；
  大量建立／刪除實體（churn）比 sparse-set baseline 慢約 5 倍。把常切換的元件標成 `Storage::Sparse` 可降到約 13～23 ns，但仍比純 sparse-set 慢約 3～4 倍。
- 本遊戲比賽中的實體只有數百個，三種實作的差異在遊戲內都不會成為瓶頸；採用 archetype ECS 是刻意的作品集展示。

重現方式見 [docs/benchmarks.md](docs/benchmarks.md#重現方式)。

## CI

`.github/workflows/ci.yml`：Windows（MSVC Debug）、Linux（Clang Debug）、Linux（Clang ASan + UBSan）建置並執行 ctest（含 `headless_determinism`），另有 clang-format 檢查。
目前尚未推送到遠端，CI 還沒有實際執行過；以上設定僅經過審查與本機（Windows/MSVC）驗證，Linux 工作要等第一次推送後才會跑。
