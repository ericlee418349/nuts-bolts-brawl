# 畫面與聲音

**什麼時候讀：** 要改 `game/View/` 或 `game/Fx/`：加一個畫面元素、按鈕、文字、音效，或打擊感時。

`game/View/` 的版面、繪圖與素材由 Codex 負責；鏡頭、平滑移動和畫面同步由 Claude 負責。動手前先看 [coordination.md](coordination.md)。

## 只讀，不寫回去

畫面和聲音拿到的是 `Arena` 和 `MatchFlow` 的內容，只能看。想讓比賽發生什麼事，送一個[請求](recipes/events.md#加一種請求)。

**直覺錯在哪：** `Arena&` 不是 `const`，所以編譯器不會擋。但是畫面每秒跑幾次依電腦而定，從這裡改任何模擬的東西，重播就對不上。

畫面自己需要的狀態（閃爍到哪了、看過第幾筆公告）放在畫面自己的類別或元件裡。

## 疊在機體上的東西，要用畫出來的位置

```cpp
✅ view.Sync(alpha, frameSeconds);
   const std::optional<Vec2> at = view.GetSmoothPosition(c.rig);
❌ const Vec2 at = arena.world.Get<physics::Pose>(c.rig)->position;
```

機體畫在前後兩個 tick 之間。直接讀 `Pose` 拿到的是最後一個 tick 的位置，名牌會一直抖。`CameraTests.cpp` 有一個測試專門檢查這件事。

順序固定是：先 `Sync`，再決定鏡頭，再 `Render`，最後疊上名牌與特效。

## 動畫用秒計算，不用幀數

每幀移動固定的量，在 144 Hz 螢幕上會快一倍以上。

- 計時用 `frameSeconds`。
- 慢慢靠近目標用 `ComputeEaseShare`，它會依這一幀的長度換算比例。

## 比賽的訊息要記住看到第幾筆

公告、撞擊、聲音放在固定大小的環形緩衝（`MatchFeed`、`EffectFeed`、`SoundFeed`），每筆有遞增的 `serial`。讀的人記住看過的號碼：

```cpp
while (seenSerial < feed.serial) {
    ++seenSerial;
    const Impact& i = feed.items[seenSerial % feed.items.size()];
    if (i.serial != seenSerial) {
        continue; // 太久沒讀，這一格已經被新的蓋掉
    }
    ...
}
```

- 換了一個場地時，把 `seenSerial` 設成目前的 `feed.serial`，不然會把上一個項目的訊息全部重播一次。
- 不要在畫面裡直接讀場地的事件。一幀跑兩個 tick 時，只看得到後面那一個的。

## 按鈕和它的點擊範圍一起畫

`ClickZones` 每幀清空重建，所以能點的永遠是看得到的東西。用 `DrawButton` 會同時畫出按鈕和登記範圍；自己畫的卡片在同一個地方呼叫 `zones.Add`。

- 兩個範圍重疊時，後登記的優先。
- 轉場的紙蓋住畫面時會清掉所有範圍。
- 加一個新動作要先有請求的種類，見[步驟](recipes/events.md#加一種請求)。

## 給玩家看的字都在 `View/Labels`

- 中文只寫在 `Labels.cpp` 和畫面檔。模擬裡的名稱（`ContestRules::name`）是英文，給工具和測試用，不會出現在畫面上。
- 稱呼玩家用 `GetSeatLabel`：一個人玩是「你」，多人是 1P 到 4P，電腦是它的名字。不要自己組「玩家 1」。
- 字型一個字一個字依需要產生，第一次出現的字會花一點時間。不要每幀換不同的字級。
- 中文沒有空白可以斷行，長句用 `WrapText`。

## 顏色從 `Theme` 拿

顏色在 `assets/theme.json`，存檔就生效。需要深一點或混色時用 `ScaleColor`、`MixColor` 從現有的算出來，不要寫死新的顏色。四位玩家的顏色用 `theme.players[seat]`。

先看有沒有現成的：紙片、膠帶、貼紙、機體零件在 `Craft`；基本圖形與文字在 `Draw2d`；按鈕在 `ClickZones`。

## 加一個聲音

所有聲音都是程式合成的，沒有音檔（[ADR 0011](adr/0011-sound-and-hit-feel.md)）。

| # | 檔案 | 做什麼 | 漏掉時 |
|---|---|---|---|
| 1 | `Fx/Synth.hpp` | `Sound` 加在 `Count` 前面，註解寫聽起來像什麼 | |
| 2 | `Fx/Synth.cpp` | `SECONDS` 加長度，順序和列舉相同 | 長度是 0，`FxTests` 失敗 |
| 3 | `Fx/Synth.cpp` | `SampleVoice` 加一個 `case` | 沒有聲音，`FxTests` 失敗 |
| 4 | `Fx/FxContext.cpp` | `GetSoundGap`：會連續發生的要拉長間隔 | 用預設的 0.04 秒 |
| 5 | 播放的地方 | 事件在 `PlayGameEventSound`，換畫面在 `PlayPhaseSound` | 永遠不會響 |

`CueSound` 只是提出要求，不保證會播。同一種聲音最多同時 3 個，全部最多 24 個，超過就丟掉，這樣混戰時才不會糊成一片。

## 頓格和震動要省著用

`AddHitFeel(fx, trauma, hitstop)`：`trauma` 是震動，`hitstop` 是停頓的秒數。

- 停頓只給很少發生的大事：擊倒、進球、零件斷掉。一般的撞擊只有震動，因為混戰時每秒好幾次，一直停會很難操作。
- 兩次停頓之間至少隔 0.4 秒，已經內建。
- 停頓時模擬不跑，時間到了再接著跑，所以不影響重播。

## 看結果

| 想看 | 指令 |
|---|---|
| 組裝台、項目卡、比賽的截圖 | `nuts_bolts --screenshot out.bmp`，加 `--bench` 或 `--brief`；比賽可以用 `--frame N` 指定第幾幀 |
| 從頭到尾自動玩一場 | `nuts_bolts --demo --seed 2` |
| 觸控按鈕 | `nuts_bolts --touch` |

截圖和錄影每幀固定跑一樣的時間，同一個種子每次都拍到同一個畫面，可以拿來比較改動前後。
