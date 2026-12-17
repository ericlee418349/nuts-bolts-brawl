# Codex 與 Claude 分工

- **Codex 主導視覺**：美術方向、生圖與素材、介面版面、純顯示的程式改動，以及畫面驗收。本輪負責項目卡的場地示意圖與搶皇冠的道具辨識。
- **Claude 主導程式**：遊戲規則、物理、AI、相機與效能、重播、建置與測試。需要視覺實作配合時，先列出要改的檔案和介面。

開始前先看目前分支、`git status --short` 和本輪檔案範圍。同一個檔案同時由一方修改。需要交接時，只傳檔案或提交、驗證結果和待辦。畫面與程式可各自在負責範圍內驗證，共用的完整測試由整合方跑一次。

Codex 本輪範圍：`game/View/BriefView.cpp`、`BenchOverlay.cpp`、`ClickZones.cpp`、`Craft.*`、`Font.*`，以及 `ArenaView.cpp` 的皇冠與氣球繪製、`MatchView.cpp` 的對局介面與市集。相機、插值、畫面同步與遊戲規則由 Claude 負責，需改同一檔案時先交接。

本輪視覺交接（2026-12-13）：四種項目卡已有場地示意圖，搶皇冠的道具有維持正向的皇冠圖案。Windows Release 建置成功，已實拍四張卡與搶皇冠對局。`headless_determinism` 和 `replay_determinism` 通過。

後續試玩用兩位 subagent 分別重放上手流程與對局。第一輪改善按鈕對比、機體選取與插槽提示。第二輪修正倒數卡溢字、加上球門標記，並改善對局玩家辨識。第三輪讓市集顯示零件用途與逾時選取方式，讓氣球和輪子外觀不同，並用既有組裝規則判斷替換與優惠後的預算。複測發現重生前也可能成為鬼魂，鬼魂標記與操作提示改依目前機體與鬼魂狀態顯示。

實際視窗已驗證滑鼠選機體、Enter 進組裝、選插槽與替換零件。方向鍵切換在視窗自動化測試中未能確認。

續作整合在 Claude 的 `bot-personas` 分支，保留 AI 個性、對話和音效。新增回場倒數、側邊公告、成績卡排名依據、四回合結算，以及市集的下輪項目與已選零件說明。Windows Release 建置成功，整套 307 項測試通過。種子 2 的四回合自動試玩走到最終排名，已確認回場後切回機體按鍵、市集逾時選取，以及四輪得分與獎項欄可同頁顯示。

Claude 交接（2026-12-13，`highlight-replay` 分支）：加入精彩重播（[ADR 0013](adr/0013-highlight-replay.md)）。在 `match_view.cpp` 只加了兩處 `case MatchPhase::Highlight`（轉場標題「精彩重播」、呼叫 `highlight.render`），`match_view.hpp` 加一個 `HighlightView` 成員；重播畫面本身在 Claude 的 `view/highlight_view.cpp`。上下黑邊、字幕與主角圈的版面可由 Codex 調整，改之前先說。電腦對話框在 `view/banter_layer.cpp`，也可交給 Codex 調樣式。

Claude 交接（2026-12-14，`rename-nuts-bolts` 分支）：專案改名為「螺絲大亂鬥 (Nuts & Bolts Brawl)」。命名空間 `prosthetic::` 改成 `nuts_bolts::`，巨集與 CMake 選項前綴 `PROSTHETIC_` 改成 `NUTS_BOLTS_`，執行檔改為 `nuts_bolts`，`po_sim` 改為 `nb_sim`，紀錄檔副檔名改為 `.nbrec`，機體代碼前綴改為 `NB-`（舊的 `PO-` 代碼仍可貼上）。這次全域取代也改到 Codex 範圍內檔案的命名空間，只有名稱替換，沒有其他改動。舊的建置資料夾留有舊選項，建議重新設定。

Claude 交接（2026-12-17，`refactor/layered-modules` 分支）：遊戲程式分層（[ADR 0016](adr/0016-layered-modules.md)），玩法、畫面與聲音和改動前逐位元相同。Codex 範圍內的檔案留在 `game/view/`，只改了 include 行。兩個檔案換了位置：`game/theme.*` 移到 `game/data/theme.*`（include 仍寫 `"theme.hpp"`），`game/draw.*` 改名為 `game/view/touch_overlay.*`。`"sandbox/arena.hpp"` 改成 `"arena/arena.hpp"`；要用到項目規則時直接 include `"event/events.hpp"`，`match.hpp` 不再順便帶進來。`view/craft.cpp` 和 `view/bench_overlay.cpp` 在 `main` 上就不符合格式設定（本機 clang-format 18.0.3 檢查），這次沒有動，CI 的 `format` 檢查可能因此不過，請 Codex 下次改到時順手重排。

Claude 交接（2026-12-17，`refactor/naming-rules` 分支）：統一命名規則（[ADR 0017](adr/0017-naming-rules.md)），只換名稱，畫面、聲音與玩法和改動前逐位元相同。Codex 範圍內的檔案都在 `game/View/`，檔名改成 PascalCase（`match_view.cpp` → `MatchView.cpp`）。寫新程式時照[命名表](coding-standards.md#51-命名與格式)：函式 PascalCase、常數 UPPER_SNAKE_CASE、公開欄位維持 camelCase。常用的改名：`drawText` → `DrawUiText`（避開 Windows 的同名巨集）、`EventId` → `ContestType`、`EventRules` → `ContestRules`、`event/events.hpp` → `Contest/ContestRules.hpp`、`match/match.hpp` → `Match/MatchFlow.hpp`、`fx/fx.hpp` → `Fx/FxContext.hpp`、`bench/bench.hpp` → `Bench/BuildBench.hpp`。`View/Craft.cpp` 和 `View/BenchOverlay.cpp` 這次一併重排格式，上一段提到的格式問題已解決。改名前開的分支合併時會衝突，建議先合併或重開。

Claude 交接（2026-12-17，`refactor/event-entities` 分支）：事件改成各自的型別（[ADR 0018](adr/0018-events-as-entities.md)），畫面文字與樣式沒有改。Codex 範圍內改到 `BriefView.cpp`、`BenchOverlay.cpp`、`ClickZones.*`（`MatchCommand` → `MatchRequest`、`FindCommandAt` → `FindRequestAt`）與 `MatchView.cpp`（公告改讀 `Announcement::event`）。要看一個事件的種類時用 `std::visit` 或 `std::get_if<FallEvent>(&event)`，座位用 `GetEventPlayer`、`GetEventKnocker`。`View/Labels.*` 的 `FormatAnnouncementLine` 和 `FormatHighlightCaption` 改成直接收事件。

Claude 交接（2026-12-17，`doc/implementation-guides` 分支）：新增實作時參考的文件，入口是 [docs/README.md](README.md) 的表。和 Codex 有關的是 [presentation.md](presentation.md)（畫面與聲音的規則，加聲音與按鈕的步驟），以及 [recipes/](recipes/README.md) 裡標示「Codex 範圍」的幾列：新零件、新項目、新變異要補的名稱、記號與示意圖。只改了文件，沒有改程式。寫法和你們實際的做法不同時，直接改文件。
