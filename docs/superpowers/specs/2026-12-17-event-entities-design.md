# 事件改成實體：設計

日期：2026-12-17　分支：`refactor/event-entities`

## 目的

每種事件有自己的型別，讀取的程式只拿需要的那幾種；事件和其他東西一樣是 ECS 裡的實體，不再是單例裡的一個陣列。

現在的 `GameEvent` 用同一組欄位裝 13 種事件，所以欄位的意思要看種類才知道：`other` 有時是對手、有時是名次，`part` 用 `0xfd`、`0xfe`、`0xff` 表示「機體本身」「陷阱」「沒有」。讀錯了也能編譯。

## 不變的東西

玩法、`.nbrec` 重播檔、狀態 hash、`nb_sim` 的輸出、聲音，以及畫面（下面「順便修正」的一點除外）。用改動前錄好的輸出逐位元比對。

## 做法的選擇

| 做法 | 取捨 | 結果 |
|---|---|---|
| A：每個事件一個實體，沿用 `GameEvent` | 改動集中，但欄位混用還在 | |
| B：再拆成各自的型別 | 讀取端都要改，要另外記先後順序 | 採用 |
| C：模擬動作也改成請求（斷肢、重生） | 會改變執行時機，舊紀錄檔失效 | 不做 |

## 事件放在哪裡

每個 `Arena` 多一個**事件 World**。事件不放進模擬 World，因為：

- 有些事件是在走訪實體的途中送出的，這時模擬 World 不能新增實體。
- 事件不會占用模擬的實體編號或 archetype，遍歷順序和 hash 就不會變。
- 以後做 rollback 時，模擬 World 的快照不必處理事件。

`engine/Ecs/EventWorld.hpp` 提供共用的做法：

- `AttachEventWorld(world, events, capacity)`：`EventWorld` 單例記住事件 World 在哪裡，擁有者是 `Arena`。
- `SendEvent(world, event)`：生成一個實體，帶事件本身和 `EventOrder`（這個 tick 的第幾個）。滿了就丟掉，和現在一樣。
- `ForEachEvent<A, B>(world, fn)`：依發生順序走訪指定的種類。
- `ClearEvents(world)`：刪掉所有事件。`BeginTickSystem` 在每個 tick 開頭呼叫，所以 `Arena::Step` 之後還讀得到。

## 事件型別

| 模組 | 型別 | 座標與玩家以外的欄位 |
|---|---|---|
| `Rig/RigEvents.hpp` | `JumpEvent`、`AttachEvent` | |
| | `PartFiredEvent`（原 `Piston`）、`GrabEvent`、`BreakEvent` | `part` |
| | `RigHitEvent` | `attacker`、`weapon` |
| `Contest/ContestEvents.hpp` | `RespawnEvent`、`EliminatedEvent`、`GoalEvent`、`OwnGoalEvent`、`GhostDropEvent` | |
| | `FallEvent` | `std::optional<Knockout>`（誰、用什麼） |
| | `FinishEvent` | `place` |
| `Physics/PhysicsComponents.hpp` | `physics::HitEvent` | 不變 |

`HitWeapon` 取代 `part` 的特殊值：`{HitWeaponType::Unknown / Part / Core / Trap, part}`。

`Arena/GameEvents.hpp` 用 `GameEvent = std::variant<…>` 列出全部種類，給需要保存事件的地方使用（`SoundFeed`、`Announcement`、`HighlightMoment`）。讀取用 `std::visit`，漏掉一種就編譯不過。

## 請求

`MatchCommand` 改名 `MatchRequest`，每個請求是比賽 World 裡的一個實體，處理完那個 tick 就刪掉。同一個 tick 最多 8 個，和現在一樣。

## 不動的部分

- `MatchFeed`、`EffectFeed`、`SoundFeed`：畫面一幀可能跑好幾個 tick，事件要留到畫面讀過為止。
- `SoundCue` 本來就是實體。
- `BenchCommand` 是一次編輯的內容，不是請求佇列。

## 順便修正

精彩重播把 `other` 一律當成對手的座位，但衝線事件的 `other` 是名次。第一名衝線時名次是 1，剛好是第二個座位的編號，所以：

- 多人同玩時，電腦第一個衝線也會被當成「和玩家有關」，分數多算一半。
- 衝線的機體如果已經不在場上，鏡頭會改跟著第二個座位。

拆型別後 `FinishEvent` 沒有對手欄位，這個錯誤就寫不出來了。這是唯一預期的差異。
