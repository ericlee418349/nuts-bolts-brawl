# 螺絲大亂鬥 (Nuts & Bolts Brawl)

2D 物理派對遊戲：你和三台電腦各自用零件拼出一台「拼裝機器人」，再拿它去比窄橋競速、旋轉擂台、皇冠搶奪與相撲，零件會被打斷、撿回來接上。建造台用滑鼠點選，比賽用鍵盤或手把開。
這個分支是以 **C++20 從零重製**的 gameplay programmer 作品集：自寫 archetype ECS、確定性模擬與逐 tick 重播、機器人加批次模擬的平衡工具。

[![展示影片：項目卡、組裝台、窄橋、市集、皇冠搶奪、頒獎、總結算](docs/media/demo-sheet.jpg)](docs/media/demo.mp4)

▶ [展示影片（77 秒）](docs/media/demo.mp4)：項目卡 → 組裝台 → 窄橋 → 成績 → 市集 → 皇冠搶奪 → 頒獎 → 總結算。玩家的座位由 `--demo` 自己玩（頭上標著「你」），其他三台是電腦；用 `--demo --video` 逐 tick 錄下，再剪成重點。

## 10 分鐘導覽

| 時間 | 看什麼 | 從哪裡開始 |
|---|---|---|
| 2 分 | **ECS 與資料佈局**：16 KiB chunk 的 SoA archetype、可選 sparse 儲存、CommandBuffer、分階段排程；附與 sparse-set、OOP 的基準比較 | [engine/Ecs/World.hpp](engine/Ecs/World.hpp)、[docs/benchmarks.md](docs/benchmarks.md)、[ADR 0001](docs/adr/0001-archetype-ecs.md) |
| 3 分 | **確定性與重播**：只錄輸入加每 tick 狀態 hash；`--verify-replay` 指出第一個不一致的 tick；`--replay` 開視窗看重跑 | [game/Simulation/Replay/InputLog.hpp](game/Simulation/Replay/InputLog.hpp)、[ADR 0004](docs/adr/0004-determinism-by-input-log.md) |
| 3 分 | **玩法系統全是表格與元件**：比賽 11 個階段是一張函式表，5 個項目是另一張；零件是元件 + `DriveType`，市集、頒獎、鬼魂都在 M5 以「加一列」的方式加入 | [game/Flow/Match/UpdateMatchPhaseSystem.cpp](game/Flow/Match/UpdateMatchPhaseSystem.cpp)、[game/Simulation/Contest/Rules/](game/Simulation/Contest/Rules/)、[一個 tick 的系統清單](game/Simulation/Arena/SimulationStartup.cpp)、[ADR 0005](docs/adr/0005-phase-and-rule-tables.md) |
| 2 分 | **用工具做平衡**：`nb_sim` 在 8 個執行緒上 2.6 秒跑 480 場（輸出與執行緒數無關），`balance_report` 對照目標產生報告，每週 CI 自動跑 | [tools/nb_sim/main.cpp](tools/nb_sim/main.cpp)、[docs/balance/README.md](docs/balance/README.md) |

其他文件：

- 動手改程式前先看：[docs/README.md](docs/README.md)（依你要做的事找文件），加零件、項目、事件的步驟在 [docs/recipes/](docs/recipes/README.md)
- 架構與資料流：[docs/architecture.md](docs/architecture.md)（含一張圖看懂與比賽階段圖）
- 決策紀錄：[docs/adr/](docs/adr/README.md)；效能數據：[docs/performance.md](docs/performance.md)；待辦清單：[docs/backlog.md](docs/backlog.md)
- 設計規格：[docs/superpowers/specs/2026-12-11-cpp-remake-design.md](docs/superpowers/specs/2026-12-11-cpp-remake-design.md)；各里程碑的實作計畫：[docs/superpowers/plans/](docs/superpowers/plans/)
- 撰寫規範：[docs/coding-standards.md](docs/coding-standards.md)；網頁玩法驗證原型：[prototype/README.md](prototype/README.md)

## 進度（M0–M6 完成）

- **M0 引擎骨架：** `core`（Handle、SlotMap、FixedVector、RingBuffer、FrameArena、PoolAllocator、PCG32、hash、固定步長時脈）、
  archetype + sparse-set 混合儲存的 ECS（World、Query、CommandBuffer、分階段 Scheduler）、SDL3 視窗與無頭確定性檢查、
  鍵盤 / 手把 / 觸控輸入、模擬與畫面分開的 World、可熱重載的 JSON 資料檔、Catch2 單元測試、基準測試、CI。
- **M1 零件與建造台：** Box2D v3.2 物理層、8 種零件與藍圖（扁平陣列的零件樹）、由藍圖組出機體（RigBuilder）、
  4 鍵巨集驅動、零件受力斷裂與撿拾接回、所有數值集中在 [assets/tuning.json](assets/tuning.json)、
  四人分割畫面的建造台（邊改邊試駕）。
- **M2 比賽流程：** 三個項目（窄橋競速、旋轉擂台、皇冠搶奪）、兩種機器人（亂按型、效用評分型）、
  大廳 → 組裝 → 倒數 → 比賽 → 結果 → 總結算的狀態機（每階段是表格裡的 enter / tick / exit 函式）、
  名次積分 3-2-1-0、空位由機器人補上、整場比賽可以無畫面跑完並印出 hash。
- **M3 確定性與重播：** 每個項目留下輸入紀錄（種子、藍圖、數值、每 tick 的輸入與狀態 hash），可以存檔、重跑並逐 tick 比對；
  20 Hz 快照環形緩衝；自動偵測精彩片段（擊倒、自己掉下去、連續斷肢、長時間滯空、進球、搶先到終點）並依字幕檔產生字幕；
  比賽後四格同時播放、三類投票（最好笑、最帥、最慘），每票 1 分（快照、精彩片段與投票在單人版移除）。
- **M4 驗證工具：** `nb_sim` 用機器人平行跑上百場比賽（每個執行緒一個 World，輸出與執行緒數無關），
  10 台原型機體（[assets/archetypes.json](assets/archetypes.json)）加隨機藍圖（隨便拼／合理拼）；
  `balance_report` 依 [assets/balance_targets.json](assets/balance_targets.json) 算出規格 3.4 的指標，
  第一份報告在 [docs/balance/2026-12-11.md](docs/balance/2026-12-11.md)；每週 CI 跑四種變異，擋的指標超出範圍就失敗。
- **M5 精簡內容切片：** 拳擊手套（一按出拳、大擊退低傷害）與氣球（被動浮力、放氣衝刺、一撞就破）；
  第 4 個項目「相撲」（兩條命，圈子會越縮越小）；每個項目 30% 機率的變異（低重力，之後加入冰面與強風）；項目之間的市集（3 種零件打 5 折，總分最低的先挑）；
  沒有機體的玩家變成鬼魂在場上飛、每 8 秒丟香蕉皮或彈簧墊；最後的頒獎（最常斷肢、飛最久、最佳配角、最愛搗蛋的鬼、最常摔），每個 +1 分。
  M5 平衡報告與還沒達標的差距記錄在 [docs/balance/README.md](docs/balance/README.md#m5-之後的報告2026-12-11-m5)。
- **M6 作品集包裝：** 這份 README、[架構圖](docs/architecture.md#一張圖看懂)、8 份[決策紀錄](docs/adr/README.md)、
  [效能數據](docs/performance.md)（`--profile-match`：比賽中每 tick 平均約 18 µs，物理占六成）、展示影片（`--demo --video`）、[待辦清單](docs/backlog.md)。
- **M6 之後：** 第 11 種零件「喇叭」、冰面與強風變異、項目結束改由模擬判定、同分同名次、數值檔範圍檢查、
  鬼魂出現在精彩片段重播裡、視窗標題的模擬／繪製時間；完整清單在[待辦清單](docs/backlog.md#已完成m6-之後)。
- **單人版：** 固定一個人對三台電腦（不用加入，直接進組裝），整把鍵盤給玩家；建造台改成全螢幕、用滑鼠點插槽與零件，
  市集與總結算也能點；拿掉精彩片段、快照與投票，「飛最久」改由模擬計算，「最佳配角」改成沒贏過項目、擊倒最多的人
  （[ADR 0009](docs/adr/0009-single-player.md)）。
- **手作工作坊風格：** 牛皮紙、紙箱平台、膠帶、便利貼，機體像貼紙；介面改成繁體中文（OFL 授權的芫荽字型，隨遊戲附上）。
  每回合先看項目卡（怎樣算贏、要小心什麼、哪些零件好用）並挑一台範本，組裝不限時；組裝台左邊用滑鼠改、右邊隨時用鍵盤試走，
  按鍵貼紙與按鍵說明直接寫在畫面上；換畫面有紙張轉場，重擊與斷肢會跳出星星（[ADR 0010](docs/adr/0010-workshop-style-and-build-flow.md)）。
- **音效與打擊感：** 25 種全部用程式合成的聲音（紙箱悶響、膠帶撕裂、小丑喇叭、摔出場的滑音哨、出局的悲傷長號），「蹦–恰」背景小樂隊在比賽最後 10 秒加快；斷肢與擊倒會頓格、畫面震動。M 鍵或 `--mute` 關聲音，`--demo --video FILE --audio FILE.wav` 錄出帶聲音的影片（[ADR 0011](docs/adr/0011-sound-and-hit-feel.md)）。
- **電腦的個性與垃圾話：** 三台電腦叫大鐵牛、小慌張和皮蛋，打法各有偏好（莽撞、膽小、專整玩家）。擊倒你會嗆聲、被你擊倒會記仇並找機會報仇，頭上冒出紙片對話框並發出嘰哩咕嚕聲（[ADR 0012](docs/adr/0012-bot-personas-and-banter.md)）。
- **精彩重播：** 每個項目結束後，從輸入紀錄重跑這回合最精彩的幾秒（撞飛、進球、出局），以 0.5 倍速播放，聲音也跟著放慢變低，加上黑邊、主角圈與一句字幕；Enter 跳過（[ADR 0013](docs/adr/0013-highlight-replay.md)）。

## 建置

需要 CMake 3.28+ 與支援 C++20 的編譯器（Windows 用 MSVC，Linux 用 Clang）。相依套件（Catch2、SDL3、Box2D、nanobench、nlohmann/json）由 FetchContent 自動下載。

Windows / MSVC：最簡單是在專案資料夾執行 `build.bat`（會自己找到 Visual Studio 附的 CMake；第一次會先 configure 並下載相依套件）。
`build.bat debug` 建 Debug 版、`build.bat all` 連測試與工具一起建、`build.bat clean` 先刪掉建置資料夾、`build.bat run` 建完直接開遊戲，選項可以組合。
只想在 Rider 或 Visual Studio 看程式、跳轉語法時執行 `build.bat sln`：只下載相依套件並產生 `build\windows-msvc-release\NutsBolts.sln`，不編譯。`.sln` 不進版控（裡面是該台電腦的路徑），每台電腦各產生一次；新增檔案或改了 `CMakeLists.txt` 後再跑一次即可。需要 Visual Studio 2022 或 Build Tools。
也可以手動執行：

```
cmake --preset windows-msvc-debug
cmake --build --preset windows-msvc-debug
ctest --preset windows-msvc-debug
```

Linux / Clang（無頭環境需加 `-DSDL_UNIX_CONSOLE_BUILD=ON`）：

```
cmake --preset linux-clang-debug -DSDL_UNIX_CONSOLE_BUILD=ON
cmake --build --preset linux-clang-debug
ctest --preset linux-clang-debug
```

執行遊戲（直接進入組裝，`Esc` 關閉）：

```
build/windows-msvc-debug/game/Debug/nuts_bolts.exe                        # 視窗模式：你對三台電腦，組裝 → 三個項目 → 頒獎 → 總結算
build/windows-msvc-debug/game/Debug/nuts_bolts.exe --bots-only            # 四個機器人一場接一場打
build/windows-msvc-debug/game/Debug/nuts_bolts.exe --bench                # 只開建造台（試駕場）
build/windows-msvc-debug/game/Debug/nuts_bolts.exe --touch                # 顯示觸控介面，滑鼠可當手指測試
build/windows-msvc-debug/game/Debug/nuts_bolts.exe --headless-ticks 600   # 無畫面跑試駕場的固定腳本，印出狀態 hash
build/windows-msvc-debug/game/Debug/nuts_bolts.exe --headless-match 7     # 無畫面跑完一整場機器人比賽，印出分數與 hash
build/windows-msvc-debug/game/Debug/nuts_bolts.exe --headless-match 7 --save-records out  # 同上，並把每個項目的輸入紀錄存成 out/*.nbrec
build/windows-msvc-debug/game/Debug/nuts_bolts.exe --verify-replay out/seed7_round1.nbrec  # 重跑紀錄，逐 tick 比對 hash
build/windows-msvc-debug/game/Debug/nuts_bolts.exe --replay out/seed7_round1.nbrec         # 開視窗看紀錄重跑
build/windows-msvc-debug/game/Debug/nuts_bolts.exe --screenshot out.bmp --frame 600  # 機器人比賽跑到第 600 幀存成 BMP
build/windows-msvc-debug/game/Debug/nuts_bolts.exe --assets D:/my-assets   # 指定資料檔資料夾
build/windows-msvc-release/game/Release/nuts_bolts.exe --profile-match 1   # 無畫面打一場，逐 tick 計時並依系統分攤（用 Release 版）
build/windows-msvc-release/game/Release/nuts_bolts.exe --bots-only --seed 3 --record out --frame 2200 --frames 420  # 錄下第 2200 幀起的 7 秒（BMP）
build/windows-msvc-release/game/Release/nuts_bolts.exe --demo   # 遊戲自己玩你的座位：看項目卡、改組裝台、試走、比賽、逛市集
```

批次模擬與平衡報告（說明見 [docs/balance/README.md](docs/balance/README.md)）：

```
build/windows-msvc-debug/tools/Debug/nb_sim.exe --out results --seeds 1..20 --random-blueprints 400 --threads 8
build/windows-msvc-debug/tools/Debug/balance_report.exe --in results/results.jsonl --out report.md --title today
```

其他選項：`--seed N`（項目順序與機器人的亂數種子）、`--rounds 1-3`（比賽輪數）。`--screenshot` 搭配 `--bench` 時拍組裝台（預設第 120 幀），搭配 `--brief` 時拍第一回合的項目卡，否則拍機器人比賽（預設第 600 幀）。CI 的 linux-clang 工作每次都會拍這三張，放在 `screenshots` 產物裡。

`--demo` 讓遊戲自己玩你的座位一整場（`Match/Autopilot.hpp`：每個畫面停一下讓人看清楚，第一回合在組裝台加一個零件、翻一下「更多零件」再試走）。加上 `--video FILE` 會把每兩個 tick 的畫面以 1280×720、30 fps 的原始 RGB24 寫進 FILE，打完就結束，給 ffmpeg 轉成 MP4。CI 只在分支名稱含 `record` 或手動 Run workflow 時錄，放在 `demo-video` 產物裡。

### 調整資料檔

畫面顏色在 [assets/theme.json](assets/theme.json)，玩法數值（核心移動、每種零件的成本 / 力量 / 耐久、預算、物理設定）在 [assets/tuning.json](assets/tuning.json)。
遊戲開著的時候修改並存檔，約半秒內就會套用（主控台印出 `reloaded`）：顏色立即生效；數值會重開組裝台的試走道（設計保留），因為進行中的模擬不能中途換數值。
存了錯誤的內容時會印出哪個欄位有問題，並繼續使用上一次正確的值。開發時遊戲直接讀原始碼樹裡的 `assets/`，所以改的就是版控裡的檔案。
架構與「哪些資料檔可以熱重載」的規則見 [docs/architecture.md](docs/architecture.md#資料檔asset)。

### 操作

一個人玩 1 號位（畫面上標成「你」），其他三個位置是電腦。也可以 2–4 個人一起玩（[ADR 0014](docs/adr/0014-local-multiplayer.md)）：1P 用鍵盤滑鼠，其他人各拿一支手把，在第一張項目卡上按 Start 加入（或啟動時加 `--players N`）；項目卡與組裝台輪流用，畫面上的名字改成 1P–4P。玩家的輸入每 tick 整理成 4 bytes 的 `InputFrame`（移動軸、跳、撿、4 個動作鍵）；模擬只讀這個結構，所以鍵盤、手把、觸控對遊戲邏輯來說沒有差別。

| 裝置 | 移動 | 跳 | 撿 | 動作 1–4 |
|---|---|---|---|---|
| 鍵盤 | A / D 或 ← / →（W / S 或 ↑ / ↓ 上下） | Space | Shift | J K L ; 或 1 2 3 4 |
| 手把 | 左搖桿 / 十字鍵 | LB / RB / RT | LT | A B X Y |
| 觸控 | 左半邊任意處按下即為浮動搖桿 | JUMP 鈕 | PICK 鈕 | 1–4 鈕 |

自己掉下來的零件，機體撞到就會接回去；按住「撿」可以撿別人掉的。

每回合開頭是項目卡：左邊寫這個項目怎樣算贏、要小心什麼、哪些零件好用，右邊三張範本卡（第一回合是推薦的機體；之後第一張是你上一輪的機體）。點一張卡或用 ← / → 選，按「開始組裝！」或 Enter 把它放上組裝台。

組裝台（全螢幕、不限時）左邊是設計圖，用滑鼠改；右邊是試走道，隨時用比賽的按鍵開，不用切換。上方的步驟條會告訴你下一步：

| 操作 | 效果 |
|---|---|
| 點機體上的小圈（插槽） | 選這個位置；虛線圈是空的，旁邊的卡片顯示上面的零件 |
| 點下方零件列 | 空插槽：放上這種零件（輪子綁 J，其他綁 K L ; 裡還沒用的）；已有零件：換成這種。游標停著會顯示說明。零件列先放 6 種常用的，其他 5 種在「更多零件」分頁 |
| 點卡片上的 J K L ; | 切換這個零件在這個鍵的綁定（開 → 反向 → 關）；零件旁的貼紙寫著現在綁的鍵 |
| 右鍵點插槽，或「拆掉」、Delete | 拆掉這個零件與它上面的一切（退回成本） |
| 試走道 | A / D 移動、空白鍵跳、J K L ; 開零件；自己掉下來的零件，撞到就會接回去；按鍵說明依你的設計自動列在下面；「重來」放回起點 |
| Ctrl+C | 把現在的設計編成機體代碼，複製到剪貼簿 |
| Ctrl+V | 照剪貼簿裡的機體代碼組裝（要付得起；撿來的零件照原價算） |
| 「準備好了！」或 Enter | 開始比賽 |

機體代碼像 `NB-990M-180W-1R0G-4R0R-G828-0200`（內建的 rocket），可以貼給朋友。每個零件 22 位元（種類、接在哪、哪個插槽、四個鍵的綁定），最後 10 位元是檢查碼，用 Crockford base32 寫成四字一組；打錯字幾乎都會被擋下（檢查碼漏掉的機率約千分之一），大小寫、空白、把 0 打成 O 或 1 打成 l 都沒關係。`nuts_bolts --blueprint-codes` 會列出所有內建設計的代碼。

比賽流程：

| 畫面 | 操作 | 效果 |
|---|---|---|
| 項目卡 | 點卡片或 ← / →，Enter 開始組裝 | 挑一台範本，或繼續用自己的機體 |
| 組裝 | 見上表 | 三台電腦自己組裝；你按準備好就開始 |
| 比賽 | 同試走道 | 窄橋：先到終點旗；擂台、相撲：把別人推出去，最後留下的贏；皇冠：把皇冠帶進對方的球門 |
| 市集 | 點卡片或「跳過」（或 A / D、J、Space） | 買下一種零件（下次組裝第一個打折）或放棄；總分最低的先挑 |
| 鬼魂（沒有機體時） | 方向、動作 1 | 在場地上方飛、丟干擾物（每 8 秒一次） |
| 總結算 | 「再玩一次」、Enter 或 J | 再打一場 |

觸控介面在 iOS 上一律顯示；桌面版在第一次收到觸控事件或使用 `--touch` 時顯示。

### iOS

需要 macOS 與 Xcode 16 以上：

```
cmake --preset ios
cmake --build --preset ios-simulator   # 產生 build/ios/game/Release-iphonesimulator/nuts_bolts.app
cmake --build --preset ios-device      # 未簽章的實機版本
```

模擬器版本可以直接拖進已開機的 iOS Simulator 執行。實機版本需要用自己的 Apple 開發者帳號簽章：在 Xcode 開啟 `build/ios/NutsBolts.xcodeproj`，於 Signing & Capabilities 選擇 Team，並把 bundle id 換成自己的（configure 時加 `-DNUTS_BOLTS_IOS_BUNDLE_ID=com.yourname.nuts_bolts`）。

其他 preset：`windows-msvc-release`、`windows-msvc-bench`（關閉 assert，量測用）、`linux-clang-release`、`linux-clang-asan`（ASan + UBSan）。
常用選項：`NUTS_BOLTS_BUILD_TESTS`、`NUTS_BOLTS_BUILD_BENCH`、`NUTS_BOLTS_WARNINGS_AS_ERRORS`、`NUTS_BOLTS_ENABLE_ASSERTS`、`NUTS_BOLTS_ENABLE_ASAN`。

## 架構摘要

- `engine/`（不認識任何遊戲概念）：`nuts_bolts_engine` 有 `Core/` 基礎型別與容器、`Ecs/` 實體元件系統、`Input/` 輸入元件與觸控系統、`Physics/` Box2D 包裝、`Asset/` 資料檔 World；SDL3 包裝另外放在 `nuts_bolts_platform`（`Platform/`）。
- `game/` 分層，只能往下用，每層一個 CMake target（[ADR 0016](docs/adr/0016-layered-modules.md)）：`Data/` 數值、零件與藍圖 → `Simulation/` 機體、項目、鬼魂、機器人與重播紀錄 → `Flow/` 建造台與比賽階段 → `Fx/` 音效與打擊感 → `View/` 繪圖 → `App/` 視窗與命令列。`Batch/` 是批次模擬與平衡指標，給 `tools/` 的 `nb_sim` 與 `balance_report` 用。
- 五個 World：模擬（固定 60 Hz，唯一參與確定性 hash）、輸入、畫面、資料檔，加上音效與打擊感的 FX World（[ADR 0011](docs/adr/0011-sound-and-hit-feel.md)）。模擬 World 不知道畫面存在，畫面與 FX World 唯讀地看著它。
- 固定步長 60 Hz 模擬，模擬與呈現分離；模擬使用明確種子的 PCG32，不開 fast-math，目標是可重播、可無畫面批次模擬。
- ECS：預設把元件以 SoA 存在 16 KiB 的 chunk（archetype），常常加上／拿掉的元件可標成 `Storage::Sparse`。結構變更在遍歷期間寫進 `CommandBuffer`，tick 結束時統一套用。

細節（記憶體規則、ECS 注意事項、ID 分配決策、模組相依圖）見 [docs/architecture.md](docs/architecture.md)。
寫程式時要遵守的規範（struct/class、記憶體配置順序、ECS 元件與系統寫法、utility 函式）見 [docs/coding-standards.md](docs/coding-standards.md)。

## ECS 效能（摘要）

`nuts_bolts_bench` 以同一份工作量比較本引擎的 archetype ECS、純 sparse-set baseline 與 OOP（GameObject + 虛擬元件）。
以下為 Windows 11 / MSVC 19.44 / Ryzen 7 7700、Release 的結果（3 次執行的中位數，完整條件與變異見 [docs/benchmarks.md](docs/benchmarks.md)）：

- **線性遍歷較快：** 遍歷 2～4 種元件時，比 sparse-set baseline 快約 1.7～2.2 倍，比 OOP 快約 6～9 倍（每個實體約 0.5～0.9 ns）。
- **結構變更較慢（這是 archetype 的代價）：** 加上／拿掉 Table 元件（需搬移 archetype）比 sparse-set baseline 慢約 13～19 倍，在 10k 實體時甚至比 OOP 慢；
  大量建立／刪除實體（churn）比 sparse-set baseline 慢約 5 倍。把常切換的元件標成 `Storage::Sparse` 可降到約 13～23 ns，但仍比純 sparse-set 慢約 3～4 倍。
- 本遊戲比賽中的實體只有數百個，三種實作的差異在遊戲內都不會成為瓶頸；採用 archetype ECS 是刻意的作品集展示。

重現方式見 [docs/benchmarks.md](docs/benchmarks.md#重現方式)。

## 遊戲效能（摘要）

Release 版（assert 開啟）無畫面打完整場機器人比賽：項目中每 tick 平均 17～19 µs、p99 約 30 µs、最差約 300 µs（60 Hz 預算是 16,667 µs）；
其中 Box2D 占 55～60%，全部玩法系統加起來每 tick 不到 7 µs。一場 4～5 分鐘的比賽 0.17 秒跑完。細節與重現指令見 [docs/performance.md](docs/performance.md)。

## CI

`.github/workflows/ci.yml`：Windows（MSVC Debug 與 Release）、Linux（Clang Debug）、Linux（Clang ASan + UBSan）建置並執行 ctest（含 `headless_determinism`），另有 clang-format 檢查與 iOS 建置（macOS runner，不跑測試）。
為了省 Actions 額度，CI 不會自動跑每個 PR：PR 要加上 `ci` 標籤才跑 MSVC Debug、Clang Debug 與格式檢查（新提交後要重跑，就拿掉標籤再加回去）；合併進 main 時跑同樣三項；Release、ASan、clang-tidy 與 iOS 只在手動執行（Run workflow）時跑。只改文件的提交不觸發。
`.github/workflows/nightly-balance.yml`：每週一（台北 02:00）、而且 main 這一週有新提交時，用 Release 版跑 `nb_sim`（50 個種子、1000 個隨機藍圖）並產生平衡報告，報告貼在該次執行的摘要頁，結果與可疑場次的紀錄上傳成 `balance-report` artifact；擋的指標超出範圍就讓它失敗。
手動執行會上傳兩個 artifact：`nuts_bolts-windows-x64`（Release 版 `nuts_bolts.exe` 與 `assets/` 資料夾）與 `nuts_bolts-ios`（未簽章的實機 `.app` 與模擬器 `.app`，各自壓成 zip），可在 GitHub Actions 該次執行的頁面下載。
