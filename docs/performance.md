# 效能數據

ECS 本身的基準（archetype vs sparse-set vs OOP）在 [benchmarks.md](benchmarks.md)。本文件量的是**遊戲**：一場真正的比賽每個 tick 花多少時間、時間花在哪些系統、批次模擬能跑多快。

## 測試環境

與 [benchmarks.md](benchmarks.md#測試環境) 相同：AMD Ryzen 7 7700（8 核 16 緒）、Windows 11、MSVC 19.44、`windows-msvc-release`（`/O2`，**assert 開啟**，這是遊戲出貨的設定）。

## 一場比賽的模擬成本

`prosthetic_olympics --profile-match SEED`：機器人打完整場比賽（3 個項目，包含組裝、市集、頒獎），沒有畫面。下面的數字是 2026-12-13 量的（單人版、相撲兩條命、四種變異、狀態 hash 含機體計時與燃料）。每個 tick 都計時；「項目 tick」只算 `Play` 階段（四台機體、危險物、鬼魂都在跑的時候）。

| 種子 | 項目 | 整場 tick 數 | 整場耗時 | 項目 tick 平均 | p99 | 最差 |
|---|---|---:|---:|---:|---:|---:|
| 1 | 旋轉擂台、相撲、皇冠搶奪 | 11,392 | 163 ms | 18.3 µs | 30.8 µs | 209.7 µs |
| 2 | 皇冠搶奪、窄橋、旋轉擂台 | 11,342 | 166 ms | 18.6 µs | 36.9 µs | 299.0 µs |
| 3 | 相撲、窄橋、皇冠搶奪 | 12,013 | 172 ms | 17.7 µs | 27.6 µs | 91.6 µs |

- 60 Hz 的預算是 16,667 µs，最差的 tick 也只用了約 2%。一場約 3 分鐘的比賽，無畫面時約 0.17 秒跑完（約 1,100 倍即時）。同一個種子連跑幾次，平均會在 ±15% 內浮動。
- 最差的 tick 出現在項目剛開始（建立機體、Box2D 第一次配置）與零件斷裂的瞬間（結構變更 + 建立碎片剛體）。

### 時間花在哪裡（種子 1，項目 tick）

| 系統 | µs / tick | 占比 |
|---|---:|---:|
| `physicsStep`（Box2D，4 個子步） | 10.31 | 56.3% |
| `recordInput`（輸入紀錄 + 狀態 hash） | 1.48 | 8.1% |
| `partDrive`（4 鍵巨集 → 馬達、推力、出拳、浮力） | 0.77 | 4.2% |
| `hitAccumulate`（接觸事件 → 撞擊應力） | 0.61 | 3.3% |
| `break`（零件斷裂） | 0.49 | 2.7% |
| `poseReadback`、`rigGround`、`cleanup` | 各約 0.4 | 合計 6.2% |
| 其餘系統 | 各 < 0.3 | 合計約 19% |

結論：物理占一半以上，遊戲邏輯全部加起來每 tick 不到 7 µs。重播需要的「每 tick 狀態 hash」是最貴的玩法系統，但也只有約 1.5 µs（把燃料、冷卻與應力也算進 hash 之後，從 1.2 µs 漲了約 0.3 µs），所以沒有理由為了效能把它關掉。

## 批次模擬（po_sim）

`po_sim --mutators none,lowgrav`：480 場試驗（10 種原型 × 4 個項目 × 2 種變異 × 多個種子、保底、隨機藍圖、技巧差距）。

| 執行緒 | 耗時 | 加速 |
|---:|---:|---:|
| 1 | 17.0 s | 1.0× |
| 8 | 2.6 s | 6.5× |

四種變異全開（`--mutators none,lowgrav,ice,wind`，840 場）在 8 個執行緒上 4.5 秒。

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
