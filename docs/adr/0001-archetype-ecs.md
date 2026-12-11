# 0001：自寫 archetype + sparse-set 混合儲存的 ECS

- **狀態：** 採用（M0）
- **相關：** [設計規格第 5 節](../superpowers/specs/2026-12-11-cpp-remake-design.md)、[效能基準](../benchmarks.md)

## 背景

這是 gameplay programmer 的作品集。面試官想看到的是：資料怎麼擺、系統怎麼排、確定性與重播怎麼做。遊戲本身的實體只有數百個，效能不是瓶頸。

## 決定

在 `engine/ecs/` 自寫 ECS：元件預設以 SoA 存在 16 KiB 的 chunk（archetype）；常常加上又拿掉的元件可以標成 `Storage::Sparse`，存在 sparse set 裡，不會觸發 archetype 搬移。結構變更在遍歷時寫進 `CommandBuffer`，tick 結束統一套用。系統是普通的函式指標，依階段排程。

所有子系統（輸入、畫面、資料檔、比賽流程、建造台）都用元件 + 系統寫，不寫 manager 類別。

## 考慮過的做法

| 做法 | 為什麼沒選 |
|---|---|
| GameObject + 虛擬元件 | 看不出資料佈局的能力；虛擬呼叫與指標追逐是作品集想對比的對象 |
| 純 sparse set（類 EnTT） | 結構變更快，但多元件遍歷較慢；也較難展示 chunk 與 SoA |
| 直接用 EnTT / flecs | 能用，但作品集看不到自己的設計 |

## 後果

- 遍歷 2～4 種元件比 sparse-set baseline 快約 1.7～2.2 倍、比 OOP 快約 6～9 倍；加上／拿掉 Table 元件比 sparse-set 慢 13～19 倍（[數字](../benchmarks.md)）。所以玩法程式碼要選對儲存方式：`Punch`、`Ghost` 這類短命狀態用元件，但會被頻繁切換的旗標要標 Sparse。
- 元件指標在結構變更後會失效，規範寫在 [coding-standards.md](../coding-standards.md)：不跨結構變更持有指標。
