# 0005：比賽階段與項目規則用函式指標表

- **狀態：** 採用（M2），M5 加入市集與頒獎時沿用
- **詳細：** [architecture.md 的「比賽流程」](../architecture.md#比賽流程m2)

## 背景

比賽有 10 個階段（大廳、組裝、倒數、比賽、收尾、精彩片段、結果、市集、頒獎、總結算；精彩片段後來在 [ADR 0009](0009-single-player.md) 拿掉；單人版又在組裝前加了「項目卡」，現在還是 10 個），4 個項目各有自己的出生點、掉落處理、結束條件與排名規則。

## 決定

- 階段：`kPhases[MatchPhase]` 是 `{name, enter, tick, exit}`。`tick` 只設定 `MatchState::next`，系統在 tick 之後統一 exit → enter。
- 項目：`EventRules{name, intro, build, spawnPoint, spawnRoom, respawnPoint, tick, onFall, isOver, before, describe}`。相撲（M5）直接重用擂台的 `onFall`、`isOver`、`before`，只換場地與命數。
- 狀態都在 ECS 的元件與單例裡（`MatchState`、`MarketState`、`AwardState`），函式本身沒有狀態。

## 考慮過的做法

- **State 類別階層（`class MarketState : public State`）：** 狀態會藏在物件裡，存檔與測試都要穿過虛擬介面；也違反「所有子系統都是 ECS」的原則。
- **一個大 switch：** 階段一多就難讀，enter / exit 容易漏。

## 後果

- 加一個階段 = 加一列表格 + 三個函式；M5 的市集與頒獎就是這樣加的。
- 換階段只發生在一個地方，所以「在 tick 中途換階段」這類錯誤不會出現。
- 函式指標表不能內嵌捕獲狀態，需要的資料都要放進元件，這是刻意的限制。
