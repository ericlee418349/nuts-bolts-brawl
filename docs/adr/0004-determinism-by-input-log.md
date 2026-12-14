# 0004：重播只錄輸入，加上每 tick 的狀態 hash

- **狀態：** 採用（M3）
- **詳細：** [architecture.md 的「確定性與重播」](../architecture.md#確定性與重播m3)

## 背景

規格要求「可重播、可無畫面批次模擬」，還要在比賽後同時播四段精彩片段。

## 決定

每個項目留下 `InputLog`：種子、四份藍圖、整份 `Tuning`、變異、每 tick 的 `InputFrame` 與狀態 hash。重播 = 用同樣的設定建一個新 Arena，再把輸入一個一個餵進去，並逐 tick 比對 hash。精彩片段另外用 20 Hz 的快照環形緩衝（只存剛體的位置與形狀），因為片段要能立刻跳到任意時間點播放（精彩片段與快照後來在 [ADR 0009](0009-single-player.md) 移除，輸入紀錄不受影響）。

確定性的前提：固定步長、明確種子的 PCG32、不開 fast-math、Box2D 單執行緒且關閉睡眠、元件 ID 依註冊順序（[0002](0002-component-ids-by-registration.md)）。

## 考慮過的做法

- **每 tick 存完整狀態：** 每場比賽數十 MB；而且無法偵測「重跑結果不同」這種確定性錯誤。
- **只存輸入、不存 hash：** 檔案更小，但重播走偏時不知道從哪個 tick 開始。

## 後果

- `.nbrec` 很小（數十 KB），`--verify-replay` 可以指出第一個不一致的 tick。
- 任何會影響模擬的改動（例如 M5 加變異）都要提高 `kInputLogVersion`，舊檔會被明確拒絕。
- 機器人與玩家都只產生 `InputFrame`，所以機器人的比賽也能重播；`nb_sim` 把可疑場次存成 `.nbrec` 給人看。
