# 0002：元件型別 ID 依註冊順序分配

- **狀態：** 採用（M0），取代規格原本的「編譯期決定」
- **詳細：** [architecture.md 的同名小節](../architecture.md#決策元件型別-id-依註冊順序分配)

## 背景

元件 ID 決定 archetype 的排序，進而決定遍歷順序。遍歷順序會影響物理與規則的處理順序，也就影響確定性 hash 和重播。

## 決定

每個 `World` 明確呼叫 `registerComponent<T>(name)`，ID 依註冊順序從 0 開始。型別查表用 template static 變數的位址當 key，不用 RTTI。上限 64 種，`ComponentMask` 是一個 `u64`。

## 考慮過的做法

- **編譯期 ID（`typeid` hash 或靜態計數器）：** 可能隨連結順序或翻譯單元的初始化順序改變，同一份程式碼在不同建置下的 hash 可能不同。
- **用名稱字串當 key：** 查表變慢，且要處理重名。

## 後果

- 所有 Arena 都由 `registerSimulationComponents` 註冊同一份清單，所以「哪個 Arena 先建立」不會影響 ID。新增元件（例如 M5 的 `Ghost`）要加進這份清單。
- 忘記註冊會在 `id<T>()` 觸發 assert；這是刻意的，比靜默分配一個 ID 好查。
