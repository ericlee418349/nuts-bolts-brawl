# 加一個東西的步驟

**什麼時候讀：** 要替遊戲加零件、項目、事件、比賽階段、數值或系統，動手之前。

先用這張表找到對應的那一份，再回來看下面的共同規則。

| 你要加的東西 | 步驟 | 最接近的現有例子 |
|---|---|---|
| 一個調整用的數值 | [數值](tuning.md) | `sumo.suddenDeath` |
| 機體或場地每個 tick 都要做的事 | [系統與元件](systems.md) | `ApplyHornBlastSystem` |
| 零件 | [零件](parts.md) | 喇叭（按一下觸發）、吸盤腳（按住、會黏住東西） |
| 比賽項目 | [項目與變異](contests.md) | 爬坡賽 |
| 變異（低重力、冰面這類） | [項目與變異](contests.md#加一種變異) | 強風 |
| 「發生了某件事」，給聲音、公告、統計用 | [事件與請求](events.md) | `GhostDropEvent` |
| 玩家在畫面上能點的動作 | [事件與請求](events.md#加一種請求) | `MatchRequestType::Pass` |
| 比賽流程的新畫面 | [比賽階段](match-phases.md) | 市集 |
| 音效、畫面文字、按鈕 | [presentation.md](../presentation.md) | |

要做的事跨好幾列時，由上往下做：先有數值和系統，再接到零件或項目，最後才是聲音和畫面。

## 新的種類加在列舉最後面

`PartType`、`ContestType`、`Mutator` 的編號會寫進紀錄檔，零件的編號還會寫進玩家分享的機體代碼。新的一律加在 `Count` 前面那一格。插在中間的話，別人貼上舊代碼時輪子會變成推桿，而且檢查碼照樣通過。

## 表格少一列不會編譯失敗

很多資料放在 `std::array<…, PART_TYPE_COUNT>` 這樣的表裡，依列舉的順序排。少寫一列時 C++ 會默默補零，得到沒有名字、沒有形狀的東西。

找出所有要補的表：

```bash
git grep -nE "PART_TYPE_COUNT|CONTEST_COUNT|MUTATOR_COUNT" -- game tools tests
```

## 漏掉 `case` 不一定有警告

| 情況 | 誰會提醒你 |
|---|---|
| `std::visit(Overloaded{…})` 少一種，也沒有 `const auto&` | 所有編譯器都編譯失敗 |
| `switch` 沒有 `default`，少一個 `case` | 只有 Clang 和 GCC 會警告。**在 Windows 用 MSVC 建置不會有任何訊息** |
| `switch` 有 `default` | 沒有人 |
| `if (type == …)` 或手寫的清單 | 沒有人 |

加完種類以後，用一個同類的名字搜尋，逐一看過每個出現的地方。例如加新項目時：

```bash
git grep -nE "ContestType::(Hill|Sumo)" -- game tools tests
```

自己寫新的分派時，`switch` 列出每一種、不寫 `default`，之後的人才有機會被提醒。

## 新檔案要寫進 CMake

每個 `.cpp` 都逐一列在 `game/CMakeLists.txt` 或 `tests/CMakeLists.txt`。漏掉遊戲的檔案會連結失敗；漏掉測試檔則什麼都不會發生，只是那些測試從來沒有跑過。

標頭從該層的根開始寫（`"Rig/RigComponents.hpp"`）。找不到標頭時，多半是用到了上層的東西，先想放的位置對不對，不要去改 CMake 的相依。

## 收尾

- [ ] 測試寫了，也跑過[對應的檢查](../testing.md#改了什麼就跑什麼)。
- [ ] 需要時升了 `INPUT_LOG_VERSION`（[對照表](../determinism.md#什麼時候升-input_log_version)）。
- [ ] 影響玩法的改動跑了 `nb_sim`，報告放進 [balance/](../balance/README.md)。
- [ ] 改到 [Codex 範圍](../coordination.md)的檔案，已經在那份文件補上交接。
- [ ] 步驟和這裡寫的不一樣時，順手改這裡。
