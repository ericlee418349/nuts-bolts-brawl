# 決策紀錄（ADR）

每份紀錄回答四件事：當時的背景、決定了什麼、考慮過哪些其他做法、要付出什麼代價。
編號依決定的先後；已經被推翻的紀錄不刪，改標「已取代」並指向新的紀錄。

| 編號 | 決定 | 狀態 |
|---|---|---|
| [0001](0001-archetype-ecs.md) | 自寫 archetype + sparse-set 混合儲存的 ECS，而不是 GameObject 或現成 ECS | 採用 |
| [0002](0002-component-ids-by-registration.md) | 元件型別 ID 依註冊順序分配，不在編譯期決定 | 採用 |
| [0003](0003-four-worlds.md) | 模擬、輸入、畫面、資料檔分成四個 World | 採用 |
| [0004](0004-determinism-by-input-log.md) | 重播只錄輸入（加上每 tick 的狀態 hash），不錄狀態 | 採用 |
| [0005](0005-phase-and-rule-tables.md) | 比賽階段與項目規則用函式指標表，不用狀態類別階層 | 採用 |
| [0006](0006-tuning-as-one-flat-struct.md) | 所有數值放在一個扁平的 `Tuning` 結構，由一個 visitor 處理讀檔、hash 與覆寫 | 採用 |
| [0007](0007-box2d-world-per-thread.md) | 批次模擬每個執行緒一個 World，Box2D 的世界建立與刪除加鎖 | 採用 |
| [0008](0008-ghosts-in-the-simulation.md) | 鬼魂放在模擬 World、用座位的輸入移動 | 採用 |
| [0009](0009-single-player.md) | 一個人對三台電腦、建造台用滑鼠；拿掉精彩片段與投票 | 採用 |
| [0010](0010-workshop-style-and-build-flow.md) | 手作工作坊風格與中文介面；每回合先看項目卡、從範本開始、組裝不限時 | 採用 |
| [0011](0011-sound-and-hit-feel.md) | 音效、音樂與打擊感放在第五個 World（FX），全部用程式合成；頓格只延後 tick，不改模擬 | 採用 |
| [0012](0012-bot-personas-and-banter.md) | 三台電腦有名字與個性（大鐵牛、小慌張、皮蛋），個性只微調打法；垃圾話與記仇放在 FX World | 採用 |
| [0013](0013-highlight-replay.md) | 每回合結束後用輸入紀錄重跑最精彩的幾秒、0.5 倍速播放；只有人在看時才播 | 採用 |
| [0014](0014-local-multiplayer.md) | 本機多人：1P 用鍵盤滑鼠、2P–4P 用手把；第一張項目卡上按 Start 加入；項目卡與組裝輪流用同一個畫面 | 採用 |
| [0015](0015-rollback-netcode.md) | 線上對戰先做固定延遲的 lockstep，再用 Box2D 快照與 ECS 表格複製加上 rollback；只有比賽階段會倒回 | 提議 |
| [0016](0016-layered-modules.md) | 遊戲程式分成 data、simulation、flow、fx、view、app 六層，每層一個 CMake target；模組單向相依，由測試檢查 | 採用 |
| [0017](0017-naming-rules.md) | 命名規則：系統是動詞＋名詞，比賽項目叫 `Contest`，函式與檔名用 PascalCase、常數用 UPPER_SNAKE_CASE | 採用 |
| [0018](0018-events-as-entities.md) | 事件與請求是只活一個 tick 的實體，每種事件一個型別；事件放在模擬旁邊的獨立 World，不影響 hash | 採用 |
