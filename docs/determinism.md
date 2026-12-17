# 確定性：同樣的輸入要得到同樣的結果

**什麼時候讀：** 要改 `game/Simulation/` 裡的任何東西之前；或是重播對不上、同一個種子跑出不同結果，要找原因時。

重播檔只存設定和按鍵，不存畫面上發生了什麼。播放時把同樣的按鍵再餵一次，靠模擬自己重跑出一樣的過程。精彩重播、`--verify-replay`、`nb_sim` 的可疑場次，以及之後的線上對戰（[ADR 0015](adr/0015-rollback-netcode.md)）都建立在這件事上。

## 先分清楚是哪一種「不一樣」

| 情況 | 是不是錯誤 | 怎麼處理 |
|---|---|---|
| 同一個執行檔、同一個種子跑兩次，hash 不同 | **一定是錯誤** | 照下面的規則找 |
| 改了玩法，舊的 `.nbrec` 對不上 | 正常 | 升 `INPUT_LOG_VERSION`，讓舊檔被明確拒絕 |
| 以為只是重構，hash 卻變了 | 不小心改到玩法 | 找出差在哪裡，不要順手升版本蓋過去 |

目前只保證**同一個執行檔**重跑會一樣。`std::sin` 這類函式在不同編譯器的最後一個位元可能不同，所以不要拿 Windows 和 Linux 的 hash 互比。

## 系統和元件的順序就是玩法的一部分

`Arena/SimulationStartup.cpp` 從上到下就是一個 tick。元件 ID 也依註冊順序分配（[ADR 0002](adr/0002-component-ids-by-registration.md)）。

**直覺錯在哪：** 調換兩個看起來不相干的系統，感覺只是整理。但是後面的系統會看到前一個剛改過的速度和關節，差一點點，幾秒後就是完全不同的比賽。

- 新系統放在它需要的資料都算好之後，並在 `SimulationStartupTests.cpp` 的名稱清單加上它。
- 新元件註冊在所屬模組註冊函式的最後一行，不插在中間。

## 建立東西的順序也是

Box2D 依建立順序處理物體。`BuildHill` 裡把 `SpawnWall` 和 `SpawnPlatform` 兩行對調，場地看起來一樣，比賽過程卻可能不同。改場地時照玩法改動處理，要升版本。

## 時間只看 `dt` 和 tick

- 倒數用 `remaining -= ctx.dt`；比較先後用 `ctx.tick`；項目已經進行多久看 `ContestClock::time`。
- 秒要換算成 tick 數時乘上 `physics.tickHz`，不要寫死 60，這個值可以在 `tuning.json` 改。
- 模擬裡不讀系統時鐘。`Scheduler` 的計時只給畫面顯示，不能拿回來用。

## 每種用途有自己的亂數

```cpp
✅ w.SpawnWith(HillState{Pcg32(seed, 0x68696c6cull), h.firstBoulder}); // "hill"
❌ static Pcg32 gRng;          // 重播時從不同的位置開始
❌ 借用 HeistState 的亂數來決定石頭  // 多抽一次，皇冠的結果也跟著變
```

第二個參數是 stream，用途的英文字轉成十六進位，搜尋 `Pcg32` 可以看到現有的，不要重複。要跨 tick 的亂數存在元件裡，這樣 World 裡就有完整的狀態。

不用 `std::rand` 或 `<random>` 的分布：各家標準函式庫的結果不同。

## 平手不能用座位決定

「先走訪到的」「編號小的」通常就是座位順序。真人固定坐第一個位置，所以這種平手規則等於偏袒真人。實際發生過：出生點、同時碰球、最終同分和市集順序都看座位時，0 號位在 100 場裡贏了 40%，公平是 25%（[報告](balance/README.md#公平座位之後的報告2026-12-12)）。

| 需要決定的事 | 怎麼做 | 例子 |
|---|---|---|
| 誰站哪裡 | 依種子洗牌 | `CreateStartSlots`、`Contestant::startSlotIndex` |
| 兩個人同時碰到 | 已經拿著的人優先，否則抽籤 | `PickToucher` |
| 名次相同 | 共用較好的名次 | `RankContest` |

「走訪到的第一個」還有另一個問題：刪除實體時會把最後一列補進空位，順序會變。

## 走訪途中不新增也不刪除

在 `Each` 裡新增、刪除實體或加減元件會觸發 assert。有兩種做法：

| 做法 | 什麼時候生效 | 用在 |
|---|---|---|
| 先記到固定大小的陣列，走訪完再改 | 立刻 | **模擬系統都用這個** |
| `world.Commands()` | 這個 tick 的所有系統跑完以後 | 資料檔 World、FX World |

模擬裡用 `Commands()` 的話，後面的系統在同一個 tick 看不到改動，會繼續處理應該已經消失的東西。

```cpp
FixedVector<ecs::Entity, 16> gone;
w.Query<Boulder, Pose>().Each([&](ecs::Entity e, Boulder& b, const Pose& p) {
    if (b.ageSeconds > h.boulderLife && !gone.IsFull()) {
        gone.push_back(e);
    }
});
for (const ecs::Entity e : gone) {
    physics::DestroyBodyEntity(w, e);
}
```

改完以後，先前拿到的元件指標都不能再用，要重新 `Get`。`UpdateContestantLifeSystem` 在 `DestroyAssembly` 之後重新拿 `Contestant`，就是這個原因。

## 事件只給外面看

模擬系統送出遊戲事件（`FallEvent`、`BreakEvent`…），自己不讀回來。要影響下一個系統就寫進元件，例如擊倒寫在 `Rig::lastHitBy`。唯一的例外是 Box2D 的 `physics::HitEvent`，它是物理步驟的輸出，由 `AccumulateHitSystem` 讀取。

原因是事件有數量上限，滿了就丟掉；玩法不能依賴一個可能被丟掉的東西。

## 畫面和聲音不能寫回模擬

頓格（撞擊時停一下）是略過幾個 tick 不跑，不是把 tick 變慢。畫面要平滑就在前後兩個 tick 之間內插，不去改物體的位置。寫法見 [presentation.md](presentation.md)。

## 會影響下一個 tick 的狀態要算進 hash

冷卻時間、燃料、分數、開關都要加進 `Rig/RigHash.cpp` 的 `HashRigState` 或 `Contest/ContestHash.cpp` 的 `HashContestState`。物體的位置已經在裡面了。

**直覺錯在哪：** 漏掉時測試多半照過，重播也照樣正確。但是等到有一天真的不同步，要到物體位置開始不同才會被發現，那時離出錯的 tick 已經很遠。

只給畫面或頒獎用、不影響模擬的值（例如 `Contestant::longestAirSeconds`）不用加。

## 什麼時候升 `INPUT_LOG_VERSION`

常數在 `Replay/InputLog.hpp`，升版時在旁邊的註解補一句改了什麼。

| 改動 | 舊紀錄會怎樣 | 要不要升 |
|---|---|---|
| 規則、物理、場地、系統順序、hash 的內容 | 讀得進來，但從某個 tick 開始對不上 | **要** |
| `Tuning` 對調欄位，或同時加一個減一個 | 讀得進來，**數值會放錯欄位而且不會報錯**：檔案只存數字，檢查的是總數與數字的 hash | **要** |
| `Tuning` 只加或只減欄位 | 因為數量不同被拒絕 | 要，錯誤訊息才會說是版本不同 |
| 只改 `tuning.json` 的數值 | 沒影響，紀錄帶著自己的數值 | 不用 |
| 機器人的打法 | 沒影響，紀錄存的是按鍵，重播時不會再想一次 | 不用 |
| 比賽流程、畫面、聲音 | 沒影響 | 不用 |

2026-12-14 加爬坡賽和三種零件時只加了欄位，沒有升版本，舊檔靠欄位數擋下來。結果安全，但錯誤訊息比較難懂，之後照表做。

## 重構之後確認玩法沒變

1. 改動前先記下結果：`nuts_bolts --headless-ticks 600`、`nuts_bolts --headless-match 3`，以及 `nb_sim` 的 `results.jsonl`。
2. 用舊版錄幾場：`nuts_bolts --headless-match 3 --save-records 資料夾`。
3. 改完用同一個編譯器、同樣的設定重建，輸出要完全相同，每個舊紀錄跑 `--verify-replay` 都要通過。

`--verify-replay` 失敗時會說出第一個不同的 tick。從那個 tick 往回找，通常就是改到順序或亂數。
