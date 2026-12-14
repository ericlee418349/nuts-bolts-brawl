# M6 作品集包裝 實作計畫

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [x]`) syntax for tracking.

**Goal:** 規格第 4 節的 M6：README、架構圖、決策紀錄（ADR）、效能數據、展示影片，加上 `docs/backlog.md`。完成判準：面試官 10 分鐘內看懂。

**Architecture:** 只有一處程式改動：遊戲執行檔多兩個量測／錄影用的選項（`--profile-match SEED`、比賽版的 `--record`），其餘都是文件。效能數據與影片都用 Release 版產生，並寫下重現指令。

**Tech Stack:** Markdown（GitHub 會畫 mermaid）、ffmpeg（只用來把 BMP 影格編成 MP4，不是建置相依）。

**Spec:** `docs/superpowers/specs/2026-12-11-cpp-remake-design.md`（第 4 節 M6 與待辦清單）

## Global Constraints

- 文件用中文；commit 訊息與程式註解用英文；遊戲內文字用英文。
- README 的第一個畫面（不捲動）就要回答：這是什麼、看影片、最值得看的三件事在哪裡。
- 數字一律寫出測試環境與重現指令；不寫沒量過的數字。
- 影片檔要小（< 3 MB），放在 `docs/media/`。

## Review Focus

1. **README 的連結：** 每個相對連結都要指到存在的檔案或標題。
2. **效能數字與環境：** 表中的數字和 `--profile-match` 的實際輸出一致，並註明 assert 開啟。
3. **`--record` 的舊用法：** 不加 `--bots-only` 時仍是建造台的 8 秒觸控示範（iOS 宣傳用的錄影不能壞）。
4. **ADR 與現況一致：** 每份 ADR 描述的是程式碼現在的樣子（例如元件註冊清單、`kInputLogVersion`）。
5. **待辦清單完整：** 規格第 4 節列出的延後項目全部出現在 `docs/backlog.md`。

---

### Task 1: 量測與錄影選項

**Files:** Modify `game/main.cpp`

- [x] `--profile-match SEED`：機器人整場比賽，每個 tick 計時；印出整場耗時、項目 tick 的平均／p99／最差，以及每個 Arena 系統的 µs/tick 與占比（讀 `Scheduler::stats()` 的 `lastMs`）。
- [x] `--record DIR` 加 `--bots-only` 時錄比賽：從 `--frame N` 開始存 `--frames M` 張（預設 480）；不加 `--bots-only` 時維持建造台示範。
- [x] Release 版跑種子 1、2、3，確認數字合理（項目 tick 平均約 15–18 µs）。

### Task 2: 效能數據

**Files:** Create `docs/performance.md`

- [x] 比賽成本表（3 個種子）、系統占比表、nb_sim 1 與 8 執行緒的耗時與輸出一致性、記憶體規則對應的測試、重現指令。

### Task 3: 決策紀錄與待辦清單

**Files:** Create `docs/adr/README.md`、`docs/adr/0001`–`0008`、`docs/backlog.md`

- [x] 8 份 ADR：archetype ECS、元件 ID、四個 World、輸入紀錄重播、階段與規則表、扁平 Tuning、每執行緒一個 World、鬼魂放在模擬 World。每份寫背景、決定、考慮過的做法、後果。
- [x] 待辦清單：規格第 4 節的延後內容、平衡報告的差距、實作中發現的技術債。

### Task 4: 架構圖與 README

**Files:** Modify `docs/architecture.md`、`README.md`；Create `docs/media/demo.mp4`、`docs/media/demo-sheet.jpg`

- [x] 架構文件開頭加「一張圖看懂」：輸入 → 比賽 → Arena → 畫面的資料流，以及工具（nb_sim、balance_report）怎麼重用同一個 Arena；加比賽階段的狀態圖。
- [x] 展示影片：Release 版、種子 3，建造台 → 相撲 → 投票 → 市集 → 窄橋（低重力）→ 皇冠搶奪 → 頒獎 → 總結算，約 50 秒。
- [x] README 第一個畫面：一句話介紹、影片、「10 分鐘導覽」（三個最值得看的地方與對應的程式碼）、進度加 M6。
