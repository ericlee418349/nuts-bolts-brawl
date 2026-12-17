# 加一種零件

**什麼時候讀：** 要新增一種可以裝在機體上的零件時。

可以參考的提交：`56ed676`（喇叭）、`da8f7fc`（磁鐵、吸盤腳、膠帶捲）。當時的檔名後來改過，以下表為準。

## 先選驅動方式

能沿用現有的 `DriveType` 就沿用，後面的步驟會少一半。

| 想要的感覺 | `DriveType` | 例子 |
|---|---|---|
| 按住就轉到某個角度 | `Servo` | 手臂、槳板 |
| 按住就一直轉 | `Spin` | 輪子、旋刀 |
| 按住就伸長 | `Piston` | 推桿 |
| 按住就推，會耗燃料 | `Thrust`、`Buoyant` | 噴射、氣球 |
| 按一下開、再按一下關 | `Grab` | 夾子 |
| 按一下觸發，要等冷卻 | `Punch`、`Honk` | 拳套、喇叭 |
| 按住就吸引附近的東西 | `Magnet` | 磁鐵 |
| 按住就黏住地面或牆壁 | `Suction` | 吸盤腳 |
| 不用按鍵 | `None` | 秤砣、膠帶捲 |

都不適合時才加新的 `DriveType`。

## 步驟

種類最多 16 種，因為機體代碼用 4 個位元存種類（`BlueprintCode.cpp` 有 `static_assert`）。

### 資料

| # | 檔案 | 做什麼 | 漏掉時 |
|---|---|---|---|
| 1 | `Data/Tuning/Tuning.hpp` | `PART_TYPE_COUNT` 加一，`PART_KEYS` 最後加上 JSON 用的名字 | 讀數值時當掉 |
| 2 | `Data/Parts/PartCatalog.hpp` | `PartType` 加在 `Count` 前面 | 編譯失敗 |
| 3 | `Data/Parts/PartCatalog.cpp` | `GEOMETRY` 加一列：形狀、關節、驅動方式、插槽 | 編譯得過，零件沒有名字也沒有形狀 |
| 4 | `Data/Tuning/Tuning.cpp`、`assets/tuning.json` | 兩邊填同樣的數值。要新欄位時見[加一個數值](tuning.md) | 測試失敗 |

### 行為

只有加了新的 `DriveType`，或零件要記住自己的狀態時才需要。

| # | 檔案 | 做什麼 | 漏掉時 |
|---|---|---|---|
| 5 | `Simulation/Rig/RigComponents.*` | 狀態元件與註冊 | 第一次用到就觸發 assert |
| 6 | `Simulation/Rig/RigSpawn.cpp` | `SpawnRigNodes` 裡依驅動方式掛上元件 | `DrivePartSystem` 第一次處理它就當掉 |
| 7 | `Simulation/Rig/Systems/DrivePartSystem.cpp` | `switch` 加一個 `case`；影響到別台機體的效果另外寫系統 | 按了沒反應 |
| 8 | `Simulation/Rig/RigHash.cpp` | 冷卻、燃料、開關加進 hash | 沒有人會發現 |
| 9 | 會抓住別的東西時 | 自己的系統在零件脫離機體時放手，見[下面](#會抓住東西的零件要想好怎麼放手) | 斷掉的零件還黏著別人 |

### 電腦與平衡

| # | 檔案 | 做什麼 | 漏掉時 |
|---|---|---|---|
| 10 | `Simulation/Bot/BotParts.cpp` | 告訴機器人這個鍵是用來移動、打人還是抓地 | 機器人裝了也不會用 |
| 11 | `Batch/RandomBlueprint.cpp` | `SENSIBLE_WEIGHTS` 加一個數字 | 「合理」的那一半隨機機體永遠抽不到它 |
| 12 | `Data/Blueprint/Archetypes.cpp`、`assets/archetypes.json` | 加一台用到它的原型機體，見[下面](#加一台原型機體) | `nb_sim` 量不到這個零件的強弱 |
| 13 | `Simulation/Bot/BotDesign.cpp` | 想讓電腦選用新原型時，填入 `nb_sim` 量到的勝率並放進一組 | 電腦永遠不會用它 |

### 比賽與回饋

| # | 檔案 | 做什麼 | 漏掉時 |
|---|---|---|---|
| 14 | `Flow/Match/ArenaEventReaders.cpp` | 能推動機體前進的驅動方式加進 `TallyCarry` 的 `switch` | 成績卡不會說「靠它前進了幾公尺」 |
| 15 | `Flow/Match/DesignNote.cpp` | 用來打人的零件加進那份清單，能飛的加進另一份 | 成績卡不會提到它 |
| 16 | `Fx/FxContext.cpp` | `PlayGameEventSound` 依 `e.part` 選聲音 | 用到別種零件的聲音 |
| 17 | `Flow/Bench/BuildBench.hpp` | 新手馬上會用到的才加進 `COMMON_PARTS` | 自動放在「更多零件」，通常這樣就好 |

### 畫面（Codex 範圍，先交接）

| # | 檔案 | 做什麼 | 漏掉時 |
|---|---|---|---|
| 18 | `View/Labels.cpp` | `PARTS` 加中文名稱和一句說明 | `TextTests` 失敗 |
| 19 | `View/Craft.cpp` | `DrawPartMark` 加辨識用的記號 | 看起來和別的零件一樣 |

## 會抓住東西的零件要想好怎麼放手

夾子、吸盤腳、膠帶捲會在兩個物體之間多建一個關節。下列情況都會讓關節的一端消失，每一種都要處理：

- 零件自己斷掉。
- 整台機體摔下去重生。
- 被抓住的機體或殘骸消失。

Box2D 刪除物體時會一起刪掉上面的關節，所以存下來的關節 ID 可能已經失效。每次使用前先用 `b2Joint_IsValid` 檢查。

照 `UpdateSuctionSystem` 的寫法：在自己的系統裡，看到零件的 `owner` 已經不是一台機體（`Rig` 拿不到）就刪掉關節。夾子是另一種寫法，由 `DetachPart` 呼叫 `ReleaseGrip`；新零件不要再往 `DetachPart` 加特例。

## 加一台原型機體

原型機體同時是項目卡的範本、電腦的設計和 `nb_sim` 的測試對象。

| # | 檔案 | 做什麼 | 漏掉時 |
|---|---|---|---|
| 1 | `Data/Blueprint/Archetypes.cpp`、`assets/archetypes.json` | 兩邊寫一樣的內容，放在最後兩台對照組（`core-only` 開始）前面 | 測試失敗 |
| 2 | `tests/Game/BatchTests.cpp` | 「eleven legal rigs」的數量與索引 | 測試失敗 |
| 3 | `View/Labels.cpp` | `TEMPLATES` 加名稱和一句介紹（Codex 範圍） | 範本卡顯示成「我的機體」 |
| 4 | `Flow/Match/BriefOptions.cpp` | 想在某個項目優先推薦時，放進 `CONTEST_TEMPLATES` | 只有前面的買不起時才會出現 |

## 測試

| 測什麼 | 放哪裡 |
|---|---|
| 放著不會自己斷、操作後不會亂飛 | 不用寫，「every part rests without breaking and survives being driven」會跑過每一種零件 |
| 它該做的事（推、拉、抓）真的發生 | `RigPhysicsTests.cpp`，用 `Sandbox` 和 `MakeCoreWith` |
| 效果有範圍：不影響自己、不影響範圍外 | 同上，參考喇叭的測試 |
| 冷卻或時間上限有效 | 同上，參考吸盤腳的測試 |

最後跑一次 `nb_sim`：新零件不能讓某個原型的勝率超過目標，舊零件的數字也不該有明顯變化。
