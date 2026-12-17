# 文件索引

動手前先看這張表，只讀和手上的事有關的那一份。每份文件第一段都寫了「什麼時候讀」。

## 要動手寫程式

| 你正要做的事 | 讀這份 |
|---|---|
| 寫 `engine/` 或 `game/` 的任何 C++ | [coding-standards.md](coding-standards.md)：命名、ECS 寫法、記憶體 |
| 找某個行為寫在哪裡，或想知道一件事在哪個時間點發生 | [locating-code.md](locating-code.md) |
| 加零件、項目、事件、比賽階段、數值、系統 | [recipes/](recipes/README.md)：一站一站的步驟 |
| 改 `game/Simulation/` 裡的任何東西 | [determinism.md](determinism.md)：哪些寫法會讓重播對不上 |
| 改畫面、音效、介面文字或按鈕 | [presentation.md](presentation.md) |
| 寫測試，或改完想知道要跑哪些檢查 | [testing.md](testing.md) |
| 調平衡、看 `nb_sim` 的報告 | [balance/README.md](balance/README.md) |
| 確認檔案由誰改（Codex 或 Claude） | [coordination.md](coordination.md) |

## 要了解現況

| 你想知道的事 | 讀這份 |
|---|---|
| 各層、五個 World、一場比賽怎麼跑 | [architecture.md](architecture.md) |
| 當初為什麼這樣決定、考慮過什麼 | [adr/](adr/README.md) |
| 還有什麼沒做 | [backlog.md](backlog.md) |
| 一個 tick 花多久、ECS 和其他做法的比較 | [performance.md](performance.md)、[benchmarks.md](benchmarks.md) |
| 某次大改動當時的設計與計畫 | [superpowers/specs/](superpowers/specs/)、[superpowers/plans/](superpowers/plans/) |

## 要寫文件

新增或修改 `docs/` 之前讀 [doc-conventions.md](doc-conventions.md)。
