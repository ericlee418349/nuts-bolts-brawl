# 效能數據

ECS 本身的基準（archetype vs sparse-set vs OOP）在 [benchmarks.md](benchmarks.md)。本文件量的是**遊戲**：一場真正的比賽每個 tick 花多少時間、時間花在哪些系統、批次模擬能跑多快。

## 測試環境

與 [benchmarks.md](benchmarks.md#測試環境) 相同：AMD Ryzen 7 7700（8 核 16 緒）、Windows 11、MSVC 19.44、`windows-msvc-release`（`/O2`，**assert 開啟**，這是遊戲出貨的設定）。

## 一場比賽的模擬成本

`prosthetic_olympics --profile-match SEED`：機器人打完整場比賽（3 個項目，包含組裝、市集、頒獎），沒有畫面。下面的數字是單人版之前量的，當時還有精彩片段的快照與偵測（約占項目 tick 的 3%），現在已經移除。每個 tick 都計時；「項目 tick」只算 `Play` 階段（四台機體、危險物、鬼魂、精彩片段偵測都在跑的時候）。

| 種子 | 項目 | 整場 tick 數 | 整場耗時 | 項目 tick 平均 | p99 | 最差 |
|---|---|---:|---:|---:|---:|---:|
| 1 | 旋轉擂台、相撲、皇冠搶奪 | 16,713 | 168 ms | 14.6 µs | 27.2 µs | 80.5 µs |
| 2 | 皇冠搶奪、窄橋、旋轉擂台 | 15,627 | 173 ms | 16.2 µs | 29.9 µs | 80.0 µs |
| 3 | 相撲、窄橋、皇冠搶奪 | 14,203 | 178 ms | 17.9 µs | 31.0 µs | 81.8 µs |

- 60 Hz 的預算是 16,667 µs，最差的 tick 也只用了約 0.5%。一場約 4–5 分鐘的比賽，無畫面時 0.17 秒跑完（約 1,500 倍即時）。
- 最差的 tick 出現在項目剛開始（建立機體、Box2D 第一次配置）與零件斷裂的瞬間（結構變更 + 建立碎片剛體）。

### 時間花在哪裡（種子 1，項目 tick）

| 系統 | µs / tick | 占比 |
|---|---:|---:|
| `physicsStep`（Box2D，4 個子步） | 8.26 | 56.8% |
| `recordInput`（輸入紀錄 + 狀態 hash） | 0.73 | 5.0% |
| `hitAccumulate`（接觸事件 → 撞擊應力） | 0.58 | 4.0% |
| `partDrive`（4 鍵巨集 → 馬達、推力、出拳、浮力） | 0.44 | 3.0% |
| `snapshot`（20 Hz 精彩片段快照） | 0.43 | 3.0% |
| `rigGround` | 0.42 | 2.9% |
| 其餘 14 個系統 | 各 < 0.4 | 合計約 25% |

結論：物理占一半以上，遊戲邏輯全部加起來每 tick 不到 7 µs。重播需要的「每 tick 狀態 hash」是最貴的玩法系統，但也只有 0.7 µs，所以沒有理由為了效能把它關掉。

## 批次模擬（po_sim）

`po_sim --mutators none,lowgrav`：預設的 460 場試驗（10 種原型 × 4 個項目 × 2 種變異 × 多個種子、保底、隨機藍圖、技巧差距）。

| 執行緒 | 耗時 | 加速 |
|---:|---:|---:|
| 1 | 15.9 s | 1.0× |
| 8 | 2.7 s | 5.9× |

兩次的 `results.jsonl` 逐位元組相同（試驗結果依編號寫回，與執行緒數無關；見 [ADR 0007](adr/0007-box2d-world-per-thread.md)）。每晚 CI 的完整平衡測試（50 個種子、1000 個隨機藍圖）在 GitHub 的 Windows runner 上約數分鐘。

## 記憶體

規則（[coding-standards.md](coding-standards.md)）：暖機後 tick 不配置記憶體；唯一的例外是 World 長大的那個 tick（第一次出現的 archetype、chunk，或新的剛體）。以下測試用計數的 `operator new` 檢查：

- `Scheduler tick does not allocate after warm-up`、`Steady-state flush does not allocate`、`World steady-state spawn/destroy and migration allocate nothing`
- `replay: event ticks allocate only while the World grows`：整個項目逐 tick 檢查，有配置的 tick 必須同時有實體數或 archetype 數增加。
- `touch input never allocates once warmed up`

## 重現方式

```
cmake --preset windows-msvc-release
cmake --build --preset windows-msvc-release --target prosthetic_olympics po_sim
build/windows-msvc-release/game/Release/prosthetic_olympics.exe --profile-match 1
build/windows-msvc-release/tools/Release/po_sim.exe --out out/sim --threads 8 --mutators none,lowgrav
```

數字會隨機器與背景負載浮動約 10%；表中是單次執行的結果。
